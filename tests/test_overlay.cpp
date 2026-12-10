// CTRL Brick's live waveform overlay against a simulated MPC display (CTRL Wave's test, for the cut-out): the page is found by its
// corner tags in all four rotations, the waveform lands in the shown buffer right after the flips, the MPC's pictures in front of
// the waveform (the cut-out, tools/gen_live.py) are never painted over, and a popup stops the painting.
//   tests/run_tests.sh overlay
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "overlay.h"
#include "theme.h"
#include "brick_live.h"
#include "live_mask.h"

using namespace ctbk;
using namespace ctbk::theme;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++fails; } else { printf("ok:   " __VA_ARGS__); printf("\n"); } } while (0)

static std::vector<uint8_t> gMask;   // 1 = the overlay paints there
static const uint32_t kFront = 0x123456;
// The rainbow the fake MPC draws: the engine's (gPageShade < 0) or, as the MPC does while COLOR moves, an older shade of it,
// blended with its own rounding (a 0..2 wobble)
static std::atomic<int> gPageShade{-1};   // per mille
static uint32_t pageStill(int instance, int x, int y) {
    const int sh = gPageShade.load();
    if (sh < 0) return liveStillPixel(instance, x, y);
    const uint32_t b = liveBrightPixel(x, y);
    uint32_t out = 0;
    for (int s = 16; s >= 0; s -= 8) {
        const int d = int((kDark >> s) & 0xff), v = int((b >> s) & 0xff);
        const int c = d + (v - d) * sh / 1000 + ((x * 7 + y * 3 + s) % 3);
        out |= uint32_t(std::min(255, c)) << s;
    }
    return out;
}   // the MPC's pictures in front of the waveform (the cut-out), in the fake page
static void buildMask() {
    gMask.assign(size_t(kGraphW) * kGraphH, 0);
    size_t k = 0;
    for (int y = 0; y < kGraphH; ++y) {
        const int runs = live::kMaskRuns[k++];
        for (int i = 0; i < runs; ++i, k += 2) std::memset(&gMask[size_t(y) * kGraphW + live::kMaskRuns[k]], 1, live::kMaskRuns[k + 1]);
    }
}

// ---------------------------------------------------------------- fake MPC display
struct FakeScreen {
    int turn = 0;
    int fbW = 1280, fbH = 800;
    int pageX = 0, pageY = 86;  // where the plugin page sits on the logical screen
    int instance = 5;
    bool popup = false;
    bool vsync = true;          // device reports vblank times
    double commitLead = 0.0;    // flip visible to the plugin this long before it is scanned out
    std::atomic<int> committed{0};
    std::vector<uint32_t> bufs[3];
    FrameBuffer fbs[3];
    std::atomic<int> shown{0};
    std::atomic<bool> holdFlips{false};   // the MPC idle (no flips): only box redraws into the shown buffer
    std::atomic<bool> run{true};
    std::mutex mu;
    std::thread th;

    void setup(int t) {
        turn = t;
        const bool rot = t & 1;
        fbW = rot ? 800 : 1280;
        fbH = rot ? 1280 : 800;
        for (int i = 0; i < 3; ++i) {
            bufs[i].assign(size_t(fbW) * fbH, 0);
            fbs[i].id = 101 + i; fbs[i].px = bufs[i].data(); fbs[i].width = fbW; fbs[i].height = fbH; fbs[i].stride = fbW;
        }
    }
    void put(FrameBuffer& fb, int lx, int ly, uint32_t c) {
        int fx, fy;
        Overlay::mapToFb(fb, turn, lx, ly, fx, fy);
        if (unsigned(fx) < unsigned(fb.width) && unsigned(fy) < unsigned(fb.height)) fb.set(fx, fy, 0xff000000u | c);
    }
    void rect(FrameBuffer& fb, int x, int y, int w, int h, uint32_t c) {
        for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) put(fb, x + i, y + j, c);
    }
    void tag(FrameBuffer& fb, int x, int y, bool reversed) {
        int ones = 0;
        for (int k = 0; k < 12; ++k) {
            uint32_t c;
            if (k < 4) c = kTagSwatch[reversed ? 3 - k : k];
            else if (k < 10) { const bool one = (instance >> (9 - k)) & 1; ones += one; c = one ? kTagBit1 : kTagBit0; }
            else if (k == 10) c = (ones & 1) ? kTagBit1 : kTagBit0;
            else c = kTagSwatch[reversed ? 3 : 0];
            rect(fb, x + k * kTagCell, y, kTagCell, kTagH, c);
        }
    }
    // What the MPC draws for our page each frame (full redraw).
    void drawPage(FrameBuffer& fb) {
        const int lw = (turn & 1) ? fbH : fbW, lh = (turn & 1) ? fbW : fbH;
        rect(fb, 0, 0, lw, lh, 0x202020);                         // MPC chrome
        rect(fb, pageX, pageY, kPageW, kPageH, kDark);            // the dark page
        const int gx = pageX + kGraphX, gy = pageY + kGraphY;
        for (int y = 0; y < kGraphH; ++y)                         // the rainbow at the instance's COLOR, the pictures in front
            for (int x = 0; x < kGraphW; ++x)
                put(fb, gx + x, gy + y, gMask[size_t(y) * kGraphW + x] ? pageStill(instance, x, y) : kFront);
        tag(fb, gx + kTagAX, gy + kTagAY, false);
        tag(fb, gx + kTagBX, gy + kTagBY, true);
        if (popup) { rect(fb, gx + 200, gy + 40, 700, 300, 0x3a3a3a); rect(fb, gx + 220, gy + 60, 660, 20, 0xffffff); }
    }
    // Display timing like the MPC: a refresh every 16.67 ms, scanned out row by row (fb row 0 first).
    // The MPC flips on 2 of every 3 refreshes; the buffer it flips to has the still graph.
    static constexpr double kPeriod = 1.0 / 60.0;
    std::condition_variable cv;
    uint64_t vblankSeq = 0;
    double vblankT = 0;
    std::thread scanner;
    std::atomic<bool> measure{false};
    std::atomic<long> scannedRows{0}, staleRows{0};
    static double now() {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    static void sleepUntil(double t) {
        const double d = t - now();
        if (d > 0) std::this_thread::sleep_for(std::chrono::duration<double>(d));
    }
    // Is fb row r of the graph area showing the MPC's still picture (the rainbow, no waveform)?
    bool rowStale(const FrameBuffer& fb, int r, int c0, int c1) {
        int flat = 0, n = 0;
        for (int c = c0; c < c1; c += 3) {
            int lx, ly;
            Overlay::mapFromFb(fb, turn, c, r, lx, ly);
            const int x = lx - (pageX + kGraphX), y = ly - (pageY + kGraphY);
            if (unsigned(x) >= unsigned(kGraphW) || unsigned(y) >= unsigned(kGraphH) || !gMask[size_t(y) * kGraphW + x]) continue;
            ++n;
            flat += (fb.px[size_t(r) * fb.stride + c] & 0xffffff) == pageStill(instance, x, y);
        }
        return n && flat > n * 92 / 100;
    }
    void start() {
        run = true;
        vblankSeq = 0;
        vblankT = 0;
        th = std::thread([this] {
            int i = 0;
            const double t0 = now();
            for (uint64_t k = 1; run; ++k) {
                const double vt = t0 + k * kPeriod;
                const bool flip = k % 3 != 0 && !holdFlips.load();
                const int next = (i + 1) % 3;
                if (flip) drawPage(fbs[next]);  // MPC renders the next frame before the refresh
                if (flip && commitLead > 0) { sleepUntil(vt - commitLead); committed = next; }
                sleepUntil(vt);
                if (flip) { shown = next; committed = next; i = next; }
                { std::lock_guard<std::mutex> g(mu); vblankSeq = k; vblankT = vt; }
                cv.notify_all();
            }
            cv.notify_all();
        });
        scanner = std::thread([this] {
            uint64_t seen = 0;
            while (run) {
                double vt;
                {
                    std::unique_lock<std::mutex> lk(mu);
                    cv.wait_for(lk, std::chrono::milliseconds(50), [&] { return vblankSeq != seen || !run; });
                    if (!run || vblankSeq == seen) continue;
                    seen = vblankSeq; vt = vblankT;
                }
                const FrameBuffer& fb = fbs[shown.load()];
                // graph area in fb coordinates
                int ax, ay, bx, by;
                Overlay::mapToFb(fb, turn, pageX + kGraphX, pageY + kGraphY, ax, ay);
                Overlay::mapToFb(fb, turn, pageX + kGraphX + kGraphW - 1, pageY + kGraphY + kGraphH - 1, bx, by);
                const int r0 = std::min(ay, by), r1 = std::max(ay, by) + 1, c0 = std::min(ax, bx), c1 = std::max(ax, bx) + 1;
                long scanned = 0, stale = 0;
                for (int r = r0; r < r1; r += 8) {
                    sleepUntil(vt + kPeriod * r / fb.height);  // the beam reaches row r now
                    for (int q = r; q < std::min(r + 8, r1); ++q) {
                        if (!(turn & 1)) {  // unrotated: skip the top rows, where our gradient is still flat
                            int lx, ly;
                            Overlay::mapFromFb(fb, turn, c0, q, lx, ly);
                            const int off = ly - (pageY + kGraphY);
                            if (off < 40 || (off > kGraphH / 2 - 40 && off < kGraphH / 2 + 40) || off > kGraphH - 40) continue;  // the lanes' middles
                        }
                        ++scanned;
                        stale += rowStale(fb, q, c0, c1);
                    }
                }
                if (measure) { scannedRows += scanned; staleRows += stale; }
            }
        });
    }
    void stop() {
        run = false;
        cv.notify_all();
        if (th.joinable()) th.join();
        if (scanner.joinable()) scanner.join();
    }
    bool waitVblank(double& t) {
        std::unique_lock<std::mutex> lk(mu);
        const uint64_t s0 = vblankSeq;
        if (!cv.wait_for(lk, std::chrono::milliseconds(100), [&] { return vblankSeq != s0 || !run; }) || !run) return false;
        t = vblankT;
        return true;
    }
};

static FakeScreen* gScreen = nullptr;

struct FakeDevice : ScreenDevice {
    bool open(const LogFn& log) override { log("fake: open"); return true; }
    void close() override {}
    uint32_t currentBuffer() override { return 101 + gScreen->committed.load(); }
    FrameBuffer* map(uint32_t id, const LogFn&) override { return (id >= 101 && id <= 103) ? &gScreen->fbs[id - 101] : nullptr; }
    bool lastVblank(double& t) override {
        if (!gScreen->vsync) return false;
        std::lock_guard<std::mutex> g(gScreen->mu);
        t = gScreen->vblankT;
        return t > 0;
    }
    const char* name() const override { return "fake"; }
};

// ---------------------------------------------------------------- the plugin instances: CTRL Brick's own, fed loud "music"
struct Feeder {
    brick_live_t* b;
    unsigned seed = 7;
    double ph = 0;
    std::atomic<bool> run{true};
    std::thread th;
    explicit Feeder(brick_live_t* x) : b(x) {
        brick_live_view(b, 7, 0, 0.6);              // COLOR all the way up, BRICK at 60 %
        feed(44100 * 9);                             // a full screen of history (16 beats at 120 BPM = 8 s)
        th = std::thread([this] { while (run) { feed(441); std::this_thread::sleep_for(std::chrono::milliseconds(10)); } });
    }
    ~Feeder() { run = false; th.join(); }
    void feed(int n) {
        std::vector<float> l(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            seed = seed * 1664525u + 1013904223u;
            l[size_t(i)] = 0.55f * float(std::sin(ph)) + 0.4f * (float(seed >> 8) / 8388608.f - 1.f);
            ph += 2 * M_PI * 70 / 44100.0;
        }
        for (int i = 0; i < n; i += 128) brick_live_process(b, &l[size_t(i)], &l[size_t(i)], std::min(128, n - i));
    }
};

static void savePpm(const char* path, const FrameBuffer& fb, int turn, int x, int y, int w, int h) {
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            int fx, fy;
            Overlay::mapToFb(fb, turn, x + i, y + j, fx, fy);
            const uint32_t v = fb.get(fx, fy);
            const unsigned char px[3] = {uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)};
            fwrite(px, 1, 3, f);
        }
    fclose(f);
}

// fraction of sample points in the lanes' middles (outside the cut-out) that show the waveform, not the still rainbow
static double livePixels(FakeScreen& s) {
    const FrameBuffer& fb = s.fbs[s.shown.load()];
    int ours = 0, n = 0;
    for (int j = 0; j < kGraphH; j += 7) {
        const int off = j % (kGraphH / 2);
        if (off < 90 || off > kGraphH / 2 - 90) continue;      // around each lane's centre line, where loud music always draws
        for (int i = 20; i < kGraphW - 20; i += 23) {
            if (!gMask[size_t(j) * kGraphW + i]) continue;
            int fx, fy;
            Overlay::mapToFb(fb, s.turn, s.pageX + kGraphX + i, s.pageY + kGraphY + j, fx, fy);
            const uint32_t v = fb.get(fx, fy) & 0xffffff;
            ++n;
            ours += v != pageStill(s.instance, i, j) && v != 0x3a3a3a && v != 0xffffff;
        }
    }
    return double(ours) / std::max(1, n);
}
// the MPC's pictures in front of the waveform: any of them painted over in the shown buffer?
static long frontPainted(FakeScreen& s) {
    const FrameBuffer& fb = s.fbs[s.shown.load()];
    long bad = 0;
    for (int y = 0; y < kGraphH; ++y)
        for (int x = 0; x < kGraphW; ++x) {
            if (gMask[size_t(y) * kGraphW + x]) continue;
            if (x >= kTagAX && x < kTagAX + kTagW && y >= kTagAY && y < kTagAY + kTagH) continue;   // tag A's corner (its own colours)
            int fx, fy;
            Overlay::mapToFb(fb, s.turn, s.pageX + kGraphX + x, s.pageY + kGraphY + y, fx, fy);
            bad += (fb.get(fx, fy) & 0xffffff) != kFront;
        }
    return bad;
}


// pixels of the shown frames of the changing pictures (live_mask.h kDyn) that the overlay painted over
static long dynPainted(FakeScreen& s, const int* frames) {
    const FrameBuffer& fb = s.fbs[s.shown.load()];
    long bad = 0;
    for (int k = 0; k < live::kDynLayers; ++k) {
        const live::DynLayer& L = live::kDyn[k];
        const uint8_t* b = live::kDynBits + L.at + size_t(frames[L.param]) * size_t((L.w * L.h + 7) / 8);
        for (int i = 0; i < L.w * L.h; ++i) {
            if (!(b[i >> 3] & (1 << (i & 7)))) continue;
            const int x = L.x + i % L.w, y = L.y + i / L.w;
            if (!gMask[size_t(y) * kGraphW + x]) continue;   // a still picture stands there anyway
            int fx, fy;
            Overlay::mapToFb(fb, s.turn, s.pageX + kGraphX + x, s.pageY + kGraphY + y, fx, fy);
            bad += (fb.get(fx, fy) & 0xffffff) != pageStill(s.instance, x, y);
        }
        if (std::getenv("CTBK_DYN_DEBUG")) printf("      layer %d: %ld\n", k, bad);
    }
    return bad;
}

// share of the BRICK knob's box (round its body, in the live area) showing the overlay's picture, not the fake MPC's rainbow
static int kBoxX0 = theme::kBodyCX - 75, kBoxY0 = theme::kBodyCY - 75, kBoxX1 = theme::kBodyCX + 75,
           kBoxY1 = std::min(theme::kGraphH, theme::kBodyCY + 75);
static double boxOurs(FakeScreen& s) {
    const FrameBuffer& fb = s.fbs[s.shown.load()];
    long n = 0, ours = 0;
    for (int y = kBoxY0; y < kBoxY1; y += 3)
        for (int x = kBoxX0; x < kBoxX1; x += 3) {
            if (!gMask[size_t(y) * kGraphW + x]) continue;
            int fx, fy;
            Overlay::mapToFb(fb, s.turn, s.pageX + kGraphX + x, s.pageY + kGraphY + y, fx, fy);
            ++n;
            ours += (fb.get(fx, fy) & 0xffffff) != pageStill(s.instance, x, y);
        }
    return double(ours) / std::max(1L, n);
}
// the MPC redrawing that box straight into the shown buffer (no flip), as it may when the knob's pictures change
static void wipeBox(FakeScreen& s) {
    FrameBuffer& fb = s.fbs[s.shown.load()];
    for (int y = kBoxY0; y < kBoxY1; ++y)
        for (int x = kBoxX0; x < kBoxX1; ++x)
            if (gMask[size_t(y) * kGraphW + x]) s.put(fb, s.pageX + kGraphX + x, s.pageY + kGraphY + y, pageStill(s.instance, x, y));
}

int main(int argc, char** argv) {
    const char* outDir = argc > 1 ? argv[1] : ".";
    buildMask();
    FakeScreen screen;
    gScreen = &screen;
    Overlay::setDeviceFactory([] { return static_cast<ScreenDevice*>(new FakeDevice()); });

    for (int turn = 0; turn < 4; ++turn) {
        printf("\n--- rotation %d deg\n", turn * 90);
        screen.setup(turn);
        screen.commitLead = (turn & 1) && !std::getenv("CTBK_TEST_LATE_FLIPS") ? 0.004 : 0.0;  // rotated runs: flips visible early (atomic DRM)
        screen.popup = false;
        Overlay& ov = Overlay::acquire();
        // instances 0..4 first, so the page's instance 5 is the 6th plugin instance
        brick_live_t* inst[6];
        for (auto& b : inst) b = brick_live_create();
        const int id = brick_live_instance(inst[5]);
        CHECK(id == 5, "instance number %d", id);
        std::unique_ptr<Feeder> feeder(new Feeder(inst[5]));
        screen.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(900));
        const PageLocation p = ov.lastPage();
        CHECK(p.valid && p.instance == 5 && p.turn == turn && p.gx == screen.pageX + kGraphX && p.gy == screen.pageY + kGraphY,
              "page found (valid %d inst %d turn %d at %d,%d)", p.valid, p.instance, p.turn, p.gx, p.gy);
        // sample several frames: the shown buffer should carry the live graph almost always
        int good = 0, total = 0;
        for (int k = 0; k < 40; ++k) {
            std::this_thread::sleep_for(std::chrono::milliseconds(7));
            ++total;
            good += livePixels(screen) > 0.5;
        }
        CHECK(good >= total * 6 / 10, "live graph visible in %d of %d samples of the shown buffer", good, total);
        // what the viewer sees: rows of the graph scanned out while still showing the MPC's still graph
        screen.scannedRows = 0; screen.staleRows = 0; screen.measure = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        screen.measure = false;
        const double stalePct = 100.0 * screen.staleRows.load() / std::max(1L, screen.scannedRows.load());
        { char sl[256]; ov.statsLine(sl, sizeof sl); printf("      %s\n", sl); }
        CHECK(stalePct < (screen.commitLead > 0 ? 0.5 : 4.0), "graph rows scanned out before the live graph landed: %.2f%%", stalePct);
        CHECK(ov.lateCopies() == 0, "copies into the shown buffer outside the time just after a refresh: %u", ov.lateCopies());
        {   // BRICK turning (the user's flicker, 1.3.1): the knob and every changing picture's frame move at the engine's rate
            std::atomic<bool> turning{true};
            std::thread knob([&] {
                std::vector<int> frames(64, 0);
                for (int k = 0; turning; ++k) {
                    const double v = 0.5 + 0.45 * std::sin(k * 0.05);
                    brick_live_view(inst[5], kBgAFrames - 1, 0, v);
                    for (int d = 0; d < live::kDynLayers; ++d) frames[size_t(live::kDyn[d].param)] = (k / 3 + d) % live::kDyn[d].frames;
                    brick_live_frames(inst[5], frames.data(), int(frames.size()));
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
            });
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            screen.scannedRows = 0; screen.staleRows = 0; screen.measure = true;
            int good2 = 0;
            for (int k = 0; k < 60; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(23)); good2 += livePixels(screen) > 0.5; }
            screen.measure = false;
            turning = false;
            knob.join();
            const double turnPct = 100.0 * screen.staleRows.load() / std::max(1L, screen.scannedRows.load());
            { char sl[256]; ov.statsLine(sl, sizeof sl); printf("      turning: %s\n", sl); }
            CHECK(turnPct < (screen.commitLead > 0 ? 0.5 : 4.0) && good2 >= 54,
                  "BRICK turning: graph rows scanned out without the waveform %.2f%%, live graph in %d of 60 looks", turnPct, good2);
            brick_live_view(inst[5], kBgAFrames - 1, 0, 0.6);
        }
        const long front = frontPainted(screen);
        CHECK(front == 0, "the MPC's pictures in front of the waveform untouched (%ld pixels painted over)", front);
        if (turn == 0 || turn == 1) {
            char path[512];
            snprintf(path, sizeof path, "%s/overlay_turn%d.ppm", outDir, turn * 90);
            savePpm(path, screen.fbs[screen.shown.load()], turn, screen.pageX, screen.pageY, kPageW, kPageH);
            printf("      screenshot %s\n", path);
        }
        if (turn == 0) {
            screen.popup = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(900));
            int painted = 0;
            for (int k = 0; k < 20; ++k) {
                std::this_thread::sleep_for(std::chrono::milliseconds(9));
                painted += livePixels(screen) > 0.3;
            }
            CHECK(painted == 0, "no painting over a popup (%d of 20 samples painted)", painted);
            char path[512];
            snprintf(path, sizeof path, "%s/overlay_popup.ppm", outDir);
            savePpm(path, screen.fbs[screen.shown.load()], 0, screen.pageX, screen.pageY, kPageW, kPageH);
            screen.popup = false;
            std::this_thread::sleep_for(std::chrono::milliseconds(600));
            CHECK(livePixels(screen) > 0.5, "live graph back after the popup closed");
            // COLOR turning: the engine already at a new shade, the MPC still showing an older one (1.2.1 paused here)
            brick_live_view(inst[5], 3, 5, 0.6);
            gPageShade = 450;
            std::this_thread::sleep_for(std::chrono::milliseconds(600));
            int seen = 0;
            for (int k = 0; k < 20; ++k) {
                std::this_thread::sleep_for(std::chrono::milliseconds(9));
                seen += livePixels(screen) > 0.5;
            }
            CHECK(seen >= 12, "live graph stays while the MPC shows another COLOR than the engine (%d of 20 samples)", seen);
            gPageShade = -1;
            brick_live_view(inst[5], 7, 0, 0.6);
            // the character, the wall and the values are cut out by the frame shown, so the waveform runs up to them: with
            // a pose and some digits set, the waveform shows round them, and never over them
            std::vector<int> frames(64, 0);
            for (int k = 0; k < live::kDynLayers; ++k) frames[size_t(live::kDyn[k].param)] = live::kDyn[k].frames > 3 ? 3 : 1;
            brick_live_frames(inst[5], frames.data(), int(frames.size()));
            std::this_thread::sleep_for(std::chrono::milliseconds(700));
            const long over = dynPainted(screen, frames.data());
            CHECK(over == 0, "the shown character and value frames untouched (%ld pixels painted over)", over);
            {
                double best = 0;                                        // a single look may land just after a flip
                for (int k = 0; k < 5; ++k) { best = std::max(best, livePixels(screen)); std::this_thread::sleep_for(std::chrono::milliseconds(7)); }
                CHECK(best > 0.5, "live graph still up with the frame-by-frame cut-out");
            }
            // the MPC idle, then redrawing the BRICK knob's box into the shown buffer without a flip: painted again within ms
            screen.holdFlips = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            double before = 0, wiped = 1, after = 0;
            for (int attempt = 0; attempt < 5 && wiped >= 0.05; ++attempt) {   // the overlay may copy at that very moment
                before = boxOurs(screen);
                wipeBox(screen);
                wiped = boxOurs(screen);
                std::this_thread::sleep_for(std::chrono::milliseconds(6));
                after = boxOurs(screen);
                if (wiped >= 0.05) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            screen.holdFlips = false;
            CHECK(before > 0.2 && wiped < 0.05 && after > before * 0.8,
                  "a box redrawn without a flip is painted again within 6 ms (ours %.2f, wiped %.2f, after %.2f)", before, wiped, after);
            // the MPC repainting a stretch of the page with no watch point in it (only its own rainbow, which matches the
            // overlay's background): the lanes' centre lines show it, painted again within ms (1.3.2)
            {
                int found = -1, foundY = 0;                         // a 200 x 200 square with no watch point in it
                for (int y0 = 0; y0 + 200 <= kWaveH && found < 0; y0 += 20)
                    for (int x0 = 0; x0 + 200 <= kGraphW && found < 0; x0 += 20) {
                        bool free = true;
                        for (int k = 0; k < live::kWatch && free; ++k) {
                            const int wx = live::kWatchPts[2 * k], wy = live::kWatchPts[2 * k + 1];
                            free = !(wx >= x0 && wx < x0 + 200 && wy >= y0 && wy < y0 + 200);
                        }
                        if (free) { found = x0; foundY = y0; }
                    }
                CHECK(found >= 0, "a 200 x 200 square of the page with no watch point in it (%d,%d)", found, foundY);
                if (found >= 0) {
                    kBoxX0 = found; kBoxX1 = found + 200; kBoxY0 = foundY; kBoxY1 = foundY + 200;
                    screen.holdFlips = true;
                    std::this_thread::sleep_for(std::chrono::milliseconds(60));
                    before = 0; wiped = 1; after = 0;
                    for (int attempt = 0; attempt < 5 && wiped >= 0.05; ++attempt) {
                        before = boxOurs(screen);
                        wipeBox(screen);
                        wiped = boxOurs(screen);
                        std::this_thread::sleep_for(std::chrono::milliseconds(6));
                        after = boxOurs(screen);
                        if (wiped >= 0.05) std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    }
                    screen.holdFlips = false;
                    CHECK(before > 0.02 && wiped < 0.01 && after > before * 0.8,
                          "a stretch of waveform drawn over without a flip (x %d..%d) is painted again within 6 ms (ours %.3f, wiped %.3f, after %.3f)",
                          kBoxX0, kBoxX1, before, wiped, after);
                }
            }
        }
        screen.stop();
        feeder.reset();
        for (auto& b : inst) brick_live_destroy(b);
        Overlay::release();
    }
    printf(fails ? "\n%d FAILURE(S)\n" : "\nall overlay checks passed\n", fails);
    return fails ? 1 : 0;
}
