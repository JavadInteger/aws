#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace ws {
struct DffMaterial {
    std::string textureName;
    std::string alphaTextureName;
    uint32_t color = 0xFFFFFFFFu;
    uint32_t flags = 0;
    bool textured = false;
};
struct DffGeometry {
    uint32_t flags = 0;
    uint32_t numTriangles = 0;
    uint32_t numVertices = 0;
    uint32_t numMorphTargets = 0;
    uint32_t numUVLayers = 0;
    bool native = false;
    std::vector<float> positions;
    std::vector<float> normals;
    std::vector<float> uvs;
    std::vector<uint16_t> indices;
    std::vector<uint16_t> triMaterial;
    std::vector<DffMaterial> materials;
    float bsCenter[3] = {0.0f, 0.0f, 0.0f};
    float bsRadius = 0.0f;
    uint32_t chunkCount = 0;
};
struct DffFrame {
    std::string name;
    int32_t parent = -1;
    float position[3] = {0.0f, 0.0f, 0.0f};
    float rotation[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
};
struct DffAtomic {
    uint32_t frameIndex = 0;
    uint32_t geometryIndex = 0;
    uint32_t flags = 0;
    uint32_t unused = 0;
};
struct DffClump {
    std::vector<DffFrame> frames;
    std::vector<DffAtomic> atomics;
    std::vector<DffGeometry> geometries;
    std::vector<std::string> textureDependencies;
    uint32_t numAtomics = 0;
    uint32_t libraryId = 0;
    uint64_t fileBytes = 0;
    size_t totalVertices() const;
    size_t totalTriangles() const;
};
bool loadDff(const std::vector<uint8_t>& data, DffClump& out, std::string* err);
} 
