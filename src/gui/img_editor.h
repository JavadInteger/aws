#pragma once
#include "formats/dff.h"
#include "formats/img_archive.h"
#include "formats/txd.h"
#include "gui/splitter.h"
#include "render/gl_texture.h"
#include "render/soft_mesh.h"
#include <functional>
#include <string>
#include <vector>
namespace ws::gui {
class ImgEditor {
public:
    ImgEditor();
    std::function<void()> onRequestOpen;
    std::function<void(const std::string&,
                       const std::vector<uint8_t>&)> onRequestFullPreview;
    std::function<void(const std::string&,
                       const std::vector<std::string>&,
                       std::function<void(const std::string&)>)> onRequestFile;
    std::function<void(const std::string&,
                       const std::string&,
                       const std::vector<std::string>&,
                       std::function<void(const std::string&)>)> onRequestSaveFile;
    bool openArchive(const std::string& path);
    bool readEntryData(int index,
                       std::string& entryName,
                       std::vector<uint8_t>& bytes,
                       std::string* error = nullptr) const;
    int findEntry(const std::string& name) const;
    const std::string& archivePath() const { return m_archive.path(); }
    void draw();
    void shutdown();
    bool hasArchive() const { return m_archive.isOpen(); }
private:
    void drawItemList();
    void drawMetadata();
    void drawPreview();
    void drawDependencies();
    void drawLogPanel();
    void drawEmptyState();
    void drawErrorBanner();
    void selectEntry(int index);
    void rebuildFilter();
    void loadPreviewFor(int index);
    void requestAddEntry();
    void requestReplaceEntry();
    void requestExportEntry(int index);
    void refreshAfterMutation(int preferredIndex);
    ImgArchive m_archive;
    int m_selected = -1;
    std::vector<int> m_filtered;
    char m_filterBuf[128] = {0};
    std::string m_filterApplied;
    std::string m_lastError;
    std::string m_lastLoadedPath;
    char m_renameBuffer[64] = {};
    bool m_renamePopup = false;
    enum class PreviewKind { None, Text, Image, Mesh, Hex };
    PreviewKind m_previewKind = PreviewKind::None;
    TxdFile m_previewTxd;
    DffClump m_previewDff;
    GLTexture m_previewTex;
    std::vector<uint8_t> m_previewBytes;
    int m_uploadedEntry = -1;
    int m_uploadedTexture = -1;
    std::string m_previewError;
    SoftMeshView m_mesh;
    float m_textureZoom = 1.0f;
    float m_texturePanX = 0.0f;
    float m_texturePanY = 0.0f;
    bool m_showTextureChecker = true;
    int m_textureIndex = 0;
    std::vector<std::string> m_deps;
    std::vector<bool> m_depFound;
    char m_logFilter[128] = {0};
    bool m_logAutoScroll = true;
    unsigned long long m_logRevision = 0;
    std::string m_logFilterApplied;
    std::vector<std::string> m_logLines;
    Split m_hSplit{0.60f, 0.30f, 0.85f};
    Split m_vLeft{0.80f, 0.40f, 0.95f};
    Split m_vPreview{0.40f, 0.20f, 0.80f};
    Split m_vDeps{0.20f, 0.10f, 0.50f};
};
} 
