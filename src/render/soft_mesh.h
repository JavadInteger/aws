#pragma once
#include "imgui.h"
#include "formats/dff.h"
#include <string>
#include <vector>
namespace ws {
struct DffTextureView {
    std::string name;
    ImTextureID id{};
};
struct SoftMeshView {
    float yaw = 0.9f;
    float pitch = 0.35f;
    float distance = 3.2f;
    bool wireframe = false;
    bool showGrid = true;
    float lightDir[3] = {0.45f, 0.72f, 0.53f};
    size_t triangleBudget = 120000;
    void reset();
    void frame(const DffClump& clump);
    size_t draw(ImDrawList* dl, const ImVec2& pos, const ImVec2& size,
                const DffClump& clump,
                const std::vector<DffTextureView>& textures = {});
};
} 
