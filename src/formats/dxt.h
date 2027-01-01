#pragma once
#include <cstdint>
#include <vector>
namespace ws::dxt {
bool decodeDXT1(const uint8_t* src, size_t srcSize, int width, int height,
                std::vector<uint8_t>& rgba);
bool decodeDXT3(const uint8_t* src, size_t srcSize, int width, int height,
                std::vector<uint8_t>& rgba);
bool decodeDXT5(const uint8_t* src, size_t srcSize, int width, int height,
                std::vector<uint8_t>& rgba);
} 
