#include "gui/img_editor.h"
#include "core/aws_file_integrity.h"
#include "core/log.h"
#include "gui/theme.h"
#include "gui/widgets.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <fstream>
#include <iterator>
namespace ws::gui {
namespace {
constexpr float kSplitter = 6.0f;
bool icontains(const std::string& haystack, const std::string& needle)
{
    if (needle.empty()) return true;
    if (needle.size() > haystack.size()) return false;
    auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
                          [](char a, char b) {
                              return std::tolower(static_cast<unsigned char>(a)) ==
                                     std::tolower(static_cast<unsigned char>(b));
                          });
    return it != haystack.end();
}
}
ImgEditor::ImgEditor() { m_mesh.triangleBudget = 120000; }
void ImgEditor::shutdown()
{
    m_previewTex.destroy();
    m_uploadedEntry = -1;
    m_uploadedTexture = -1;
}
bool ImgEditor::openArchive(const std::string& path)
{
    m_lastError.clear();
    std::string err;
    if (!m_archive.open(path, &err)) {
        m_lastError = err;
        Log::error("IMG open failed: %s", err.c_str());
        return false;
    }
    m_lastLoadedPath = path;
    m_selected = -1;
    m_filtered.clear();
    m_filterApplied.clear();
    m_filterBuf[0] = '\0';
    m_previewKind = PreviewKind::None;
    m_previewTxd.textures.clear();
    m_previewDff = DffClump{};
    m_previewTex.destroy();
    m_deps.clear();
    m_depFound.clear();
    rebuildFilter();
    if (!m_filtered.empty())
        selectEntry(m_filtered.front());
    return true;
}
bool ImgEditor::readEntryData(
    int index,
    std::string& entryName,
    std::vector<uint8_t>& bytes,
    std::string* error) const
{
    if (index < 0 || index >= static_cast<int>(m_archive.entries().size())) {
        if (error)
            *error = "IMG entry index is out of range";
        return false;
    }
    entryName = m_archive.entries()[static_cast<size_t>(index)].name;
    return m_archive.readEntry(static_cast<size_t>(index), bytes, error);
}
int ImgEditor::findEntry(const std::string& name) const
{
    return m_archive.findEntry(name);
}
void ImgEditor::rebuildFilter()
{
    m_filtered.clear();
    const std::string needle(m_filterBuf);
    m_filterApplied = needle;
    const auto& entries = m_archive.entries();
    m_filtered.reserve(entries.size());
    for (size_t i = 0; i < entries.size(); ++i)
        if (needle.empty() || icontains(entries[i].name, needle))
            m_filtered.push_back(static_cast<int>(i));
}
void ImgEditor::selectEntry(int index)
{
    if (index == m_selected) return;
    m_selected = index;
    m_textureZoom = 1.0f;
    m_texturePanX = 0.0f;
    m_texturePanY = 0.0f;
    loadPreviewFor(index);
}
void ImgEditor::loadPreviewFor(int index)
{
    m_previewKind = PreviewKind::None;
    m_previewTxd.textures.clear();
    m_previewDff = DffClump{};
    m_previewBytes.clear();
    m_previewTex.destroy();
    m_uploadedEntry = -1;
    m_uploadedTexture = -1;
    m_previewError.clear();
    m_deps.clear(); m_depFound.clear();
    m_textureIndex = 0;
    if (index < 0 || index >= static_cast<int>(m_archive.entries().size())) return;
    std::string err;
    if (!m_archive.readEntry(static_cast<size_t>(index), m_previewBytes, &err)) {
        m_previewError = err;
        Log::error("read entry failed: %s", err.c_str());
        m_previewKind = PreviewKind::Hex;
        return;
    }
    const ImgEntry& entry = m_archive.entries()[index];
    const std::string kind = assetKind(entry.name);
    if (kind == "TXD") {
        if (m_previewTxd.load(m_previewBytes, &err)) {
            m_previewKind = PreviewKind::Image;
            if (m_previewTxd.textures.empty())
                m_previewError = "TXD dictionary contains no textures.";
            else {
                for (auto& texture : m_previewTxd.textures) {
                    if (!texture.decoded) {
                        std::string decodeError;
                        if (!texture.decode(&decodeError) && m_previewError.empty())
                            m_previewError = texture.name + ": " + decodeError;
                    }
                }
            }
        } else {
            m_previewError = err;
            Log::warn("%s: %s", entry.name.c_str(), err.c_str());
            m_previewKind = PreviewKind::Hex;
        }
    } else if (kind == "DFF") {
        if (loadDff(m_previewBytes, m_previewDff, &err)) {
            m_previewKind = PreviewKind::Mesh;
            m_mesh.frame(m_previewDff);
            m_deps = m_previewDff.textureDependencies;
            m_depFound.assign(m_deps.size(), false);
            for (size_t d = 0; d < m_deps.size(); ++d) {
                const int found = m_archive.findEntry(m_deps[d] + ".txd");
                m_depFound[d] = found >= 0;
            }
        } else {
            m_previewError = err;
            Log::warn("%s: %s", entry.name.c_str(), err.c_str());
            m_previewKind = PreviewKind::Hex;
        }
    } else if (kind == "TXT" || kind == "IDE" || kind == "IPL" || kind == "GXT") {
        m_previewKind = PreviewKind::Text;
    } else {
        m_previewKind = PreviewKind::Hex;
    }
}
void ImgEditor::draw()
{
    if (!m_archive.isOpen()) { drawEmptyState(); return; }
    drawErrorBanner();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float leftW = avail.x * m_hSplit.ratio - kSplitter * 0.5f;
    const float rightW = avail.x - leftW - kSplitter;
    ImGui::BeginChild("img.left", ImVec2(leftW, avail.y), ImGuiChildFlags_None);
    {
        const ImVec2 inner = ImGui::GetContentRegionAvail();
        const float itemsH = inner.y * m_vLeft.ratio - kSplitter * 0.5f;
        ImGui::BeginChild("img.items", ImVec2(0, itemsH), ImGuiChildFlags_Border);
        drawItemList();
        ImGui::EndChild();
        horizontalSplitter("img.split_left", m_vLeft, inner.y, inner.x, kSplitter);
        ImGui::BeginChild("img.meta", ImVec2(0, 0), ImGuiChildFlags_Border);
        drawMetadata();
        ImGui::EndChild();
    }
    ImGui::EndChild();
    ImGui::SameLine(0.0f, 0.0f);
    verticalSplitter("img.split_main", m_hSplit, avail.x, avail.y, kSplitter);
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::BeginChild(
        "img.right",
        ImVec2(rightW, avail.y),
        ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);
    {
        const ImVec2 inner = ImGui::GetContentRegionAvail();
        const float previewH = inner.y * m_vPreview.ratio - kSplitter * 0.5f;
        ImGui::BeginChild(
            "img.preview",
            ImVec2(0, previewH),
            ImGuiChildFlags_Border,
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse
        );
        drawPreview();
        ImGui::EndChild();
        horizontalSplitter("img.split_right1", m_vPreview, inner.y, inner.x, kSplitter);
        const float depsH = inner.y * m_vDeps.ratio - kSplitter * 0.5f;
        ImGui::BeginChild("img.deps", ImVec2(0, depsH), ImGuiChildFlags_Border);
        drawDependencies();
        ImGui::EndChild();
        horizontalSplitter("img.split_right2", m_vDeps, inner.y, inner.x, kSplitter);
        ImGui::BeginChild("img.log", ImVec2(0, 0), ImGuiChildFlags_Border);
        drawLogPanel();
        ImGui::EndChild();
    }
    ImGui::EndChild();
}
void ImgEditor::drawErrorBanner()
{
    if (m_lastError.empty()) return;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.30f, 0.10f, 0.12f, 0.55f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.85f, 0.30f, 0.35f, 0.65f));
    ImGui::BeginChild("##imgerror", ImVec2(0, 42), true);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.82f, 0.82f, 1.0f));
    ImGui::TextUnformatted("Could not open archive:");
    ImGui::SameLine();
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.95f, 0.98f, 1.0f));
    ImGui::TextUnformatted(m_lastError.c_str());
    ImGui::PopStyleColor();
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
}
void ImgEditor::drawEmptyState()
{
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    ImGui::SetCursorPos(ImVec2(avail.x * 0.5f - 220.0f, avail.y * 0.35f));
    ImGui::BeginGroup();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.94f, 0.98f, 1.0f));
    ImGui::SetWindowFontScale(1.25f);
    ImGui::TextUnformatted("IMG workspace");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.58f, 0.66f, 1.0f));
    ImGui::TextUnformatted("Open a San Andreas IMG archive (gta3.img, player.img, ...)");
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.353f, 0.478f, 1.000f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.353f, 0.478f, 1.000f, 1.0f));
    if (ImGui::Button("  Open IMG archive...  ", ImVec2(260, 38))) {
        if (onRequestOpen) onRequestOpen();
    }
    ImGui::PopStyleColor(2);
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.42f, 0.45f, 0.52f, 1.0f));
    ImGui::TextUnformatted("Tip: use the File menu or press Ctrl+I");
    ImGui::PopStyleColor();
    ImGui::EndGroup();
}
void ImgEditor::refreshAfterMutation(int preferredIndex)
{
    m_selected = -1;
    m_previewKind = PreviewKind::None;
    m_previewBytes.clear();
    m_previewTxd.textures.clear();
    m_previewDff = DffClump{};
    m_previewTex.destroy();
    m_uploadedEntry = -1;
    m_uploadedTexture = -1;
    rebuildFilter();
    if (!m_filtered.empty()) {
        int target = std::max(0, std::min(
            preferredIndex, static_cast<int>(m_archive.entries().size()) - 1));
        auto it = std::find(m_filtered.begin(), m_filtered.end(), target);
        if (it == m_filtered.end())
            target = m_filtered.front();
        selectEntry(target);
    }
}
void ImgEditor::requestAddEntry()
{
    if (!onRequestFile) {
        m_lastError = "File picker is not connected";
        return;
    }
    onRequestFile("Add file to IMG archive",
        {"dff", "txd", "col", "ifp", "dat", "ide", "ipl", "gxt", "txt"},
        [this](const std::string& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in) {
                m_lastError = "Cannot read selected file";
                return;
            }
            std::vector<uint8_t> bytes(
                (std::istreambuf_iterator<char>(in)),
                std::istreambuf_iterator<char>());
            const size_t slash = path.find_last_of("/\\");
            std::string name = slash == std::string::npos
                ? path : path.substr(slash + 1);
            if (name.size() > 24) {
                m_lastError = "IMG entry names are limited to 24 bytes";
                return;
            }
            std::string err;
            if (!m_archive.addEntry(name, bytes, &err)) {
                m_lastError = err;
                Log::error("IMG add failed: %s", err.c_str());
                return;
            }
            m_lastError.clear();
            refreshAfterMutation(
                static_cast<int>(m_archive.entries().size()) - 1);
            Log::info("IMG entry added: %s (%zu bytes)",
                      name.c_str(), bytes.size());
        });
}
void ImgEditor::requestReplaceEntry()
{
    if (!onRequestFile || m_selected < 0)
        return;
    const int target = m_selected;
    onRequestFile("Replace IMG entry payload",
        {"dff", "txd", "col", "ifp", "dat", "ide", "ipl", "gxt", "txt"},
        [this, target](const std::string& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in) {
                m_lastError = "Cannot read selected replacement file";
                return;
            }
            std::vector<uint8_t> bytes(
                (std::istreambuf_iterator<char>(in)),
                std::istreambuf_iterator<char>());
            std::string err;
            if (!m_archive.replaceEntry(
                    static_cast<size_t>(target), bytes, &err)) {
                m_lastError = err;
                Log::error("IMG replace failed: %s", err.c_str());
                return;
            }
            m_lastError.clear();
            refreshAfterMutation(target);
            Log::info("IMG entry replaced: %s (%zu bytes)",
                m_archive.entries()[static_cast<size_t>(target)].name.c_str(),
                bytes.size());
        });
}
void ImgEditor::requestExportEntry(int index)
{
    if (!m_archive.isOpen() ||
        index < 0 ||
        index >= static_cast<int>(m_archive.entries().size())) {
        m_lastError = "Invalid IMG entry selected for export";
        return;
    }
    if (!onRequestSaveFile) {
        m_lastError = "Save As file picker is not connected";
        return;
    }
    const std::string suggested =
        m_archive.entries()[static_cast<size_t>(index)].name;
    const size_t dot = suggested.find_last_of('.');
    std::vector<std::string> extensions;
    if (dot != std::string::npos && dot + 1 < suggested.size())
        extensions.push_back(suggested.substr(dot + 1));
    onRequestSaveFile(
        "Export IMG entry",
        suggested,
        extensions,
        [this, index](const std::string& path) {
            if (!m_archive.isOpen() ||
                index < 0 ||
                index >= static_cast<int>(m_archive.entries().size()))
                return;
            std::string error;
            if (!m_archive.extractEntry(
                    static_cast<size_t>(index), path, &error)) {
                m_lastError = error;
                Log::error("IMG export failed: %s", error.c_str());
                return;
            }
            m_lastError.clear();
            Log::info("IMG entry exported: %s", path.c_str());
        });
}
void ImgEditor::drawItemList()
{
    paneHeader("Items", m_archive.fileName().c_str());
    ImGui::TextDisabled("%s", m_archive.dirty()
        ? "Unsaved archive changes"
        : "Archive unchanged");
    if (ImGui::Button("Add")) requestAddEntry();
    ImGui::SameLine();
    ImGui::BeginDisabled(m_selected < 0);
    if (ImGui::Button("Replace")) requestReplaceEntry();
    ImGui::SameLine();
    if (ImGui::Button("Rename")) {
        if (m_selected >= 0) {
            std::snprintf(m_renameBuffer, sizeof(m_renameBuffer), "%s",
                m_archive.entries()[static_cast<size_t>(m_selected)].name.c_str());
            ImGui::OpenPopup("Rename IMG entry");
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove")) ImGui::OpenPopup("Remove IMG entry?");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Save IMG")) {
        const std::string savePath = m_archive.path();
        if (savePath.empty()) {
            m_lastError = "IMG save rejected: archive path is empty";
            Log::error("%s", m_lastError.c_str());
        } else {
            std::string backupError;
            if (!integrity::backupBeforeSave(savePath, &backupError)) {
                m_lastError = "IMG backup failed: " + backupError;
                Log::error("%s", m_lastError.c_str());
            } else {
                std::string saveError;
                if (!m_archive.save(&saveError)) {
                    m_lastError = saveError;
                    Log::error("IMG save failed: %s", saveError.c_str());
                } else {
                    std::string metadataError;
                    if (!integrity::recordSaved(
                            savePath,
                            &metadataError)) {
                        m_lastError =
                            "IMG saved, but AWS metadata update failed: " +
                            metadataError;
                        Log::error("%s", m_lastError.c_str());
                    } else {
                        m_lastError.clear();
                        Log::info(
                            "IMG saved with AWSBK and updated AWSMETA: %s",
                            savePath.c_str());
                    }
                    m_lastLoadedPath = savePath;
                    refreshAfterMutation(m_selected);
                }
            }
        }
    }
    if (ImGui::BeginPopupModal("Rename IMG entry", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("New name", m_renameBuffer, sizeof(m_renameBuffer));
        if (ImGui::Button("Rename", ImVec2(110, 0))) {
            std::string renameError;
            if (m_selected >= 0 &&
                m_archive.renameEntry(static_cast<size_t>(m_selected),
                                      m_renameBuffer, &renameError)) {
                m_lastError.clear();
                refreshAfterMutation(m_selected);
                ImGui::CloseCurrentPopup();
            } else {
                m_lastError = renameError;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Remove IMG entry?", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Remove the selected entry from this archive?");
        if (ImGui::Button("Remove", ImVec2(110, 0))) {
            std::string removeError;
            if (m_selected >= 0 &&
                m_archive.removeEntry(static_cast<size_t>(m_selected),
                                      &removeError)) {
                m_lastError.clear();
                refreshAfterMutation(std::max(0, m_selected - 1));
                ImGui::CloseCurrentPopup();
            } else {
                m_lastError = removeError;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::Separator();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##imgfilter", "Filter by name...", m_filterBuf, sizeof(m_filterBuf))) rebuildFilter();
    ImGui::TextDisabled("%zu / %zu entries", m_filtered.size(), m_archive.entries().size());
    ImGui::Spacing();
    ImGui::BeginChild("img.list.scroll", ImVec2(0, 0), ImGuiChildFlags_None);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(m_filtered.size()));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const int idx = m_filtered[static_cast<size_t>(row)];
            const ImgEntry& e = m_archive.entries()[static_cast<size_t>(idx)];
            ImGui::PushID(idx);
            char label[256];
            std::snprintf(label, sizeof(label), "%-24s  %-6s  %s", e.name.c_str(),
                          assetKind(e.name), formatBytes(e.byteSize()).c_str());
            if (ImGui::Selectable(label, idx == m_selected)) selectEntry(idx);
            if (ImGui::BeginPopupContextItem("##ctx")) {
                const std::string ext = [&]() {
                    const size_t dot = e.name.find_last_of('.');
                    if (dot == std::string::npos) return std::string{};
                    std::string value = e.name.substr(dot + 1);
                    for (char& ch : value)
                        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    return value;
                }();
                const bool previewable = ext == "dff" || ext == "txd";
                if (ImGui::MenuItem("Full Preview", nullptr, false, previewable)) {
                    std::vector<uint8_t> bytes;
                    std::string error;
                    if (m_archive.readEntry(static_cast<size_t>(idx), bytes, &error)) {
                        if (onRequestFullPreview)
                            onRequestFullPreview(e.name, bytes);
                    } else {
                        m_lastError = error;
                    }
                }
                if (ImGui::MenuItem("Export..."))
                    requestExportEntry(idx);
                if (ImGui::MenuItem("Copy name")) ImGui::SetClipboardText(e.name.c_str());
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}
void ImgEditor::drawMetadata()
{
    paneHeader("Metadata");
    if (m_selected < 0) { ImGui::TextDisabled("Select an entry to inspect it."); return; }
    const ImgEntry& e = m_archive.entries()[static_cast<size_t>(m_selected)];
    keyValue("Name", "%s", e.name.c_str());
    keyValue("Kind", "%s", assetKind(e.name));
    keyValue("Offset", "sector %u (0x%llX)", e.offsetSectors,
             static_cast<unsigned long long>(e.offsetSectors) * 2048ull);
    keyValue("Size", "%s (%u sectors)", formatBytes(e.byteSize()).c_str(), e.sizeSectors);
    keyValue("Streaming", "%u sectors", e.streamingSectors);
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    if (m_previewKind == PreviewKind::Image && !m_previewTxd.textures.empty()) {
        keyValue("Textures", "%zu", m_previewTxd.textures.size());
        keyValue("Device id", "%u", m_previewTxd.deviceId);
        const TxdTexture& t = m_previewTxd.textures[0];
        keyValue("First", "%s  %ux%u  %s", t.name.c_str(), t.width, t.height, txdFormatName(t.format));
    } else if (m_previewKind == PreviewKind::Mesh) {
        keyValue("Frames", "%zu", m_previewDff.frames.size());
        keyValue("Geometries", "%zu", m_previewDff.geometries.size());
        keyValue("Vertices", "%zu", m_previewDff.totalVertices());
        keyValue("Triangles", "%zu", m_previewDff.totalTriangles());
        size_t materials = 0;
        for (const auto& g : m_previewDff.geometries) materials += g.materials.size();
        keyValue("Materials", "%zu", materials);
        keyValue("Library", "0x%08X", m_previewDff.libraryId);
        if (!m_previewDff.geometries.empty()) {
            const auto& g0 = m_previewDff.geometries[0];
            keyValue("Geom 0", "flags 0x%04X, UV layers %u", g0.flags, g0.numUVLayers);
            keyValue("Bounding sphere", "r=%.3f", g0.bsRadius);
        }
    } else {
        keyValue("Raw size", "%zu bytes", m_previewBytes.size());
    }
}
void ImgEditor::drawPreview()
{
    paneHeader("Live preview");
    if (m_selected < 0) { ImGui::TextDisabled("Nothing selected."); return; }
    if (!m_previewError.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(1.0f, 0.68f, 0.30f, 1.0f), "%s", m_previewError.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Separator();
    }
    switch (m_previewKind) {
    case PreviewKind::Mesh: {
        if (ImGui::Button("Reset view")) m_mesh.frame(m_previewDff);
        ImGui::SameLine();
        ImGui::Checkbox("Wireframe", &m_mesh.wireframe);
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        m_mesh.draw(dl, origin, avail, m_previewDff);
        ImGui::InvisibleButton("##meshview", avail);
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            const ImVec2 d = ImGui::GetIO().MouseDelta;
            m_mesh.yaw -= d.x * 0.01f;
            m_mesh.pitch = std::min(1.4f, std::max(-1.4f, m_mesh.pitch + d.y * 0.01f));
        }
        if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f)
            m_mesh.distance *= (1.0f - ImGui::GetIO().MouseWheel * 0.12f);
        break;
    }
    case PreviewKind::Image: {
        if (m_previewTxd.textures.empty()) { ImGui::TextDisabled("No textures."); break; }
        m_textureIndex = std::max(
            0,
            std::min(
                m_textureIndex,
                static_cast<int>(m_previewTxd.textures.size()) - 1
            )
        );
        const std::string currentTextureName =
            m_previewTxd.textures[static_cast<size_t>(m_textureIndex)].name;
        ImGui::SetNextItemWidth(220.0f);
        if (ImGui::BeginCombo("##texcombo", currentTextureName.c_str())) {
            for (int i = 0; i < static_cast<int>(m_previewTxd.textures.size()); ++i) {
                const bool sel = (i == m_textureIndex);
                if (ImGui::Selectable(
                        m_previewTxd.textures[static_cast<size_t>(i)].name.c_str(),
                        sel)) {
                    m_textureIndex = i;
                    m_textureZoom = 1.0f;
                    m_texturePanX = 0.0f;
                    m_texturePanY = 0.0f;
                }
            }
            ImGui::EndCombo();
        }
        const TxdTexture& t =
            m_previewTxd.textures[static_cast<size_t>(m_textureIndex)];
        ImGui::SameLine();
        ImGui::SetNextItemWidth(160.0f);
        ImGui::SliderFloat("##zoom", &m_textureZoom, 0.05f, 16.0f, "%.2fx");
        ImGui::SameLine();
        if (ImGui::SmallButton("Fit")) {
            m_textureZoom = 1.0f;
            m_texturePanX = 0.0f;
            m_texturePanY = 0.0f;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Reset")) {
            m_textureZoom = 1.0f;
            m_texturePanX = 0.0f;
            m_texturePanY = 0.0f;
        }
        ImGui::SameLine();
        ImGui::Checkbox("Checker", &m_showTextureChecker);
        if (!t.decoded) {
            ImGui::TextDisabled("Texture could not be decoded.");
            if (!m_previewError.empty()) ImGui::TextWrapped("%s", m_previewError.c_str());
            break;
        }
        const uint64_t expectedBytes = static_cast<uint64_t>(t.width) *
                                       static_cast<uint64_t>(t.height) * 4ull;
        if (t.width == 0 || t.height == 0 ||
            expectedBytes > static_cast<uint64_t>(SIZE_MAX) ||
            t.rgba.size() != static_cast<size_t>(expectedBytes)) {
            ImGui::TextWrapped("Invalid decoded RGBA buffer (%u x %u, %zu bytes).",
                               t.width, t.height, t.rgba.size());
            break;
        }
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        if (avail.x <= 1.0f || avail.y <= 1.0f) {
            ImGui::TextDisabled("Preview area is too small.");
            break;
        }
        if (m_uploadedEntry != m_selected || m_uploadedTexture != m_textureIndex ||
            m_previewTex.width() != static_cast<int>(t.width) ||
            m_previewTex.height() != static_cast<int>(t.height) ||
            !m_previewTex.valid()) {
            m_previewTex.upload(static_cast<int>(t.width),
                                static_cast<int>(t.height), t.rgba.data());
            if (m_previewTex.valid() &&
                m_previewTex.width() == static_cast<int>(t.width) &&
                m_previewTex.height() == static_cast<int>(t.height)) {
                m_uploadedEntry = m_selected;
                m_uploadedTexture = m_textureIndex;
            } else {
                m_uploadedEntry = -1;
                m_uploadedTexture = -1;
                ImGui::TextWrapped("OpenGL texture upload failed. Check the application log and graphics context.");
                break;
            }
        }
        const ImVec2 viewportOrigin = ImGui::GetCursorScreenPos();
        if (m_showTextureChecker) {
            drawCheckerboard(
                ImGui::GetWindowDrawList(),
                viewportOrigin,
                ImVec2(
                    viewportOrigin.x + avail.x,
                    viewportOrigin.y + avail.y
                )
            );
        }
        ImGui::InvisibleButton("##imageviewport", avail);
        const bool viewportHovered = ImGui::IsItemHovered();
        const bool viewportActive = ImGui::IsItemActive();
        if (viewportHovered && ImGui::GetIO().MouseWheel != 0.0f) {
            const float wheel = ImGui::GetIO().MouseWheel;
            m_textureZoom *= std::pow(1.15f, wheel);
            m_textureZoom = std::max(
                0.05f,
                std::min(16.0f, m_textureZoom)
            );
        }
        if (viewportActive &&
            ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            m_texturePanX += delta.x;
            m_texturePanY += delta.y;
        }
        const float scale = std::min(
            avail.x / static_cast<float>(t.width),
            avail.y / static_cast<float>(t.height)
        );
        if (scale <= 0.0f || !std::isfinite(scale)) {
            ImGui::TextDisabled("Invalid preview scale.");
            break;
        }
        const float zoom = std::max(
            0.05f,
            std::min(16.0f, m_textureZoom)
        );
        const ImVec2 imageSize(
            static_cast<float>(t.width) * scale * zoom,
            static_cast<float>(t.height) * scale * zoom
        );
        const ImVec2 imagePos(
            viewportOrigin.x +
                (avail.x - imageSize.x) * 0.5f +
                m_texturePanX,
            viewportOrigin.y +
                (avail.y - imageSize.y) * 0.5f +
                m_texturePanY
        );
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->PushClipRect(
            viewportOrigin,
            ImVec2(
                viewportOrigin.x + avail.x,
                viewportOrigin.y + avail.y
            ),
            true
        );
        drawList->AddImage(
            m_previewTex.imguiId(),
            imagePos,
            ImVec2(
                imagePos.x + imageSize.x,
                imagePos.y + imageSize.y
            )
        );
        drawList->PopClipRect();
        break;
    }
    case PreviewKind::Text: {
        std::string text(m_previewBytes.begin(),
                         m_previewBytes.begin() + std::min<size_t>(m_previewBytes.size(), 64 * 1024));
        ImGui::BeginChild("##textpreview", ImVec2(0, 0), ImGuiChildFlags_None);
        ImGui::TextUnformatted(text.c_str());
        ImGui::EndChild();
        break;
    }
    case PreviewKind::Hex:
    default: {
        ImGui::BeginChild("##hexpreview", ImVec2(0, 0), ImGuiChildFlags_None);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
        drawHexDump(m_previewBytes.data(), m_previewBytes.size(), 16 * 512);
        ImGui::PopStyleVar();
        ImGui::EndChild();
        break;
    }
    }
}
void ImgEditor::drawDependencies()
{
    paneHeader("Dependencies");
    if (m_previewKind != PreviewKind::Mesh || m_deps.empty()) {
        ImGui::TextDisabled("No texture references for this entry.");
        return;
    }
    ImGui::TextDisabled("Referenced textures (%zu)", m_deps.size());
    ImGui::Spacing();
    ImGui::BeginChild("##deplist", ImVec2(0, 0), ImGuiChildFlags_None);
    for (size_t i = 0; i < m_deps.size(); ++i) {
        const ImU32 color = m_depFound[i] ? IM_COL32(120, 220, 150, 255) : IM_COL32(230, 120, 110, 255);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(color));
        ImGui::TextUnformatted(m_depFound[i] ? "[ok]  " : "[--]  ");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextUnformatted(m_deps[i].c_str());
    }
    ImGui::EndChild();
}
void ImgEditor::drawLogPanel()
{
    paneHeader("Log & search");
    ImGui::SetNextItemWidth(-70.0f);
    ImGui::InputTextWithHint("##logfilter", "Search log...", m_logFilter, sizeof(m_logFilter));
    ImGui::SameLine();
    if (ImGui::Button("Clear", ImVec2(62, 0))) Log::clear();
    ImGui::SameLine();
    ImGui::Checkbox("Auto", &m_logAutoScroll);
    ImGui::BeginChild("##logscroll", ImVec2(0, 0), ImGuiChildFlags_None);
    const std::string needle(m_logFilter);
    const unsigned long long currentRevision = Log::revision();
    const bool filterChanged = needle != m_logFilterApplied;
    const bool logChanged = currentRevision != m_logRevision;
    if (filterChanged || logChanged) {
        m_logRevision = currentRevision;
        m_logFilterApplied = needle;
        const auto entries = Log::snapshot();
        m_logLines.clear();
        m_logLines.reserve(entries.size());
        for (const auto& e : entries) {
            if (!needle.empty() && !icontains(e.text, needle))
                continue;
            const char* tag =
                (e.level == LogLevel::Error) ? "[E]" :
                (e.level == LogLevel::Warn)  ? "[W]" : "[I]";
            char stamp[32];
            std::snprintf(stamp, sizeof(stamp), "%6.2fs ", e.time);
            m_logLines.push_back(
                std::string(stamp) + tag + "  " + e.text
            );
        }
    }
    for (const auto& line : m_logLines) {
        ImU32 color = IM_COL32(200, 205, 215, 255);
        if (line.find("[E]") != std::string::npos) color = IM_COL32(235, 120, 110, 255);
        else if (line.find("[W]") != std::string::npos) color = IM_COL32(235, 200, 120, 255);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(color));
        ImGui::TextUnformatted(line.c_str());
        ImGui::PopStyleColor();
    }
    if (m_logAutoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f)
        ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
}
} 
