// CTRL Wave analysis: turns the live audio into scrolling waveform columns.
//
// Per sample (audio thread), for each of left, mono and right: split into low / mid / high with
// two 2nd-order Butterworth state-variable filters (TPT form, fixed 250 Hz and 2.5 kHz), and track
// each band's level as a smoothed RMS. Every `samplesPerColumn` samples one column is published:
// for each lane the min and max of the signal over the column (its height on screen) and a colour
// from the band balance (red = low, green = mid, blue = high; the strongest band at full
// brightness), plus beat-grid marks.
//
// The screen spans a number of beats; the column length follows the song tempo. Beats come from
// the host's song position while the transport plays, and free-run at the tempo while stopped.
//
// The audio itself passes through unchanged.
#pragma once
#include <atomic>
#include <cstdint>
#include "theme.h"

namespace ctbk {

enum Lane : int { L_Left = 0, L_Mono, L_Right, kNumLanes };

enum Mark : uint8_t { M_Beat = 1, M_Beat4 = 2, M_Bar = 4 };

struct LaneColumn {
    float lo = 0.f, hi = 0.f;     // signal range over the column (-1..1 = full scale)
    uint8_t r = 0, g = 0, b = 0;  // band-balance colour
    uint8_t pad = 0;
};

struct Column {
    LaneColumn lane[kNumLanes];
    uint8_t marks = 0;            // Mark bits: a beat / 4-beat / bar line starts in this column
};

struct Transport {
    bool valid = false, playing = false, tempoValid = false, ppqValid = false, barValid = false;
    double bpm = 120.0, ppq = 0.0, barStart = 0.0;
    int num = 4, den = 4;
};

class WaveEngine {
public:
    static constexpr int kRing = 4096;  // columns kept (power of two), more than one screen

    WaveEngine();
    void setSampleRate(double fs);
    void reset();
    // Analysis only: the audio is the caller's and is not changed. beats = the TIME setting (beats across the screen),
    // frozen = FREEZE (no new columns).
    void process(const float* l, const float* r, int frames, int beats, bool frozen, const Transport& t);

    // Reader side (render thread): columns [written - n, written) are valid for n <= kRing - 64.
    uint64_t written() const { return written_.load(std::memory_order_acquire); }
    const Column& column(uint64_t i) const { return ring_[i & (kRing - 1)]; }
    double sampleRate() const { return fs_; }
    double tempo() const { return bpm_.load(std::memory_order_relaxed); }

    // How many columns the screen holds; the Time setting is spread over this many.
    static constexpr int kScreenColumns = theme::kGraphW;

private:
    struct Svf {  // 2nd-order TPT state-variable filter (Q = 1/sqrt 2)
        float a1 = 0, a2 = 0, a3 = 0, k = 1.41421356f, ic1 = 0, ic2 = 0;
        void set(float fc, double fs);
        inline void tick(float x, float& lp, float& hp) {
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.f * v1 - ic1;
            ic2 = 2.f * v2 - ic2;
            lp = v2;
            hp = x - k * v1 - v2;
        }
    };
    struct Analyzer {
        Svf s1, s2;
        float eLow = 0, eMid = 0, eHigh = 0;
        float sLow = 0, sMid = 0, sHigh = 0;  // sums of the smoothed levels over the column
        float lo = 1e9f, hi = -1e9f, last = 0.f;
        uint8_t r = 128, g = 128, b = 128;
        inline void tick(float x, float a) {
            float low, rest, mid, high;
            s1.tick(x, low, rest);
            s2.tick(rest, mid, high);
            eLow += (low * low - eLow) * a;
            eMid += (mid * mid - eMid) * a;
            eHigh += (high * high - eHigh) * a;
            sLow += eLow; sMid += eMid; sHigh += eHigh;  // column average (long columns)
            last = x;
            lo = x < lo ? x : lo;
            hi = x > hi ? x : hi;
        }
        void finish(LaneColumn& out);
        void clear();
        bool finite() const;
    };
    void configure(int beats, const Transport& t);
    void finishColumn(bool frozen);

    double fs_ = 44100.0;
    Analyzer an_[kNumLanes];
    int lastBeats_ = -1;
    double lastBpm_ = -1.0;
    std::atomic<double> bpm_{120.0};
    double spc_ = 141.0;     // samples per column (fractional)
    double acc_ = 0.0;       // samples into the current column
    float eAlpha_ = 0.001f;
    // beat clock (quarter notes)
    double beatPos_ = 0.0, barAnchor_ = 0.0, barLen_ = 4.0, beatStep_ = 0.0;
    double nextBeat_ = 1.0, nextBar_ = 1.0;  // next boundary, relative to barAnchor_ (beats / bars)
    uint8_t marks_ = 0;
    bool wasPlaying_ = false;
    Column ring_[kRing];
    std::atomic<uint64_t> written_{0};
};

}  // namespace ctbk
