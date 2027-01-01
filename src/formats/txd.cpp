#include "formats/txd.h"
#include "core/byte_reader.h"
#include "core/log.h"
#include "core/aws_file_integrity.h"
#include "formats/dxt.h"
#include "formats/dxt_encoder.h"
#include "formats/png_io.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <utility>
#if defined(_WIN32)
#  include <windows.h>
#endif
namespace ws {
namespace {
constexpr uint32_t kChunkStruct = 0x01;
constexpr uint32_t kChunkExtension = 0x03;
constexpr uint32_t kChunkTextureNative = 0x15;
constexpr uint32_t kChunkTextureDictionary = 0x16;
constexpr uint32_t kChunkPalette = 0x20;
struct RwChunk {
    uint32_t type = 0;
    uint32_t size = 0;
    uint32_t version = 0;
    size_t data = 0;
    size_t end = 0;
};
bool readChunk(ByteReader& r, size_t limit, RwChunk& out)
{
    if (r.pos() + 12 > limit) return false;
    out.type = r.u32();
    out.size = r.u32();
    out.version = r.u32();
    out.data = r.pos();
    out.end = out.data + out.size;
    if (out.end > limit || !r.ok()) return false;
    return true;
}
TxdPixelFormat formatFromD3D(uint32_t d3d, uint32_t depth)
{
    switch (d3d) {
    case 0x31545844u: return TxdPixelFormat::DXT1;
    case 0x32545844u: return TxdPixelFormat::DXT2;
    case 0x33545844u: return TxdPixelFormat::DXT3;
    case 0x34545844u: return TxdPixelFormat::DXT4;
    case 0x35545844u: return TxdPixelFormat::DXT5;
    case 21: return TxdPixelFormat::A8R8G8B8;
    case 22: return TxdPixelFormat::X8R8G8B8;
    case 23: return TxdPixelFormat::R5G6B5;
    case 24:
    case 25: return TxdPixelFormat::A1R5G5B5;
    case 26: return TxdPixelFormat::A4R4G4B4;
    case 50: return TxdPixelFormat::L8;
    case 28: return TxdPixelFormat::A8;
    default: break;
    }
    if (depth == 8) return TxdPixelFormat::PAL8;
    if (depth == 32) return TxdPixelFormat::A8R8G8B8;
    if (depth == 16) return TxdPixelFormat::R5G6B5;
    return TxdPixelFormat::Unknown;
}
void unpack16(uint16_t v, TxdPixelFormat fmt, uint8_t* out)
{
    uint8_t r = 0, g = 0, b = 0, a = 255;
    switch (fmt) {
    case TxdPixelFormat::R5G6B5: {
        const uint32_t rr = (v >> 11) & 0x1F, gg = (v >> 5) & 0x3F, bb = v & 0x1F;
        r = static_cast<uint8_t>((rr << 3) | (rr >> 2));
        g = static_cast<uint8_t>((gg << 2) | (gg >> 4));
        b = static_cast<uint8_t>((bb << 3) | (bb >> 2));
        break;
    }
    case TxdPixelFormat::A1R5G5B5: {
        const uint32_t rr = (v >> 10) & 0x1F, gg = (v >> 5) & 0x1F, bb = v & 0x1F;
        r = static_cast<uint8_t>((rr << 3) | (rr >> 2));
        g = static_cast<uint8_t>((gg << 3) | (gg >> 2));
        b = static_cast<uint8_t>((bb << 3) | (bb >> 2));
        a = (v & 0x8000) ? 255 : 0;
        break;
    }
    case TxdPixelFormat::A4R4G4B4: {
        const uint32_t rr = (v >> 8) & 0xF, gg = (v >> 4) & 0xF, bb = v & 0xF;
        r = static_cast<uint8_t>(rr * 17);
        g = static_cast<uint8_t>(gg * 17);
        b = static_cast<uint8_t>(bb * 17);
        a = static_cast<uint8_t>(((v >> 12) & 0xF) * 17);
        break;
    }
    default: break;
    }
    out[0] = r; out[1] = g; out[2] = b; out[3] = a;
}
void computeMipDims(uint32_t w, uint32_t h, uint32_t level, uint32_t& ow, uint32_t& oh)
{
    ow = w >> level;
    oh = h >> level;
    if (ow == 0) ow = 1;
    if (oh == 0) oh = 1;
}
} 
const char* txdFormatName(TxdPixelFormat f)
{
    switch (f) {
    case TxdPixelFormat::DXT1: return "DXT1";
    case TxdPixelFormat::DXT2: return "DXT2";
    case TxdPixelFormat::DXT3: return "DXT3";
    case TxdPixelFormat::DXT4: return "DXT4";
    case TxdPixelFormat::DXT5: return "DXT5";
    case TxdPixelFormat::A8R8G8B8: return "A8R8G8B8";
    case TxdPixelFormat::X8R8G8B8: return "X8R8G8B8";
    case TxdPixelFormat::R5G6B5: return "R5G6B5";
    case TxdPixelFormat::A1R5G5B5: return "A1R5G5B5";
    case TxdPixelFormat::A4R4G4B4: return "A4R4G4B4";
    case TxdPixelFormat::L8: return "L8";
    case TxdPixelFormat::A8: return "A8";
    case TxdPixelFormat::PAL8: return "PAL8";
    default: return "Unknown";
    }
}
bool TxdTexture::decode(std::string* err)
{
    decoded = false;
    rgba.clear();
    if (mips.empty()) {
        if (err) *err = "texture has no mip levels";
        return false;
    }
    const TxdMip& mip = mips[0];
    const int w = static_cast<int>(mip.width);
    const int h = static_cast<int>(mip.height);
    if (w <= 0 || h <= 0) {
        if (err) *err = "invalid texture dimensions";
        return false;
    }
    const size_t pixels = static_cast<size_t>(w) * h;
    bool decodeOk = true;
    switch (format) {
    case TxdPixelFormat::DXT1:
        decodeOk = dxt::decodeDXT1(mip.raw.data(), mip.raw.size(), w, h, rgba);
        break;
    case TxdPixelFormat::DXT2:
    case TxdPixelFormat::DXT3:
        decodeOk = dxt::decodeDXT3(mip.raw.data(), mip.raw.size(), w, h, rgba);
        break;
    case TxdPixelFormat::DXT4:
    case TxdPixelFormat::DXT5:
        decodeOk = dxt::decodeDXT5(mip.raw.data(), mip.raw.size(), w, h, rgba);
        break;
    case TxdPixelFormat::A8R8G8B8:
    case TxdPixelFormat::X8R8G8B8: {
        if (mip.raw.size() < pixels * 4) {
            if (err) *err = "32-bit mip data is truncated";
            return false;
        }
        rgba.resize(pixels * 4);
        for (size_t i = 0; i < pixels; ++i) {
            const uint8_t* s = mip.raw.data() + i * 4;
            uint8_t* d = rgba.data() + i * 4;
            d[0] = s[2];
            d[1] = s[1];
            d[2] = s[0];
            d[3] = (format == TxdPixelFormat::X8R8G8B8) ? 255 : s[3];
        }
        break;
    }
    case TxdPixelFormat::R5G6B5:
    case TxdPixelFormat::A1R5G5B5:
    case TxdPixelFormat::A4R4G4B4: {
        if (mip.raw.size() < pixels * 2) {
            if (err) *err = "16-bit mip data is truncated";
            return false;
        }
        rgba.resize(pixels * 4);
        for (size_t i = 0; i < pixels; ++i) {
            const uint16_t v = static_cast<uint16_t>(mip.raw[i * 2] | (mip.raw[i * 2 + 1] << 8));
            unpack16(v, format, rgba.data() + i * 4);
        }
        break;
    }
    case TxdPixelFormat::L8: {
        if (mip.raw.size() < pixels) {
            if (err) *err = "L8 mip data is truncated";
            return false;
        }
        rgba.resize(pixels * 4);
        for (size_t i = 0; i < pixels; ++i) {
            const uint8_t l = mip.raw[i];
            rgba[i * 4 + 0] = l;
            rgba[i * 4 + 1] = l;
            rgba[i * 4 + 2] = l;
            rgba[i * 4 + 3] = 255;
        }
        break;
    }
    case TxdPixelFormat::A8: {
        if (mip.raw.size() < pixels) {
            if (err) *err = "A8 mip data is truncated";
            return false;
        }
        rgba.resize(pixels * 4);
        for (size_t i = 0; i < pixels; ++i) {
            const uint8_t a = mip.raw[i];
            rgba[i * 4 + 0] = 255;
            rgba[i * 4 + 1] = 255;
            rgba[i * 4 + 2] = 255;
            rgba[i * 4 + 3] = a;
        }
        break;
    }
    case TxdPixelFormat::PAL8: {
        if (mip.raw.size() < pixels || palette.size() < 256 * 4) {
            if (err) *err = "8-bit texture without a usable palette";
            return false;
        }
        rgba.resize(pixels * 4);
        for (size_t i = 0; i < pixels; ++i) {
            const uint8_t idx = mip.raw[i];
            const uint8_t* p = palette.data() + idx * 4;
            rgba[i * 4 + 0] = p[2];
            rgba[i * 4 + 1] = p[1];
            rgba[i * 4 + 2] = p[0];
            rgba[i * 4 + 3] = p[3];
        }
        break;
    }
    default:
        if (err) *err = "unsupported pixel format";
        return false;
    }
    if (!decodeOk || rgba.size() != pixels * 4) {
        rgba.clear();
        decoded = false;
        if (err) *err = "pixel decoder rejected incomplete or invalid mip data";
        return false;
    }
    hasAlphaChannel = false;
    if (rgba.size() == pixels * 4) {
        for (size_t i = 3; i < rgba.size(); i += 4) {
            if (rgba[i] != 255) { hasAlphaChannel = true; break; }
        }
    }
    decoded = true;
    return true;
}
bool TxdFile::load(const std::vector<uint8_t>& data, std::string* err)
{
    return loadFromMemory(data.data(), data.size(), err);
}
bool TxdFile::loadFromMemory(const uint8_t* data, size_t size, std::string* err)
{
    textures.clear();
    deviceId = 0;
    libraryId = 0;
    if (!data || size < 12) {
        if (err) *err = "buffer too small for a TXD";
        return false;
    }
    ByteReader r(data, size);
    RwChunk root;
    if (!readChunk(r, size, root)) {
        if (err) *err = "malformed RW stream header";
        return false;
    }
    if (root.type != kChunkTextureDictionary) {
        char buf[160];
        std::snprintf(buf, sizeof(buf),
                      "root chunk type is 0x%08X, expected 0x16 (TextureDictionary)",
                      root.type);
        if (err) *err = buf;
        return false;
    }
    libraryId = root.version;
    const uint8_t* contentStart = r.data() + root.data;
    const size_t contentSize = root.size;
    const size_t limit = contentSize;
    uint16_t declared = 0;
    size_t texChunksStart = 0;
    {
        ByteReader probe(contentStart, contentSize);
        RwChunk first;
        if (readChunk(probe, contentSize, first) &&
            first.type == kChunkStruct && first.size >= 4 && first.size <= 16) {
            ByteReader s(contentStart + first.data, first.size);
            declared = s.u16();
            deviceId = s.u16();
            texChunksStart = first.end;
            std::fprintf(stderr, "[txd] form=Struct-chunk declared=%u deviceId=%u libraryId=0x%08X\n",
                         declared, deviceId, libraryId);
        } else {
            ByteReader s(contentStart, contentSize);
            declared = s.u16();
            deviceId = s.u16();
            texChunksStart = 4;
            std::fprintf(stderr, "[txd] form=Inline declared=%u deviceId=%u libraryId=0x%08X\n",
                         declared, deviceId, libraryId);
        }
    }
    ByteReader dict(contentStart, contentSize);
    dict.seek(texChunksStart);
    while (dict.pos() + 12 <= limit) {
        RwChunk c;
        if (!readChunk(dict, limit, c)) break;
        if (c.type == kChunkTextureNative) {
            TxdTexture tex;
            ByteReader body(contentStart, contentSize);
            body.seek(c.data);
            RwChunk sc;
            bool ok = false;
            if (readChunk(body, c.end, sc) && sc.type == kChunkStruct) {
                ByteReader s(body.data() + sc.data, sc.size);
                tex.platformId = s.u32();
                tex.filterFlags = s.u32();
                tex.name = s.fixedString(32);
                tex.maskName = s.fixedString(32);
                tex.rasterFormat = s.u32();
                tex.d3dFormat = s.u32();
                tex.width = s.u16();
                tex.height = s.u16();
                tex.depth = s.u8();
                tex.numLevels = s.u8();
                tex.rasterType = s.u8();
                tex.flags = s.u8();
                ok = s.ok();
                if (tex.numLevels == 0) tex.numLevels = 1;
                if (tex.numLevels > 16) tex.numLevels = 16;
                tex.format = formatFromD3D(tex.d3dFormat, tex.depth);
                auto readMipChain = [&](ByteReader& source,
                                        std::vector<TxdMip>& destination) -> bool {
                    destination.clear();
                    for (uint32_t lvl = 0; lvl < tex.numLevels; ++lvl) {
                        if (!source.ok() || source.remaining() < 4)
                            return false;
                        const uint32_t len = source.u32();
                        TxdMip mip;
                        computeMipDims(tex.width, tex.height, lvl,
                                       mip.width, mip.height);
                        if (!source.ok() || len == 0 ||
                            static_cast<size_t>(len) > source.remaining())
                            return false;
                        if (!source.readVec(mip.raw, len))
                            return false;
                        destination.push_back(std::move(mip));
                    }
                    return destination.size() == tex.numLevels;
                };
                bool mipsOk = false;
                if (ok && s.remaining() >= 4) {
                    mipsOk = readMipChain(s, tex.mips);
                }
                if (ok && !mipsOk && s.remaining() == 0) {
                    tex.mips.clear();
                    body.seek(sc.end);
                    if (tex.depth == 8) {
                        const size_t savePos = body.pos();
                        RwChunk pc;
                        if (readChunk(body, c.end, pc) &&
                            pc.type == kChunkPalette) {
                            if (body.readVec(tex.palette, pc.size))
                                body.seek(pc.end);
                            else
                                body.seek(c.end);
                        } else {
                            body.seek(savePos);
                        }
                    }
                    mipsOk = readMipChain(body, tex.mips);
                }
                if (!mipsOk) {
                    tex.mips.clear();
                    ok = false;
                    std::fprintf(stderr,
                                 "[txd] invalid or truncated mip chain for '%s' "
                                 "(Struct remaining=%zu)\n",
                                 tex.name.c_str(), s.remaining());
                }
            }
            if (ok) {
                std::string derr;
                if (!tex.decode(&derr))
                    std::fprintf(stderr, "[txd] decode '%s' failed: %s\n",
                                 tex.name.c_str(), derr.c_str());
                std::fprintf(stderr, "[txd] tex[%zu] '%s' %ux%u %s depth=%u levels=%u\n",
                             textures.size(), tex.name.c_str(), tex.width, tex.height,
                             txdFormatName(tex.format), tex.depth, tex.numLevels);
                textures.push_back(std::move(tex));
            } else {
                std::fprintf(stderr, "[txd] failed to parse a TextureNative chunk (type 0x%02X size %u)\n",
                             c.type, c.size);
            }
        } else if (c.type == kChunkExtension) {
        } else {
            std::fprintf(stderr, "[txd] skipping unknown chunk type 0x%02X size=%u\n",
                         c.type, c.size);
        }
        dict.seek(c.end);
    }
    std::fprintf(stderr, "[txd] parsed %zu textures (declared=%u)\n",
                 textures.size(), declared);
    if (textures.empty()) {
        if (err) *err = "dictionary contains no textures";
        return false;
    }
    return true;
}
bool TxdTexture::importFromFile(
    const std::string& path,
    TxdPixelFormat targetFormat,
    std::string* err)
{
    return importFromFile(path, targetFormat, TxdImportOptions{}, err);
}
bool TxdTexture::importFromFile(
    const std::string& path,
    TxdPixelFormat targetFormat,
    const TxdImportOptions& options,
    std::string* err)
{
    auto fail = [&](const char* message) {
        if (err) *err = message;
        return false;
    };
    int sourceW = 0;
    int sourceH = 0;
    std::vector<uint8_t> source;
    if (!png::loadRGBA(path, sourceW, sourceH, source, err))
        return false;
    if (sourceW <= 0 || sourceH <= 0 ||
        sourceW > 8192 || sourceH > 8192)
        return fail("source image dimensions are outside the supported range");
    const size_t sourcePixels =
        static_cast<size_t>(sourceW) * static_cast<size_t>(sourceH);
    if (sourcePixels > std::numeric_limits<size_t>::max() / 4 ||
        source.size() != sourcePixels * 4)
        return fail("source image has an invalid RGBA buffer");
    int targetW = options.width > 0 ? options.width : sourceW;
    int targetH = options.height > 0 ? options.height : sourceH;
    if (targetW <= 0 || targetH <= 0 ||
        targetW > 8192 || targetH > 8192)
        return fail("requested dimensions must be between 1 and 8192");
    if (options.powerOfTwo) {
        auto nextPowerOfTwo = [](int value) {
            int result = 1;
            while (result < value && result <= 4096)
                result *= 2;
            return result;
        };
        targetW = nextPowerOfTwo(targetW);
        targetH = nextPowerOfTwo(targetH);
    }
    if (targetW <= 0 || targetH <= 0 ||
        targetW > 8192 || targetH > 8192)
        return fail("power-of-two dimensions exceed the supported range");
    auto resizeImage = [](const std::vector<uint8_t>& input,
                          int inputW, int inputH,
                          int outputW, int outputH,
                          TxdResizeFilter filter) {
        std::vector<uint8_t> output(
            static_cast<size_t>(outputW) * outputH * 4);
        for (int y = 0; y < outputH; ++y) {
            for (int x = 0; x < outputW; ++x) {
                uint8_t* dst =
                    output.data() +
                    (static_cast<size_t>(y) * outputW + x) * 4;
                if (filter == TxdResizeFilter::Nearest) {
                    const int sx = std::min(
                        inputW - 1,
                        static_cast<int>(
                            (static_cast<int64_t>(x) * inputW) / outputW));
                    const int sy = std::min(
                        inputH - 1,
                        static_cast<int>(
                            (static_cast<int64_t>(y) * inputH) / outputH));
                    const uint8_t* src =
                        input.data() +
                        (static_cast<size_t>(sy) * inputW + sx) * 4;
                    std::copy(src, src + 4, dst);
                    continue;
                }
                const float fx =
                    (static_cast<float>(x) + 0.5f) *
                    static_cast<float>(inputW) / outputW - 0.5f;
                const float fy =
                    (static_cast<float>(y) + 0.5f) *
                    static_cast<float>(inputH) / outputH - 0.5f;
                const float cx = std::max(0.0f, std::min(
                    static_cast<float>(inputW - 1), fx));
                const float cy = std::max(0.0f, std::min(
                    static_cast<float>(inputH - 1), fy));
                const int x0 = static_cast<int>(std::floor(cx));
                const int y0 = static_cast<int>(std::floor(cy));
                const int x1 = std::min(inputW - 1, x0 + 1);
                const int y1 = std::min(inputH - 1, y0 + 1);
                const float tx = cx - x0;
                const float ty = cy - y0;
                const uint8_t* p00 =
                    input.data() +
                    (static_cast<size_t>(y0) * inputW + x0) * 4;
                const uint8_t* p10 =
                    input.data() +
                    (static_cast<size_t>(y0) * inputW + x1) * 4;
                const uint8_t* p01 =
                    input.data() +
                    (static_cast<size_t>(y1) * inputW + x0) * 4;
                const uint8_t* p11 =
                    input.data() +
                    (static_cast<size_t>(y1) * inputW + x1) * 4;
                for (int c = 0; c < 4; ++c) {
                    const float top =
                        p00[c] * (1.0f - tx) + p10[c] * tx;
                    const float bottom =
                        p01[c] * (1.0f - tx) + p11[c] * tx;
                    dst[c] = static_cast<uint8_t>(
                        std::max(0.0f, std::min(
                            255.0f,
                            std::round(top * (1.0f - ty) +
                                       bottom * ty))));
                }
            }
        }
        return output;
    };
    auto makeNextMip = [](const std::vector<uint8_t>& input,
                          int inputW, int inputH,
                          int& outputW, int& outputH) {
        outputW = std::max(1, inputW / 2);
        outputH = std::max(1, inputH / 2);
        std::vector<uint8_t> output(
            static_cast<size_t>(outputW) * outputH * 4);
        for (int y = 0; y < outputH; ++y) {
            for (int x = 0; x < outputW; ++x) {
                unsigned int sums[4] = {0, 0, 0, 0};
                unsigned int count = 0;
                const int xBegin = x * inputW / outputW;
                const int xEnd = std::max(
                    xBegin + 1, (x + 1) * inputW / outputW);
                const int yBegin = y * inputH / outputH;
                const int yEnd = std::max(
                    yBegin + 1, (y + 1) * inputH / outputH);
                for (int sy = yBegin; sy < std::min(inputH, yEnd); ++sy) {
                    for (int sx = xBegin; sx < std::min(inputW, xEnd); ++sx) {
                        const uint8_t* pixel =
                            input.data() +
                            (static_cast<size_t>(sy) * inputW + sx) * 4;
                        for (int c = 0; c < 4; ++c)
                            sums[c] += pixel[c];
                        ++count;
                    }
                }
                uint8_t* dst =
                    output.data() +
                    (static_cast<size_t>(y) * outputW + x) * 4;
                for (int c = 0; c < 4; ++c)
                    dst[c] = static_cast<uint8_t>(
                        (sums[c] + count / 2) / count);
            }
        }
        return output;
    };
    auto encodeLevel = [&](const std::vector<uint8_t>& pixels,
                           int w, int h,
                           std::vector<uint8_t>& raw) -> bool {
        const size_t pixelCount =
            static_cast<size_t>(w) * static_cast<size_t>(h);
        switch (targetFormat) {
        case TxdPixelFormat::DXT1: {
            const size_t expected =
                ((static_cast<size_t>(w) + 3) / 4) *
                ((static_cast<size_t>(h) + 3) / 4) * 8;
            raw = dxt::compressDXT1(pixels.data(), w, h);
            return raw.size() == expected;
        }
        case TxdPixelFormat::DXT5: {
            const size_t expected =
                ((static_cast<size_t>(w) + 3) / 4) *
                ((static_cast<size_t>(h) + 3) / 4) * 16;
            raw = dxt::compressDXT5(pixels.data(), w, h);
            return raw.size() == expected;
        }
        case TxdPixelFormat::A8R8G8B8:
            raw.resize(pixelCount * 4);
            for (size_t i = 0; i < pixelCount; ++i) {
                raw[i * 4 + 0] = pixels[i * 4 + 2];
                raw[i * 4 + 1] = pixels[i * 4 + 1];
                raw[i * 4 + 2] = pixels[i * 4 + 0];
                raw[i * 4 + 3] = pixels[i * 4 + 3];
            }
            return true;
        case TxdPixelFormat::R5G6B5:
            raw.resize(pixelCount * 2);
            for (size_t i = 0; i < pixelCount; ++i) {
                const uint16_t r = (pixels[i * 4 + 0] >> 3) & 0x1F;
                const uint16_t g = (pixels[i * 4 + 1] >> 2) & 0x3F;
                const uint16_t b = (pixels[i * 4 + 2] >> 3) & 0x1F;
                const uint16_t value =
                    static_cast<uint16_t>((r << 11) | (g << 5) | b);
                raw[i * 2 + 0] = static_cast<uint8_t>(value & 0xFF);
                raw[i * 2 + 1] = static_cast<uint8_t>(value >> 8);
            }
            return true;
        default:
            return false;
        }
    };
    std::vector<uint8_t> working = source;
    if (targetW != sourceW || targetH != sourceH) {
        working = resizeImage(
            source, sourceW, sourceH,
            targetW, targetH, options.resizeFilter);
    }
    std::vector<TxdMip> generatedMips;
    int mipW = targetW;
    int mipH = targetH;
    for (unsigned int level = 0; ; ++level) {
        TxdMip mip;
        mip.width = static_cast<uint32_t>(mipW);
        mip.height = static_cast<uint32_t>(mipH);
        if (!encodeLevel(working, mipW, mipH, mip.raw))
            return fail("pixel encoder failed or returned an invalid buffer");
        generatedMips.push_back(std::move(mip));
        if (!options.generateMipmaps || (mipW == 1 && mipH == 1))
            break;
        int nextW = 1;
        int nextH = 1;
        std::vector<uint8_t> next = makeNextMip(
            working, mipW, mipH, nextW, nextH);
        working = std::move(next);
        mipW = nextW;
        mipH = nextH;
        if (level >= 31)
            return fail("mipmap generation exceeded the safety limit");
    }
    width = static_cast<uint32_t>(targetW);
    height = static_cast<uint32_t>(targetH);
    format = targetFormat;
    mips = std::move(generatedMips);
    palette.clear();
    switch (targetFormat) {
    case TxdPixelFormat::DXT1:
        d3dFormat = 0x31545844u;
        depth = 8;
        break;
    case TxdPixelFormat::DXT5:
        d3dFormat = 0x35545844u;
        depth = 16;
        break;
    case TxdPixelFormat::A8R8G8B8:
        d3dFormat = 21;
        depth = 32;
        break;
    case TxdPixelFormat::R5G6B5:
        d3dFormat = 23;
        depth = 16;
        break;
    default:
        return fail("unsupported target format");
    }
    numLevels = static_cast<uint32_t>(mips.size());
    rasterType = 4;
    flags = (targetFormat == TxdPixelFormat::A8R8G8B8 ||
             targetFormat == TxdPixelFormat::DXT5) ? 0x02 : 0x01;
    std::string decodeError;
    if (!decode(&decodeError)) {
        if (err) *err = "generated texture failed validation: " + decodeError;
        return false;
    }
    return true;
}
bool TxdTexture::exportToPng(const std::string& path,
                             const std::vector<uint8_t>* rgbaOverride,
                             int overrideW, int overrideH,
                             std::string* err) const
{
    if (rgbaOverride && !rgbaOverride->empty() && overrideW > 0 && overrideH > 0)
        return png::saveRGBA(path, overrideW, overrideH, *rgbaOverride, err);
    if (!decoded || rgba.empty()) {
        if (err) *err = "texture not decoded";
        return false;
    }
    return png::saveRGBA(path, static_cast<int>(width), static_cast<int>(height), rgba, err);
}
namespace {
void writeU8(std::vector<uint8_t>& out, uint8_t v) { out.push_back(v); }
void writeU16(std::vector<uint8_t>& out, uint16_t v)
{
    out.push_back(static_cast<uint8_t>(v));
    out.push_back(static_cast<uint8_t>(v >> 8));
}
void writeU32(std::vector<uint8_t>& out, uint32_t v)
{
    out.push_back(static_cast<uint8_t>(v));
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v >> 16));
    out.push_back(static_cast<uint8_t>(v >> 24));
}
void writeFixedString(std::vector<uint8_t>& out, const std::string& s, size_t fieldSize)
{
    const size_t n = std::min(fieldSize, s.size());
    out.insert(out.end(), s.begin(), s.begin() + n);
    for (size_t i = n; i < fieldSize; ++i) out.push_back(0);
}
void appendChunkHeader(std::vector<uint8_t>& out, uint32_t type,
                       uint32_t size, uint32_t version)
{
    writeU32(out, type);
    writeU32(out, size);
    writeU32(out, version);
}
}
std::vector<uint8_t> TxdFile::serialize() const
{
    constexpr uint32_t kVer = 0x1803FFFFu;  
    std::vector<uint8_t> texChunks;
    for (const auto& tex : textures) {
        std::vector<uint8_t> structData;
        writeU32(structData, tex.platformId ? tex.platformId : 9);   
        writeU32(structData, tex.filterFlags ? tex.filterFlags : 0x110);
        writeFixedString(structData, tex.name, 32);
        writeFixedString(structData, tex.maskName, 32);
        writeU32(structData, tex.rasterFormat);
        writeU32(structData, tex.d3dFormat);
        writeU16(structData, static_cast<uint16_t>(tex.width));
        writeU16(structData, static_cast<uint16_t>(tex.height));
        writeU8(structData, static_cast<uint8_t>(tex.depth));
        writeU8(structData, static_cast<uint8_t>(tex.numLevels ? tex.numLevels : 1));
        writeU8(structData, tex.rasterType ? tex.rasterType : 4);
        writeU8(structData, static_cast<uint8_t>(tex.flags));
        std::vector<uint8_t> body;
        appendChunkHeader(body, 0x01, static_cast<uint32_t>(structData.size()), kVer);
        body.insert(body.end(), structData.begin(), structData.end());
        if (tex.depth == 8 && !tex.palette.empty()) {
            appendChunkHeader(body, 0x20, static_cast<uint32_t>(tex.palette.size()), kVer);
            body.insert(body.end(), tex.palette.begin(), tex.palette.end());
        }
        for (const auto& mip : tex.mips) {
            writeU32(body, static_cast<uint32_t>(mip.raw.size()));
            body.insert(body.end(), mip.raw.begin(), mip.raw.end());
        }
        appendChunkHeader(texChunks, 0x15, static_cast<uint32_t>(body.size()), kVer);
        texChunks.insert(texChunks.end(), body.begin(), body.end());
    }
    std::vector<uint8_t> dictStruct;
    writeU16(dictStruct, static_cast<uint16_t>(textures.size()));
    writeU16(dictStruct, static_cast<uint16_t>(deviceId ? deviceId : 8));
    std::vector<uint8_t> dictBody;
    appendChunkHeader(dictBody, 0x01, static_cast<uint32_t>(dictStruct.size()), kVer);
    dictBody.insert(dictBody.end(), dictStruct.begin(), dictStruct.end());
    dictBody.insert(dictBody.end(), texChunks.begin(), texChunks.end());
    std::vector<uint8_t> out;
    appendChunkHeader(out, 0x16, static_cast<uint32_t>(dictBody.size()), kVer);
    out.insert(out.end(), dictBody.begin(), dictBody.end());
    return out;
}
bool TxdFile::save(const std::string& path, std::string* err) const
{
    auto fail = [&](const std::string& message) {
        if (err) *err = message;
        return false;
    };
    const std::vector<uint8_t> data = serialize();
    if (data.size() < 12)
        return fail("serialized TXD is unexpectedly small");
    TxdFile verified;
    std::string verifyError;
    if (!verified.loadFromMemory(data.data(), data.size(), &verifyError))
        return fail("serialized TXD failed in-memory validation: " + verifyError);
    if (verified.textures.size() != textures.size())
        return fail("serialized TXD texture count does not match the source");
    for (size_t i = 0; i < textures.size(); ++i) {
        const auto& expected = textures[i];
        const auto& actual = verified.textures[i];
        if (expected.name != actual.name ||
            expected.width != actual.width ||
            expected.height != actual.height ||
            expected.format != actual.format ||
            expected.mips.size() != actual.mips.size()) {
            return fail("serialized TXD texture metadata mismatch at index " +
                        std::to_string(i));
        }
        for (size_t level = 0; level < expected.mips.size(); ++level) {
            if (expected.mips[level].width != actual.mips[level].width ||
                expected.mips[level].height != actual.mips[level].height ||
                expected.mips[level].raw.size() != actual.mips[level].raw.size()) {
                return fail("serialized TXD mip validation failed");
            }
        }
    }
    const std::string temporaryPath = path + ".aws2.11.tmp";
    {
        std::ofstream file(
            temporaryPath,
            std::ios::binary | std::ios::trunc);
        if (!file)
            return fail("cannot create temporary TXD file: " + temporaryPath);
        file.write(
            reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size()));
        file.flush();
        if (!file) {
            file.close();
            std::remove(temporaryPath.c_str());
            return fail("failed while writing temporary TXD file");
        }
    }
    std::ifstream input(temporaryPath, std::ios::binary);
    if (!input) {
        std::remove(temporaryPath.c_str());
        return fail("cannot reopen temporary TXD file for verification");
    }
    std::vector<uint8_t> diskData(
        (std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());
    input.close();
    if (diskData != data) {
        std::remove(temporaryPath.c_str());
        return fail("temporary TXD file differs from serialized data");
    }
    TxdFile diskVerified;
    verifyError.clear();
    if (!diskVerified.load(diskData, &verifyError) ||
        diskVerified.textures.size() != textures.size()) {
        std::remove(temporaryPath.c_str());
        return fail("temporary TXD file failed disk validation: " + verifyError);
    }
    if (!integrity::backupBeforeSave(path, err)) {
        std::remove(temporaryPath.c_str());
        return false;
    }
#if defined(_WIN32)
    if (!MoveFileExA(
            temporaryPath.c_str(),
            path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD code = GetLastError();
        std::remove(temporaryPath.c_str());
        return fail("failed to replace destination TXD (Windows error " +
                    std::to_string(static_cast<unsigned long>(code)) + ")");
    }
#else
    if (std::rename(temporaryPath.c_str(), path.c_str()) != 0) {
        std::remove(temporaryPath.c_str());
        return fail("failed to atomically replace destination TXD");
    }
#endif
    std::string integrityError;
    if (!integrity::recordSaved(path, &integrityError)) {
        Log::error(
            "TXD saved, but AWS metadata update failed: %s",
            integrityError.c_str());
    } else {
        Log::info("TXD AWS metadata updated: Modified and Saved");
    }
    return true;
}
} 
