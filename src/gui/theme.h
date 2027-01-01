#pragma once
#include "imgui.h"
namespace ws::gui {
void applyTheme();
void drawAccentBar(ImDrawList* dl, const ImVec2& pos, float height, float width = 3.0f);
ImU32 accentU32(float alpha = 1.0f);
ImVec4 accentVec4(float alpha = 1.0f);
ImU32 panelBorderU32();
ImU32 typeColorU32(const char* kind);
} 
