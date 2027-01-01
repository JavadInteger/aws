#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace ws {
enum class TxdPixelFormat {
    Unknown,
    DXT1, DXT2, DXT3, DXT4, DXT5,
    A8R8G8B8, X8R8G8B8,
    R5G6B5, A1R5G5B5, A4R4G4B4,
    L8, A8, PAL8
};
struct TxdMip {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> raw;
};
enum class TxdResizeFilter {
    Nearest,
    Bilinear
};
struct TxdImportOptions {
    int width = 0;
    int height = 0;
    TxdResizeFilter resizeFilter = TxdResizeFilter::Bilinear;
    bool powerOfTwo = true;
    bool generateMipmaps = true;
};
struct TxdTexture {
    std::string name;
    std::string maskName;
    uint32_t platformId = 0;
    uint32_t filterFlags = 0;
    uint32_t rasterFormat = 0;
    uint32_t d3dFormat = 0;
    uint32_t flags = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 0;
    uint32_t numLevels = 0;
    uint8_t rasterType = 0;
    TxdPixelFormat format = TxdPixelFormat::Unknown;
    std::vector<TxdMip> mips;
    std::vector<uint8_t> palette;   
    std::vector<uint8_t> rgba;      
    bool decoded = false;
    bool hasAlphaChannel = false;
    bool decode(std::string* err);
    bool importFromFile(const std::string& path,
                        TxdPixelFormat targetFormat,
                        std::string* err);
    bool importFromFile(const std::string& path,
                        TxdPixelFormat targetFormat,
                        const TxdImportOptions& options,
                        std::string* err);
    bool exportToPng(const std::string& path,
                     const std::vector<uint8_t>* rgbaOverride,
                     int overrideW, int overrideH,
                     std::string* err) const;
};
struct TxdFile {
    std::vector<TxdTexture> textures;
    uint32_t deviceId = 0;
    uint32_t libraryId = 0;
    bool load(const std::vector<uint8_t>& data, std::string* err);
    bool loadFromMemory(const uint8_t* data, size_t size, std::string* err);
    std::vector<uint8_t> serialize() const;
    bool save(const std::string& path, std::string* err) const;
};
const char* txdFormatName(TxdPixelFormat f);
} 
