#pragma once
#include "imgui.h"
#include <algorithm>
namespace ws::gui {
struct Split {
    float ratio = 0.5f;
    float minRatio = 0.25f;
    float maxRatio = 0.95f;
    Split() = default;
    Split(float r, float mn, float mx) : ratio(r), minRatio(mn), maxRatio(mx) {}
    void clamp() { ratio = std::min(maxRatio, std::max(minRatio, ratio)); }
};
inline bool verticalSplitter(const char* id, Split& s,
                             float totalWidth, float height,
                             float thickness = 8.0f)
{
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
    ImGui::InvisibleButton(id, ImVec2(thickness, height));
    const bool hovered = ImGui::IsItemHovered();
    const bool active  = ImGui::IsItemActive();
    if (hovered || active) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    const ImVec2 mn = ImGui::GetItemRectMin();
    const ImVec2 mx = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float midX = mn.x + thickness * 0.5f;
    dl->AddRectFilled(ImVec2(midX - 0.5f, mn.y + 4.0f),
                      ImVec2(midX + 0.5f, mx.y - 4.0f),
                      active ? IM_COL32(90, 122, 255, 255)
                             : (hovered ? IM_COL32(255, 255, 255, 60)
                                        : IM_COL32(255, 255, 255, 22)),
                      1.0f);
    const float cy = (mn.y + mx.y) * 0.5f;
    for (int i = -2; i <= 2; ++i) {
        dl->AddCircleFilled(ImVec2(midX, cy + i * 6.0f),
                            active ? 2.5f : (hovered ? 2.0f : 1.5f),
                            active ? IM_COL32(90, 122, 255, 255)
                                   : (hovered ? IM_COL32(220, 230, 245, 230)
                                              : IM_COL32(200, 210, 230, 110)));
    }
    bool changed = false;
    if (active && totalWidth > 1.0f) {
        s.ratio += ImGui::GetIO().MouseDelta.x / totalWidth;
        s.clamp();
        changed = true;
    }
    ImGui::PopStyleColor(3);
    return changed;
}
inline bool horizontalSplitter(const char* id, Split& s,
                               float totalHeight, float width,
                               float thickness = 8.0f)
{
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
    ImGui::InvisibleButton(id, ImVec2(width, thickness));
    const bool hovered = ImGui::IsItemHovered();
    const bool active  = ImGui::IsItemActive();
    if (hovered || active) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    const ImVec2 mn = ImGui::GetItemRectMin();
    const ImVec2 mx = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float midY = mn.y + thickness * 0.5f;
    dl->AddRectFilled(ImVec2(mn.x + 4.0f, midY - 0.5f),
                      ImVec2(mx.x - 4.0f, midY + 0.5f),
                      active ? IM_COL32(90, 122, 255, 255)
                             : (hovered ? IM_COL32(255, 255, 255, 60)
                                        : IM_COL32(255, 255, 255, 22)),
                      1.0f);
    const float cx = (mn.x + mx.x) * 0.5f;
    for (int i = -2; i <= 2; ++i) {
        dl->AddCircleFilled(ImVec2(cx + i * 6.0f, midY),
                            active ? 2.5f : (hovered ? 2.0f : 1.5f),
                            active ? IM_COL32(90, 122, 255, 255)
                                   : (hovered ? IM_COL32(220, 230, 245, 230)
                                              : IM_COL32(200, 210, 230, 110)));
    }
    bool changed = false;
    if (active && totalHeight > 1.0f) {
        s.ratio += ImGui::GetIO().MouseDelta.y / totalHeight;
        s.clamp();
        changed = true;
    }
    ImGui::PopStyleColor(3);
    return changed;
}
} 
