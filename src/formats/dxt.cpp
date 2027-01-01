#include "formats/dxt.h"
#include <cstring>
namespace ws::dxt {
namespace {
inline uint32_t rgb565(uint16_t c)
{
    const uint32_t r = (c >> 11) & 0x1F;
    const uint32_t g = (c >> 5) & 0x3F;
    const uint32_t b = c & 0x1F;
    const uint32_t r8 = (r << 3) | (r >> 2);
    const uint32_t g8 = (g << 2) | (g >> 4);
    const uint32_t b8 = (b << 3) | (b >> 2);
    return 0xFF000000u | (b8 << 16) | (g8 << 8) | r8; 
}
inline void storeRGBA(uint8_t* dst, uint32_t abgr)
{
    dst[0] = static_cast<uint8_t>((abgr >> 16) & 0xFF); 
    dst[1] = static_cast<uint8_t>((abgr >> 8) & 0xFF);  
    dst[2] = static_cast<uint8_t>(abgr & 0xFF);         
    dst[3] = static_cast<uint8_t>((abgr >> 24) & 0xFF); 
}
inline uint32_t lerpColor(uint32_t a, uint32_t b, int wa, int wb, int div)
{
    const int r = (((a >> 16) & 0xFF) * wa + ((b >> 16) & 0xFF) * wb) / div;
    const int g = (((a >> 8) & 0xFF) * wa + ((b >> 8) & 0xFF) * wb) / div;
    const int bl = ((a & 0xFF) * wa + (b & 0xFF) * wb) / div;
    const int al = (((a >> 24) & 0xFF) * wa + ((b >> 24) & 0xFF) * wb) / div;
    return (static_cast<uint32_t>(al) << 24) | (static_cast<uint32_t>(bl) << 16) |
           (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(r);
}
void decodeColorBlock(const uint8_t* src, bool allowAlpha, uint8_t* dst,
                      int dstWidth, int dstHeight, int px, int py)
{
    const uint16_t c0 = static_cast<uint16_t>(src[0] | (src[1] << 8));
    const uint16_t c1 = static_cast<uint16_t>(src[2] | (src[3] << 8));
    const uint8_t* bits = src + 4;
    uint32_t palette[4];
    palette[0] = rgb565(c0);
    palette[1] = rgb565(c1);
    if (c0 > c1 || !allowAlpha) {
        palette[2] = lerpColor(palette[0], palette[1], 2, 1, 3);
        palette[3] = lerpColor(palette[0], palette[1], 1, 2, 3);
    } else {
        palette[2] = lerpColor(palette[0], palette[1], 1, 1, 2);
        palette[3] = 0x00000000u; 
    }
    for (int y = 0; y < 4; ++y) {
        const int ty = py + y;
        if (ty >= dstHeight) break;
        for (int x = 0; x < 4; ++x) {
            const int tx = px + x;
            if (tx >= dstWidth) continue;
            const int idx = (y * 4 + x);
            const int code = (bits[idx >> 2] >> ((idx & 3) * 2)) & 0x3;
            storeRGBA(dst + (static_cast<size_t>(ty) * dstWidth + tx) * 4, palette[code]);
        }
    }
}
void decodeAlphaBlockDXT5(const uint8_t* src, uint8_t* dst, int dstWidth, int dstHeight,
                          int px, int py)
{
    const uint8_t a0 = src[0];
    const uint8_t a1 = src[1];
    uint8_t table[8];
    table[0] = a0;
    table[1] = a1;
    if (a0 > a1) {
        for (int i = 1; i <= 6; ++i)
            table[i + 1] = static_cast<uint8_t>(((7 - i) * a0 + i * a1) / 7);
    } else {
        for (int i = 1; i <= 4; ++i)
            table[i + 1] = static_cast<uint8_t>(((5 - i) * a0 + i * a1) / 5);
        table[6] = 0;
        table[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= static_cast<uint64_t>(src[2 + i]) << (8 * i);
    for (int y = 0; y < 4; ++y) {
        const int ty = py + y;
        if (ty >= dstHeight) break;
        for (int x = 0; x < 4; ++x) {
            const int tx = px + x;
            if (tx >= dstWidth) continue;
            const int idx = y * 4 + x;
            const int code = static_cast<int>((bits >> (3 * idx)) & 0x7);
            dst[(static_cast<size_t>(ty) * dstWidth + tx) * 4 + 3] = table[code];
        }
    }
}
} 
bool decodeDXT1(const uint8_t* src, size_t srcSize, int width, int height,
                std::vector<uint8_t>& rgba)
{
    rgba.clear();
    if (!src || width <= 0 || height <= 0) return false;
    const size_t w = static_cast<size_t>(width);
    const size_t h = static_cast<size_t>(height);
    if (w > static_cast<size_t>(-1) / h / 4) return false;
    const size_t blocksX = (w + 3) / 4;
    const size_t blocksY = (h + 3) / 4;
    if (blocksX > static_cast<size_t>(-1) / blocksY / 8) return false;
    const size_t required = blocksX * blocksY * 8;
    if (srcSize < required) return false;
    rgba.assign(w * h * 4, 0);
    const uint8_t* p = src;
    for (size_t by = 0; by < blocksY; ++by) {
        for (size_t bx = 0; bx < blocksX; ++bx, p += 8) {
            decodeColorBlock(p, true, rgba.data(), width, height,
                             static_cast<int>(bx) * 4, static_cast<int>(by) * 4);
        }
    }
    return true;
}
bool decodeDXT3(const uint8_t* src, size_t srcSize, int width, int height,
                std::vector<uint8_t>& rgba)
{
    rgba.clear();
    if (!src || width <= 0 || height <= 0) return false;
    const size_t w = static_cast<size_t>(width);
    const size_t h = static_cast<size_t>(height);
    if (w > static_cast<size_t>(-1) / h / 4) return false;
    const size_t blocksX = (w + 3) / 4;
    const size_t blocksY = (h + 3) / 4;
    if (blocksX > static_cast<size_t>(-1) / blocksY / 16) return false;
    const size_t required = blocksX * blocksY * 16;
    if (srcSize < required) return false;
    rgba.assign(w * h * 4, 0);
    const uint8_t* p = src;
    for (size_t by = 0; by < blocksY; ++by) {
        for (size_t bx = 0; bx < blocksX; ++bx, p += 16) {
            const int px = static_cast<int>(bx) * 4;
            const int py = static_cast<int>(by) * 4;
            for (int y = 0; y < 4; ++y) {
                const int ty = py + y;
                if (ty >= height) break;
                const uint32_t row = static_cast<uint32_t>(p[y * 2]) |
                                     (static_cast<uint32_t>(p[y * 2 + 1]) << 8);
                for (int x = 0; x < 4; ++x) {
                    const int tx = px + x;
                    if (tx >= width) continue;
                    const uint8_t a = static_cast<uint8_t>(((row >> (4 * x)) & 0xF) * 17);
                    rgba[(static_cast<size_t>(ty) * width + tx) * 4 + 3] = a;
                }
            }
            decodeColorBlock(p + 8, false, rgba.data(), width, height, px, py);
        }
    }
    return true;
}
bool decodeDXT5(const uint8_t* src, size_t srcSize, int width, int height,
                std::vector<uint8_t>& rgba)
{
    rgba.clear();
    if (!src || width <= 0 || height <= 0) return false;
    const size_t w = static_cast<size_t>(width);
    const size_t h = static_cast<size_t>(height);
    if (w > static_cast<size_t>(-1) / h / 4) return false;
    const size_t blocksX = (w + 3) / 4;
    const size_t blocksY = (h + 3) / 4;
    if (blocksX > static_cast<size_t>(-1) / blocksY / 16) return false;
    const size_t required = blocksX * blocksY * 16;
    if (srcSize < required) return false;
    rgba.assign(w * h * 4, 0);
    const uint8_t* p = src;
    for (size_t by = 0; by < blocksY; ++by) {
        for (size_t bx = 0; bx < blocksX; ++bx, p += 16) {
            const int px = static_cast<int>(bx) * 4;
            const int py = static_cast<int>(by) * 4;
            decodeAlphaBlockDXT5(p, rgba.data(), width, height, px, py);
            decodeColorBlock(p + 8, false, rgba.data(), width, height, px, py);
        }
    }
    return true;
}
} 
