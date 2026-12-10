#include "wave_engine.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "wave_params.h"

namespace ctbk {

namespace {
constexpr float kLevelTime = 0.025f;     // band level smoothing (s)
constexpr float kTrebleLift = 1.68f;     // highs carry less energy: lift them so hats read blue
constexpr double kPi = 3.14159265358979323846;
}

void WaveEngine::Svf::set(float fc, double fs) {
    fc = std::min(float(fs * 0.45), std::max(10.f, fc));
    const float g = float(std::tan(kPi * fc / fs));
    a1 = 1.f / (1.f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

void WaveEngine::Analyzer::finish(LaneColumn& out) {
    // colour from the band levels averaged over the whole column: short columns see the 25 ms
    // smoothed level, long ones (big Time settings) their whole span instead of its last moment
    const float rr = std::sqrt(sLow), gg = std::sqrt(sMid), bb = std::sqrt(sHigh) * kTrebleLift;
    sLow = sMid = sHigh = 0.f;
    const float m = std::max(rr, std::max(gg, bb));
    if (m > 1e-6f) {
        const float s = 255.f / m;
        r = uint8_t(rr * s + 0.5f);
        g = uint8_t(gg * s + 0.5f);
        b = uint8_t(bb * s + 0.5f);
    }
    out.lo = lo; out.hi = hi;
    out.r = r; out.g = g; out.b = b;
    // next column starts at this column's last sample, so neighbouring columns join up
    lo = hi = last;
}

void WaveEngine::Analyzer::clear() {
    s1.ic1 = s1.ic2 = s2.ic1 = s2.ic2 = 0.f;
    eLow = eMid = eHigh = 0.f;
    sLow = sMid = sHigh = 0.f;
    lo = 1e9f; hi = -1e9f; last = 0.f;
}

bool WaveEngine::Analyzer::finite() const {
    return std::isfinite(s1.ic1 + s1.ic2 + s2.ic1 + s2.ic2 + eLow + eMid + eHigh + sLow + sMid + sHigh + last);
}

WaveEngine::WaveEngine() { setSampleRate(44100.0); reset(); }

void WaveEngine::setSampleRate(double fs) {
    fs_ = fs > 0 ? fs : 44100.0;
    eAlpha_ = float(1.0 - std::exp(-1.0 / (kLevelTime * fs_)));
    for (auto& a : an_) { a.s1.set(kLowCrossover, fs_); a.s2.set(kHighCrossover, fs_); }
    lastBeats_ = -1;
}

void WaveEngine::reset() {
    for (auto& a : an_) a.clear();
    acc_ = 0.0;
    marks_ = 0;
}

void WaveEngine::configure(int beats, const Transport& t) {
    double bpm = t.tempoValid && t.bpm > 1.0 ? t.bpm : (lastBpm_ > 0 ? lastBpm_ : kDefaultTempo);
    bpm = std::min(999.0, std::max(20.0, bpm));
    if (beats != lastBeats_ || std::fabs(bpm - lastBpm_) > 1e-4) {
        spc_ = std::max(1.0, double(beats) * 60.0 / bpm * fs_ / double(kScreenColumns));
        lastBeats_ = beats;
        lastBpm_ = bpm;
        bpm_.store(bpm, std::memory_order_relaxed);
    }
    beatStep_ = bpm / 60.0 / fs_;
    if (t.valid && t.num > 0 && t.den > 0) barLen_ = std::max(0.25, double(t.num) * 4.0 / double(t.den));
    // follow the song position while playing; otherwise keep counting at the tempo
    if (t.valid && t.playing && t.ppqValid && std::isfinite(t.ppq)) {
        const double anchor = t.barValid && std::isfinite(t.barStart) ? t.barStart : barAnchor_;
        bool jump = !wasPlaying_ || std::fabs(t.ppq - beatPos_) > 0.05;  // play pressed, or a locate
        if (anchor != barAnchor_) {
            // hosts move the bar start forward every bar: a whole number of bars is a re-base,
            // not a jump (keeps already-drawn boundaries from being drawn twice)
            const double d = anchor - barAnchor_, q = d / barLen_;
            if (!jump && std::fabs(q - std::floor(q + 0.5)) < 1e-6) { nextBeat_ -= d; nextBar_ -= std::floor(q + 0.5); }
            else jump = true;
            barAnchor_ = anchor;
        }
        beatPos_ = t.ppq;  // small differences: just follow; boundaries are still detected below
        if (jump) {  // start, locate, loop: re-sync; a boundary exactly here still gets its line
            const double rel = beatPos_ - barAnchor_;
            nextBeat_ = std::ceil(rel);
            nextBar_ = std::ceil(rel / barLen_);
        }
    }
    wasPlaying_ = t.valid && t.playing && t.ppqValid;
}

void WaveEngine::finishColumn(bool frozen) {
    const uint64_t w = written_.load(std::memory_order_relaxed);
    Column& c = ring_[w & (kRing - 1)];
    for (int k = 0; k < kNumLanes; ++k) an_[k].finish(c.lane[k]);
    c.marks = marks_;
    marks_ = 0;
    if (!frozen) written_.store(w + 1, std::memory_order_release);
}

void WaveEngine::process(const float* l, const float* r, int frames, int beats, bool frozen, const Transport& t) {
    configure(beats, t);
    if (!r) r = l;
    const float a = eAlpha_;
    for (int i = 0; i < frames; ++i) {
        const float xl = l[i], xr = r[i];
        an_[L_Left].tick(xl, a);
        an_[L_Right].tick(xr, a);
        an_[L_Mono].tick(0.5f * (xl + xr), a);
        beatPos_ += beatStep_;
        const double rel = beatPos_ - barAnchor_;
        if (rel >= nextBeat_) {
            const double b = std::floor(rel);
            marks_ |= M_Beat;
            if (b - 4.0 * std::floor(b * 0.25) == 0.0) marks_ |= M_Beat4;
            nextBeat_ = b + 1.0;
        }
        if (rel >= nextBar_ * barLen_) {
            marks_ |= M_Bar;
            nextBar_ = std::floor(rel / barLen_) + 1.0;
        }
        acc_ += 1.0;
        if (acc_ >= spc_) {
            acc_ -= spc_;
            finishColumn(frozen);
        }
    }
    // keep the filter states finite whatever arrives
    bool ok = std::isfinite(beatPos_);
    for (auto& an : an_) ok &= an.finite();
    if (!ok) {
        reset();
        if (!std::isfinite(beatPos_)) { beatPos_ = barAnchor_ = 0.0; nextBeat_ = nextBar_ = 1.0; }
    }
}

}  // namespace ctbk
