#include "overlay.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "theme.h"
#include "live_mask.h"

namespace ctbk {

using namespace theme;

namespace {
double monoNow() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return double(ts.tv_sec) + 1e-9 * double(ts.tv_nsec);
}
double threadCpuNow() {
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return double(ts.tv_sec) + 1e-9 * double(ts.tv_nsec);
}
void sleepUs(int us) {
    timespec ts{us / 1000000, long(us % 1000000) * 1000};
    nanosleep(&ts, nullptr);
}
// time since the most recent refresh (fmod would pull in a glibc 2.38 symbol)
inline double phaseOf(double t, double ref, double period) {
    const double d = std::max(0.0, t - ref);
    return d - period * std::floor(d / period);
}
inline bool near(uint32_t a, uint32_t b, int tol) {
    const int dr = int((a >> 16) & 0xff) - int((b >> 16) & 0xff);
    const int dg = int((a >> 8) & 0xff) - int((b >> 8) & 0xff);
    const int db = int(a & 0xff) - int(b & 0xff);
    return dr <= tol && dr >= -tol && dg <= tol && dg >= -tol && db <= tol && db >= -tol;
}
void setThreadNice(int nice) {
#if defined(__linux__)
    setpriority(PRIO_PROCESS, pid_t(syscall(SYS_gettid)), nice);
#else
    (void)nice;
#endif
}
// 1.2.9: while the page shows, the output thread runs SCHED_FIFO at the lowest real-time priority (above every ordinary thread,
// the MPC's drawing included, below its audio): it sleeps between looks (200..600 us) and copies for ~0.5 ms a refresh, so it
// costs ~5 % of a core, and a busy moment (a knob turned) no longer keeps it from a flip for a whole refresh. false = refused.
bool setThreadRealtime(bool on) {
#if defined(__linux__)
    sched_param sp{};
    sp.sched_priority = on ? 1 : 0;
    return pthread_setschedparam(pthread_self(), on ? SCHED_FIFO : SCHED_OTHER, &sp) == 0;
#else
    (void)on;
    return false;
#endif
}
// CTRL Brick: the probe points are generated (tools/gen_live.py), all on the waveform's own ground, clear of the MPC's pictures
constexpr int kProbes = live::kProbes;
static_assert(kProbes == 320, "ProbeRecord holds 320 probes");
constexpr int kMaxBadProbes = 12;  // a few probes may sit under still-picture points
inline void probePoint(int k, int& x, int& y) {
    x = live::kProbePts[2 * k];
    y = live::kProbePts[2 * k + 1];
}
}  // namespace

std::mutex Overlay::globalMu_;
Overlay* Overlay::instance_ = nullptr;
int Overlay::refs_ = 0;
std::function<ScreenDevice*()> Overlay::factory_;

// ---------------------------------------------------------------- lifetime

Overlay& Overlay::acquire() {
    std::lock_guard<std::mutex> g(globalMu_);
    if (!instance_) {
        instance_ = new Overlay();
        instance_->start();
    }
    ++refs_;
    return *instance_;
}

void Overlay::release() {
    Overlay* dead = nullptr;
    {
        std::lock_guard<std::mutex> g(globalMu_);
        if (refs_ > 0 && --refs_ == 0) { dead = instance_; instance_ = nullptr; }
    }
    if (dead) { dead->stop(); delete dead; }
}

void Overlay::setDeviceFactory(std::function<ScreenDevice*()> f) {
    std::lock_guard<std::mutex> g(globalMu_);
    factory_ = std::move(f);
}

Overlay::Overlay() {
    // the cut-out (tools/gen_live.py): 1 where the overlay paints, 0 where the MPC's pictures stand in front of the waveform
    mask_.assign(size_t(kGraphW) * kGraphH, 0);
    size_t k = 0;
    for (int y = 0; y < kGraphH; ++y) {
        const int runs = live::kMaskRuns[k++];
        for (int i = 0; i < runs; ++i, k += 2)
            std::memset(&mask_[size_t(y) * kGraphW + live::kMaskRuns[k]], 1, live::kMaskRuns[k + 1]);
    }
    // until an instance gives its own (liveMask: by the frames shown), every frame of the changing pictures stays cut out too
    for (int d = 0; d < live::kDynLayers; ++d) {
        const live::DynLayer& L = live::kDyn[d];
        const int bytes = (L.w * L.h + 7) / 8;
        for (int f = 0; f < L.frames; ++f) {
            const uint8_t* b = live::kDynBits + L.at + size_t(f) * size_t(bytes);
            for (int i = 0; i < L.w * L.h; ++i)
                if (b[i >> 3] & (1 << (i & 7))) mask_[size_t(L.y + i / L.w) * kGraphW + L.x + i % L.w] = 0;
        }
    }
    back_.reset(new Canvas(kGraphW, kGraphH));
    ready_.reset(new Canvas(kGraphW, kGraphH));
    front_.reset(new Canvas(kGraphW, kGraphH));
    packBack_.reset(new PicturePack());
    packReady_.reset(new PicturePack());
    packFront_.reset(new PicturePack());
}

Overlay::~Overlay() = default;

void Overlay::start() {
    ScreenDevice* d = nullptr;
    if (factory_) d = factory_();
    else {
#if defined(__aarch64__) || defined(__arm__)
        const bool allowed = std::getenv("CTWV_NO_OVERLAY") == nullptr;
#else
        const bool allowed = std::getenv("CTWV_FORCE_OVERLAY") != nullptr;  // desktop test builds: off by default
#endif
        if (allowed) d = createDrmDevice();
    }
    dev_.reset(d);
    log("CTRL Brick live waveform: %s", dev_ ? dev_->name() : "disabled");
    quit_ = false;
    outThread_ = std::thread([this] { outputLoop(); });
    renderThread_ = std::thread([this] { renderLoop(); });
}

void Overlay::stop() {
    quit_ = true;
    renderCv_.notify_all();
    if (outThread_.joinable()) outThread_.join();
    if (renderThread_.joinable()) renderThread_.join();
    flushDiagnostics(true);
}

int Overlay::attach(OverlayClient* c) {
    std::lock_guard<std::mutex> g(regMu_);
    for (int i = 0; i < 64; ++i)
        if (!clients_[i]) { clients_[i] = c; live_[i] = false; return i; }
    return -1;
}

void Overlay::detach(int id) {
    if (id < 0 || id >= 64) return;
    std::lock_guard<std::mutex> g(regMu_);
    clients_[id] = nullptr;
    live_[id] = false;
    if (visibleInstance_.load() == id) visibleInstance_ = -1;
}

bool Overlay::isLive(int id) const {
    if (id < 0 || id >= 64) return false;
    std::lock_guard<std::mutex> g(regMu_);
    return live_[id];
}

void Overlay::setLive(int id, bool live) {
    if (id < 0 || id >= 64) return;
    std::lock_guard<std::mutex> g(regMu_);
    if (live_[id] == live) return;
    live_[id] = live;
    if (clients_[id]) clients_[id]->liveChanged(live);
}

void Overlay::setFolder(const std::string& folder) {
    {
        std::lock_guard<std::mutex> g(logMu_);
        if (folder_ == folder) return;
        folder_ = folder;
    }
}

// ---------------------------------------------------------------- geometry

void Overlay::mapToFb(const FrameBuffer& fb, int turn, int lx, int ly, int& fx, int& fy) {
    switch (turn & 3) {
        case 0: fx = lx; fy = ly; break;
        case 1: fx = fb.width - 1 - ly; fy = lx; break;
        case 2: fx = fb.width - 1 - lx; fy = fb.height - 1 - ly; break;
        default: fx = ly; fy = fb.height - 1 - lx; break;
    }
}

void Overlay::mapFromFb(const FrameBuffer& fb, int turn, int fx, int fy, int& lx, int& ly) {
    switch (turn & 3) {
        case 0: lx = fx; ly = fy; break;
        case 1: lx = fy; ly = fb.width - 1 - fx; break;
        case 2: lx = fb.width - 1 - fx; ly = fb.height - 1 - fy; break;
        default: lx = fb.height - 1 - fy; ly = fx; break;
    }
}

static inline bool logicalPixel(const FrameBuffer& fb, int turn, int lx, int ly, uint32_t& v) {
    int fx, fy;
    Overlay::mapToFb(fb, turn, lx, ly, fx, fy);
    if (unsigned(fx) >= unsigned(fb.width) || unsigned(fy) >= unsigned(fb.height)) return false;
    v = fb.get(fx, fy) & 0xffffff;
    return true;
}

bool Overlay::decodeTag(const FrameBuffer& fb, int turn, int tx, int ty, bool reversed, int& id) {
    auto cell = [&](int k, uint32_t& v) { return logicalPixel(fb, turn, tx + k * kTagCell + kTagCell / 2, ty + 1, v); };
    uint32_t v;
    for (int k = 0; k < 4; ++k) {
        const uint32_t want = kTagSwatch[reversed ? 3 - k : k];
        if (!cell(k, v) || !near(v, want, kTagTolerance)) return false;
    }
    int bits = 0, ones = 0;
    for (int k = 0; k < 7; ++k) {
        if (!cell(4 + k, v)) return false;
        const bool one = near(v, kTagBit1, kTagTolerance * 3);
        const bool zero = near(v, kTagBit0, kTagTolerance * 3);
        if (one == zero) return false;
        if (k < 6) bits = (bits << 1) | (one ? 1 : 0);
        ones += one;
    }
    if (ones & 1) return false;  // even parity over 6 bits + parity cell
    if (!cell(11, v) || !near(v, kTagSwatch[reversed ? 3 : 0], kTagTolerance)) return false;
    id = bits;
    return true;
}

bool Overlay::findPage(const FrameBuffer& fb, PageLocation& out) {
    const uint32_t s0 = kTagSwatch[0];
    for (int fy = 0; fy < fb.height; fy += 2) {
        const uint32_t* row = fb.px + size_t(fy) * fb.stride;
        for (int fx = 0; fx < fb.width; ++fx) {
            if (!near(row[fx] & 0xffffff, s0, kTagTolerance)) continue;
            for (int turn = 0; turn < 4; ++turn) {
                int lx, ly;
                mapFromFb(fb, turn, fx, fy, lx, ly);
                uint32_t v;
                for (int k = 0; k < kTagCell && logicalPixel(fb, turn, lx - 1, ly, v) && near(v, s0, kTagTolerance); ++k) --lx;
                for (int k = 0; k < kTagH && logicalPixel(fb, turn, lx, ly - 1, v) && near(v, s0, kTagTolerance); ++k) --ly;
                int id;
                if (!decodeTag(fb, turn, lx, ly, false, id)) continue;
                const int gx = lx - kTagAX, gy = ly - kTagAY;
                const int lw = (turn & 1) ? fb.height : fb.width, lh = (turn & 1) ? fb.width : fb.height;
                if (gx < 0 || gy < 0 || gx + kGraphW > lw || gy + kGraphH > lh) continue;
                int idB;
                if (!decodeTag(fb, turn, gx + kTagBX, gy + kTagBY, true, idB) || idB != id) continue;
                out.valid = true; out.turn = turn; out.gx = gx; out.gy = gy; out.instance = id;
                return true;
            }
        }
    }
    return false;
}

// ---------------------------------------------------------------- probing + copying

Overlay::ProbeRecord& Overlay::recordFor(uint32_t fbId) {
    for (auto& r : records_) if (r.fbId == fbId) return r;
    ProbeRecord& r = records_[nextRecord_++ % 6];
    r.fbId = fbId;
    r.seq = 0;
    std::memset(r.v, 0xff, sizeof r.v);
    std::memset(r.w, 0xff, sizeof r.w);
    return r;
}

// The MPC's rainbow is the full-COLOR rainbow faded toward the dark page by one amount t for the whole page (layer B over layer
// A over the dark page, both the same picture). The probe takes t from the screen itself (the median over the probes), so it
// holds while the MPC still shows an older COLOR than the engine's and whatever its blending rounds to; the engine's own
// prediction (liveStillPixel) is accepted too.
namespace {
inline uint32_t fadeTo(uint32_t bright, double t) {
    uint32_t out = 0;
    for (int s = 16; s >= 0; s -= 8) {
        const double d = double((kDark >> s) & 0xff), b = double((bright >> s) & 0xff);
        out |= uint32_t(std::lround(std::max(0.0, std::min(255.0, d + t * (b - d))))) << s;
    }
    return out;
}
}  // namespace

int Overlay::probe(const FrameBuffer& fb, const PageLocation& p, const Canvas& pic, ProbeRecord* rec, uint32_t* firstBad) {
    int bad = 0;
    int px[kProbes], py[kProbes];
    uint32_t pv[kProbes];
    int open = 0;                    // probes not showing a picture of the overlay's own
    double ts[kProbes];
    int nt = 0;
    for (int k = 0; k < kProbes; ++k) {
        int x, y;
        probePoint(k, x, y);
        uint32_t v;
        if (!logicalPixel(fb, p.turn, p.gx + x, p.gy + y, v)) { ++bad; continue; }
        if (v == (pic.at(x, y) & 0xffffff)) continue;
        if (rec && v == rec->v[k]) continue;
        const uint32_t still = liveStillPixel(p.instance, x, y);   // the engine's rainbow there
        if (still != 0xffffffffu && near(v, still, 10)) continue;
        px[open] = x; py[open] = y; pv[open] = v; ++open;
        const uint32_t b = liveBrightPixel(x, y);
        if (b == 0xffffffffu) continue;
        double num = 0.0, den = 0.0;
        for (int s = 16; s >= 0; s -= 8) {
            const double d = double((kDark >> s) & 0xff), e = double((b >> s) & 0xff) - d;
            num += (double((v >> s) & 0xff) - d) * e;
            den += e * e;
        }
        if (den >= 400.0) ts[nt++] = num / den;   // a point bright enough to tell the shade
    }
    double t = -1.0;
    if (nt > 0) {
        std::nth_element(ts, ts + nt / 2, ts + nt);
        t = std::max(0.0, std::min(1.0, ts[nt / 2]));
    }
    lastShade_ = t;
    for (int i = 0; i < open; ++i) {
        const uint32_t b = liveBrightPixel(px[i], py[i]);
        if (t >= 0.0 && b != 0xffffffffu && near(pv[i], fadeTo(b, t), 12)) continue;
        if (!bad && firstBad) {
            *firstBad = pv[i];
            lastWant_ = b == 0xffffffffu ? 0xffffffffu : fadeTo(b, std::max(0.0, t));
            lastBadX_ = px[i]; lastBadY_ = py[i];
        }
        ++bad;
    }
    return bad;
}

// buffer-order element (r, c) of the live area = picture index base + r * ar + c * ac; (lx, ly) = the logical point on the box's
// top-left buffer corner (as copyPicture)
static void bufferOrder(int turn, ptrdiff_t& base, ptrdiff_t& ar, ptrdiff_t& ac, int& rows, int& cols, int& dlx, int& dly) {
    const int W = kGraphW, H = kGraphH;
    base = 0; ar = W; ac = 1; dlx = 0; dly = 0;
    switch (turn & 3) {
        case 1: base = ptrdiff_t(H - 1) * W; ar = 1; ac = -W; dly = H - 1; break;
        case 2: base = ptrdiff_t(H - 1) * W + (W - 1); ar = -W; ac = -1; dlx = W - 1; dly = H - 1; break;
        case 3: base = W - 1; ar = -1; ac = W; dlx = W - 1; break;
        default: break;
    }
    rows = (turn & 1) ? W : H;
    cols = (turn & 1) ? H : W;
}

// The picture in the shown buffer's order (rows x cols, one buffer row after another) and the cut-out's runs in that order: the
// copy is then one block per run, reads and writes in order. The turning is one pass without tests (16 buffer rows at a time,
// each read a cache line); the runs are worked out again only when the cut-out or the turn changes.
void Overlay::buildPack(const Canvas& pic, const uint32_t* /*still*/, const uint8_t* mask, int turn, PicturePack& pk) {
    constexpr int kBand = 16;
    const int W = kGraphW, H = kGraphH;
    ptrdiff_t base, ar, ac;
    int rows, cols, dlx, dly;
    bufferOrder(turn, base, ar, ac, rows, cols, dlx, dly);
    const uint32_t* src = pic.data();
    pk.px.resize(size_t(W) * H);
    uint32_t* out = pk.px.data();
    if (!(turn & 1)) {                                            // buffer rows are picture rows (reversed when upside down)
        for (int r = 0; r < rows; ++r) {
            const uint32_t* q = src + base + ptrdiff_t(r) * ar;
            uint32_t* o = out + size_t(r) * cols;
            if (ac == 1) std::memcpy(o, q, size_t(cols) * sizeof(uint32_t));
            else for (int c = 0; c < cols; ++c) o[c] = q[-c];
        }
    } else {
        for (int r0 = 0; r0 < rows; r0 += kBand) {
            const int nb = std::min(kBand, rows - r0);
            for (int c = 0; c < cols; ++c) {
                const uint32_t* q = src + base + ptrdiff_t(r0) * ar + ptrdiff_t(c) * ac;
                uint32_t* o = out + size_t(r0) * cols + c;
                for (int k = 0; k < nb; ++k) o[size_t(k) * cols] = q[ptrdiff_t(k) * ar];
            }
        }
    }
    const uint32_t gen = mask == mask_.data() ? 0u : liveMaskGen(pageInstanceForPack_);
    if (runsTurn_ != turn || runsMask_ != mask || runsGen_ != gen || runsCache_.empty()) {
        // the cut-out in buffer order (turned like the picture, 16 rows at a time), then its runs row by row, in order
        const double t0 = monoNow();
        maskBuf_.resize(size_t(W) * H);
        uint8_t* mo = maskBuf_.data();
        for (int r0 = 0; r0 < rows; r0 += kBand) {
            const int nb = std::min(kBand, rows - r0);
            for (int c = 0; c < cols; ++c) {
                const uint8_t* q = mask + base + ptrdiff_t(r0) * ar + ptrdiff_t(c) * ac;
                for (int k = 0; k < nb; ++k) mo[size_t(r0 + k) * cols + c] = q[ptrdiff_t(k) * ar];
            }
        }
        runsCache_.clear();
        for (int r = 0; r < rows; ++r) {
            const uint8_t* row = mo + size_t(r) * cols;
            int c = 0;
            while (c < cols) {
                const uint8_t* z = static_cast<const uint8_t*>(std::memchr(row + c, 1, size_t(cols - c)));
                if (!z) break;
                const int start = int(z - row);
                const uint8_t* e = static_cast<const uint8_t*>(std::memchr(z, 0, size_t(cols - start)));
                const int end = e ? int(e - row) : cols;
                runsCache_.push_back({uint16_t(r), uint16_t(start), uint16_t(end - start), uint32_t(size_t(r) * cols + start)});
                c = end;
            }
        }
        runsTurn_ = turn; runsMask_ = mask; runsGen_ = gen;
        ++stats_.maskRebuilds;
        stats_.maskMs += ((monoNow() - t0) * 1000.0 - stats_.maskMs) * 0.2;
    }
    if (pk.maskPtr != mask || pk.maskGen != gen || pk.turn != turn || pk.runs.size() != runsCache_.size()) {
        pk.runs = runsCache_;
        pk.painted = 0;
        for (const auto& u : pk.runs) pk.painted += u.n;
        pk.maskPtr = mask;
        pk.maskGen = gen;
    }
    pk.probeOurs.assign(size_t(kProbes), 1);   // every probe point sits where the overlay paints
    pk.turn = turn;
}

void Overlay::copyPack(FrameBuffer& fb, const PageLocation& p, const Canvas& pic, const PicturePack& pk, ProbeRecord& rec) {
    ptrdiff_t base, ar, ac;
    int rows, cols, dlx, dly;
    bufferOrder(p.turn, base, ar, ac, rows, cols, dlx, dly);
    int fx, fy;
    mapToFb(fb, p.turn, p.gx + dlx, p.gy + dly, fx, fy);
    uint32_t* dst = fb.px + ptrdiff_t(fy) * fb.stride + fx;
    const uint32_t* px = pk.px.data();
    for (const PicturePack::Run& u : pk.runs)                     // buffer rows top-down, one block each
        std::memcpy(dst + ptrdiff_t(u.r) * fb.stride + u.c, px + u.at, size_t(u.n) * sizeof(uint32_t));
    for (int k = 0; k < kProbes; ++k) {
        int x, y;
        probePoint(k, x, y);
        rec.v[k] = pk.probeOurs[size_t(k)] ? (pic.at(x, y) & 0xffffff) : 0xffffffffu;   // else the MPC's own rainbow shows
    }
    recordWatch(pic, pk.maskPtr, rec);
}

static_assert(live::kWatch <= 128, "ProbeRecord holds 128 watch points");
void Overlay::recordWatch(const Canvas& pic, const uint8_t* mask, ProbeRecord& rec) {
    for (int k = 0; k < live::kWatch; ++k) rec.w[k] = pic.at(live::kWatchPts[2 * k], live::kWatchPts[2 * k + 1]) & 0xffffff;
    for (int lane = 0; lane < 2; ++lane)
        for (int i = 0; i < kLineCols; ++i) {
            const int x = std::min(kGraphW - 1, i * kLineStep + kLineStep / 2), y = lineY(lane);
            const bool ours = !mask || mask[size_t(y) * kGraphW + x];   // under the MPC's pictures in front: not ours
            rec.l[lane * kLineCols + i] = ours ? (pic.at(x, y) & 0xffffff) : 0xffffffffu;
        }
}

// the lanes' centre lines still on screen: the rainbow behind the waveform is the MPC's own too, so only the waveform's own
// pixels tell a page redrawn over it (1.3.2: BRICK turns repainted the area unseen, and the waveform vanished for a frame)
bool Overlay::linesPresent(const FrameBuffer& fb, const PageLocation& p, const ProbeRecord& rec, int* x0, int* x1, int* lanes) {
    bool ok = true;
    for (int k = 0; k < kLinePts; ++k) {
        if (rec.l[k] == 0xffffffffu) continue;
        const int lane = k / kLineCols, x = std::min(kGraphW - 1, (k % kLineCols) * kLineStep + kLineStep / 2);
        uint32_t v;
        if (logicalPixel(fb, p.turn, p.gx + x, p.gy + lineY(lane), v) && v == rec.l[k]) continue;
        if (ok) { *x0 = x; *x1 = x; *lanes = 0; ok = false; }
        *x0 = std::min(*x0, x); *x1 = std::max(*x1, x); *lanes |= 1 << lane;
    }
    return ok;
}

// the overlay's last write still on screen at the watch points (in the boxes the MPC redraws as their pictures change)
bool Overlay::watchPresent(const FrameBuffer& fb, const PageLocation& p, const ProbeRecord& rec, int* firstX, int* firstY) {
    for (int k = 0; k < live::kWatch; ++k) {
        if (rec.w[k] == 0xffffffffu) continue;
        const int x = live::kWatchPts[2 * k], y = live::kWatchPts[2 * k + 1];
        uint32_t v;
        if (!logicalPixel(fb, p.turn, p.gx + x, p.gy + y, v) || v != rec.w[k]) { *firstX = x; *firstY = y; return false; }
    }
    return true;
}

// the overlay's last write still on screen (the probe points it wrote: after a pack, only those the pack covers)
bool Overlay::picturePresent(const FrameBuffer& fb, const PageLocation& p, const ProbeRecord& rec) {
    for (int k = 3; k < kProbes; k += 21) {
        if (rec.v[k] == 0xffffffffu) continue;
        int x, y;
        probePoint(k, x, y);
        uint32_t v;
        if (!logicalPixel(fb, p.turn, p.gx + x, p.gy + y, v) || v != rec.v[k]) return false;
    }
    return true;
}

void Overlay::copyPicture(FrameBuffer& fb, const PageLocation& p, const Canvas& pic, ProbeRecord& rec) {
    const int W = kGraphW, H = kGraphH;
    const bool side = p.turn & 1;
    const int rows = side ? W : H, cols = side ? H : W;  // graph size in buffer order
    // picture index of buffer-order element (r, c) = base + r * ar + c * ac
    ptrdiff_t base = 0, ar = W, ac = 1;
    int lx = p.gx, ly = p.gy;  // logical point that lands on the graph's top-left buffer corner
    switch (p.turn & 3) {
        case 1: base = ptrdiff_t(H - 1) * W; ar = 1; ac = -W; ly += H - 1; break;
        case 2: base = ptrdiff_t(H - 1) * W + (W - 1); ar = -W; ac = -1; lx += W - 1; ly += H - 1; break;
        case 3: base = W - 1; ar = -1; ac = W; lx += W - 1; break;
        default: break;
    }
    int fx, fy;
    mapToFb(fb, p.turn, lx, ly, fx, fy);
    uint32_t* dst = fb.px + ptrdiff_t(fy) * fb.stride + fx;
    const uint32_t* src = pic.data() + base;
    const uint8_t* live = liveMask(p.instance);
    const uint8_t* msk = (live ? live : mask_.data()) + base;   // the cut-out, indexed as the picture: the MPC's pictures in front stay
    // Top rows first, like the scan-out: the copy outruns the beam, so nothing is shown half-written.
    if (!side) {
        for (int r = 0; r < rows; ++r) {
            uint32_t* d = dst + ptrdiff_t(r) * fb.stride;
            const uint32_t* q = src + ptrdiff_t(r) * ar;
            const uint8_t* m = msk + ptrdiff_t(r) * ar;
            if (ac == 1) { for (int c = 0; c < cols; ++c) if (m[c]) d[c] = q[c]; }
            else for (int c = 0; c < cols; ++c) if (m[-c]) d[c] = q[-c];
        }
    } else {
        // Turned screen: picture columns become buffer rows. Each buffer row is written in one
        // sequential run; rows go in bands of 16, whose picture reads (16 neighbouring pixels of
        // every picture row) stay in cache.
        constexpr int TR = 16;
        for (int r0 = 0; r0 < rows; r0 += TR) {
            const int r1 = std::min(r0 + TR, rows);
            for (int r = r0; r < r1; ++r) {
                uint32_t* d = dst + ptrdiff_t(r) * fb.stride;
                const uint32_t* q = src + ptrdiff_t(r) * ar;
                const uint8_t* m = msk + ptrdiff_t(r) * ar;
                for (int c = 0; c < cols; ++c) if (m[c * ac]) d[c] = q[c * ac];
            }
        }
    }
    for (int k = 0; k < kProbes; ++k) {
        int x, y;
        probePoint(k, x, y);
        rec.v[k] = pic.at(x, y) & 0xffffff;
    }
    recordWatch(pic, live ? live : mask_.data(), rec);
}

// ---------------------------------------------------------------- threads

void Overlay::outputLoop() {
    auto logfn = [this](const char* s) { log("%s", s); };
    bool devOk = false, announced = false, blocked = false, raised = false, rtLogged = false;
    int openFails = 0;
    double lastOpenTry = -100, lastScan = -100, lastPaint = 0, lastFlip = 0, lastPresentCheck = 0, blockedSince = 0, lastWatch = 0;
    uint32_t lastFb = 0;
    int lastFoundInstance = -2, lastFoundTurn = -1, lastFoundX = -1, lastFoundY = -1;
    // Refresh timing. The shown buffer is polled all the time (every 200 us near the expected flip,
    // 600 us otherwise), and a flip is answered at once. The copy runs top row first and is much
    // faster than the scan-out, so nothing is shown half-written. Pictures without a flip go out
    // just after a vblank when the display reports vblank times; otherwise only with flips (or when
    // the MPC has not flipped for a while).
    double vblankEst = -1;   // time of some recent refresh (-1 = unknown)
    bool vblankFromDevice = false, vblankLogged = false;
    double lastPoll = 0;
    setThreadNice(10);
    while (!quit_) {
        const double now = monoNow();
        flushDiagnostics(false);
        if (!dev_) { sleepUs(200000); continue; }
        if (!devOk) {
            if (now - lastOpenTry > (openFails < 3 ? 2.0 : 15.0)) {
                lastOpenTry = now;
                devOk = dev_->open(logfn);
                if (!devOk) ++openFails;
                if (devOk || !announced) {
                    log(devOk ? "display: reachable, live graph available" : "display: not reachable, still picture only");
                    announced = true;
                }
            }
            if (!devOk) { sleepUs(100000); continue; }
        }
        const double period = dev_->refreshPeriod();
        {
            double lv;
            if (dev_->lastVblank(lv) && std::fabs(lv - now) < 1.0) { vblankEst = lv; vblankFromDevice = true; }
            if (!vblankLogged && page_.valid) {
                log(vblankFromDevice ? "timing: vblank times from the display" : "timing: no vblank times, estimated from flips");
                vblankLogged = true;
                stats_.vblankDevice = vblankFromDevice;
            }
        }
        // time since the last refresh (large = unknown)
        const double sinceV = vblankEst < 0 ? 1.0 : phaseOf(now, vblankEst, period);
        const bool fresh = vblankFromDevice && sinceV < 0.0015;  // the scan-out is still near the top
        const uint32_t fbId = dev_->currentBuffer();
        // The query can wait while a flip is pending, so time flips from when it answered.
        const double seen = monoNow();
        const double pollGap = lastPoll > 0 ? seen - lastPoll : 0;
        lastPoll = seen;
        if (!fbId) {
            log("display: no buffer shown (graphics mode changed), reopening");
            dev_->close();
            devOk = false;
            page_.valid = false;
            continue;
        }
        const bool flip = fbId != lastFb;
        if (flip) {
            if (lastFb && page_.valid) {
                ++stats_.flips;
                if (lastFlip > 0) stats_.longestGap = std::max(stats_.longestGap, (now - lastFlip) * 1000.0);
            }
            lastFb = fbId;
            lastFlip = seen;
            if (page_.valid) {
                if (vblankFromDevice) {
                    const double ph = phaseOf(seen, vblankEst, period);
                    const int bin = int(ph * 1000.0);
                    ++stats_.phaseHist[bin >= 0 && bin < 17 ? bin : 17];
                    if (ph > period - 0.0015) ++stats_.early;  // seen just before its refresh
                }
                const double g = std::min(pollGap, 0.1) * 1000.0;
                stats_.flipGapMs += (g - stats_.flipGapMs) * 0.05;
                stats_.flipGapMax = std::max(stats_.flipGapMax, g);
            }
            if (!vblankFromDevice) vblankEst = seen - 0.0002;  // flips happen at refreshes
        }
        FrameBuffer* fb = dev_->map(fbId, logfn);
        if (!fb) { sleepUs(100000); continue; }

        // ---- where is the page?
        bool pageOk = false;
        if (page_.valid) {
            int id;
            pageOk = decodeTag(*fb, page_.turn, page_.gx + kTagAX, page_.gy + kTagAY, false, id) && id == page_.instance;
            if (!pageOk) {
                page_.valid = false;
                ++stats_.pageLost;
                visibleInstance_ = -1;
            }
        }
        if (!pageOk && now - lastScan > 0.25) {
            lastScan = now;
            PageLocation p;
            if (findPage(*fb, p)) {
                bool known;
                {
                    std::lock_guard<std::mutex> g(regMu_);
                    known = clients_[p.instance] != nullptr;
                }
                if (known) {
                    page_ = p;
                    pageTurn_.store(p.turn, std::memory_order_relaxed);
                    pageOk = true;
                    if (p.instance != lastFoundInstance || p.turn != lastFoundTurn || p.gx != lastFoundX || p.gy != lastFoundY)
                        log("page found: buffer %dx%d turn %d graph at %d,%d instance %d", fb->width, fb->height, p.turn * 90, p.gx, p.gy, p.instance);
                    lastFoundInstance = p.instance; lastFoundTurn = p.turn; lastFoundX = p.gx; lastFoundY = p.gy;
                    visibleInstance_ = p.instance;
                    requestRedraw();
                }
            }
        }
        if (!pageOk) {
            if (raised) { setThreadRealtime(false); setThreadNice(10); raised = false; }
            // page gone: the live flag of every instance falls back to the still picture
            if (now - lastPaint > 1.0) for (int i = 0; i < 64; ++i) setLive(i, false);
            sleepUs(40000);
            continue;
        }
        if (!raised) {
            raised = true;
            setThreadNice(-8);
            const bool rt = std::getenv("CTBK_NO_RT") == nullptr && setThreadRealtime(true);
            if (!rtLogged) {
                log(rt ? "output thread: real-time (FIFO 1) while the page shows" : "output thread: real-time refused, nice -8");
                rtLogged = true;
            }
        }


        // ---- newest picture
        {
            std::lock_guard<std::mutex> g(picMu_);
            if (readySeq_ != frontSeq_) { std::swap(ready_, front_); std::swap(packReady_, packFront_); frontSeq_ = readySeq_; }
        }
        if (!frontSeq_ || !paintEnabled_.load()) {
            if (!paintEnabled_.load()) setLive(page_.instance, false);
            sleepUs(2000);
            continue;
        }
        ProbeRecord& rec = recordFor(fbId);
        // New pictures go out right after a vblank (writes then stay ahead of the scan-out). Without
        // vblank waits they only go out with a flip, or when the MPC has not flipped for a while.
        bool need = flip || (rec.seq != frontSeq_ && (fresh || (!vblankFromDevice && now - lastFlip > 0.04)));
        if (!need && (fresh || (!vblankFromDevice && now - lastFlip > 0.04)) && now - lastPresentCheck > 0.012) {
            lastPresentCheck = now;
            need = !picturePresent(*fb, page_, rec);    // once a refresh: the MPC drawing over it without a flip
            if (need && rec.seq == frontSeq_) {
                ++stats_.wiped;
                if (stats_.wiped <= 5) log("instance %d: picture drawn over without a flip (%u so far)", page_.instance, stats_.wiped);
            }
        }
        // every millisecond between refreshes (also while a newer picture waits for the next one: 1.3.2): a box the MPC redrew straight into the shown buffer (a knob, a value, the
        // character, as they change) wipes the waveform there until the next copy: copy again at once
        if (!need && rec.seq != 0 && now - lastWatch > 0.001) {
            lastWatch = now;
            int wx = 0, wy = 0;
            if (!watchPresent(*fb, page_, rec, &wx, &wy)) {
                need = true;
                ++stats_.boxRedraws;
                if (stats_.boxRedraws <= 5)
                    log("instance %d: a box redrawn without a flip at %d,%d, %.1f ms after the refresh (%u so far)", page_.instance, wx, wy,
                        sinceV * 1000.0, stats_.boxRedraws);
            }
            int x0 = 0, x1 = 0, lanes = 0;
            if (!need && !linesPresent(*fb, page_, rec, &x0, &x1, &lanes)) {
                need = true;
                ++stats_.lineWipes;
                if (stats_.lineWipes <= 12)
                    log("instance %d: waveform drawn over without a flip, x %d..%d, lanes %d, %.1f ms after the refresh (%u so far)", page_.instance,
                        x0, x1, lanes, sinceV * 1000.0, stats_.lineWipes);
            }
        }
        if (need) {
            uint32_t firstBad = 0;
            const double tp = monoNow(), cp = threadCpuNow();
            const int bad = probe(*fb, page_, *front_, &rec, &firstBad);
            const double probeMs = (monoNow() - tp) * 1000.0;
            if (bad > 0 && bad <= kMaxBadProbes) {
                ++stats_.partial;
                if (stats_.partial <= 5)
                    log("instance %d: %d probes not as expected (e.g. %06x at %d,%d, rainbow %06x, shade %.3f): painting on", page_.instance, bad,
                        firstBad, lastBadX_, lastBadY_, lastWant_, lastShade_);
            }
            if (bad > kMaxBadProbes) {
                ++stats_.notFree;
                if (!blocked) {
                    log("instance %d: graph area not free (%d of %d probes, e.g. %06x at %d,%d where the rainbow would be %06x, shade %.3f): live graph paused", page_.instance, bad, kProbes, firstBad, lastBadX_, lastBadY_, lastWant_, lastShade_);
                    blocked = true;
                    blockedSince = now;
                }
                if (now - blockedSince > 0.5) setLive(page_.instance, false);
            } else {
                if (blocked) { log("instance %d: graph area free again", page_.instance); blocked = false; }
                const double t0 = monoNow();
                const bool packed = packFront_->turn == page_.turn;
                if (packed) {
                    copyPack(*fb, page_, *front_, *packFront_, rec);
                    ++stats_.packCopies;
                    stats_.packShare += (double(packFront_->painted) / (double(kGraphW) * kGraphH) - stats_.packShare) * 0.05;
                } else {
                    copyPicture(*fb, page_, *front_, rec);
                }
                const double t1 = monoNow();
                if (vblankFromDevice && !flip && sinceV > 0.004) ++stats_.late;
                if (flip) {
                    const double cm = (t1 - t0) * 1000.0, wall = t1 - tp, cpu = threadCpuNow() - cp;
                    stats_.probeMs += (probeMs - stats_.probeMs) * 0.05;
                    stats_.probeMax = std::max(stats_.probeMax, probeMs);
                    stats_.flipCopyMs += (cm - stats_.flipCopyMs) * 0.05;
                    stats_.flipCopyMax = std::max(stats_.flipCopyMax, cm);
                    if (wall > 0) stats_.cpuShare += (std::min(1.0, cpu / wall) - stats_.cpuShare) * 0.05;
                }
                rec.seq = frontSeq_;
                ++stats_.copies;
                stats_.copyMs += ((t1 - t0) * 1000.0 - stats_.copyMs) * 0.05;
                if (flip) {
                    ++stats_.frames;
                    const double ans = (t1 - seen) * 1000.0;  // from the moment the flip was seen
                    stats_.answerMs += (ans - stats_.answerMs) * 0.05;
                    stats_.answerMax = std::max(stats_.answerMax, ans);
                    if (ans > 4.0) ++stats_.slow4;
                    if (ans > 8.0) ++stats_.slow8;
                }
                lastPaint = now;
                setLive(page_.instance, true);
            }
        }
        // keep looking: closely around the expected flip, a little less often in between
        const double since = vblankEst < 0 ? 0.0 : phaseOf(monoNow(), vblankEst, period);
        sleepUs(since < 0.001 || since > period - 0.0015 ? 200 : 600);
    }
    if (dev_) dev_->close();
}

void Overlay::renderLoop() {
    setThreadNice(5);
    uint32_t lastVersion = 0, lastRedraw = 0;
    int lastId = -1;
    double lastT = monoNow();
    while (!quit_) {
        {
            std::unique_lock<std::mutex> lk(renderMu_);
            renderCv_.wait_for(lk, std::chrono::milliseconds(visibleInstance_.load() >= 0 ? 33 : 100));
        }
        if (quit_) break;
        const int id = visibleInstance_.load();
        if (id < 0) continue;
        const double now = monoNow();
        if (now - lastT < 0.030 && redraw_.load() == lastRedraw) continue;  // cap at ~30 fps
        bool rendered = false;
        {
            std::lock_guard<std::mutex> g(regMu_);
            OverlayClient* c = clients_[id];
            if (!c) continue;
            const uint32_t ver = c->graphVersion(), rd = redraw_.load();
            if (c->animating() || ver != lastVersion || rd != lastRedraw || id != lastId) {
                const double t0 = monoNow(), c0 = threadCpuNow();
                c->renderPicture(*back_, float(std::min(0.1, now - lastT)));
                const uint32_t* still = c->stillPicture();
                const int turn = pageTurn_.load(std::memory_order_relaxed);
                if (still && turn >= 0) {
                    const uint8_t* lm = liveMask(id);
                    const double tb = monoNow();
                    pageInstanceForPack_ = id;
                    buildPack(*back_, still, lm ? lm : mask_.data(), turn, *packBack_);
                    stats_.packMs += ((monoNow() - tb) * 1000.0 - stats_.packMs) * 0.05;
                } else {
                    packBack_->turn = -1;
                }
                stats_.renderMs += ((monoNow() - t0) * 1000.0 - stats_.renderMs) * 0.05;
                stats_.renderCpuMs += ((threadCpuNow() - c0) * 1000.0 - stats_.renderCpuMs) * 0.05;
                ++stats_.renders;
                lastVersion = ver; lastRedraw = rd; lastId = id; lastT = now;
                rendered = true;
            }
        }
        if (rendered) {
            std::lock_guard<std::mutex> g(picMu_);
            std::swap(back_, ready_);
            std::swap(packBack_, packReady_);
            ++readySeq_;
            if (!readySeq_) readySeq_ = 1;
        }
    }
}

// ---------------------------------------------------------------- diagnostics

void Overlay::log(const char* fmt, ...) {
    char msg[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    static const double t0 = monoNow();
    char line[440];
    snprintf(line, sizeof line, "[%8.3f] %s", monoNow() - t0, msg);
    std::lock_guard<std::mutex> g(logMu_);
    if (logLines_.size() < 400) logLines_.push_back(line);
    else if (logLines_.size() == 400) logLines_.push_back("... (log full)");
    logDirty_ = true;
    if (std::getenv("CTBK_LOG_STDERR")) fprintf(stderr, "ctrl-brick: %s\n", msg);
}

void Overlay::statsLine(char* buf, size_t n) const {
    snprintf(buf, n, "flips %u (seen early %u) frames %u copies %u late %u | copy %.2f ms render %.2f ms flip answered in %.2f ms (longest %.2f)",
             stats_.flips, stats_.early, stats_.frames, stats_.copies, stats_.late, stats_.copyMs, stats_.renderMs, stats_.answerMs, stats_.answerMax);
}

void Overlay::flushDiagnostics(bool force) {
    const double now = monoNow();
    std::lock_guard<std::mutex> g(logMu_);
    if (folder_.empty()) return;
    if (!force && (now - lastFlush_ < 5.0)) return;
    if (!force && !logDirty_ && stats_.copies == 0) return;
    lastFlush_ = now;
    logDirty_ = false;
    const std::string path = folder_ + "/ctrl-brick-diagnose.txt";
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return;
    fprintf(f, "CTRL Brick live waveform diagnostics (send this file with any report)\n\n");
    fprintf(f, "flips %u (seen just before their refresh %u)  frames %u  copies %u  not-free %u  page-lost %u  renders %u\n", stats_.flips, stats_.early, stats_.frames,
            stats_.copies, stats_.notFree, stats_.pageLost, stats_.renders);
    fprintf(f, "copy %.2f ms  render %.2f ms (CPU %.2f ms)  flip answered in %.2f ms (longest %.2f)  late copies %u  longest flip gap %.1f ms\n",
            stats_.copyMs, stats_.renderMs, stats_.renderCpuMs, stats_.answerMs, stats_.answerMax, stats_.late, stats_.longestGap);
    fprintf(f, "per flip: seen %.2f ms after the previous look (longest %.2f)  probe %.2f ms (longest %.2f)  copy %.2f ms (longest %.2f)  CPU share %.0f%%\n",
            stats_.flipGapMs, stats_.flipGapMax, stats_.probeMs, stats_.probeMax, stats_.flipCopyMs, stats_.flipCopyMax, stats_.cpuShare * 100.0);
    fprintf(f, "flips answered late: over 4 ms %u, over 8 ms %u (of %u)  copies from the prepared picture %u (%.0f%% of the area)\n",
            stats_.slow4, stats_.slow8, stats_.frames, stats_.packCopies, stats_.packShare * 100.0);
    fprintf(f, "render %.2f ms of which turning the picture for the screen %.2f ms; cut-out changes %u (%.2f ms each)\n", stats_.renderMs,
            stats_.packMs, stats_.maskRebuilds, stats_.maskMs);
    fprintf(f, "picture drawn over without a flip %u; boxes redrawn without a flip %u; waveform drawn over without a flip %u; copies with a few probes off %u\n",
            stats_.wiped, stats_.boxRedraws, stats_.lineWipes, stats_.partial);
    {
        char extra[160];
        liveDiagLine(extra, sizeof extra);
        fprintf(f, "%s\n", extra);
    }
    if (stats_.vblankDevice) {
        fprintf(f, "flips seen, by ms after the display's vblank:");
        for (int i = 0; i < 18; ++i) fprintf(f, " %s%u", i == 17 ? ">16:" : "", stats_.phaseHist[i]);
        fprintf(f, "\n");
    }
    fprintf(f, "\n");
    for (auto& l : logLines_) fprintf(f, "%s\n", l.c_str());
    fclose(f);
}

}  // namespace ctbk
