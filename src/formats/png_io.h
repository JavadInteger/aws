#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace ws::png {
bool loadRGBA(const std::string& path, int& w, int& h,
              std::vector<uint8_t>& rgba, std::string* err);
bool saveRGBA(const std::string& path, int w, int h,
              const std::vector<uint8_t>& rgba, std::string* err);
} 
