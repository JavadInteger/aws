#pragma once
#include "imgui.h"
#include <cstdint>
#include <cstddef>
#include <string>
namespace ws::gui {
void paneHeader(const char* title, const char* subtitle = nullptr);
void keyValue(const char* key, const char* fmt, ...);
void helpMarker(const char* text);
void drawHexDump(const uint8_t* data, size_t size, size_t maxBytes = 4096);
void drawCheckerboard(ImDrawList* dl, const ImVec2& a, const ImVec2& b, float cell = 12.0f);
std::string formatBytes(uint64_t bytes);
const char* assetKind(const std::string& fileName);
} 
