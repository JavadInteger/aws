#include "formats/image_resampler.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <vector>
namespace ws::resample {
namespace {
constexpr size_t kMaxPixels = 64u * 1024u * 1024u;
constexpr double kPi = 3.14159265358979323846;
bool validDimensions(int w, int h)
{
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192)
        return false;
    const size_t pixels = static_cast<size_t>(w) *
                          static_cast<size_t>(h);
    return pixels <= kMaxPixels &&
           pixels <= std::numeric_limits<size_t>::max() / 4;
}
double clamp01(double v)
{
    return std::max(0.0, std::min(1.0, v));
}
double sinc(double x)
{
    if (std::abs(x) < 1e-12)
        return 1.0;
    const double px = kPi * x;
    return std::sin(px) / px;
}
double cubicKeys(double x, double a)
{
    x = std::abs(x);
    if (x < 1.0)
        return (a + 2.0) * x * x * x -
               (a + 3.0) * x * x + 1.0;
    if (x < 2.0)
        return a * x * x * x -
               5.0 * a * x * x +
               8.0 * a * x - 4.0 * a;
    return 0.0;
}
double mitchell(double x)
{
    constexpr double B = 1.0 / 3.0;
    constexpr double C = 1.0 / 3.0;
    x = std::abs(x);
    if (x < 1.0) {
        return ((12.0 - 9.0 * B - 6.0 * C) * x * x * x +
                (-18.0 + 12.0 * B + 6.0 * C) * x * x +
                (6.0 - 2.0 * B)) / 6.0;
    }
    if (x < 2.0) {
        return ((-B - 6.0 * C) * x * x * x +
                (6.0 * B + 30.0 * C) * x * x +
                (-12.0 * B - 48.0 * C) * x +
                (8.0 * B + 24.0 * C)) / 6.0;
    }
    return 0.0;
}
double kernel(double x, Algorithm algorithm)
{
    switch (algorithm) {
    case Algorithm::Nearest:
        return std::abs(x) < 0.5 ? 1.0 : 0.0;
    case Algorithm::Bilinear:
        return std::max(0.0, 1.0 - std::abs(x));
    case Algorithm::Bicubic:
        return cubicKeys(x, -0.75);
    case Algorithm::CatmullRom:
        return cubicKeys(x, -0.5);
    case Algorithm::MitchellNetravali:
        return mitchell(x);
    case Algorithm::Lanczos2:
        return std::abs(x) < 2.0
            ? sinc(x) * sinc(x / 2.0) : 0.0;
    case Algorithm::Lanczos3:
        return std::abs(x) < 3.0
            ? sinc(x) * sinc(x / 3.0) : 0.0;
    case Algorithm::Lanczos4:
        return std::abs(x) < 4.0
            ? sinc(x) * sinc(x / 4.0) : 0.0;
    case Algorithm::Gaussian:
        return std::abs(x) <= 2.5
            ? std::exp(-2.0 * x * x) : 0.0;
    default:
        return 0.0;
    }
}
double support(Algorithm algorithm)
{
    switch (algorithm) {
    case Algorithm::Nearest: return 0.5;
    case Algorithm::Bilinear: return 1.0;
    case Algorithm::Bicubic:
    case Algorithm::CatmullRom:
    case Algorithm::MitchellNetravali: return 2.0;
    case Algorithm::Lanczos2: return 2.0;
    case Algorithm::Lanczos3: return 3.0;
    case Algorithm::Lanczos4: return 4.0;
    case Algorithm::Gaussian: return 2.5;
    default: return 0.0;
    }
}
void writePixel(
    std::vector<uint8_t>& out,
    int width,
    int x,
    int y,
    const uint8_t* p)
{
    const size_t offset =
        (static_cast<size_t>(y) * width + x) * 4;
    std::copy(p, p + 4, out.data() + offset);
}
bool equalPixel(const uint8_t* a, const uint8_t* b)
{
    return a[0] == b[0] &&
           a[1] == b[1] &&
           a[2] == b[2] &&
           a[3] == b[3];
}
double colorDistance(const uint8_t* a, const uint8_t* b)
{
    const double dr = static_cast<double>(a[0]) - b[0];
    const double dg = static_cast<double>(a[1]) - b[1];
    const double db = static_cast<double>(a[2]) - b[2];
    const double da = static_cast<double>(a[3]) - b[3];
    return dr * dr + dg * dg + db * db + da * da;
}
bool scale2x(
    const std::vector<uint8_t>& in,
    int w,
    int h,
    std::vector<uint8_t>& out)
{
    const int ow = w * 2;
    const int oh = h * 2;
    out.resize(static_cast<size_t>(ow) * oh * 4);
    auto pixel = [&](int x, int y) -> const uint8_t* {
        x = std::max(0, std::min(w - 1, x));
        y = std::max(0, std::min(h - 1, y));
        return in.data() +
            (static_cast<size_t>(y) * w + x) * 4;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* B = pixel(x, y - 1);
            const uint8_t* D = pixel(x - 1, y);
            const uint8_t* E = pixel(x, y);
            const uint8_t* F = pixel(x + 1, y);
            const uint8_t* H = pixel(x, y + 1);
            const uint8_t* p1 = E;
            const uint8_t* p2 = E;
            const uint8_t* p3 = E;
            const uint8_t* p4 = E;
            if (!equalPixel(B, H) && !equalPixel(D, F)) {
                if (equalPixel(D, B)) p1 = D;
                if (equalPixel(B, F)) p2 = F;
                if (equalPixel(D, H)) p3 = D;
                if (equalPixel(H, F)) p4 = F;
            }
            writePixel(out, ow, x * 2,     y * 2,     p1);
            writePixel(out, ow, x * 2 + 1, y * 2,     p2);
            writePixel(out, ow, x * 2,     y * 2 + 1, p3);
            writePixel(out, ow, x * 2 + 1, y * 2 + 1, p4);
        }
    }
    return true;
}
bool scale3x(
    const std::vector<uint8_t>& in,
    int w,
    int h,
    std::vector<uint8_t>& out)
{
    const int ow = w * 3;
    const int oh = h * 3;
    out.resize(static_cast<size_t>(ow) * oh * 4);
    auto pixel = [&](int x, int y) -> const uint8_t* {
        x = std::max(0, std::min(w - 1, x));
        y = std::max(0, std::min(h - 1, y));
        return in.data() +
            (static_cast<size_t>(y) * w + x) * 4;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* A = pixel(x - 1, y - 1);
            const uint8_t* B = pixel(x,     y - 1);
            const uint8_t* C = pixel(x + 1, y - 1);
            const uint8_t* D = pixel(x - 1, y);
            const uint8_t* E = pixel(x,     y);
            const uint8_t* F = pixel(x + 1, y);
            const uint8_t* G = pixel(x - 1, y + 1);
            const uint8_t* H = pixel(x,     y + 1);
            const uint8_t* I = pixel(x + 1, y + 1);
            const uint8_t* p[9] = {
                E, E, E,
                E, E, E,
                E, E, E
            };
            if (!equalPixel(B, H) && !equalPixel(D, F)) {
                p[0] = equalPixel(D, B) ? D : E;
                p[1] = ((equalPixel(D, B) && !equalPixel(E, C)) ||
                        (equalPixel(B, F) && !equalPixel(E, A)))
                    ? B : E;
                p[2] = equalPixel(B, F) ? F : E;
                p[3] = ((equalPixel(D, B) && !equalPixel(E, G)) ||
                        (equalPixel(D, H) && !equalPixel(E, A)))
                    ? D : E;
                p[5] = ((equalPixel(B, F) && !equalPixel(E, I)) ||
                        (equalPixel(H, F) && !equalPixel(E, C)))
                    ? F : E;
                p[6] = equalPixel(D, H) ? D : E;
                p[7] = ((equalPixel(D, H) && !equalPixel(E, I)) ||
                        (equalPixel(H, F) && !equalPixel(E, G)))
                    ? H : E;
                p[8] = equalPixel(H, F) ? F : E;
            }
            for (int oy = 0; oy < 3; ++oy)
                for (int ox = 0; ox < 3; ++ox)
                    writePixel(
                        out, ow,
                        x * 3 + ox,
                        y * 3 + oy,
                        p[oy * 3 + ox]);
        }
    }
    return true;
}
bool edi2x(
    const std::vector<uint8_t>& in,
    int w,
    int h,
    std::vector<uint8_t>& out)
{
    const int ow = w * 2;
    const int oh = h * 2;
    out.resize(static_cast<size_t>(ow) * oh * 4);
    auto pixel = [&](int x, int y) -> const uint8_t* {
        x = std::max(0, std::min(w - 1, x));
        y = std::max(0, std::min(h - 1, y));
        return in.data() +
            (static_cast<size_t>(y) * w + x) * 4;
    };
    auto blend = [](const uint8_t* a, const uint8_t* b,
                    uint8_t* dst) {
        for (int c = 0; c < 4; ++c)
            dst[c] = static_cast<uint8_t>(
                (static_cast<unsigned int>(a[c]) + b[c] + 1u) / 2u);
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* E = pixel(x, y);
            const uint8_t* N = pixel(x, y - 1);
            const uint8_t* S = pixel(x, y + 1);
            const uint8_t* W = pixel(x - 1, y);
            const uint8_t* R = pixel(x + 1, y);
            const uint8_t* NW = pixel(x - 1, y - 1);
            const uint8_t* NE = pixel(x + 1, y - 1);
            const uint8_t* SW = pixel(x - 1, y + 1);
            const uint8_t* SE = pixel(x + 1, y + 1);
            uint8_t tr[4], bl[4], br[4];
            const double horizontal = colorDistance(W, R);
            const double vertical = colorDistance(N, S);
            if (horizontal < vertical)
                blend(E, R, tr);
            else
                blend(E, N, tr);
            if (vertical < horizontal)
                blend(E, S, bl);
            else
                blend(E, W, bl);
            const double diagA = colorDistance(NW, SE);
            const double diagB = colorDistance(NE, SW);
            if (diagA <= diagB)
                blend(E, SE, br);
            else
                blend(E, SW, br);
            writePixel(out, ow, x * 2,     y * 2,     E);
            writePixel(out, ow, x * 2 + 1, y * 2,     tr);
            writePixel(out, ow, x * 2,     y * 2 + 1, bl);
            writePixel(out, ow, x * 2 + 1, y * 2 + 1, br);
        }
    }
    return true;
}
bool areaResize(
    const std::vector<uint8_t>& in,
    int iw,
    int ih,
    int ow,
    int oh,
    bool alphaAware,
    std::vector<uint8_t>& out)
{
    out.resize(static_cast<size_t>(ow) * oh * 4);
    for (int y = 0; y < oh; ++y) {
        const double y0 = static_cast<double>(y) * ih / oh;
        const double y1 = static_cast<double>(y + 1) * ih / oh;
        const int sy0 = static_cast<int>(std::floor(y0));
        const int sy1 = static_cast<int>(std::ceil(y1));
        for (int x = 0; x < ow; ++x) {
            const double x0 = static_cast<double>(x) * iw / ow;
            const double x1 = static_cast<double>(x + 1) * iw / ow;
            const int sx0 = static_cast<int>(std::floor(x0));
            const int sx1 = static_cast<int>(std::ceil(x1));
            double sum[4] = {0, 0, 0, 0};
            double total = 0;
            for (int sy = sy0; sy < sy1; ++sy) {
                if (sy < 0 || sy >= ih) continue;
                const double wy = std::max(
                    0.0,
                    std::min(y1, static_cast<double>(sy + 1)) -
                    std::max(y0, static_cast<double>(sy)));
                for (int sx = sx0; sx < sx1; ++sx) {
                    if (sx < 0 || sx >= iw) continue;
                    const double wx = std::max(
                        0.0,
                        std::min(x1, static_cast<double>(sx + 1)) -
                        std::max(x0, static_cast<double>(sx)));
                    const double weight = wx * wy;
                    if (weight <= 0.0) continue;
                    const uint8_t* p = in.data() +
                        (static_cast<size_t>(sy) * iw + sx) * 4;
                    const double a = p[3] / 255.0;
                    if (alphaAware) {
                        sum[0] += p[0] * a * weight;
                        sum[1] += p[1] * a * weight;
                        sum[2] += p[2] * a * weight;
                        sum[3] += p[3] * weight;
                    } else {
                        for (int c = 0; c < 4; ++c)
                            sum[c] += p[c] * weight;
                    }
                    total += weight;
                }
            }
            uint8_t* d = out.data() +
                (static_cast<size_t>(y) * ow + x) * 4;
            if (total <= 0.0) {
                d[0] = d[1] = d[2] = 0;
                d[3] = 0;
                continue;
            }
            for (int c = 0; c < 4; ++c)
                sum[c] /= total;
            if (alphaAware) {
                const double alpha = clamp01(sum[3] / 255.0);
                d[3] = static_cast<uint8_t>(
                    std::lround(alpha * 255.0));
                if (alpha > 1e-8) {
                    for (int c = 0; c < 3; ++c)
                        d[c] = static_cast<uint8_t>(
                            std::clamp(
                                std::lround(sum[c] / alpha),
                                0l, 255l));
                } else {
                    d[0] = d[1] = d[2] = 0;
                }
            } else {
                for (int c = 0; c < 4; ++c)
                    d[c] = static_cast<uint8_t>(
                        std::clamp(std::lround(sum[c]), 0l, 255l));
            }
        }
    }
    return true;
}
bool kernelResize(
    const std::vector<uint8_t>& in,
    int iw,
    int ih,
    int ow,
    int oh,
    Algorithm algorithm,
    bool alphaAware,
    std::vector<uint8_t>& out)
{
    const double scaleX = static_cast<double>(iw) / ow;
    const double scaleY = static_cast<double>(ih) / oh;
    const double filterScaleX = std::max(1.0, scaleX);
    const double filterScaleY = std::max(1.0, scaleY);
    const double radius = support(algorithm);
    out.resize(static_cast<size_t>(ow) * oh * 4);
    for (int y = 0; y < oh; ++y) {
        const double centerY =
            (static_cast<double>(y) + 0.5) * scaleY - 0.5;
        const int firstY = static_cast<int>(
            std::floor(centerY - radius * filterScaleY));
        const int lastY = static_cast<int>(
            std::ceil(centerY + radius * filterScaleY));
        for (int x = 0; x < ow; ++x) {
            const double centerX =
                (static_cast<double>(x) + 0.5) * scaleX - 0.5;
            const int firstX = static_cast<int>(
                std::floor(centerX - radius * filterScaleX));
            const int lastX = static_cast<int>(
                std::ceil(centerX + radius * filterScaleX));
            double sum[4] = {0, 0, 0, 0};
            double total = 0.0;
            for (int sy = firstY; sy <= lastY; ++sy) {
                const int cy = std::max(0, std::min(ih - 1, sy));
                const double wy = kernel(
                    (centerY - sy) / filterScaleY,
                    algorithm) / filterScaleY;
                if (wy == 0.0) continue;
                for (int sx = firstX; sx <= lastX; ++sx) {
                    const int cx = std::max(0, std::min(iw - 1, sx));
                    const double wx = kernel(
                        (centerX - sx) / filterScaleX,
                        algorithm) / filterScaleX;
                    const double weight = wx * wy;
                    if (weight == 0.0) continue;
                    const uint8_t* p = in.data() +
                        (static_cast<size_t>(cy) * iw + cx) * 4;
                    if (alphaAware) {
                        const double a = p[3] / 255.0;
                        sum[0] += p[0] * a * weight;
                        sum[1] += p[1] * a * weight;
                        sum[2] += p[2] * a * weight;
                        sum[3] += p[3] * weight;
                    } else {
                        for (int c = 0; c < 4; ++c)
                            sum[c] += p[c] * weight;
                    }
                    total += weight;
                }
            }
            uint8_t* d = out.data() +
                (static_cast<size_t>(y) * ow + x) * 4;
            if (std::abs(total) < 1e-12) {
                const int sx = std::max(
                    0, std::min(iw - 1, static_cast<int>(centerX)));
                const int sy = std::max(
                    0, std::min(ih - 1, static_cast<int>(centerY)));
                const uint8_t* p = in.data() +
                    (static_cast<size_t>(sy) * iw + sx) * 4;
                std::copy(p, p + 4, d);
                continue;
            }
            for (double& value : sum)
                value /= total;
            if (alphaAware) {
                const double alpha = clamp01(sum[3] / 255.0);
                d[3] = static_cast<uint8_t>(
                    std::lround(alpha * 255.0));
                if (alpha > 1e-8) {
                    for (int c = 0; c < 3; ++c)
                        d[c] = static_cast<uint8_t>(
                            std::clamp(
                                std::lround(sum[c] / alpha),
                                0l, 255l));
                } else {
                    d[0] = d[1] = d[2] = 0;
                }
            } else {
                for (int c = 0; c < 4; ++c)
                    d[c] = static_cast<uint8_t>(
                        std::clamp(std::lround(sum[c]), 0l, 255l));
            }
        }
    }
    return true;
}
} 
const char* name(Algorithm algorithm)
{
    switch (algorithm) {
    case Algorithm::Nearest: return "Nearest Neighbor";
    case Algorithm::Bilinear: return "Bilinear";
    case Algorithm::Bicubic: return "Bicubic (Keys)";
    case Algorithm::CatmullRom: return "Catmull-Rom";
    case Algorithm::MitchellNetravali: return "Mitchell-Netravali";
    case Algorithm::Lanczos2: return "Lanczos 2";
    case Algorithm::Lanczos3: return "Lanczos 3";
    case Algorithm::Lanczos4: return "Lanczos 4";
    case Algorithm::Area: return "Area / Box";
    case Algorithm::Gaussian: return "Gaussian";
    case Algorithm::Scale2x: return "Scale2x";
    case Algorithm::Scale3x: return "Scale3x";
    case Algorithm::EDI2x: return "EDI-2x (local diagonal gradient)";
    default: return "Unknown";
    }
}
bool resize(
    const std::vector<uint8_t>& input,
    int inputW,
    int inputH,
    int outputW,
    int outputH,
    Algorithm algorithm,
    bool alphaAware,
    std::vector<uint8_t>& output,
    std::string* error)
{
    auto fail = [&](const char* message) {
        output.clear();
        if (error) *error = message;
        return false;
    };
    if (!validDimensions(inputW, inputH) ||
        !validDimensions(outputW, outputH))
        return fail("image dimensions exceed the supported range");
    const size_t inputPixels =
        static_cast<size_t>(inputW) * inputH;
    const size_t outputPixels =
        static_cast<size_t>(outputW) * outputH;
    if (input.size() != inputPixels * 4)
        return fail("input RGBA buffer size mismatch");
    if (outputPixels > kMaxPixels)
        return fail("output image is too large");
    try {
        if (algorithm == Algorithm::Scale2x ||
            algorithm == Algorithm::Scale3x ||
            algorithm == Algorithm::EDI2x) {
            const int factor =
                algorithm == Algorithm::Scale3x ? 3 : 2;
            if (outputW != inputW * factor ||
                outputH != inputH * factor)
                return fail("pixel-art algorithm requires its fixed scale factor");
            if (algorithm == Algorithm::Scale2x)
                return scale2x(input, inputW, inputH, output);
            if (algorithm == Algorithm::Scale3x)
                return scale3x(input, inputW, inputH, output);
            return edi2x(input, inputW, inputH, output);
        }
        if (inputW == outputW && inputH == outputH) {
            output = input;
            return true;
        }
        if (algorithm == Algorithm::Area)
            return areaResize(
                input, inputW, inputH,
                outputW, outputH, alphaAware, output);
        return kernelResize(
            input, inputW, inputH,
            outputW, outputH,
            algorithm, alphaAware, output);
    } catch (const std::bad_alloc&) {
        return fail("not enough memory for image resampling");
    } catch (...) {
        return fail("unexpected image resampling failure");
    }
}
} 
