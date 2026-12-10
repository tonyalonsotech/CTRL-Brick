// Small software rasteriser for the live graph: opaque 0x00RRGGBB pixels, anti-aliased
// primitives tuned for "one value per column" curves (EQ curves, spectra).
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include "font_data.h"

namespace ctbk {

class Canvas {
public:
    Canvas() = default;
    Canvas(int w, int h) { resize(w, h); }
    void resize(int w, int h) { w_ = w; h_ = h; px_.assign(size_t(w) * h, 0); }
    int width() const { return w_; }
    int height() const { return h_; }
    uint32_t* data() { return px_.data(); }
    const uint32_t* data() const { return px_.data(); }
    uint32_t at(int x, int y) const { return px_[size_t(y) * w_ + x]; }

    void clear(uint32_t c);
    void copyFrom(const Canvas& o) { px_ = o.px_; w_ = o.w_; h_ = o.h_; }

    // alpha 0..255
    inline void blend(int x, int y, uint32_t c, int a) {
        if (unsigned(x) >= unsigned(w_) || unsigned(y) >= unsigned(h_) || a <= 0) return;
        uint32_t& d = px_[size_t(y) * w_ + x];
        if (a >= 255) { d = c; return; }
        const uint32_t rb = ((c & 0xff00ff) * a + (d & 0xff00ff) * (255 - a) + 0x800080) >> 8;
        const uint32_t g = ((c & 0x00ff00) * a + (d & 0x00ff00) * (255 - a) + 0x008000) >> 8;
        d = (rb & 0xff00ff) | (g & 0x00ff00);
    }
    void fillRect(int x, int y, int w, int h, uint32_t c, int a = 255);
    void hline(int x0, int x1, int y, uint32_t c, int a = 255);
    void vline(int x, int y0, int y1, uint32_t c, int a = 255);
    // Vertical gradient fill.
    void gradientRect(int x, int y, int w, int h, uint32_t top, uint32_t bottom);

    // Curve given as y[x] (float, pixels), for x in [0, n). Thickness in px.
    void curve(const float* y, int n, uint32_t c, float thickness, int alpha = 255, int x0 = 0);
    // Fill between curve y[x] and baseline (float y), with alpha; anti-aliased edge.
    void fillToBaseline(const float* y, int n, float base, uint32_t c, int alpha, int x0 = 0);
    // Fill from y[x] down to the bottom of the canvas with a vertical alpha fade.
    void fillUnder(const float* y, int n, uint32_t c, int alphaTop, int alphaBottom, int x0 = 0);

    void disc(float cx, float cy, float r, uint32_t c, int alpha = 255);
    void ring(float cx, float cy, float r, float width, uint32_t c, int alpha = 255);

    // Text; returns the advance width. (x, y) is the top-left of the line box.
    int text(const FontAtlas& f, int x, int y, const char* s, uint32_t c, int alpha = 255);
    static int textWidth(const FontAtlas& f, const char* s);

private:
    int w_ = 0, h_ = 0;
    std::vector<uint32_t> px_;
};

inline uint32_t mixColour(uint32_t a, uint32_t b, float t) {
    auto ch = [&](int s) {
        const float va = float((a >> s) & 0xff), vb = float((b >> s) & 0xff);
        return uint32_t(va + (vb - va) * t + 0.5f) << s;
    };
    return ch(16) | ch(8) | ch(0);
}

}  // namespace ctbk
