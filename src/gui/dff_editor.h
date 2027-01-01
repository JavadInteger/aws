#pragma once
#include "formats/dff.h"
#include "formats/txd.h"
#include "gui/splitter.h"
#include "render/gl_texture.h"
#include "render/soft_mesh.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace ws::gui {
class DffEditor {
public:
    std::function<void()> onRequestOpen;
    bool openFile(const std::string& path);
    bool openBytes(const std::vector<uint8_t>& bytes,
                   const std::string& sourceName);
    void draw();
    bool hasFile() const { return !m_clump.geometries.empty(); }
    const std::string& filePath() const { return m_filePath; }
    std::function<void()> onRequestAddTexture;
    bool attachTextureDictionary(const TxdFile& dictionary,
                                 const std::string& source);
    void clearAttachedTextures();
    size_t attachedTextureCount() const { return m_boundTextures.size(); }
    const std::string& textureStatus() const { return m_textureStatus; }
private:
    struct BoundTexture {
        std::string name;
        std::unique_ptr<GLTexture> gpu;
    };
    void drawTree();
    void drawPreview();
    void drawMetadata();
    void drawEmptyState();
    DffClump m_clump;
    std::string m_filePath;
    std::vector<BoundTexture> m_boundTextures;
    std::string m_textureStatus = "No textures attached";
    int m_selectedGeometry = -1;
    SoftMeshView m_mesh;
    float m_distanceScale = 1.0f;
    Split m_hSplit{0.30f, 0.15f, 0.60f};
    Split m_vRight{0.80f, 0.40f, 0.95f};
};
} 
