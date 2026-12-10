// CTRL Brick live-picture overlay (CTRL Wave's, from CTRL EQ's screen technique), painting through a cut-out: the MPC's
// pictures in front of the waveform stay (tools/gen_live.py).
//
// One process-wide Overlay serves every plugin instance. Two threads:
//   * output thread: watches which buffer the display shows (page flips), finds the plugin page
//     on screen by its marker strips (also giving rotation and instance number), checks the graph
//     area is not covered (probe grid), and copies the latest picture into the shown buffer right
//     after each flip;
//   * render thread: draws the picture of the instance whose page is visible, up to 30 fps.
// Neither thread ever blocks the audio thread: they only read atomics / lock-free rings.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "canvas.h"
#include "screen.h"
#include "live_geom.h"

namespace ctbk {

class OverlayClient {
public:
    virtual ~OverlayClient() = default;
    // Draw the whole live picture (theme::kGraphW x kGraphH) into c. dt = seconds since the
    // previous call. Called on the overlay's render thread, only while this instance's page shows.
    virtual void renderPicture(Canvas& c, float dt) = 0;
    // true while the picture moves on its own (redraw every frame); false = redraw on version change.
    virtual bool animating() = 0;
    // Changes whenever something affecting the picture changes (parameters).
    virtual uint32_t graphVersion() = 0;
    // Overlay -> instance: live painting on/off for this instance (called from overlay threads;
    // the instance forwards it to the host from its UI thread).
    virtual void liveChanged(bool live) = 0;
    // The MPC's own picture under the live one (kGraphW x kGraphH, valid on the render thread right after renderPicture), or
    // nullptr. With it, the copy after a flip writes only the pixels that differ from it (the MPC has just drawn the rest).
    virtual const uint32_t* stillPicture() { return nullptr; }
};

// A picture's pixels that differ from the client's still picture, in the shown buffer's order for one turn: runs of buffer-order
// (row, column) in the live area's box, each with its pixels. Built on the render thread, copied by the output thread after flips.
struct PicturePack {
    struct Run { uint16_t r, c, n; uint32_t at; };
    int turn = -1;                  // -1: none (copy the whole picture)
    std::vector<Run> runs;
    std::vector<uint32_t> px;
    std::vector<uint8_t> probeOurs; // per probe point: 1 where the pack writes it
    const uint8_t* maskPtr = nullptr;  // the cut-out the runs were worked out from
    uint32_t maskGen = 0;
    size_t painted = 0;             // pixels the runs cover
};

struct PageLocation {
    bool valid = false;
    int turn = 0;        // 0..3 quarter turns between the UI and the scan-out buffer
    int gx = 0, gy = 0;  // graph origin in UI (logical) coordinates
    int instance = -1;
};

class Overlay {
public:
    static Overlay& acquire();   // first call starts the threads
    static void release();       // last call stops them
    // Testing: replace the device factory (must be called before the first acquire()).
    static void setDeviceFactory(std::function<ScreenDevice*()> f);

    int attach(OverlayClient* c);  // returns instance number 0..63 (-1 if full)
    void detach(int id);
    void requestRedraw() { redraw_.fetch_add(1, std::memory_order_relaxed); renderCv_.notify_one(); }
    bool isLive(int id) const;
    void setFolder(const std::string& folder);
    const PageLocation& lastPage() const { return page_; }
    uint32_t lateCopies() const { return stats_.late; }
    void statsLine(char* buf, size_t n) const;

    // ---- exposed for tests
    static bool decodeTag(const FrameBuffer& fb, int turn, int tx, int ty, bool reversed, int& id);
    static bool findPage(const FrameBuffer& fb, PageLocation& out);
    static void mapToFb(const FrameBuffer& fb, int turn, int lx, int ly, int& fx, int& fy);
    static void mapFromFb(const FrameBuffer& fb, int turn, int fx, int fy, int& lx, int& ly);

private:
    Overlay();
    ~Overlay();
    void start();
    void stop();
    void outputLoop();
    void renderLoop();
    void log(const char* fmt, ...);
    void flushDiagnostics(bool force);
    void setLive(int id, bool live);

    // the waveform lanes' centre lines (drawn in every column, so never the MPC's plain rainbow): points every kLineStep px
    static constexpr int kLineStep = 20, kLineCols = (theme::kGraphW + kLineStep - 1) / kLineStep, kLinePts = 2 * kLineCols;
    static constexpr int lineY(int lane) { return lane == 0 ? (theme::kWaveH / 2) / 2 : theme::kWaveH / 2 + (theme::kWaveH - theme::kWaveH / 2) / 2; }
    struct ProbeRecord { uint32_t fbId = 0; uint32_t seq = 0; uint32_t v[320]; uint32_t w[128]; uint32_t l[kLinePts]; };
    int probe(const FrameBuffer& fb, const PageLocation& p, const Canvas& pic, ProbeRecord* rec, uint32_t* firstBad);
    void copyPicture(FrameBuffer& fb, const PageLocation& p, const Canvas& pic, ProbeRecord& rec);
    void copyPack(FrameBuffer& fb, const PageLocation& p, const Canvas& pic, const PicturePack& pk, ProbeRecord& rec);
    void buildPack(const Canvas& pic, const uint32_t* still, const uint8_t* mask, int turn, PicturePack& pk);
    bool picturePresent(const FrameBuffer& fb, const PageLocation& p, const ProbeRecord& rec);
    bool watchPresent(const FrameBuffer& fb, const PageLocation& p, const ProbeRecord& rec, int* firstX, int* firstY);
    void recordWatch(const Canvas& pic, const uint8_t* mask, ProbeRecord& rec);
    bool linesPresent(const FrameBuffer& fb, const PageLocation& p, const ProbeRecord& rec, int* x0, int* x1, int* lanes);
    ProbeRecord& recordFor(uint32_t fbId);

    static std::mutex globalMu_;
    static Overlay* instance_;
    static int refs_;
    static std::function<ScreenDevice*()> factory_;

    std::unique_ptr<ScreenDevice> dev_;
    std::thread outThread_, renderThread_;
    std::atomic<bool> quit_{false};

    mutable std::mutex regMu_;
    OverlayClient* clients_[64] = {};
    bool live_[64] = {};

    // pictures: render thread fills back_, swaps into ready_; output thread takes ready_ -> front_
    std::mutex picMu_;
    std::unique_ptr<Canvas> back_, ready_, front_;
    std::unique_ptr<PicturePack> packBack_, packReady_, packFront_;   // travel with back_, ready_, front_
    std::atomic<int> pageTurn_{-1};
    int pageInstanceForPack_ = -1;                                     // render thread
    std::vector<uint8_t> maskBuf_;                                     // render thread: the cut-out in buffer order
    std::vector<PicturePack::Run> runsCache_;                          // its runs, for runsTurn_ / runsMask_ / runsGen_
    int runsTurn_ = -1;
    const uint8_t* runsMask_ = nullptr;
    uint32_t runsGen_ = 0;                                    // the page's turn, for the render thread's packs
    uint32_t readySeq_ = 0, frontSeq_ = 0;
    std::atomic<int> visibleInstance_{-1};
    std::atomic<bool> paintEnabled_{true};
    std::atomic<uint32_t> redraw_{0};
    std::mutex renderMu_;
    std::condition_variable renderCv_;

    PageLocation page_;
    std::vector<uint8_t> mask_;
    double lastShade_ = -1.0;          // the rainbow's shade the last probe read off the screen (diagnostics)
    uint32_t lastWant_ = 0;
    int lastBadX_ = 0, lastBadY_ = 0;   // kGraphW x kGraphH: 1 = painted by the overlay (tools/gen_live.py)
    ProbeRecord records_[6];
    int nextRecord_ = 0;


    // diagnostics
    std::mutex logMu_;
    std::string folder_;
    std::vector<std::string> logLines_;
    bool logDirty_ = false;
    double lastFlush_ = 0;
    struct Stats {
        uint32_t flips = 0, frames = 0, copies = 0, notFree = 0, pageLost = 0, renders = 0, late = 0, early = 0;
        double copyMs = 0, renderMs = 0, renderCpuMs = 0, answerMs = 0, answerMax = -1e9, longestGap = 0;
        // per flip: detection gap (time since the previous look), probe, copy, copy CPU share
        double flipGapMs = 0, flipGapMax = 0, probeMs = 0, probeMax = 0, flipCopyMs = 0, flipCopyMax = 0, cpuShare = 1;
        uint32_t slow4 = 0, slow8 = 0, packCopies = 0;
        double packShare = 0, packMs = 0, maskMs = 0;
        uint32_t maskRebuilds = 0, wiped = 0, partial = 0, boxRedraws = 0, lineWipes = 0;           // share of the area a pack writes (moving average)  // flips answered more than 4 / 8 ms after they were seen (the waveform missing for a frame)
        uint32_t phaseHist[18] = {};  // flips by ms after the display's vblank (device clock)
        bool vblankDevice = false;
    } stats_;
};

}  // namespace ctbk
