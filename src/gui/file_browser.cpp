#include "gui/file_browser.h"
#include "gui/theme.h"
#include "gui/widgets.h"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <system_error>
namespace fs = std::filesystem;
namespace ws::gui {
namespace {
constexpr float kSidebarW = 210.0f;
constexpr float kRowHeight = 34.0f;
bool matchesExtension(const std::string& name, const std::vector<std::string>& exts)
{
    if (exts.empty()) return true;
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = name.substr(dot + 1);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const auto& e : exts) if (ext == e) return true;
    return false;
}
bool icontains(const std::string& hay, const std::string& needle)
{
    if (needle.empty()) return true;
    return std::search(hay.begin(), hay.end(), needle.begin(), needle.end(),
                       [](char a, char b) {
                           return std::tolower(static_cast<unsigned char>(a)) ==
                                  std::tolower(static_cast<unsigned char>(b));
                       }) != hay.end();
}
const char* envOr(const char* key, const char* fallback)
{
    const char* v = std::getenv(key);
    return v ? v : fallback;
}
}
void FileBrowser::open(
    const std::string& title,
    const std::vector<std::string>& extensions,
    std::function<void(const std::string&)> onPick,
    const std::string& startDir)
{
    m_title = title;
    m_extensions = extensions;
    m_onPick = std::move(onPick);
    m_selectedPath.clear();
    m_pendingOpen.clear();
    m_cancelRequested = false;
    m_saveMode = false;
    m_overwriteConfirm = false;
    m_overwritePath.clear();
    m_saveError.clear();
    m_fileName[0] = '\0';
    m_searchBuf[0] = '\0';
    m_homePath = fs::path(envOr("HOME", envOr("USERPROFILE", "/")));
    std::error_code ec;
    if (!startDir.empty() && fs::is_directory(startDir, ec))
        m_directory = startDir;
    else if (!m_recentDirs.empty() &&
             fs::is_directory(m_recentDirs.front(), ec))
        m_directory = m_recentDirs.front();
    else if (!m_directory.empty() && fs::is_directory(m_directory, ec)) {
    } else {
        m_directory = m_homePath;
    }
    m_open = true;
    m_requestFocus = true;
    refresh();
}
void FileBrowser::saveAs(
    const std::string& title,
    const std::string& suggestedName,
    const std::vector<std::string>& extensions,
    std::function<void(const std::string&)> onSave,
    const std::string& startDir)
{
    m_title = title;
    m_extensions = extensions;
    m_onPick = std::move(onSave);
    m_selectedPath.clear();
    m_pendingOpen.clear();
    m_cancelRequested = false;
    m_saveMode = true;
    m_overwriteConfirm = false;
    m_overwritePath.clear();
    m_saveError.clear();
    std::snprintf(
        m_fileName,
        sizeof(m_fileName),
        "%s",
        suggestedName.c_str());
    m_searchBuf[0] = '\0';
    m_homePath = fs::path(envOr("HOME", envOr("USERPROFILE", "/")));
    std::error_code ec;
    if (!startDir.empty() && fs::is_directory(startDir, ec))
        m_directory = startDir;
    else if (!m_directory.empty() && fs::is_directory(m_directory, ec)) {
    } else {
        m_directory = m_homePath;
    }
    m_open = true;
    m_requestFocus = true;
    refresh();
}
void FileBrowser::pushRecent(const std::string& dir)
{
    m_recentDirs.erase(std::remove(m_recentDirs.begin(), m_recentDirs.end(), dir),
                       m_recentDirs.end());
    m_recentDirs.insert(m_recentDirs.begin(), dir);
    if (m_recentDirs.size() > 5) m_recentDirs.resize(5);
}
void FileBrowser::navigate(const fs::path& dir)
{
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return;
    m_directory = dir;
    m_selectedPath.clear();
    m_searchBuf[0] = '\0';
    pushRecent(dir.string());
    refresh();
}
void FileBrowser::refresh()
{
    m_items.clear();
    std::error_code ec;
    if (!fs::is_directory(m_directory, ec)) m_directory = m_homePath;
    if (m_directory != m_directory.root_path()) {
        Item p;
        p.name = "..";
        p.path = m_directory.parent_path();
        p.isDirectory = true;
        m_items.push_back(p);
    }
    fs::directory_iterator it(m_directory,
        fs::directory_options::skip_permission_denied, ec);
    if (ec) { rebuildFilter(); return; }
    for (const auto& entry : it) {
        std::error_code fec;
        Item item;
        item.name = entry.path().filename().string();
        if (item.name.empty() || item.name[0] == '.') continue;
        item.path = entry.path();
        if (entry.is_directory(fec)) {
            item.isDirectory = true;
        } else if (!matchesExtension(item.name, m_extensions)) {
            continue;
        } else {
            item.size = static_cast<unsigned long long>(entry.file_size(fec));
            item.kind = assetKind(item.name);
        }
        m_items.push_back(std::move(item));
    }
    std::sort(m_items.begin(), m_items.end(), [](const Item& a, const Item& b) {
        if (a.isDirectory != b.isDirectory) return a.isDirectory;
        std::string an = a.name, bn = b.name;
        for (char& c : an) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : bn) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return an < bn;
    });
    rebuildFilter();
}
void FileBrowser::rebuildFilter()
{
    m_filtered.clear();
    const std::string needle(m_searchBuf);
    for (const auto& item : m_items) {
        if (item.name == "..") { m_filtered.push_back(item); continue; }
        if (icontains(item.name, needle)) m_filtered.push_back(item);
    }
}
void FileBrowser::draw()
{
    if (!m_open) return;
    if (m_requestFocus) {
        ImGui::SetNextWindowFocus();
        m_requestFocus = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImVec2 desired(1080.0f, 680.0f);
    desired.x = std::min(desired.x, vp->Size.x - 80.0f);
    desired.y = std::min(desired.y, vp->Size.y - 80.0f);
    ImGui::SetNextWindowSize(desired, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f - desired.x * 0.5f,
                                   vp->WorkPos.y + vp->WorkSize.y * 0.5f - desired.y * 0.5f),
                            ImGuiCond_FirstUseEver);
    bool stillOpen = true;
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
    if (!ImGui::Begin(m_title.c_str(), &stillOpen, flags)) {
        ImGui::End();
        if (!stillOpen) { m_open = false; }
        return;
    }
    m_pendingOpen.clear();
    m_cancelRequested = false;
    const float footerH = m_saveMode ? 132.0f : 56.0f;
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float mainH = avail.y - footerH;
    ImGui::BeginChild("##fb_sidebar", ImVec2(kSidebarW, mainH), true);
    drawSidebar();
    ImGui::EndChild();
    ImGui::SameLine(0.0f, 10.0f);
    ImGui::BeginChild("##fb_main", ImVec2(0, mainH), false);
    drawPathBar();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##fb_search", "  Search this folder...",
                                 m_searchBuf, sizeof(m_searchBuf)))
        rebuildFilter();
    ImGui::Spacing();
    ImGui::BeginChild("##fb_files", ImVec2(0, 0), true);
    drawFileList();
    ImGui::EndChild();
    ImGui::EndChild();
    drawFooter();
    if (!stillOpen) m_cancelRequested = true;
    if (m_cancelRequested) {
        m_open = false;
    } else if (!m_pendingOpen.empty()) {
        std::string p = m_pendingOpen;
        m_pendingOpen.clear();
        m_open = false;
        ImGui::End();
        if (m_onPick) m_onPick(p);
        return;
    }
    ImGui::End();
}
void FileBrowser::drawSidebar()
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.58f, 0.66f, 1.0f));
    ImGui::TextUnformatted("PLACES");
    ImGui::PopStyleColor();
    ImGui::Spacing();
    struct Place { const char* label; fs::path path; };
    std::vector<Place> places;
    places.push_back({"Home", m_homePath});
    places.push_back({"Desktop", m_homePath / "Desktop"});
    places.push_back({"Documents", m_homePath / "Documents"});
    places.push_back({"Downloads", m_homePath / "Downloads"});
    places.push_back({"Root", fs::path("/")});
    for (const auto& p : places) {
        std::error_code ec;
        if (!fs::is_directory(p.path, ec)) continue;
        const bool active = (m_directory == p.path);
        if (active) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.90f, 0.93f, 1.0f, 1.0f));
        else        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 0.75f, 0.82f, 1.0f));
        if (ImGui::Selectable(p.label, active, ImGuiSelectableFlags_None, ImVec2(0, 26)))
            navigate(p.path);
        ImGui::PopStyleColor();
    }
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    if (!m_recentDirs.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.58f, 0.66f, 1.0f));
        ImGui::TextUnformatted("RECENT");
        ImGui::PopStyleColor();
        ImGui::Spacing();
        for (size_t i = 0; i < m_recentDirs.size(); ++i) {
            std::string label = m_recentDirs[i];
            const size_t pos = label.find_last_of('/');
            if (pos != std::string::npos && pos > 0) {
                const size_t prev = label.find_last_of('/', pos - 1);
                if (prev != std::string::npos && prev > 0) label = "..." + label.substr(prev);
            }
            ImGui::PushID(static_cast<int>(i));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.62f, 0.66f, 0.74f, 1.0f));
            if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_None, ImVec2(0, 22)))
                navigate(m_recentDirs[i]);
            ImGui::PopStyleColor();
            ImGui::PopID();
        }
    }
}
void FileBrowser::drawPathBar()
{
    ImGui::Spacing();
    if (ImGui::Button(" ^ ", ImVec2(38, 0))) {
        if (m_directory != m_directory.root_path())
            navigate(m_directory.parent_path());
    }
    ImGui::SameLine();
    std::vector<std::string> parts;
    fs::path p = m_directory;
    while (!p.empty() && p != p.root_path()) {
        parts.push_back(p.filename().string());
        p = p.parent_path();
    }
    std::reverse(parts.begin(), parts.end());
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.09f, 0.10f, 0.125f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.176f, 0.192f, 0.231f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.78f, 0.82f, 0.90f, 1.0f));
    fs::path acc = m_directory.root_path();
    if (ImGui::Button("/", ImVec2(28, 0))) navigate(acc);
    for (const auto& part : parts) {
        acc /= part;
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::Button(part.c_str(), ImVec2(0, 0))) navigate(acc);
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::TextDisabled(">");
    }
    ImGui::PopStyleColor(3);
    ImGui::Spacing();
}
void FileBrowser::drawFileList()
{
    if (m_filtered.empty()) {
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        ImGui::SetCursorPos(ImVec2(avail.x * 0.5f - 80.0f, avail.y * 0.45f));
        ImGui::TextDisabled("No matching files");
        return;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (size_t i = 0; i < m_filtered.size(); ++i) {
        const Item& item = m_filtered[i];
        const bool isSelected = (m_selectedPath == item.path.string());
        ImGui::PushID(static_cast<int>(i));
        const ImVec2 rowMin = ImGui::GetCursorScreenPos();
        const float rowW = ImGui::GetContentRegionAvail().x;
        const ImVec2 rowMax(rowMin.x + rowW, rowMin.y + kRowHeight);
        if (isSelected) {
            dl->AddRectFilled(rowMin, rowMax, IM_COL32(90, 122, 255, 55), 6.0f);
        } else if (ImGui::IsMouseHoveringRect(rowMin, rowMax)) {
            dl->AddRectFilled(rowMin, rowMax, IM_COL32(255, 255, 255, 14), 6.0f);
        }
        if (ImGui::Selectable("##row", isSelected,
                              ImGuiSelectableFlags_AllowDoubleClick,
                              ImVec2(rowW, kRowHeight))) {
            m_selectedPath = item.path.string();
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                if (item.isDirectory) navigate(item.path);
                else                  m_pendingOpen = item.path.string();
            }
        }
        const float textY = rowMin.y + (kRowHeight - ImGui::GetFontSize()) * 0.5f;
        const float dotX = rowMin.x + 14.0f;
        const float textX = rowMin.x + 34.0f;
        ImU32 dotColor;
        if (item.name == "..")            dotColor = IM_COL32(200, 200, 210, 255);
        else if (item.isDirectory)        dotColor = IM_COL32(245, 200, 90, 255);
        else                              dotColor = typeColorU32(item.kind.c_str());
        dl->AddCircleFilled(ImVec2(dotX, rowMin.y + kRowHeight * 0.5f),
                            item.isDirectory ? 5.0f : 4.0f, dotColor);
        ImU32 nameColor = item.isDirectory
            ? IM_COL32(245, 235, 200, 255) : IM_COL32(230, 232, 240, 255);
        dl->AddText(ImVec2(textX, textY), nameColor, item.name.c_str());
        if (!item.isDirectory && item.kind != "binary") {
            const ImVec2 nameSize = ImGui::CalcTextSize(item.name.c_str());
            const float badgeX = textX + nameSize.x + 12.0f;
            const ImVec2 badgeMin(badgeX, rowMin.y + 8.0f);
            const ImVec2 badgeMax(badgeX + 46.0f, rowMin.y + kRowHeight - 8.0f);
            dl->AddRectFilled(badgeMin, badgeMax, typeColorU32(item.kind.c_str()), 4.0f);
            const ImVec2 bs = ImGui::CalcTextSize(item.kind.c_str());
            dl->AddText(ImVec2(badgeX + (46.0f - bs.x) * 0.5f,
                               badgeMin.y + (badgeMax.y - badgeMin.y - bs.y) * 0.5f),
                        IM_COL32(20, 24, 32, 255), item.kind.c_str());
        }
        if (!item.isDirectory) {
            const std::string sizeStr = formatBytes(item.size);
            const ImVec2 ss = ImGui::CalcTextSize(sizeStr.c_str());
            dl->AddText(ImVec2(rowMax.x - ss.x - 12.0f, textY),
                        IM_COL32(140, 145, 160, 255), sizeStr.c_str());
        }
        ImGui::SetCursorScreenPos(ImVec2(rowMin.x, rowMin.y + kRowHeight));
        ImGui::PopID();
    }
}
void FileBrowser::drawFooter()
{
    ImGui::Separator();
    ImGui::Spacing();
    const float btnW = 120.0f;
    if (!m_saveMode) {
        if (!m_selectedPath.empty())
            ImGui::TextDisabled("%s", m_selectedPath.c_str());
        else
            ImGui::TextDisabled(
                "Double-click a file to open it, or select and press Open.");
        ImGui::SameLine(
            ImGui::GetContentRegionAvail().x - btnW * 2.0f - 12.0f);
        const bool canOpen =
            !m_selectedPath.empty() && !fs::is_directory(m_selectedPath);
        if (!canOpen) ImGui::BeginDisabled();
        ImGui::PushStyleColor(ImGuiCol_Button, accentVec4(0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentVec4(1.0f));
        if (ImGui::Button("Open", ImVec2(btnW, 34)) && canOpen)
            m_pendingOpen = m_selectedPath;
        ImGui::PopStyleColor(2);
        if (!canOpen) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(btnW, 34)))
            m_cancelRequested = true;
        return;
    }
    ImGui::TextDisabled("Save destination");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("File name", m_fileName, sizeof(m_fileName));
    if (!m_saveError.empty())
        ImGui::TextColored(
            ImVec4(1.0f, 0.35f, 0.30f, 1.0f),
            "%s",
            m_saveError.c_str());
    ImGui::Spacing();
    ImGui::SameLine(
        ImGui::GetContentRegionAvail().x - btnW * 2.0f - 12.0f);
    const bool hasName = m_fileName[0] != '\0';
    if (!hasName) ImGui::BeginDisabled();
    ImGui::PushStyleColor(ImGuiCol_Button, accentVec4(0.95f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentVec4(1.0f));
    if (ImGui::Button("Save As", ImVec2(btnW, 34)) && hasName) {
        const std::string name(m_fileName);
        const fs::path namePath(name);
        if (name == "." || name == ".." ||
            namePath.has_parent_path() ||
            name.find('/') != std::string::npos ||
            name.find('\\') != std::string::npos) {
            m_saveError = "Enter a file name, not a directory path.";
        } else {
            fs::path output = m_directory / namePath;
            if (output.extension().empty() && m_extensions.size() == 1)
                output += "." + m_extensions.front();
            std::error_code ec;
            if (fs::exists(output, ec)) {
                m_overwritePath = output.string();
                ImGui::OpenPopup("Confirm file overwrite");
            } else {
                m_pendingOpen = output.string();
            }
        }
    }
    ImGui::PopStyleColor(2);
    if (!hasName) ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(btnW, 34)))
        m_cancelRequested = true;
    if (ImGui::BeginPopupModal(
            "Confirm file overwrite",
            nullptr,
            ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped(
            "The destination file already exists. Replace it?");
        ImGui::Spacing();
        ImGui::TextDisabled("%s", m_overwritePath.c_str());
        ImGui::Spacing();
        if (ImGui::Button("Replace", ImVec2(120, 0))) {
            m_pendingOpen = m_overwritePath;
            m_overwritePath.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) {
            m_overwritePath.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
} 
