#pragma once
#include "formats/image_effects.h"
#include "formats/image_resampler.h"
#include "formats/txd.h"
#include "gui/splitter.h"
#include "render/gl_texture.h"
#include <functional>
#include <string>
#include <vector>
namespace ws::gui {
enum class TxdViewMode { RGBA, RGB, Alpha, Red, Green, Blue, Luminance };
class TxdEditor {
public:
    std::function<void()> onRequestOpen;
    std::function<void(const std::string&, std::function<void(const std::string&)>)> onRequestFile;
    std::function<void(const std::string&,
                       const std::string&,
                       const std::vector<std::string>&,
                       std::function<void(const std::string&)>)> onRequestSaveFile;
    bool openFile(const std::string& path);
    bool openBytes(const std::vector<uint8_t>& bytes,
                   const std::string& sourceName,
                   const std::string& sourceStatus);
    void draw();
    bool hasFile() const { return !m_textures.empty(); }
    const std::string& sourceStatus() const { return m_sourceStatus; }
private:
    struct TextureEdit {
        ws::imgfx::Params effects;
        std::vector<uint8_t> previewRgba;
        int previewW = 0, previewH = 0;
        bool previewDirty = true;
        int outputFormat = -1;       
        int targetWidth = 0;         
        int targetHeight = 0;        
        int resizeFilter = 1;        
        int resampleAlgorithm = 1;  
        bool alphaAwareResampling = true;
        bool powerOfTwo = true;
        bool generateMipmaps = true;
        bool pendingChanges = false;
    };
    void rebuildPreview(int index);
    void rebuildAllPreviews();
    void uploadPreview(int index);
    void copyPimgSettings(TextureEdit& destination,
                          const TextureEdit& source);
    void drawToolbar();
    void drawList();
    void drawPreview();
    void drawEffectsPanel();
    void drawMetadata();
    void drawEmptyState();
    void refreshFilter();
    void doImportPng();
    void doExportPng();
    void doSaveTxd();
    void doSavePimg();
    void doImportInto(int textureIndex, const std::string& path);
    std::vector<TxdTexture> m_textures;
    TxdFile m_file;
    std::vector<TextureEdit> m_edits;
    std::string m_filePath;
    std::string m_sourceStatus = "Loaded from file";
    std::vector<int> m_filtered;
    char m_filterBuf[128] = {0};
    int m_selected = -1;
    TxdViewMode m_viewMode = TxdViewMode::RGBA;
    float m_zoom = 1.0f;
    float m_panX = 0.0f;
    float m_panY = 0.0f;
    bool m_showEffects = true;
    bool m_showChecker = true;
    bool m_gridOverlay = false;
    bool m_pimgNoReset = false;
    bool m_applyToAll = false;
    bool m_hasPimgTemplate = false;
    TextureEdit m_pimgTemplate;
    GLTexture m_glTex;
    std::vector<uint8_t> m_viewPixels;
    int m_viewW = 0, m_viewH = 0;
    uint64_t m_glTexStamp = 0;
    Split m_hSplit{0.30f, 0.15f, 0.60f};
    Split m_vRight{0.72f, 0.35f, 0.92f};
};
} 
