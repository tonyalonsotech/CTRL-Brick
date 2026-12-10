// Linux DRM scan-out access (shared with CTRL EQ).
//
// The MPC application owns the display (it is the DRM master and runs as root). The plugin runs
// inside that process, so it may open the card again and look at what the CRTC is showing:
//   GETRESOURCES -> CRTC ids, GETCRTC -> the framebuffer id currently scanned out,
//   GETFB2 (or GETFB) -> GEM handle, size, pitch, format of that framebuffer,
//   PRIME_HANDLE_TO_FD + mmap -> CPU mapping through a dma-buf ("shared"),
//   or MODE_MAP_DUMB + mmap on the card fd ("direct") as a fallback.
// Only linear 32-bit XR24/AR24 buffers are used. The application flips between a small set of
// buffers, so up to kSlots mappings are kept.
// The ioctl structures below are written from the Linux UAPI definitions (no libdrm needed).
#if defined(__linux__)
#include "screen.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <ctime>

namespace ctbk {

namespace drm {
struct CardRes { uint64_t fbs, crtcs, connectors, encoders; uint32_t countFbs, countCrtcs, countConnectors, countEncoders; uint32_t minW, maxW, minH, maxH; };
struct ModeInfo { uint32_t clock; uint16_t hdisplay, hsyncStart, hsyncEnd, htotal, hskew; uint16_t vdisplay, vsyncStart, vsyncEnd, vtotal, vscan; uint32_t vrefresh, flags, type; char name[32]; };
struct Crtc { uint64_t setConnectorsPtr; uint32_t countConnectors, crtcId, fbId, x, y, gammaSize, modeValid; ModeInfo mode; };
struct FbCmd { uint32_t fbId, width, height, pitch, bpp, depth, handle; };
struct FbCmd2 { uint32_t fbId, width, height, pixelFormat, flags; uint32_t handles[4], pitches[4], offsets[4]; uint64_t modifier[4]; };
struct PrimeHandle { uint32_t handle, flags; int32_t fd; };
struct MapDumb { uint32_t handle, pad; uint64_t offset; };
struct GemClose { uint32_t handle, pad; };
struct VblankReq { uint32_t type, sequence; unsigned long signal; };
struct VblankReply { uint32_t type, sequence; long sec, usec; };
union WaitVblank { VblankReq req; VblankReply rep; };

constexpr unsigned long kGetResources = _IOWR('d', 0xA0, CardRes);
constexpr unsigned long kGetCrtc = _IOWR('d', 0xA1, Crtc);
constexpr unsigned long kGetFb = _IOWR('d', 0xAD, FbCmd);
constexpr unsigned long kGetFb2 = _IOWR('d', 0xCE, FbCmd2);
constexpr unsigned long kPrimeHandleToFd = _IOWR('d', 0x2D, PrimeHandle);
constexpr unsigned long kMapDumb = _IOWR('d', 0xB3, MapDumb);
constexpr unsigned long kGemClose = _IOW('d', 0x09, GemClose);
constexpr unsigned long kWaitVblank = _IOWR('d', 0x3A, WaitVblank);

constexpr uint32_t fourcc(char a, char b, char c, char d) { return uint32_t(a) | uint32_t(b) << 8 | uint32_t(c) << 16 | uint32_t(d) << 24; }
constexpr uint32_t kXR24 = fourcc('X', 'R', '2', '4'), kAR24 = fourcc('A', 'R', '2', '4');
constexpr uint64_t kModLinear = 0, kModInvalid = 0x00ffffffffffffffull;
constexpr uint32_t kFbModifiers = 2;
constexpr uint32_t kVblankRelative = 0x1;
constexpr int kHighCrtcShift = 1;

int xioctl(int fd, unsigned long req, void* arg) {
    int r;
    do r = ioctl(fd, req, arg);
    while (r == -1 && (errno == EINTR || errno == EAGAIN));
    return r;
}
}  // namespace drm

class DrmScreen final : public ScreenDevice {
public:
    ~DrmScreen() override { close(); }
    const char* name() const override { return "drm"; }

    bool open(const LogFn& log) override {
        close();
        char path[32], msg[160];
        for (int card = 0; card < 4 && fd_ < 0; ++card) {
            snprintf(path, sizeof path, "/dev/dri/card%d", card);
            const int fd = ::open(path, O_RDWR | O_CLOEXEC);
            if (fd < 0) { snprintf(msg, sizeof msg, "drm: %s cannot be opened (errno %d)", path, errno); log(msg); continue; }
            uint32_t crtcs[16] = {};
            drm::CardRes res{};
            res.crtcs = uint64_t(uintptr_t(crtcs));
            res.countCrtcs = 16;
            if (drm::xioctl(fd, drm::kGetResources, &res) != 0) {
                snprintf(msg, sizeof msg, "drm: %s has no mode setting (errno %d)", path, errno); log(msg);
                ::close(fd); continue;
            }
            const uint32_t n = res.countCrtcs < 16 ? res.countCrtcs : 16;
            for (uint32_t i = 0; i < n; ++i) {
                drm::Crtc c{};
                c.crtcId = crtcs[i];
                if (drm::xioctl(fd, drm::kGetCrtc, &c) != 0) continue;
                snprintf(msg, sizeof msg, "drm: %s crtc %u fb %u mode %ux%u valid %u", path, c.crtcId, c.fbId,
                         c.mode.hdisplay, c.mode.vdisplay, c.modeValid);
                log(msg);
                if (c.fbId && !crtcId_) {
                    crtcId_ = c.crtcId;
                    crtcIndex_ = int(i);
                    period_ = 1.0 / 60.0;
                    if (c.modeValid && c.mode.htotal && c.mode.vtotal && c.mode.clock)
                        period_ = double(c.mode.htotal) * c.mode.vtotal / (double(c.mode.clock) * 1000.0);
                    else if (c.modeValid && c.mode.vrefresh)
                        period_ = 1.0 / c.mode.vrefresh;
                    snprintf(msg, sizeof msg, "drm: refresh %.3f Hz", 1.0 / period_);
                    log(msg);
                }
            }
            if (crtcId_) {
                fd_ = fd;
                snprintf(msg, sizeof msg, "drm: using %s crtc %u (uid %d)", path, crtcId_, int(geteuid()));
                log(msg);
            } else {
                ::close(fd);
            }
        }
        return fd_ >= 0;
    }

    void close() override {
        for (auto& s : slots_) release(s);
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1; crtcId_ = 0; crtcIndex_ = 0; vblankBroken_ = false;
    }

    uint32_t currentBuffer() override {
        if (fd_ < 0) return 0;
        drm::Crtc c{};
        c.crtcId = crtcId_;
        if (drm::xioctl(fd_, drm::kGetCrtc, &c) != 0) return 0;
        return c.fbId;
    }

    FrameBuffer* map(uint32_t id, const LogFn& log) override {
        if (!id || fd_ < 0) return nullptr;
        for (auto& s : slots_) if (s.fb.id == id) return s.fb.px ? &s.fb : nullptr;  // cached (or known bad)
        Slot* slot = nullptr;
        for (auto& s : slots_) if (!s.fb.id) { slot = &s; break; }
        if (!slot) {  // all slots used: recycle the oldest
            slot = &slots_[next_++ % kSlots];
            release(*slot);
        }
        slot->fb.id = id;
        slot->stamp = ++stamp_;
        char msg[200];
        uint32_t w = 0, h = 0, pitch = 0, handle = 0;
        drm::FbCmd2 f2{};
        f2.fbId = id;
        if (drm::xioctl(fd_, drm::kGetFb2, &f2) == 0) {
            const uint64_t mod = (f2.flags & drm::kFbModifiers) ? f2.modifier[0] : 0;
            snprintf(msg, sizeof msg, "drm: fb %u %ux%u pitch %u format %c%c%c%c modifier %llx offset %u handle %u", id,
                     f2.width, f2.height, f2.pitches[0], char(f2.pixelFormat), char(f2.pixelFormat >> 8),
                     char(f2.pixelFormat >> 16), char(f2.pixelFormat >> 24), (unsigned long long)mod, f2.offsets[0], f2.handles[0]);
            log(msg);
            // close extra plane handles we do not use
            for (int p = 1; p < 4; ++p)
                if (f2.handles[p] && f2.handles[p] != f2.handles[0]) closeHandle(f2.handles[p]);
            if ((f2.pixelFormat != drm::kXR24 && f2.pixelFormat != drm::kAR24) ||
                (mod != drm::kModLinear && mod != drm::kModInvalid) || f2.offsets[0] != 0) {
                snprintf(msg, sizeof msg, "drm: fb %u layout not supported", id); log(msg);
                if (f2.handles[0]) closeHandle(f2.handles[0]);
                return nullptr;
            }
            w = f2.width; h = f2.height; pitch = f2.pitches[0]; handle = f2.handles[0];
        } else {
            drm::FbCmd f{};
            f.fbId = id;
            if (drm::xioctl(fd_, drm::kGetFb, &f) != 0) {
                snprintf(msg, sizeof msg, "drm: fb %u not readable (errno %d)", id, errno); log(msg);
                return nullptr;
            }
            snprintf(msg, sizeof msg, "drm: fb %u %ux%u pitch %u bpp %u depth %u handle %u", id, f.width, f.height, f.pitch, f.bpp, f.depth, f.handle);
            log(msg);
            if (f.bpp != 32) { snprintf(msg, sizeof msg, "drm: fb %u is not 32 bit", id); log(msg); if (f.handle) closeHandle(f.handle); return nullptr; }
            w = f.width; h = f.height; pitch = f.pitch; handle = f.handle;
        }
        if (!handle) { snprintf(msg, sizeof msg, "drm: fb %u gives no handle (not privileged)", id); log(msg); return nullptr; }
        if (w < 64 || h < 64 || w > 8192 || h > 8192 || pitch < w * 4) {
            snprintf(msg, sizeof msg, "drm: fb %u size not plausible", id); log(msg);
            closeHandle(handle);
            return nullptr;
        }
        const size_t len = size_t(pitch) * h;
        void* p = MAP_FAILED;
        int dmafd = -1;
        drm::PrimeHandle ph{handle, uint32_t(O_RDWR | O_CLOEXEC), -1};
        if (drm::xioctl(fd_, drm::kPrimeHandleToFd, &ph) == 0 && ph.fd >= 0) {
            dmafd = ph.fd;
            p = mmap(nullptr, len, PROT_READ | PROT_WRITE, MAP_SHARED, dmafd, 0);
            if (p == MAP_FAILED) {
                snprintf(msg, sizeof msg, "drm: fb %u shared map failed (errno %d)", id, errno); log(msg);
                ::close(dmafd); dmafd = -1;
            }
        } else {
            snprintf(msg, sizeof msg, "drm: fb %u export failed (errno %d)", id, errno); log(msg);
        }
        const char* how = "shared";
        if (p == MAP_FAILED) {
            drm::MapDumb md{handle, 0, 0};
            if (drm::xioctl(fd_, drm::kMapDumb, &md) == 0)
                p = mmap(nullptr, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, off_t(md.offset));
            if (p == MAP_FAILED) {
                snprintf(msg, sizeof msg, "drm: fb %u direct map failed (errno %d)", id, errno); log(msg);
                closeHandle(handle);
                return nullptr;
            }
            how = "direct";
        }
        slot->map = p; slot->len = len; slot->dmaFd = dmafd; slot->handle = handle;
        slot->fb.px = static_cast<uint32_t*>(p);
        slot->fb.width = int(w); slot->fb.height = int(h); slot->fb.stride = int(pitch / 4);
        snprintf(msg, sizeof msg, "drm: fb %u mapped (%s)", id, how);
        log(msg);
        return &slot->fb;
    }

    double refreshPeriod() override { return period_; }

    bool lastVblank(double& t) override {
        if (fd_ < 0 || vblankBroken_) return false;
        drm::WaitVblank v{};
        // relative wait of 0 frames on our CRTC returns the timestamp of the last vblank immediately
        v.req.type = drm::kVblankRelative | (uint32_t(crtcIndex_ & 0x1f) << drm::kHighCrtcShift);
        v.req.sequence = 0;
        if (ioctl(fd_, drm::kWaitVblank, &v) != 0) { vblankBroken_ = true; return false; }
        if (!v.rep.sec && !v.rep.usec) return false;
        t = double(v.rep.sec) + 1e-6 * double(v.rep.usec);
        return true;
    }

private:
    static constexpr int kSlots = 6;
    struct Slot {
        FrameBuffer fb;
        void* map = nullptr;
        size_t len = 0;
        int dmaFd = -1;
        uint32_t handle = 0;
        uint64_t stamp = 0;
    };
    void closeHandle(uint32_t h) {
        if (fd_ < 0 || !h) return;
        drm::GemClose g{h, 0};
        drm::xioctl(fd_, drm::kGemClose, &g);
    }
    void release(Slot& s) {
        if (s.map) munmap(s.map, s.len);
        if (s.dmaFd >= 0) ::close(s.dmaFd);
        closeHandle(s.handle);
        s = Slot();
    }
    int fd_ = -1;
    uint32_t crtcId_ = 0;
    int crtcIndex_ = 0;
    bool vblankBroken_ = false;
    double period_ = 1.0 / 60.0;
    Slot slots_[kSlots];
    unsigned next_ = 0;
    uint64_t stamp_ = 0;
};

ScreenDevice* createDrmDevice() { return new DrmScreen(); }

}  // namespace ctbk
#else
#include "screen.h"
namespace ctbk { ScreenDevice* createDrmDevice() { return nullptr; } }
#endif
