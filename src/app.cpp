#include "app.h"
#include "core/log.h"
#include "core/aws_file_integrity.h"
#include "gui/theme.h"
#include "gui/widgets.h"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#if defined(_WIN32)
#  include <windows.h>
#  include <shellapi.h>
#endif
namespace ws {
namespace {
void openAuthorProfile()
{
    const char* url =
        "https://forum.arsacia.ir/profile/23522-phaethon/";
#if defined(_WIN32)
    ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    std::system("open 'https://forum.arsacia.ir/profile/23522-phaethon/'");
#else
    std::system("xdg-open 'https://forum.arsacia.ir/profile/23522-phaethon/' >/dev/null 2>&1 &");
#endif
}
std::string lowerExt(const std::string& path)
{
    auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return {};
    std::string e = path.substr(dot + 1);
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}
}
void App::init()
{
    gui::applyTheme();
    m_img.onRequestOpen = [this]() { requestOpenImg(); };
    m_img.onRequestFile = [this](
        const std::string& title,
        const std::vector<std::string>& extensions,
        std::function<void(const std::string&)> cb) {
        m_browser.open(title, extensions,
            [cb](const std::string& path) { if (cb) cb(path); });
    };
    m_img.onRequestSaveFile = [this](
        const std::string& title,
        const std::string& suggested,
        const std::vector<std::string>& extensions,
        std::function<void(const std::string&)> cb) {
        m_browser.saveAs(title, suggested, extensions,
            [cb](const std::string& path) { if (cb) cb(path); });
    };
    m_txd.onRequestOpen = [this]() { requestOpenTxd(); };
    m_dff.onRequestOpen = [this]() { requestOpenDff(); };
    m_dff.onRequestAddTexture = [this]() { requestDffTexture(); };
    m_img.onRequestFullPreview = [this](
        const std::string& name,
        const std::vector<uint8_t>& bytes) {
        openImgEntryPreview(name, bytes);
    };
    m_txd.onRequestFile = [this](const std::string& title,
                                 std::function<void(const std::string&)> cb) {
        m_browser.open(title, {"png","jpg","jpeg","bmp","tga"},
                       [cb](const std::string& path) { if (cb) cb(path); });
    };
    m_txd.onRequestSaveFile = [this](
        const std::string& title,
        const std::string& suggested,
        const std::vector<std::string>& extensions,
        std::function<void(const std::string&)> cb) {
        m_browser.saveAs(title, suggested, extensions,
            [cb](const std::string& path) { if (cb) cb(path); });
    };
    Log::info("AWS (ArSaCiA Workshop) ready. Target: GTA: San Andreas (PC, RW 3.6).");
    std::fprintf(stderr, "[app] initialized\n");
}
void App::shutdown()
{
    m_dff.clearAttachedTextures();
    m_img.shutdown();
}
void App::openPathDirect(const std::string& path)
{
    const std::string ext = lowerExt(path);
    if (ext != "img" && ext != "txd" && ext != "dff") {
        std::fprintf(stderr,
            "[app] unsupported extension '%s'\n", ext.c_str());
        return;
    }
    if (!m_skipIntegrityCheckOnce) {
        ws::integrity::CheckResult check;
        std::string integrityError;
        if (ws::integrity::inspect(path, check, &integrityError) &&
            check.status == ws::integrity::CheckStatus::Changed) {
            m_pendingIntegrityPath = path;
            m_integrityHasBackup = check.backupExists;
            m_integrityError.clear();
            m_integrityPopupRequested = true;
            return;
        }
    }
    m_skipIntegrityCheckOnce = false;
    std::fprintf(stderr,
        "[app] openPathDirect '%s' (ext=%s)\n",
        path.c_str(), ext.c_str());
    bool opened = false;
    if (ext == "img") {
        opened = m_img.openArchive(path);
        if (opened) {
            m_showWelcome = false;
            m_requestedTab = 0;
        }
    } else if (ext == "txd") {
        opened = m_txd.openFile(path);
        if (opened) {
            m_showWelcome = false;
            m_requestedTab = 1;
        }
    } else if (ext == "dff") {
        opened = m_dff.openFile(path);
        if (opened) {
            m_currentDffFromImg = false;
            m_currentDffEntryName.clear();
            m_currentDffStandalonePath = path;
            m_showWelcome = false;
            m_requestedTab = 2;
        }
    }
    if (!opened) {
        Log::error("Asset open failed: %s", path.c_str());
        return;
    }
    std::string metadataError;
    if (m_acceptCurrentOnce) {
        if (!ws::integrity::acceptCurrent(path, &metadataError))
            Log::warn("Could not accept external file state: %s",
                      metadataError.c_str());
        m_acceptCurrentOnce = false;
    } else {
        if (!ws::integrity::recordOpened(path, &metadataError))
            Log::warn("Could not update AWS metadata: %s",
                      metadataError.c_str());
    }
    m_lastOpenedPath = path;
}
void App::handleDrop(const std::string& path)
{
    std::fprintf(stderr, "[app] drop: %s\\n", path.c_str());
    openPathDirect(path);
}
void App::openImgEntryPreview(
    const std::string& entryName,
    const std::vector<uint8_t>& bytes)
{
    const size_t dot = entryName.find_last_of('.');
    if (dot == std::string::npos)
        return;
    std::string ext = entryName.substr(dot + 1);
    for (char& ch : ext)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    bool opened = false;
    if (ext == "dff") {
        opened = m_dff.openBytes(bytes, entryName);
        if (opened) {
            m_currentDffFromImg = true;
            m_currentDffEntryName = entryName;
            m_currentDffStandalonePath.clear();
            m_requestedTab = 2;
        }
    } else if (ext == "txd") {
        opened = m_txd.openBytes(bytes, entryName, "Loaded from IMG");
        if (opened)
            m_requestedTab = 1;
    }
    if (opened)
        m_showWelcome = false;
}
void App::requestDffTexture()
{
    auto attachDictionary = [this](const std::vector<uint8_t>& bytes,
                                   const std::string& source) {
        TxdFile dictionary;
        std::string error;
        if (!dictionary.load(bytes, &error)) {
            Log::error("Add Texture: TXD parse failed (%s): %s",
                       source.c_str(), error.c_str());
            return;
        }
        if (!m_dff.attachTextureDictionary(dictionary, source))
            Log::warn("Add Texture: no usable DFF material matches in %s",
                      source.c_str());
    };
    if (m_currentDffFromImg) {
        const size_t dot = m_currentDffEntryName.find_last_of('.');
        if (dot == std::string::npos)
            return;
        const std::string txdName =
            m_currentDffEntryName.substr(0, dot) + ".txd";
        const int index = m_img.findEntry(txdName);
        if (index < 0) {
            Log::warn("Add Texture: matching TXD not found in IMG: %s",
                      txdName.c_str());
            return;
        }
        std::string actualName;
        std::vector<uint8_t> bytes;
        std::string error;
        if (!m_img.readEntryData(index, actualName, bytes, &error)) {
            Log::error("Add Texture failed: %s", error.c_str());
            return;
        }
        attachDictionary(bytes, actualName + " (IMG)");
        return;
    }
    if (m_currentDffStandalonePath.empty())
        return;
    std::filesystem::path dffPath(m_currentDffStandalonePath);
    std::filesystem::path txdPath = dffPath;
    txdPath.replace_extension(".txd");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(txdPath, ec)) {
        Log::warn("Add Texture: matching TXD not found: %s",
                  txdPath.string().c_str());
        return;
    }
    std::ifstream input(txdPath, std::ios::binary);
    if (!input) {
        Log::error("Add Texture: cannot read TXD: %s", txdPath.string().c_str());
        return;
    }
    std::vector<uint8_t> bytes(
        (std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());
    attachDictionary(bytes, txdPath.filename().string());
}
void App::requestOpenImg()
{
    m_browser.open("Open IMG archive", {"img"}, [this](const std::string& path) {
        openPathDirect(path);
    });
}
void App::requestOpenTxd()
{
    m_browser.open("Open TXD file", {"txd"}, [this](const std::string& path) {
        openPathDirect(path);
    });
}
void App::requestOpenDff()
{
    m_browser.open("Open DFF file", {"dff"}, [this](const std::string& path) {
        openPathDirect(path);
    });
}
void App::drawMenuBar()
{
    if (!ImGui::BeginMenuBar()) return;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Open IMG archive...", "Ctrl+I")) requestOpenImg();
        if (ImGui::MenuItem("Open TXD file...", "Ctrl+T")) requestOpenTxd();
        if (ImGui::MenuItem("Open DFF file...", "Ctrl+D")) requestOpenDff();
        ImGui::Separator();
        if (ImGui::MenuItem(
                "Compare AWS versions...",
                nullptr,
                false,
                !m_lastOpenedPath.empty()))
            openIntegrityDiff(m_lastOpenedPath);
        ImGui::Separator();
        if (ImGui::MenuItem("Quit")) m_shouldClose = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("IMG workspace")) { m_showWelcome = false; m_requestedTab = 0; }
        if (ImGui::MenuItem("TXD workspace")) { m_showWelcome = false; m_requestedTab = 1; }
        if (ImGui::MenuItem("DFF workspace")) { m_showWelcome = false; m_requestedTab = 2; }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        ImGui::MenuItem("Drag a file onto the window to open it", nullptr, false, false);
        ImGui::EndMenu();
    }
    ImGui::EndMenuBar();
}
void App::drawStatusBar()
{
    const char* version =
        "AWS (ArSaCiA Workshop) v1.0 Testing Beta";
    ImGui::Separator();
    if (m_showWelcome) {
        const float versionWidth =
            ImGui::CalcTextSize(version).x;
        const float versionX = std::max(
            ImGui::GetStyle().WindowPadding.x,
            ImGui::GetWindowWidth() -
                ImGui::GetStyle().WindowPadding.x -
                versionWidth);
        ImGui::SetCursorPosX(versionX);
        ImGui::TextDisabled("%s", version);
        const char* prefix = "By ";
        const char* author = "JavadInteger";
        const char* suffix = " with Love FOR ArSaCiA Community";
        const float totalWidth =
            ImGui::CalcTextSize(prefix).x +
            ImGui::CalcTextSize(author).x +
            ImGui::CalcTextSize(suffix).x;
        ImGui::SetCursorPosX(std::max(
            ImGui::GetStyle().WindowPadding.x,
            (ImGui::GetWindowWidth() - totalWidth) * 0.5f));
        ImGui::TextDisabled("%s", prefix);
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::PushStyleColor(
            ImGuiCol_Text,
            ImVec4(0.50f, 0.66f, 1.0f, 1.0f));
        ImGui::TextUnformatted(author);
        if (ImGui::IsItemHovered()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                openAuthorProfile();
        }
        ImGui::PopStyleColor();
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::TextDisabled("%s", suffix);
        return;
    }
    ImGui::TextDisabled(
        "IMG: %s",
        m_img.hasArchive() ? "loaded" : "not loaded");
    ImGui::SameLine();
    ImGui::TextDisabled(
        "DFF: %s",
        m_dff.hasFile() ? "loaded" : "not loaded");
    ImGui::SameLine();
    ImGui::TextDisabled(
        "TXD: %s",
        m_txd.hasFile() ? "loaded" : "not loaded");
    if (m_txd.hasFile()) {
        ImGui::SameLine();
        ImGui::TextDisabled("| %s", m_txd.sourceStatus().c_str());
    }
    const float versionWidth =
        ImGui::CalcTextSize(version).x;
    const float rightX = std::max(
        ImGui::GetCursorPosX() + 16.0f,
        ImGui::GetWindowWidth() -
            ImGui::GetStyle().WindowPadding.x -
            versionWidth);
    ImGui::SameLine(rightX);
    ImGui::TextDisabled("%s", version);
}
void App::drawWelcomeScreen()
{
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float blockWidth = std::min(620.0f, avail.x - 40.0f);
    const float blockHeight = 370.0f;
    const float x = std::max(
        20.0f,
        (avail.x - blockWidth) * 0.5f);
    const float y = std::max(
        20.0f,
        (avail.y - blockHeight) * 0.5f);
    ImGui::SetCursorPos(ImVec2(x, y));
    ImGui::BeginChild(
        "##aws_welcome_card",
        ImVec2(blockWidth, blockHeight),
        ImGuiChildFlags_Border);
    const float center = blockWidth * 0.5f;
    ImGui::SetCursorPosX(
        std::max(12.0f, center - 90.0f));
    ImGui::SetWindowFontScale(2.0f);
    ImGui::TextUnformatted("AWS");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::SetCursorPosX(
        std::max(12.0f, center - 120.0f));
    ImGui::TextDisabled("(ArSaCiA Workshop)");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    const char* madeBy = "Made by JavadInteger";
    ImGui::SetCursorPosX(
        std::max(12.0f, center -
            ImGui::CalcTextSize(madeBy).x * 0.5f));
    ImGui::TextUnformatted(madeBy);
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::SetCursorPosX(24.0f);
    ImGui::TextDisabled("Choose a workspace");
    const float buttonWidth = blockWidth - 48.0f;
    if (ImGui::Button("IMG Workspace", ImVec2(buttonWidth, 38.0f)))
        requestOpenImg();
    if (ImGui::Button("TXD Workspace", ImVec2(buttonWidth, 38.0f)))
        requestOpenTxd();
    if (ImGui::Button("DFF Workspace", ImVec2(buttonWidth, 38.0f)))
        requestOpenDff();
    ImGui::Spacing();
    ImGui::SetCursorPosX(24.0f);
    ImGui::TextDisabled(
        "You can also open an asset from the File menu "
        "or drag a file onto the window.");
    ImGui::EndChild();
}
void App::drawIntegrityWarning()
{
    if (m_integrityPopupRequested) {
        ImGui::OpenPopup("AWS File Integrity Warning");
        m_integrityPopupRequested = false;
    }
    int action = 0;
    if (ImGui::BeginPopupModal(
            "AWS File Integrity Warning",
            nullptr,
            ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped(
            "Did you know that last time you opened this file, "
            "it wasn't with AWS?");
        ImGui::Spacing();
        ImGui::TextDisabled("%s", m_pendingIntegrityPath.c_str());
        ImGui::Spacing();
        if (!m_integrityHasBackup) {
            ImGui::TextColored(
                ImVec4(1.0f, 0.65f, 0.25f, 1.0f),
                "No AWSBK backup exists. Restore is unavailable.");
        }
        if (!m_integrityError.empty()) {
            ImGui::TextWrapped("%s", m_integrityError.c_str());
        }
        ImGui::Spacing();
        if (ImGui::Button("Yes", ImVec2(110, 0))) {
            action = 1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (!m_integrityHasBackup)
            ImGui::BeginDisabled();
        if (ImGui::Button("No", ImVec2(110, 0))) {
            action = 2;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("I don't know!", ImVec2(130, 0))) {
            action = 3;
            ImGui::CloseCurrentPopup();
        }
        if (!m_integrityHasBackup)
            ImGui::EndDisabled();
        ImGui::Spacing();
        if (m_integrityHasBackup) {
            if (ImGui::Button("View Differences...", ImVec2(-1, 0))) {
                openIntegrityDiff(m_pendingIntegrityPath);
            }
        }
        ImGui::EndPopup();
    }
    if (action == 1) {
        const std::string path = m_pendingIntegrityPath;
        m_acceptCurrentOnce = true;
        m_skipIntegrityCheckOnce = true;
        openPathDirect(path);
        if (!m_acceptCurrentOnce) {
            m_pendingIntegrityPath.clear();
            m_integrityError.clear();
        } else {
            m_acceptCurrentOnce = false;
            m_integrityError =
                "AWS could not open this file. The AWSBK backup was preserved.";
            m_integrityPopupRequested = true;
        }
    } else if (action == 2 || action == 3) {
        const std::string path = m_pendingIntegrityPath;
        std::string error;
        if (ws::integrity::restoreBackup(path, &error)) {
            m_skipIntegrityCheckOnce = true;
            openPathDirect(path);
            m_pendingIntegrityPath.clear();
            m_integrityError.clear();
        } else {
            m_integrityError = error;
            m_integrityPopupRequested = true;
        }
    }
}
void App::openIntegrityDiff(const std::string& path)
{
    m_diffPath = path;
    m_diffError.clear();
    m_diffReedRuns.clear();
    m_diffCurrentRuns.clear();
    m_diffReedSummary = {};
    m_diffCurrentSummary = {};
    m_diffShowReed = false;
    m_diffShowCurrent = false;
    const std::string backup = path + ".awsbk";
    const std::string reed = path + ".awsreed";
    std::string error;
    if (!ws::integrity::compareFiles(
            backup,
            path,
            m_diffCurrentSummary,
            m_diffCurrentRuns,
            &error)) {
        m_diffError = error;
        m_diffPopupRequested = true;
        return;
    }
    bool currentSame = false;
    if (!ws::integrity::sameContent(
            backup, path, currentSame, &error)) {
        m_diffError = error;
        m_diffPopupRequested = true;
        return;
    }
    m_diffShowCurrent = !currentSame;
    std::error_code ec;
    if (std::filesystem::is_regular_file(reed, ec)) {
        if (ws::integrity::compareFiles(
                backup,
                reed,
                m_diffReedSummary,
                m_diffReedRuns,
                &error)) {
            m_diffShowReed = true;
        } else {
            m_diffError = error;
        }
    }
    m_diffPopupRequested = true;
}
void App::drawIntegrityDiff()
{
    if (m_diffPopupRequested) {
        ImGui::OpenPopup("AWS File Diff");
        m_diffPopupRequested = false;
    }
    ImGui::SetNextWindowSize(
        ImVec2(900.0f, 580.0f),
        ImGuiCond_FirstUseEver);
    if (!ImGui::BeginPopupModal(
            "AWS File Diff",
            nullptr,
            ImGuiWindowFlags_NoResize))
        return;
    ImGui::TextUnformatted("AWS File Comparison");
    ImGui::TextDisabled("%s", m_diffPath.c_str());
    ImGui::TextDisabled(
        "Byte-level, offset-aligned comparison. The AWSBK version is the baseline.");
    if (!m_diffError.empty())
        ImGui::TextColored(
            ImVec4(1.0f, 0.45f, 0.35f, 1.0f),
            "%s",
            m_diffError.c_str());
    auto showRuns = [](const char* label,
                       const ws::integrity::DiffSummary& summary,
                       const std::vector<ws::integrity::DiffRun>& runs) {
        ImGui::Text("%s", label);
        ImGui::Text(
            "Modified: %llu bytes   Added: %llu bytes   Removed: %llu bytes",
            static_cast<unsigned long long>(summary.modifiedBytes),
            static_cast<unsigned long long>(summary.addedBytes),
            static_cast<unsigned long long>(summary.removedBytes));
        if (summary.identical) {
            ImGui::TextColored(
                ImVec4(0.35f, 0.85f, 0.45f, 1.0f),
                "No differences.");
            return;
        }
        if (summary.truncated)
            ImGui::TextDisabled(
                "The displayed range list is capped at 8192 runs.");
        ImGui::Separator();
        ImGui::BeginChild(
            "##aws_diff_runs",
            ImVec2(0, 0),
            true);
        for (const auto& run : runs) {
            ImVec4 color;
            const char* kind = "";
            switch (run.kind) {
            case ws::integrity::ChangeKind::Modified:
                color = ImVec4(0.95f, 0.75f, 0.20f, 1.0f);
                kind = "MODIFIED";
                break;
            case ws::integrity::ChangeKind::Added:
                color = ImVec4(0.25f, 0.85f, 0.40f, 1.0f);
                kind = "ADDED";
                break;
            case ws::integrity::ChangeKind::Removed:
                color = ImVec4(0.95f, 0.30f, 0.30f, 1.0f);
                kind = "REMOVED";
                break;
            }
            ImGui::TextColored(
                color,
                "%-8s  Offset: 0x%016llX  Length: %llu bytes",
                kind,
                static_cast<unsigned long long>(run.offset),
                static_cast<unsigned long long>(run.length));
        }
        ImGui::EndChild();
    };
    if (ImGui::BeginTabBar("##aws_diff_tabs")) {
        if (ImGui::BeginTabItem("AWSBK")) {
            ImGui::TextWrapped(
                "AWSBK is the baseline: the file contents preserved "
                "immediately before the latest AWS Save.");
            ImGui::EndTabItem();
        }
        if (m_diffShowReed &&
            ImGui::BeginTabItem("AWSREED")) {
            showRuns(
                "AWSREED compared with AWSBK",
                m_diffReedSummary,
                m_diffReedRuns);
            ImGui::EndTabItem();
        }
        if (m_diffShowCurrent &&
            ImGui::BeginTabItem("CURRENT")) {
            showRuns(
                "Current file compared with AWSBK",
                m_diffCurrentSummary,
                m_diffCurrentRuns);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::Spacing();
    if (ImGui::Button("Close", ImVec2(120, 0)))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
void App::draw()
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_MenuBar;
    ImGui::Begin("##wormseek_main", nullptr, flags);
    drawMenuBar();
    const float footerHeight = m_showWelcome ? 54.0f : 30.0f;
    ImGui::BeginChild(
        "##aws_main_content",
        ImVec2(0.0f, -footerHeight),
        ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);
    if (m_showWelcome) {
        drawWelcomeScreen();
    } else {
        const ImGuiTabItemFlags imgFlag =
            (m_requestedTab == 0)
                ? ImGuiTabItemFlags_SetSelected : 0;
        const ImGuiTabItemFlags txdFlag =
            (m_requestedTab == 1)
                ? ImGuiTabItemFlags_SetSelected : 0;
        const ImGuiTabItemFlags dffFlag =
            (m_requestedTab == 2)
                ? ImGuiTabItemFlags_SetSelected : 0;
        if (ImGui::BeginTabBar("##workspaces", ImGuiTabBarFlags_None)) {
            if (ImGui::BeginTabItem("IMG", nullptr, imgFlag)) {
                m_activeTab = 0;
                m_img.draw();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("TXD", nullptr, txdFlag)) {
                m_activeTab = 1;
                m_txd.draw();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("DFF", nullptr, dffFlag)) {
                m_activeTab = 2;
                m_dff.draw();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::EndChild();
    m_requestedTab = -1;
    drawStatusBar();
    drawIntegrityWarning();
    drawIntegrityDiff();
    ImGui::End();
    m_browser.draw();
}
} 
