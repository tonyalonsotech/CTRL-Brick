#include "canvas.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ctbk {

void Canvas::clear(uint32_t c) { std::fill(px_.begin(), px_.end(), c); }

void Canvas::fillRect(int x, int y, int w, int h, uint32_t c, int a) {
    const int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(w_, x + w), y1 = std::min(h_, y + h);
    if (x0 >= x1 || y0 >= y1) return;
    if (a >= 255) {
        for (int yy = y0; yy < y1; ++yy) std::fill(px_.begin() + size_t(yy) * w_ + x0, px_.begin() + size_t(yy) * w_ + x1, c);
        return;
    }
    for (int yy = y0; yy < y1; ++yy)
        for (int xx = x0; xx < x1; ++xx) blend(xx, yy, c, a);
}

void Canvas::hline(int x0, int x1, int y, uint32_t c, int a) { fillRect(x0, y, x1 - x0, 1, c, a); }
void Canvas::vline(int x, int y0, int y1, uint32_t c, int a) { fillRect(x, y0, 1, y1 - y0, c, a); }

void Canvas::gradientRect(int x, int y, int w, int h, uint32_t top, uint32_t bottom) {
    for (int i = 0; i < h; ++i) fillRect(x, y + i, w, 1, mixColour(top, bottom, h > 1 ? float(i) / float(h - 1) : 0.f));
}

// Column-span rasterisation: for each column the curve covers the vertical range between the
// half-way points to its neighbours, widened by the thickness corrected for the local slope.
void Canvas::curve(const float* y, int n, uint32_t c, float thickness, int alpha, int x0) {
    if (n < 2) return;
    const float half = 0.5f * thickness;
    for (int i = 0; i < n; ++i) {
        const int x = x0 + i;
        if (unsigned(x) >= unsigned(w_)) continue;
        const float yc = y[i];
        const float yl = i > 0 ? 0.5f * (y[i - 1] + yc) : yc;
        const float yr = i < n - 1 ? 0.5f * (y[i + 1] + yc) : yc;
        const float slope = (i > 0 && i < n - 1) ? 0.5f * (y[i + 1] - y[i - 1]) : 0.f;
        const float hw = half * std::sqrt(1.f + slope * slope) * 0.5f + half * 0.5f;
        float top = std::min(std::min(yl, yr), yc) - hw;
        float bot = std::max(std::max(yl, yr), yc) + hw;
        if (bot < 0 || top > h_) continue;
        top = std::max(top, -1.f);
        bot = std::min(bot, float(h_));
        const int it = int(std::floor(top)), ib = int(std::floor(bot));
        for (int yy = it; yy <= ib; ++yy) {
            if (unsigned(yy) >= unsigned(h_)) continue;
            float cov = 1.f;
            if (yy == it) cov = 1.f - (top - float(it));
            if (yy == ib) cov = std::min(cov, bot - float(ib));
            if (it == ib) cov = bot - top;
            if (cov <= 0.f) continue;
            blend(x, yy, c, int(cov * alpha + 0.5f));
        }
    }
}

void Canvas::fillToBaseline(const float* y, int n, float base, uint32_t c, int alpha, int x0) {
    for (int i = 0; i < n; ++i) {
        const int x = x0 + i;
        if (unsigned(x) >= unsigned(w_)) continue;
        float a = y[i], b = base;
        if (a > b) std::swap(a, b);
        a = std::max(a, 0.f);
        b = std::min(b, float(h_));
        if (b <= a) continue;
        const int ia = int(std::floor(a)), ib = int(std::floor(b));
        for (int yy = ia; yy <= ib && yy < h_; ++yy) {
            float cov = 1.f;
            if (yy == ia) cov = 1.f - (a - float(ia));
            if (yy == ib) cov = std::min(cov, b - float(ib));
            if (cov > 0.f) blend(x, yy, c, int(cov * alpha + 0.5f));
        }
    }
}

void Canvas::fillUnder(const float* y, int n, uint32_t c, int alphaTop, int alphaBottom, int x0) {
    const float hh = float(h_);
    for (int i = 0; i < n; ++i) {
        const int x = x0 + i;
        if (unsigned(x) >= unsigned(w_)) continue;
        const float top = std::max(0.f, y[i]);
        if (top >= hh) continue;
        const int it = int(std::floor(top));
        for (int yy = it; yy < h_; ++yy) {
            const float t = float(yy) / hh;
            int a = int(alphaTop + (alphaBottom - alphaTop) * t);
            if (yy == it) a = int(a * (1.f - (top - float(it))));
            blend(x, yy, c, a);
        }
    }
}

void Canvas::disc(float cx, float cy, float r, uint32_t c, int alpha) {
    const int x0 = int(std::floor(cx - r - 1)), x1 = int(std::ceil(cx + r + 1));
    const int y0 = int(std::floor(cy - r - 1)), y1 = int(std::ceil(cy + r + 1));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float cov = std::min(1.f, std::max(0.f, r - d + 0.5f));
            if (cov > 0.f) blend(x, y, c, int(cov * alpha + 0.5f));
        }
}

void Canvas::ring(float cx, float cy, float r, float width, uint32_t c, int alpha) {
    const float ro = r + 0.5f * width, ri = r - 0.5f * width;
    const int x0 = int(std::floor(cx - ro - 1)), x1 = int(std::ceil(cx + ro + 1));
    const int y0 = int(std::floor(cy - ro - 1)), y1 = int(std::ceil(cy + ro + 1));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float cov = std::min(1.f, std::max(0.f, ro - d + 0.5f)) * std::min(1.f, std::max(0.f, d - ri + 0.5f));
            if (cov > 0.f) blend(x, y, c, int(cov * alpha + 0.5f));
        }
}

int Canvas::textWidth(const FontAtlas& f, const char* s) {
    int w = 0;
    for (; *s; ++s) {
        int ch = uint8_t(*s);
        if (ch < kFontFirst || ch > kFontLast) ch = '?';
        w += f.glyphs[ch - kFontFirst].advance;
    }
    return w;
}

int Canvas::text(const FontAtlas& f, int x, int y, const char* s, uint32_t c, int alpha) {
    const int start = x;
    for (; *s; ++s) {
        int ch = uint8_t(*s);
        if (ch < kFontFirst || ch > kFontLast) ch = '?';
        const GlyphInfo& g = f.glyphs[ch - kFontFirst];
        const uint8_t* p = f.px + g.offset;
        for (int yy = 0; yy < f.height; ++yy)
            for (int xx = 0; xx < g.width; ++xx) {
                const int a = p[yy * g.width + xx];
                if (a) blend(x + xx - 1, y + yy, c, (a * alpha + 127) / 255);
            }
        x += g.advance;
    }
    return x - start;
}

}  // namespace ctbk
