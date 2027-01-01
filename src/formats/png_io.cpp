#include "formats/png_io.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <climits>
#include <limits>
#ifdef AWS_HAVE_STB
#include "stb_image.h"
#include "stb_image_write.h"
#endif
namespace ws::png {
namespace {
std::string lowerExt(const std::string& path)
{
    auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return {};
    std::string e = path.substr(dot + 1);
    for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e;
}
}
bool loadRGBA(const std::string& path, int& w, int& h,
              std::vector<uint8_t>& rgba, std::string* err)
{
    w = h = 0;
    rgba.clear();
#ifdef AWS_HAVE_STB
    int channels = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &channels, 4);
    if (!data) {
        if (err) *err = std::string("stb_image: ") + (stbi_failure_reason() ? stbi_failure_reason() : "unknown");
        return false;
    }
    if (w <= 0 || h <= 0 || w > INT_MAX / 4) {
        stbi_image_free(data);
        w = h = 0;
        if (err) *err = "invalid image dimensions";
        return false;
    }
    const uint64_t pixels =
        static_cast<uint64_t>(w) * static_cast<uint64_t>(h);
    if (pixels > std::numeric_limits<size_t>::max() / 4u) {
        stbi_image_free(data);
        w = h = 0;
        if (err) *err = "image dimensions exceed addressable memory";
        return false;
    }
    rgba.assign(data, data + static_cast<size_t>(pixels * 4u));
    stbi_image_free(data);
    return true;
#else
    if (err) *err = "PNG support not compiled in (stb_image unavailable)";
    return false;
#endif
}
bool saveRGBA(const std::string& path, int w, int h,
              const std::vector<uint8_t>& rgba, std::string* err)
{
    if (w <= 0 || h <= 0 || w > INT_MAX / 4) {
        if (err) *err = "invalid image dimensions";
        return false;
    }
    const uint64_t pixels =
        static_cast<uint64_t>(w) * static_cast<uint64_t>(h);
    if (pixels > std::numeric_limits<size_t>::max() / 4u) {
        if (err) *err = "image dimensions exceed addressable memory";
        return false;
    }
    const size_t expectedBytes = static_cast<size_t>(pixels * 4u);
    if (rgba.size() != expectedBytes) {
        if (err) *err = "invalid image buffer size";
        return false;
    }
#ifdef AWS_HAVE_STB
    const std::string ext = lowerExt(path);
    int result = 0;
    if (ext == "bmp") {
        result = stbi_write_bmp(path.c_str(), w, h, 4, rgba.data());
    } else if (ext == "tga") {
        result = stbi_write_tga(path.c_str(), w, h, 4, rgba.data());
    } else {
        result = stbi_write_png(path.c_str(), w, h, 4, rgba.data(), w * 4);
    }
    if (!result) {
        if (err) *err = "stb_image_write failed";
        return false;
    }
    return true;
#else
    if (err) *err = "PNG support not compiled in";
    return false;
#endif
}
} 
