#include "gui/dff_editor.h"
#include "core/log.h"
#include "gui/widgets.h"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <unordered_set>
namespace ws::gui {
namespace {
constexpr float kSplitter = 6.0f;
std::string normalizedTextureName(std::string value)
{
    for (char& ch : value)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const size_t dot = value.find_last_of('.');
    if (dot != std::string::npos)
        value.resize(dot);
    return value;
}
}
void DffEditor::clearAttachedTextures()
{
    m_boundTextures.clear();
    m_textureStatus = "No textures attached";
}
bool DffEditor::attachTextureDictionary(
    const TxdFile& dictionary,
    const std::string& source)
{
    clearAttachedTextures();
    std::unordered_set<std::string> required;
    size_t materialCount = 0;
    for (const DffGeometry& geometry : m_clump.geometries) {
        for (const DffMaterial& material : geometry.materials) {
            if (material.textureName.empty())
                continue;
            ++materialCount;
            required.insert(normalizedTextureName(material.textureName));
        }
    }
    if (required.empty()) {
        m_textureStatus = "DFF has no named texture materials";
        Log::warn("DFF texture binding: model has no named texture materials");
        return false;
    }
    for (const TxdTexture& texture : dictionary.textures) {
        const std::string key = normalizedTextureName(texture.name);
        if (required.find(key) == required.end())
            continue;
        if (!texture.decoded || texture.width == 0 || texture.height == 0 ||
            texture.width > 8192 || texture.height > 8192)
            continue;
        const size_t pixels = static_cast<size_t>(texture.width) *
                              static_cast<size_t>(texture.height);
        if (pixels > (static_cast<size_t>(8192) * 8192) ||
            texture.rgba.size() != pixels * 4)
            continue;
        bool duplicate = false;
        for (const BoundTexture& bound : m_boundTextures) {
            if (normalizedTextureName(bound.name) == key) {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
            continue;
        BoundTexture binding;
        binding.name = texture.name;
        binding.gpu = std::make_unique<GLTexture>();
        binding.gpu->upload(static_cast<int>(texture.width),
                            static_cast<int>(texture.height),
                            texture.rgba.data());
        if (!binding.gpu->valid()) {
            Log::warn("DFF texture upload failed: %s", texture.name.c_str());
            continue;
        }
        m_boundTextures.push_back(std::move(binding));
    }
    size_t matchedMaterials = 0;
    for (const DffGeometry& geometry : m_clump.geometries) {
        for (const DffMaterial& material : geometry.materials) {
            if (material.textureName.empty())
                continue;
            const std::string key = normalizedTextureName(material.textureName);
            for (const BoundTexture& bound : m_boundTextures) {
                if (normalizedTextureName(bound.name) == key) {
                    ++matchedMaterials;
                    break;
                }
            }
        }
    }
    m_textureStatus = std::to_string(m_boundTextures.size()) +
        " textures bound to " + std::to_string(matchedMaterials) + "/" +
        std::to_string(materialCount) + " materials (" + source + ")";
    if (m_boundTextures.empty()) {
        Log::warn("DFF texture binding: no TXD textures matched model materials (%s)",
                  source.c_str());
        return false;
    }
    Log::info("DFF texture binding: %zu textures bound to %zu/%zu materials from %s",
              m_boundTextures.size(), matchedMaterials, materialCount,
              source.c_str());
    return true;
}
bool DffEditor::openFile(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        Log::error("DFF open failed: cannot read '%s'", path.c_str());
        return false;
    }
    std::vector<uint8_t> bytes(
        (std::istreambuf_iterator<char>(f)),
        std::istreambuf_iterator<char>());
    if (!openBytes(bytes, path))
        return false;
    return true;
}
bool DffEditor::openBytes(
    const std::vector<uint8_t>& bytes,
    const std::string& sourceName)
{
    std::string err;
    DffClump candidate;
    if (!loadDff(bytes, candidate, &err)) {
        Log::error("DFF parse failed (%s): %s",
                   sourceName.c_str(), err.c_str());
        return false;
    }
    clearAttachedTextures();
    m_clump = std::move(candidate);
    m_filePath = sourceName;
    m_mesh.frame(m_clump);
    m_distanceScale = 1.0f;
    m_selectedGeometry = m_clump.geometries.empty() ? -1 : 0;
    Log::info("DFF opened: %s", sourceName.c_str());
    return true;
}
void DffEditor::draw()
{
    if (m_clump.geometries.empty()) { drawEmptyState(); return; }
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float leftW = avail.x * m_hSplit.ratio - kSplitter * 0.5f;
    const float rightW = avail.x - leftW - kSplitter;
    ImGui::BeginChild("dff.left", ImVec2(leftW, avail.y), ImGuiChildFlags_Border);
    drawTree();
    ImGui::EndChild();
    ImGui::SameLine(0.0f, 0.0f);
    verticalSplitter("dff.split", m_hSplit, avail.x, avail.y, kSplitter);
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::BeginChild(
        "dff.right",
        ImVec2(rightW, avail.y),
        ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);
    {
        const ImVec2 inner = ImGui::GetContentRegionAvail();
        const float previewH = inner.y * m_vRight.ratio - kSplitter * 0.5f;
        ImGui::BeginChild(
            "dff.preview",
            ImVec2(0, previewH),
            ImGuiChildFlags_Border,
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse);
        drawPreview();
        ImGui::EndChild();
        horizontalSplitter("dff.split_right", m_vRight, inner.y, inner.x, kSplitter);
        ImGui::BeginChild("dff.meta", ImVec2(0, 0), ImGuiChildFlags_Border);
        drawMetadata();
        ImGui::EndChild();
    }
    ImGui::EndChild();
}
void DffEditor::drawEmptyState()
{
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    ImGui::SetCursorPos(ImVec2(avail.x * 0.5f - 160.0f, avail.y * 0.4f));
    ImGui::BeginGroup();
    ImGui::TextDisabled("No DFF loaded");
    ImGui::Spacing();
    if (ImGui::Button("Open DFF file...", ImVec2(240, 34))) {
        if (onRequestOpen) onRequestOpen();
    }
    ImGui::EndGroup();
}
void DffEditor::drawTree()
{
    paneHeader("Clump");
    ImGui::TextDisabled("%zu frames / %zu geometries", m_clump.frames.size(), m_clump.geometries.size());
    ImGui::Separator();
    ImGui::BeginChild("##dfftree", ImVec2(0, 0), ImGuiChildFlags_None);
    if (ImGui::TreeNodeEx("Frames", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (size_t i = 0; i < m_clump.frames.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::BulletText("%s (parent %d)", m_clump.frames[i].name.c_str(), m_clump.frames[i].parent);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNodeEx("Geometries", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (size_t i = 0; i < m_clump.geometries.size(); ++i) {
            const DffGeometry& g = m_clump.geometries[i];
            ImGui::PushID(static_cast<int>(i) + 10000);
            char label[128];
            std::snprintf(label, sizeof(label), "geom #%zu  (%u verts, %u tris)", i, g.numVertices, g.numTriangles);
            if (ImGui::Selectable(label, static_cast<int>(i) == m_selectedGeometry)) m_selectedGeometry = static_cast<int>(i);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    if (!m_clump.textureDependencies.empty()) {
        if (ImGui::TreeNodeEx("Texture references", ImGuiTreeNodeFlags_DefaultOpen)) {
            for (const auto& name : m_clump.textureDependencies) ImGui::BulletText("%s", name.c_str());
            ImGui::TreePop();
        }
    }
    ImGui::EndChild();
}
void DffEditor::drawPreview()
{
    paneHeader("Preview");
    if (ImGui::Button("Frame model")) {
        m_mesh.frame(m_clump);
        m_distanceScale = 1.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Add Texture")) {
        if (onRequestAddTexture)
            onRequestAddTexture();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Wireframe", &m_mesh.wireframe);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(180.0f);
    ImGui::SliderFloat("Distance", &m_distanceScale, 0.25f, 4.0f, "%.2fx");
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    SoftMeshView view = m_mesh;
    view.distance *= m_distanceScale;
    std::vector<DffTextureView> textureViews;
    textureViews.reserve(m_boundTextures.size());
    for (const BoundTexture& bound : m_boundTextures) {
        if (bound.gpu && bound.gpu->valid())
            textureViews.push_back({bound.name, bound.gpu->imguiId()});
    }
    view.draw(dl, origin, avail, m_clump, textureViews);
    dl->AddText(ImVec2(origin.x + 8.0f, origin.y + 8.0f),
                IM_COL32(190, 198, 210, 230),
                m_textureStatus.c_str());
    ImGui::InvisibleButton("##dffview", avail);
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        const ImVec2 d = ImGui::GetIO().MouseDelta;
        m_mesh.yaw -= d.x * 0.01f;
        m_mesh.pitch = std::min(1.4f, std::max(-1.4f, m_mesh.pitch + d.y * 0.01f));
    }
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f)
        m_mesh.distance *= (1.0f - ImGui::GetIO().MouseWheel * 0.12f);
}
void DffEditor::drawMetadata()
{
    paneHeader("Geometry data");
    ImGui::BeginChild("##dffmeta", ImVec2(0, 0), ImGuiChildFlags_None);
    keyValue("Frames", "%zu", m_clump.frames.size());
    keyValue("Geometries", "%zu", m_clump.geometries.size());
    keyValue("Vertices", "%zu", m_clump.totalVertices());
    keyValue("Triangles", "%zu", m_clump.totalTriangles());
    keyValue("Atomics", "%u", m_clump.numAtomics);
    keyValue("Library id", "0x%08X", m_clump.libraryId);
    keyValue("File size", "%s", formatBytes(m_clump.fileBytes).c_str());
    if (m_selectedGeometry >= 0 && m_selectedGeometry < static_cast<int>(m_clump.geometries.size())) {
        const DffGeometry& g = m_clump.geometries[static_cast<size_t>(m_selectedGeometry)];
        ImGui::Separator();
        ImGui::TextDisabled("Selected geometry #%d", m_selectedGeometry);
        keyValue("Flags", "0x%04X", g.flags);
        keyValue("UV layers", "%u", g.numUVLayers);
        keyValue("Bounding radius", "%.3f", g.bsRadius);
        keyValue("Materials", "%zu", g.materials.size());
        for (size_t i = 0; i < g.materials.size(); ++i) {
            const DffMaterial& m = g.materials[i];
            ImGui::BulletText("#%zu  %s  color 0x%08X", i,
                              m.textureName.empty() ? "(untextured)" : m.textureName.c_str(),
                              m.color);
        }
    }
    ImGui::EndChild();
}
} 
