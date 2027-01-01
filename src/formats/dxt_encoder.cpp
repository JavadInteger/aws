#include "formats/dxt_encoder.h"
#include <algorithm>
#include <cstring>
#ifdef AWS_HAVE_STB
#include "stb_dxt.h"
#endif
namespace ws::dxt {
namespace {
void extractBlock(const uint8_t* rgba, int w, int h, int bx, int by, uint8_t out[64])
{
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            int px = bx * 4 + x;
            int py = by * 4 + y;
            if (px >= w) px = w - 1;
            if (py >= h) py = h - 1;
            const uint8_t* s = rgba + (static_cast<size_t>(py) * w + px) * 4;
            uint8_t* d = out + (y * 4 + x) * 4;
            d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
        }
    }
}
}
std::vector<uint8_t> compressDXT1(const uint8_t* rgba, int w, int h)
{
    const int bx = (w + 3) / 4;
    const int by = (h + 3) / 4;
    std::vector<uint8_t> out(static_cast<size_t>(bx) * by * 8, 0);
#ifdef AWS_HAVE_STB
    uint8_t block[64];
    uint8_t* dest = out.data();
    for (int y = 0; y < by; ++y) {
        for (int x = 0; x < bx; ++x) {
            extractBlock(rgba, w, h, x, y, block);
            stb_compress_dxt_block(dest, block, 0, STB_DXT_HIGHQUAL);
            dest += 8;
        }
    }
#endif
    return out;
}
std::vector<uint8_t> compressDXT5(const uint8_t* rgba, int w, int h)
{
    const int bx = (w + 3) / 4;
    const int by = (h + 3) / 4;
    std::vector<uint8_t> out(static_cast<size_t>(bx) * by * 16, 0);
#ifdef AWS_HAVE_STB
    uint8_t block[64];
    uint8_t* dest = out.data();
    for (int y = 0; y < by; ++y) {
        for (int x = 0; x < bx; ++x) {
            extractBlock(rgba, w, h, x, y, block);
            stb_compress_dxt_block(dest, block, 1, STB_DXT_HIGHQUAL);
            dest += 16;
        }
    }
#endif
    return out;
}
} 
