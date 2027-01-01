#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace ws::resample {
enum class Algorithm : int {
    Nearest = 0,
    Bilinear,
    Bicubic,
    CatmullRom,
    MitchellNetravali,
    Lanczos2,
    Lanczos3,
    Lanczos4,
    Area,
    Gaussian,
    Scale2x,
    Scale3x,
    EDI2x
};
bool resize(
    const std::vector<uint8_t>& input,
    int inputW,
    int inputH,
    int outputW,
    int outputH,
    Algorithm algorithm,
    bool alphaAware,
    std::vector<uint8_t>& output,
    std::string* error = nullptr);
const char* name(Algorithm algorithm);
} 
