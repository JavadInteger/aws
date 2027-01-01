#pragma once
#include "core/aws_file_integrity.h"
#include "gui/dff_editor.h"
#include "gui/file_browser.h"
#include "gui/img_editor.h"
#include "gui/txd_editor.h"
#include <string>
#include <vector>
namespace ws {
class App {
public:
    void init();
    void draw();
    void shutdown();
    bool shouldClose() const { return m_shouldClose; }
    void handleDrop(const std::string& path);
    void requestOpenImg();
    void requestOpenTxd();
    void requestOpenDff();
    void openPathDirect(const std::string& path);
    void openImgEntryPreview(const std::string& entryName,
                             const std::vector<uint8_t>& bytes);
    void requestDffTexture();
private:
    void drawMenuBar();
    void drawStatusBar();
    void drawWelcomeScreen();
    void drawIntegrityWarning();
    void drawIntegrityDiff();
    void openIntegrityDiff(const std::string& path);
    gui::FileBrowser m_browser;
    gui::ImgEditor m_img;
    gui::TxdEditor m_txd;
    gui::DffEditor m_dff;
    int m_activeTab = 0;
    int m_requestedTab = -1;
    bool m_shouldClose = false;
    bool m_showWelcome = true;
    std::string m_lastOpenedPath;
    std::string m_currentDffEntryName;
    std::string m_currentDffStandalonePath;
    bool m_currentDffFromImg = false;
    std::string m_pendingIntegrityPath;
    std::string m_integrityError;
    bool m_integrityPopupRequested = false;
    bool m_skipIntegrityCheckOnce = false;
    bool m_acceptCurrentOnce = false;
    bool m_integrityHasBackup = false;
    bool m_diffPopupRequested = false;
    std::string m_diffPath;
    std::string m_diffError;
    bool m_diffShowReed = false;
    bool m_diffShowCurrent = false;
    ws::integrity::DiffSummary m_diffReedSummary;
    ws::integrity::DiffSummary m_diffCurrentSummary;
    std::vector<ws::integrity::DiffRun> m_diffReedRuns;
    std::vector<ws::integrity::DiffRun> m_diffCurrentRuns;
};
} 
