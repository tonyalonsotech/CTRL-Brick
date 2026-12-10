// brick_live.cpp -- see brick_live.h. The OverlayClient of one CTRL Brick instance: the C engine feeds it the output audio and
// the BRICK and COLOR settings; the overlay's render thread asks it for the picture:
//   the rainbow at the instance's COLOR shade (as the MPC composites the two layers over the dark page),
//   the beat and bar grid and the stereo waveform (CTRL Wave's engine, 16 beats; each lane outlined in the cartoon ink),
//   the BRICK knob's body at the knob's exact angle (the MPC's own pictures step with the brick count).
// The overlay copies it through the cut-out (tools/gen_live.py), so the MPC's pictures in front stay.
#include "brick_live.h"
#include "live_mask.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <new>
#include <string>
#include <vector>
#include "overlay.h"
#include "theme.h"
#include "wave_engine.h"
#include "live_data.h"

using namespace ctbk;
using namespace ctbk::theme;

static_assert(WaveEngine::kScreenColumns == kGraphW, "the engine's column count must match the live area's width");

namespace {
constexpr double kFs = 44100.0;     // the platform's rate (mpc-vst-plugins wrapper/engine.h)
constexpr int kBeats = 16;          // the user: CTRL Wave at a TIME of 16 beats
constexpr int kW = kGraphW, kH = kGraphH;

std::string pluginFolder() {
    // <drive>/VST2 Plugins/CTRL - VST - CTRL Brick/ctrl_brick.so -> that folder (the overlay writes ctrl-brick-diagnose.txt there)
    Dl_info info{};
    if (dladdr(reinterpret_cast<void*>(&brick_live_create), &info) && info.dli_fname) {
        std::string p = info.dli_fname;
        const size_t s = p.find_last_of('/');
        if (s != std::string::npos && s > 0) return p.substr(0, s);
    }
    if (const char* env = std::getenv("MPC_PLUGIN_FOLDER")) return env;
    return std::string();
}

// ---- the rainbow at full brightness over the live area: live::kRainbow scaled up as PIL's bicubic resize (a = -0.5;
// horizontal pass, rounded to 8 bits, then vertical), then cut to the live area
double cubic(double x) {
    const double a = -0.5;
    x = std::fabs(x);
    if (x < 1.0) return ((a + 2.0) * x - (a + 3.0)) * x * x + 1.0;
    if (x < 2.0) return (((x - 5.0) * x + 8.0) * x - 4.0) * a;
    return 0.0;
}
struct Taps { int first; std::vector<double> w; };
std::vector<Taps> taps(int in, int out) {
    std::vector<Taps> t(static_cast<size_t>(out));
    const double scale = double(in) / out, support = 2.0 * std::max(1.0, scale), fs = std::max(1.0, scale);
    for (int o = 0; o < out; ++o) {
        const double centre = (o + 0.5) * scale;
        int lo = int(centre - support + 0.5), hi = int(centre + support + 0.5);
        lo = std::max(lo, 0); hi = std::min(hi, in);
        double sum = 0.0;
        t[size_t(o)].first = lo;
        for (int i = lo; i < hi; ++i) { const double w = cubic((i - centre + 0.5) / fs); t[size_t(o)].w.push_back(w); sum += w; }
        for (double& w : t[size_t(o)].w) w = sum != 0.0 ? w / sum : 0.0;
    }
    return t;
}
inline uint8_t clip8(double v) { return uint8_t(v <= 0.0 ? 0 : v >= 255.0 ? 255 : int(v + 0.5)); }

const std::vector<uint32_t>& bright() {
    static std::vector<uint32_t> img;
    static std::once_flag once;
    std::call_once(once, [] {
        const int sw = live::kRainbowW, sh = live::kRainbowH;
        const auto tx = taps(sw, kPageW), ty = taps(sh, kPageH);
        std::vector<uint8_t> mid(size_t(kW) * sh * 3);                // horizontal pass, only the live area's columns
        for (int y = 0; y < sh; ++y)
            for (int x = 0; x < kW; ++x) {
                const Taps& t = tx[size_t(kGraphX + x)];
                for (int c = 0; c < 3; ++c) {
                    double v = 0.0;
                    for (size_t k = 0; k < t.w.size(); ++k) v += t.w[k] * live::kRainbow[(size_t(y) * sw + t.first + k) * 3 + c];
                    mid[(size_t(y) * kW + x) * 3 + c] = clip8(v);
                }
            }
        img.assign(size_t(kW) * kH, 0);
        for (int y = 0; y < kH; ++y) {
            const Taps& t = ty[size_t(kGraphY + y)];
            for (int x = 0; x < kW; ++x) {
                uint32_t px = 0;
                for (int c = 0; c < 3; ++c) {
                    double v = 0.0;
                    for (size_t k = 0; k < t.w.size(); ++k) v += t.w[k] * mid[((t.first + k) * size_t(kW) + x) * 3 + c];
                    px |= uint32_t(clip8(v)) << (16 - 8 * c);
                }
                img[size_t(y) * kW + x] = px;
            }
        }
        // 1.3.5: round the BRICK knob, on the floor, the MPC shows the midground over the rainbow: so does the still picture
        for (int y = 0; y < live::kFloorSide; ++y) {
            const int py = live::kFloorY + y;
            if (unsigned(py) >= unsigned(kH)) continue;
            for (int x = 0; x < live::kFloorSide; ++x) {
                const int px = live::kFloorX + x;
                if (unsigned(px) >= unsigned(kW)) continue;
                const uint8_t* f = &live::kFloor[(size_t(y) * live::kFloorSide + x) * 4];
                if (!f[3]) continue;
                uint32_t& d = img[size_t(py) * kW + px];
                const uint32_t c = uint32_t(f[0]) << 16 | uint32_t(f[1]) << 8 | f[2];
                const uint32_t rb = ((c & 0xff00ff) * f[3] + (d & 0xff00ff) * (255u - f[3]) + 0x800080) >> 8;
                const uint32_t g = ((c & 0x00ff00) * f[3] + (d & 0x00ff00) * (255u - f[3]) + 0x008000) >> 8;
                d = (rb & 0xff00ff) | (g & 0x00ff00);
            }
        }
    });
    return img;
}

// the two rainbow layers' opacities (0..255) for their frames, as tools/gen_brick_art.py bg_layers() writes them
int layerA(int i) { return i >= kBgAFrames - 1 ? 255 : int(std::lround(255.0 * (1.0 - std::pow(kBgR, i)))); }
int layerB(int j) { return int(std::lround(255.0 * (1.0 - std::pow(kBgR, double(j) / kBgBFrames)))); }
// layer B over layer A over the dark page, both the same rainbow: dark + t (rainbow - dark), t = 1 - (1-a)(1-b), in 16 bits
inline int shadeT16(int a8, int b8) { return 65536 - ((255 - a8) * (255 - b8) * 65536 + 32512) / 65025; }
inline uint32_t shadeT(uint32_t r, int t16) {
    uint32_t out = 0;
    for (int s = 16; s >= 0; s -= 8) {
        const int d = int((kDark >> s) & 0xff), v = int((r >> s) & 0xff);
        out |= uint32_t(d + (((v - d) * t16 + 32768) >> 16)) << s;
    }
    return out;
}
inline uint32_t shadePixel(uint32_t r, int a8, int b8) { return shadeT(r, shadeT16(a8, b8)); }

std::atomic<uint32_t> gBodyDraws{0};
std::atomic<int> gBodyUs{0}, gBodyMaxUs{0};   // the knob body's drawing time (moving average, longest), microseconds
std::atomic<int> gShade[64];   // per instance: layer A's opacity << 8 | layer B's, or -1 (for the overlay's probe)
struct ShadeInit { ShadeInit() { for (auto& s : gShade) s.store(-1); } } gShadeInit;

inline uint32_t blendPx(uint32_t d, uint32_t c, int a) {
    const uint32_t rb = ((c & 0xff00ff) * a + (d & 0xff00ff) * (255 - a) + 0x800080) >> 8;
    const uint32_t g = ((c & 0x00ff00) * a + (d & 0x00ff00) * (255 - a) + 0x008000) >> 8;
    return (rb & 0xff00ff) | (g & 0x00ff00);
}
}  // namespace

uint32_t ctbk::liveStillPixel(int instance, int x, int y) {
    if (instance < 0 || instance >= 64 || unsigned(x) >= unsigned(kW) || unsigned(y) >= unsigned(kH)) return 0xffffffffu;
    const int s = gShade[instance].load(std::memory_order_relaxed);
    if (s < 0) return 0xffffffffu;
    return shadePixel(bright()[size_t(y) * kW + x], s >> 8, s & 0xff);
}

uint32_t ctbk::liveBrightPixel(int x, int y) {
    if (unsigned(x) >= unsigned(kW) || unsigned(y) >= unsigned(kH)) return 0xffffffffu;
    return bright()[size_t(y) * kW + x] & 0xffffff;
}

// ---------------------------------------------------------------------------------------------------- the knob's body
namespace {
constexpr int kSide = live::kMapSide;            // 2 * kBodyR
// the body at an angle (degrees, clockwise from 12 o'clock): premultiplied RGBA floats, kSide square (tools/brick_knobs.py
// big(): the cap turned, then shade() with its fixed light and shade)
// the cap at the body's own size (premultiplied RGBA floats): the stored 2x cap averaged 2 x 2, once
const std::vector<float>& cap1() {
    static const std::vector<float> c = [] {
        static_assert(kCapSS == 2, "cap1() halves a 2x cap");
        const int cn = live::kCapSide;
        std::vector<float> v(size_t(kSide) * kSide * 4);
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x)
                for (int ch = 0; ch < 4; ++ch) {
                    float sum = 0.f;
                    for (int j = 0; j < 2; ++j)
                        for (int i = 0; i < 2; ++i) sum += live::kCap[(size_t(2 * y + j) * cn + 2 * x + i) * 4 + ch];
                    v[(size_t(y) * kSide + x) * 4 + ch] = sum * 0.25f;
                }
        return v;
    }();
    return c;
}

// the body at an angle (degrees, clockwise from 12 o'clock): premultiplied RGBA floats, kSide square (tools/brick_knobs.py
// big(): the cap turned, then shade() with its fixed light and shade). One bilinear sample of the body-size cap per pixel,
// stepped along each row (1.2.8: it was 4 samples of the 2x cap, with trig for each, tens of ms on the MPC at every BRICK step)
void drawBody(double deg, std::vector<float>& out) {
    out.assign(size_t(kSide) * kSide * 4, 0.f);
    const std::vector<float>& cap = cap1();
    const double th = deg * M_PI / 180.0, cs = std::cos(th), sn = std::sin(th);
    const double half = kBodyR, lim = (half + 1.0) * (half + 1.0);
    for (int py = 0; py < kSide; ++py) {
        const double dy = py + 0.5 - half;
        const double w2 = lim - dy * dy;
        if (w2 <= 0) continue;
        const double w = std::sqrt(w2);
        const int x0 = std::max(0, int(std::floor(half - w))), x1 = std::min(kSide - 1, int(std::ceil(half + w)));
        double dx = x0 + 0.5 - half;
        float u = float(dx * cs + dy * sn + half - 0.5), v = float(-dx * sn + dy * cs + half - 0.5);
        const float du = float(cs), dv = float(-sn);
        for (int px = x0; px <= x1; ++px, u += du, v += dv) {
            const int ix = int(std::floor(u)), iy = int(std::floor(v));
            const float fx = u - float(ix), fy = v - float(iy);
            float acc[4] = {0, 0, 0, 0};
            for (int j = 0; j < 2; ++j) {
                const int y = iy + j;
                if (unsigned(y) >= unsigned(kSide)) continue;
                const float wy = j ? fy : 1.f - fy;
                for (int i = 0; i < 2; ++i) {
                    const int x = ix + i;
                    if (unsigned(x) >= unsigned(kSide)) continue;
                    const float wgt = (i ? fx : 1.f - fx) * wy;
                    const float* p = &cap[(size_t(y) * kSide + x) * 4];
                    acc[0] += wgt * p[0]; acc[1] += wgt * p[1]; acc[2] += wgt * p[2]; acc[3] += wgt * p[3];
                }
            }
            float r = acc[0], g = acc[1], b = acc[2], a = acc[3];
            if (a > 0.5f) {
                // shade(): white by the light map, dark blue by the shade map, only on the coloured parts (not the black ink)
                const bool solid = a >= 254.5f;                  // most of the body: no un-premultiplying
                const float ia = solid ? 1.f : 255.f / a;
                float sr = r * ia, sg = g * ia, sb = b * ia;
                const float lum = sr * 0.299f + sg * 0.587f + sb * 0.114f;
                if (lum >= 40.f) {
                    const size_t m = size_t(py) * kSide + px;
                    const float k1 = live::kLight[m] * a / (255.f * 255.f), k2 = live::kShade[m] * a / (255.f * 255.f);
                    sr += (255.f - sr) * k1; sg += (255.f - sg) * k1; sb += (255.f - sb) * k1;
                    sr += (10.f - sr) * k2; sg += (5.f - sg) * k2; sb += (30.f - sb) * k2;
                }
                const float pa = solid ? 1.f : a * (1.f / 255.f);
                r = sr * pa; g = sg * pa; b = sb * pa;
            } else {
                r = g = b = a = 0.f;
            }
            float* o = &out[(size_t(py) * kSide + px) * 4];
            o[0] = r; o[1] = g; o[2] = b; o[3] = a;
        }
    }
}
}  // namespace

// ---------------------------------------------------------------------------------------------------- one instance
// ------------------------------------------------------------------------------------------- the cut-out, frame by frame
// The fixed cut-out (live_mask.h) leaves out every frame of the pictures in front; the changing ones (the character, the wall,
// the knob values) are cut out only by the frame the engine shows, and for a moment (kHold) by the one before too, as the MPC
// shows a new frame up to ~100 ms after the engine sets it: the waveform never covers either.
namespace {
constexpr double kHold = 0.35;
std::vector<uint8_t> gMaskBuf[64][2];             // per instance, two buffers (the copy reads one while the other is written)
std::atomic<const uint8_t*> gMaskLive[64];
std::atomic<uint32_t> gMaskGen[64];
struct MaskInit { MaskInit() { for (auto& m : gMaskLive) m.store(nullptr); } } gMaskInit;
const std::vector<uint8_t>& fixedOpen() {          // the fixed cut-out without the changing pictures: 1 = the overlay paints
    static const std::vector<uint8_t> m = [] {
        std::vector<uint8_t> v(size_t(kW) * kH, 0);
        size_t k = 0;
        for (int y = 0; y < kH; ++y) {
            const int n = live::kMaskRuns[k++];
            for (int r = 0; r < n; ++r, k += 2) std::memset(&v[size_t(y) * kW + live::kMaskRuns[k]], 1, live::kMaskRuns[k + 1]);
        }
        return v;
    }();
    return m;
}
// clear the layer's frame f (f < 0: every frame) from the mask
void cutFrame(std::vector<uint8_t>& m, const live::DynLayer& L, int f) {
    const int bytes = (L.w * L.h + 7) / 8;
    for (int g = f < 0 ? 0 : f; g < (f < 0 ? L.frames : f + 1); ++g) {
        if (g >= L.frames) break;
        const uint8_t* b = live::kDynBits + L.at + size_t(g) * bytes;
        for (int i = 0; i < L.w * L.h; ++i)
            if (b[i >> 3] & (1 << (i & 7))) m[size_t(L.y + i / L.w) * kW + L.x + i % L.w] = 0;
    }
}
double nowSec() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}  // namespace

void ctbk::liveDiagLine(char* buf, size_t n) {
    std::snprintf(buf, n, "BRICK knob body drawn %u times, %.2f ms each (longest %.2f)", gBodyDraws.load(), gBodyUs.load() / 1000.0,
                  gBodyMaxUs.load() / 1000.0);
}

uint32_t ctbk::liveMaskGen(int instance) {
    return instance >= 0 && instance < 64 ? gMaskGen[instance].load(std::memory_order_acquire) : 0u;
}

const uint8_t* ctbk::liveMask(int instance) {
    return instance >= 0 && instance < 64 ? gMaskLive[instance].load(std::memory_order_acquire) : nullptr;
}

struct brick_live_t final : public OverlayClient {
    WaveEngine engine;
    Overlay* overlay = nullptr;
    int id = -1;
    std::atomic<int> shade{-1};            // layer A << 8 | layer B
    std::atomic<int> knob{0};              // the BRICK knob in millionths
    std::atomic<uint32_t> version{1};
    // the host block's position (audio thread only)
    bool posValid = false, playing = false;
    double ppq0 = -1.0, bpm = 0.0;
    long offset = 0;
    // render thread only
    std::vector<uint32_t> still;           // the rainbow at this instance's shade
    int stillShade = -2;
    std::vector<float> body;
    int bodyKnob = -1;
    std::vector<float> y0[2], y1[2];
    std::vector<uint8_t> has;
    std::atomic<int> dynFrame[live::kDynLayers];       // the engine's frames (-1 = not known yet: every frame cut out)
    int cutCur[live::kDynLayers], cutPrev[live::kDynLayers];   // render thread: what the mask holds
    double cutUntil[live::kDynLayers];
    int maskSide = 0;
    bool maskBuilt = false;

    brick_live_t() {
        for (int k = 0; k < live::kDynLayers; ++k) { dynFrame[k].store(-1); cutCur[k] = cutPrev[k] = -1; cutUntil[k] = 0.0; }
        engine.setSampleRate(kFs);
        overlay = &Overlay::acquire();
        overlay->setFolder(pluginFolder());
        id = overlay->attach(this);
    }
    ~brick_live_t() override {
        if (overlay) {
            if (id >= 0) { gShade[id].store(-1); gMaskLive[id].store(nullptr, std::memory_order_release); }
            overlay->detach(id);
            Overlay::release();
        }
    }
    // the picture always moves (animating()), so the render thread's next frame (at most 33 ms away) takes changes in: no extra
    // redraws (1.2.2 asked for one on every BRICK step, which made the copy after each flip late, and the waveform blink)
    void bump() { version.fetch_add(1, std::memory_order_relaxed); }

    void renderPicture(Canvas& c, float) override {
        if (c.width() != kW || c.height() != kH) c.resize(kW, kH);
        const int sh = shade.load(std::memory_order_relaxed);
        if (sh != stillShade || still.empty()) {
            const auto& br = bright();
            still.resize(br.size());
            const int a8 = sh < 0 ? 0 : sh >> 8, b8 = sh < 0 ? 0 : sh & 0xff;
            // layer B over layer A over the dark page, both the same rainbow: dark + t (rainbow - dark), t = 1 - (1-a)(1-b);
            // one multiply and shift a channel (1.2.9: two rounded blends with divisions made every COLOR step cost ~10+ ms)
            const int t16 = shadeT16(a8, b8);
            const int dr = int((kDark >> 16) & 0xff), dg = int((kDark >> 8) & 0xff), db = int(kDark & 0xff);
            const uint32_t* bp = br.data();
            uint32_t* sp = still.data();
            for (size_t i = 0, n = br.size(); i < n; ++i) {
                const uint32_t v = bp[i];
                const int r = dr + (((int((v >> 16) & 0xff) - dr) * t16 + 32768) >> 16);
                const int g = dg + (((int((v >> 8) & 0xff) - dg) * t16 + 32768) >> 16);
                const int b = db + (((int(v & 0xff) - db) * t16 + 32768) >> 16);
                sp[i] = uint32_t(r) << 16 | uint32_t(g) << 8 | uint32_t(b);
            }
            stillShade = sh;
        }
        std::memcpy(c.data(), still.data(), still.size() * sizeof(uint32_t));
        drawWave(c);
        drawKnob(c);
        updateMask();
    }

    // the cut-out for the frames shown now (and, kHold after a change, the frames before)
    void updateMask() {
        if (id < 0) return;
        const double t = nowSec();
        bool dirty = !maskBuilt;
        for (int k = 0; k < live::kDynLayers; ++k) {
            const int f = dynFrame[k].load(std::memory_order_relaxed);
            if (f != cutCur[k]) { cutPrev[k] = cutCur[k]; cutCur[k] = f; cutUntil[k] = t + kHold; dirty = true; }
            else if (cutPrev[k] != cutCur[k] && t >= cutUntil[k]) { cutPrev[k] = cutCur[k]; dirty = true; }
        }
        if (!dirty) return;
        maskSide ^= 1;
        std::vector<uint8_t>& m = gMaskBuf[id][maskSide];
        m = fixedOpen();
        for (int k = 0; k < live::kDynLayers; ++k) {
            cutFrame(m, live::kDyn[k], cutCur[k]);
            if (cutPrev[k] != cutCur[k]) cutFrame(m, live::kDyn[k], cutPrev[k]);
        }
        gMaskGen[id].fetch_add(1, std::memory_order_acq_rel);
        gMaskLive[id].store(m.data(), std::memory_order_release);
        maskBuilt = true;
    }

    // CTRL Wave's stereo view at 16 beats (L above R), on the rainbow: the beats and bars as faint ink lines, every lane in the
    // cartoon ink, 2 px round the shape, the band colours inside
    void drawWave(Canvas& c) {
        uint32_t* px = c.data();
        const uint64_t avail = engine.written();
        const int half = kWaveH / 2;
        const float scale = 0.25f * float(kWaveH) - 4.f;
        for (int l = 0; l < 2; ++l) { y0[l].assign(size_t(kW), 0.f); y1[l].assign(size_t(kW), 0.f); }
        has.assign(size_t(kW), 0);
        for (int x = 0; x < kW; ++x) {
            if (avail + uint64_t(x) < uint64_t(kW)) continue;
            const uint64_t idx = avail - uint64_t(kW) + uint64_t(x);
            if (avail - idx > uint64_t(WaveEngine::kRing - 64)) continue;
            const Column& col = engine.column(idx);
            const int a = (col.marks & M_Bar) ? 70 : (col.marks & M_Beat) ? 34 : 0;
            if (a) for (int y = 0; y < kWaveH; ++y) px[size_t(y) * kW + x] = blendPx(px[size_t(y) * kW + x], kInk, a);
            has[size_t(x)] = 1;
            for (int l = 0; l < 2; ++l) {
                const LaneColumn& lc = col.lane[l == 0 ? L_Left : L_Right];
                const float cy = l == 0 ? 0.5f * half : half + 0.5f * (kWaveH - half);
                const float top = l == 0 ? 3.f : half + 3.f, bot = l == 0 ? half - 3.f : kWaveH - 3.f;
                float a0 = cy - lc.hi * scale, a1 = cy - lc.lo * scale;
                a0 = std::max(top, std::min(bot, a0));
                a1 = std::max(top, std::min(bot, a1));
                if (a1 - a0 < 1.f) { const float m = 0.5f * (a0 + a1); a0 = std::max(top, m - 0.5f); a1 = std::min(bot, m + 0.5f); }
                y0[l][size_t(x)] = a0; y1[l][size_t(x)] = a1;
            }
        }
        for (int y : {half / 2, half + (kWaveH - half) / 2})            // the lanes' centre lines
            for (int x = 0; x < kW; ++x) px[size_t(y) * kW + x] = blendPx(px[size_t(y) * kW + x], kInk, 40);
        for (int l = 0; l < 2; ++l) {
            const int top = l == 0 ? 0 : half, bot = l == 0 ? half : kWaveH;
            for (int x = 0; x < kW; ++x) {                           // the ink: 2 px round this and the neighbouring columns
                if (!has[size_t(x)]) continue;
                float lo = y0[l][size_t(x)], hi = y1[l][size_t(x)];
                for (int k = -1; k <= 1; k += 2) {
                    const int n = x + k;
                    if (n < 0 || n >= kW || !has[size_t(n)]) continue;
                    lo = std::min(lo, y0[l][size_t(n)]); hi = std::max(hi, y1[l][size_t(n)]);
                }
                const int i0 = std::max(top, int(std::floor(lo)) - 2), i1 = std::min(bot, int(std::ceil(hi)) + 2);
                for (int y = i0; y < i1; ++y) px[size_t(y) * kW + x] = kInk;
            }
            for (int x = 0; x < kW; ++x) {                           // the colour inside, its ends anti-aliased
                if (!has[size_t(x)]) continue;
                const uint64_t idx = avail - uint64_t(kW) + uint64_t(x);
                const LaneColumn& lc = engine.column(idx).lane[l == 0 ? L_Left : L_Right];
                const uint32_t col = (uint32_t(lc.r) << 16) | (uint32_t(lc.g) << 8) | lc.b;
                const float a0 = y0[l][size_t(x)], a1 = y1[l][size_t(x)];
                for (int y = int(a0); y < int(std::ceil(a1)); ++y) {
                    const float cover = std::min(float(y + 1), a1) - std::max(float(y), a0);
                    if (cover >= 0.999f) px[size_t(y) * kW + x] = col;
                    else if (cover > 0.f) c.blend(x, y, col, int(cover * 255.f));
                }
            }
        }
    }

    // the BRICK knob's body at the knob's angle, its shadow under it
    static void bakeShadow(uint32_t* px) {   // the knob's shadow over the picture (integer blends: cheap)
        for (int y = 0; y < live::kShadowSide; ++y) {            // the shadow: a larger box round the same centre
            const int py = kBodyCY - live::kShadowSide / 2 + y;
            if (unsigned(py) >= unsigned(kH)) continue;
            for (int x = 0; x < live::kShadowSide; ++x) {
                const int qx = kBodyCX - live::kShadowSide / 2 + x;
                if (unsigned(qx) >= unsigned(kW)) continue;
                const int s = live::kShadow[size_t(y) * live::kShadowSide + x];
                if (s) px[size_t(py) * kW + qx] = blendPx(px[size_t(py) * kW + qx], 0x00000a, s);
            }
        }
    }

    void drawKnob(Canvas& c) {
        const int k = knob.load(std::memory_order_relaxed);
        if (k != bodyKnob || body.empty()) {
            const auto t0 = std::chrono::steady_clock::now();
            drawBody(-kTurn + 2.0 * kTurn * (k / 1e6), body);
            const int us = int(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
            gBodyDraws.fetch_add(1);
            gBodyUs.store(gBodyUs.load() + (us - gBodyUs.load()) / 8);
            if (us > gBodyMaxUs.load()) gBodyMaxUs.store(us);
            bodyKnob = k;
        }
        uint32_t* px = c.data();
        bakeShadow(px);                                          // the shadow, over the waveform
        const int ox = kBodyCX - kBodyR, oy = kBodyCY - kBodyR;
        for (int y = 0; y < kSide; ++y) {
            const int py = oy + y;
            if (unsigned(py) >= unsigned(kH)) continue;
            for (int x = 0; x < kSide; ++x) {
                const int qx = ox + x;
                if (unsigned(qx) >= unsigned(kW)) continue;
                uint32_t& d = px[size_t(py) * kW + qx];
                const float* b = &body[(size_t(y) * kSide + x) * 4];
                if (b[3] <= 0.f) continue;
                const float ia = 1.f - b[3] / 255.f;
                const int r = int(b[0] + ((d >> 16) & 0xff) * ia + 0.5f), g = int(b[1] + ((d >> 8) & 0xff) * ia + 0.5f),
                          bl = int(b[2] + (d & 0xff) * ia + 0.5f);
                d = (uint32_t(std::min(r, 255)) << 16) | (uint32_t(std::min(g, 255)) << 8) | uint32_t(std::min(bl, 255));
            }
        }
    }

    const uint32_t* stillPicture() override { return still.empty() ? nullptr : still.data(); }
    bool animating() override { return true; }   // the waveform scrolls with the tempo, playing or not
    uint32_t graphVersion() override { return version.load(std::memory_order_relaxed); }
    void liveChanged(bool) override {}
};

extern "C" {

brick_live_t* brick_live_create(void) { return new (std::nothrow) brick_live_t(); }

void brick_live_destroy(brick_live_t* b) { delete b; }

int brick_live_instance(const brick_live_t* b) { return b ? b->id : -1; }

void brick_live_view(brick_live_t* b, int bg_a_frame, int bg_b_frame, double knob01) {
    if (!b) return;
    const int sh = (layerA(std::max(0, std::min(kBgAFrames - 1, bg_a_frame))) << 8) |
                   layerB(std::max(0, std::min(kBgBFrames - 1, bg_a_frame >= kBgAFrames - 1 ? 0 : bg_b_frame)));
    const int k = int(std::lround(std::max(0.0, std::min(1.0, knob01)) * 1e6));
    bool changed = b->shade.exchange(sh) != sh;
    changed |= b->knob.exchange(k) != k;
    if (b->id >= 0) gShade[b->id].store(sh, std::memory_order_relaxed);
    if (changed) b->bump();
}

void brick_live_frames(brick_live_t* b, const int* frames, int count) {
    if (!b || !frames) return;
    bool changed = false;
    for (int k = 0; k < live::kDynLayers; ++k) {
        const int p = live::kDyn[k].param;
        const int f = p < count ? std::max(0, std::min(live::kDyn[k].frames - 1, frames[p])) : -1;
        changed |= b->dynFrame[k].exchange(f, std::memory_order_relaxed) != f;
    }
    if (changed) b->bump();
}

void brick_live_song_pos(brick_live_t* b, double ppq, double bpm, int playing) {
    if (!b) return;
    b->posValid = ppq >= 0.0 && bpm > 0.0;
    b->ppq0 = ppq;
    b->bpm = bpm;
    b->playing = playing != 0;
    b->offset = 0;
}

void brick_live_process(brick_live_t* b, const float* l, const float* r, int frames) {
    if (!b || frames <= 0) return;
    Transport t;
    t.valid = true;
    t.tempoValid = b->bpm > 0.0;
    t.bpm = b->bpm;
    t.playing = b->playing;
    // the song position at THIS part of the host block (the wrapper reports the block's start; the engine works in 128-frame parts)
    t.ppqValid = b->posValid;
    t.ppq = b->posValid ? b->ppq0 + double(b->offset) * b->bpm / 60.0 / kFs : 0.0;
    t.barValid = false;                   // no bar start or time signature from the platform: 4/4 bars from the song's start
    b->offset += frames;
    b->engine.process(l, r, frames, kBeats, false, t);
}

}  // extern "C"
