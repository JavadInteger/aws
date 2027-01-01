#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
namespace ws::gui {
class FileBrowser {
public:
    void open(const std::string& title,
              const std::vector<std::string>& extensions,
              std::function<void(const std::string&)> onPick,
              const std::string& startDir = {});
    void saveAs(const std::string& title,
                const std::string& suggestedName,
                const std::vector<std::string>& extensions,
                std::function<void(const std::string&)> onSave,
                const std::string& startDir = {});
    void draw();
    bool isOpen() const { return m_open; }
private:
    void refresh();
    void navigate(const std::filesystem::path& dir);
    void rebuildFilter();
    void drawSidebar();
    void drawPathBar();
    void drawFileList();
    void drawFooter();
    bool m_open = false;
    bool m_requestFocus = false;
    std::string m_title = "Open file";
    std::filesystem::path m_directory;
    std::filesystem::path m_homePath;
    std::string m_selectedPath;
    std::string m_pendingOpen;
    bool m_cancelRequested = false;
    bool m_saveMode = false;
    bool m_overwriteConfirm = false;
    std::string m_overwritePath;
    std::string m_saveError;
    char m_fileName[256] = {};
    char m_searchBuf[256] = {0};
    std::vector<std::string> m_extensions;
    std::function<void(const std::string&)> m_onPick;
    struct Item {
        std::string name;
        std::filesystem::path path;
        bool isDirectory = false;
        unsigned long long size = 0;
        std::string kind;
    };
    std::vector<Item> m_items;
    std::vector<Item> m_filtered;
    std::vector<std::string> m_recentDirs;
    void pushRecent(const std::string& dir);
};
} 
