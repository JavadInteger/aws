#include "formats/image_effects.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
namespace ws::imgfx {
namespace {
inline uint8_t clamp8(float v) {
    if (v < 0.0f) return 0;
    if (v > 255.0f) return 255;
    return static_cast<uint8_t>(v);
}
void applyPerPixel(std::vector<uint8_t>& rgba, const Params& p)
{
    if (p.brightness == 0.0f && p.contrast == 1.0f && p.gamma == 1.0f &&
        p.saturation == 1.0f && p.alphaScale == 1.0f &&
        p.tintR == 1.0f && p.tintG == 1.0f && p.tintB == 1.0f &&
        !p.invertColors && p.hue == 0.0f)
        return;
    const float bright = p.brightness * 255.0f;
    const float invGamma = 1.0f / std::max(0.01f, p.gamma);
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        float r = rgba[i + 0];
        float g = rgba[i + 1];
        float b = rgba[i + 2];
        float a = rgba[i + 3];
        r += bright;
        g += bright;
        b += bright;
        r = (r - 128.0f) * p.contrast + 128.0f;
        g = (g - 128.0f) * p.contrast + 128.0f;
        b = (b - 128.0f) * p.contrast + 128.0f;
        if (p.saturation != 1.0f) {
            const float luma = 0.299f * r + 0.587f * g + 0.114f * b;
            r = luma + (r - luma) * p.saturation;
            g = luma + (g - luma) * p.saturation;
            b = luma + (b - luma) * p.saturation;
        }
        r *= p.tintR;
        g *= p.tintG;
        b *= p.tintB;
        if (p.gamma != 1.0f) {
            r = 255.0f * std::pow(std::max(0.0f, r) / 255.0f, invGamma);
            g = 255.0f * std::pow(std::max(0.0f, g) / 255.0f, invGamma);
            b = 255.0f * std::pow(std::max(0.0f, b) / 255.0f, invGamma);
        }
        if (p.invertColors) {
            r = 255.0f - r;
            g = 255.0f - g;
            b = 255.0f - b;
        }
        if (p.hue != 0.0f) {
            const float rf = r / 255.0f;
            const float gf = g / 255.0f;
            const float bf = b / 255.0f;
            const float mx = std::max(rf, std::max(gf, bf));
            const float mn = std::min(rf, std::min(gf, bf));
            const float delta = mx - mn;
            float hh = 0.0f;
            float ss = (mx <= 0.0f) ? 0.0f : delta / mx;
            const float vv = mx;
            if (delta > 0.00001f) {
                if (mx == rf)
                    hh = 60.0f * std::fmod((gf - bf) / delta, 6.0f);
                else if (mx == gf)
                    hh = 60.0f * (((bf - rf) / delta) + 2.0f);
                else
                    hh = 60.0f * (((rf - gf) / delta) + 4.0f);
            }
            hh = std::fmod(hh + p.hue + 360.0f, 360.0f);
            const float chroma = vv * ss;
            const float x = chroma * (1.0f - std::fabs(
                std::fmod(hh / 60.0f, 2.0f) - 1.0f));
            const float m = vv - chroma;
            float nr = 0.0f, ng = 0.0f, nb = 0.0f;
            if (hh < 60.0f)       { nr = chroma; ng = x; }
            else if (hh < 120.0f) { nr = x; ng = chroma; }
            else if (hh < 180.0f) { ng = chroma; nb = x; }
            else if (hh < 240.0f) { ng = x; nb = chroma; }
            else if (hh < 300.0f) { nr = x; nb = chroma; }
            else                 { nr = chroma; nb = x; }
            r = (nr + m) * 255.0f;
            g = (ng + m) * 255.0f;
            b = (nb + m) * 255.0f;
        }
        a *= p.alphaScale;
        rgba[i + 0] = clamp8(r);
        rgba[i + 1] = clamp8(g);
        rgba[i + 2] = clamp8(b);
        rgba[i + 3] = clamp8(a);
    }
}
void applySharpen(std::vector<uint8_t>& rgba, int w, int h, float amount)
{
    if (amount <= 0.0f || w < 3 || h < 3)
        return;
    const size_t expected =
        static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
    if (rgba.size() != expected)
        return;
    const std::vector<uint8_t> source = rgba;
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            const size_t i =
                (static_cast<size_t>(y) * w + x) * 4u;
            for (int channel = 0; channel < 3; ++channel) {
                const int center = source[i + channel];
                const int left =
                    source[i - 4 + channel];
                const int right =
                    source[i + 4 + channel];
                const int up =
                    source[i - static_cast<size_t>(w) * 4u + channel];
                const int down =
                    source[i + static_cast<size_t>(w) * 4u + channel];
                const float blur =
                    (static_cast<float>(left) +
                     static_cast<float>(right) +
                     static_cast<float>(up) +
                     static_cast<float>(down)) * 0.25f;
                const float result =
                    static_cast<float>(center) +
                    (static_cast<float>(center) - blur) * amount;
                rgba[i + channel] = clamp8(result);
            }
        }
    }
}
void flipH(std::vector<uint8_t>& rgba, int w, int h)
{
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w / 2; ++x) {
            const int x2 = w - 1 - x;
            uint8_t* a = rgba.data() + (static_cast<size_t>(y) * w + x) * 4;
            uint8_t* b = rgba.data() + (static_cast<size_t>(y) * w + x2) * 4;
            for (int c = 0; c < 4; ++c) std::swap(a[c], b[c]);
        }
    }
}
void flipV(std::vector<uint8_t>& rgba, int w, int h)
{
    for (int y = 0; y < h / 2; ++y) {
        const int y2 = h - 1 - y;
        uint8_t* a = rgba.data() + static_cast<size_t>(y) * w * 4;
        uint8_t* b = rgba.data() + static_cast<size_t>(y2) * w * 4;
        for (int i = 0; i < w * 4; ++i) std::swap(a[i], b[i]);
    }
}
void rotateCW(std::vector<uint8_t>& rgba, int& w, int& h, int quarterTurns)
{
    quarterTurns = ((quarterTurns % 4) + 4) % 4;
    if (quarterTurns == 0) return;
    for (int t = 0; t < quarterTurns; ++t) {
        std::vector<uint8_t> out(static_cast<size_t>(h) * w * 4);
        const int newW = h;
        const int newH = w;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const int nx = newW - 1 - y;
                const int ny = x;
                const uint8_t* src = rgba.data() + (static_cast<size_t>(y) * w + x) * 4;
                uint8_t* dst = out.data() + (static_cast<size_t>(ny) * newW + nx) * 4;
                for (int c = 0; c < 4; ++c) dst[c] = src[c];
            }
        }
        rgba = std::move(out);
        std::swap(w, h);
    }
}
}
void apply(std::vector<uint8_t>& rgba, int& w, int& h, const Params& p)
{
    if (rgba.empty() || w <= 0 || h <= 0) return;
    const uint64_t pixels =
        static_cast<uint64_t>(w) * static_cast<uint64_t>(h);
    if (pixels > std::numeric_limits<size_t>::max() / 4u)
        return;
    const size_t expectedBytes = static_cast<size_t>(pixels * 4u);
    if (rgba.size() != expectedBytes)
        return;
    applyPerPixel(rgba, p);
    applySharpen(rgba, w, h, std::max(0.0f, std::min(2.0f, p.sharpen)));
    if (p.rotate90 != 0) rotateCW(rgba, w, h, p.rotate90);
    if (p.flipH) flipH(rgba, w, h);
    if (p.flipV) flipV(rgba, w, h);
}
} 
