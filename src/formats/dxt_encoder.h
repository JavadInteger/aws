#pragma once
#include <cstdint>
#include <vector>
namespace ws::dxt {
std::vector<uint8_t> compressDXT1(const uint8_t* rgba, int w, int h);
std::vector<uint8_t> compressDXT5(const uint8_t* rgba, int w, int h);
} 
