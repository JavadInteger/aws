#include "formats/dff.h"
#include "core/byte_reader.h"
#include "core/log.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
namespace ws {
namespace {
constexpr uint32_t kStruct = 0x01;
constexpr uint32_t kExtension = 0x03;
constexpr uint32_t kTexture = 0x06;
constexpr uint32_t kMaterial = 0x07;
constexpr uint32_t kMaterialList = 0x08;
constexpr uint32_t kFrameList = 0x0E;
constexpr uint32_t kGeometry = 0x0F;
constexpr uint32_t kClump = 0x10;
constexpr uint32_t kAtomic = 0x14;
constexpr uint32_t kGeometryList = 0x1A;
constexpr uint32_t kGeometryTextured = 0x00000004u;
constexpr uint32_t kGeometryTextured2 = 0x00000080u;
constexpr uint32_t kGeometryNative = 0x01000000u;
constexpr uint32_t kGeometryPrelit = 0x00000008u;
struct Chunk {
    uint32_t type = 0;
    uint32_t size = 0;
    uint32_t version = 0;
    size_t data = 0;
    size_t end = 0;
};
bool nextChunk(ByteReader& r, size_t limit, Chunk& out)
{
    if (r.pos() > limit || limit - r.pos() < 12)
        return false;
    out.type = r.u32();
    out.size = r.u32();
    out.version = r.u32();
    out.data = r.pos();
    if (!r.ok() || out.data > limit)
        return false;
    if (static_cast<size_t>(out.size) > limit - out.data)
        return false;
    out.end = out.data + static_cast<size_t>(out.size);
    return true;
}
bool checkedArrayBytes(size_t count, size_t element, size_t remaining)
{
    return element == 0 || count <= remaining / element;
}
std::string extractName(const uint8_t* data, size_t size)
{
    static const size_t offsets[] = {8, 12, 0, 4};
    std::string best;
    if (!data)
        return best;
    for (size_t off : offsets) {
        if (off > size || size - off < 32)
            continue;
        std::string candidate;
        bool terminated = false;
        for (size_t i = 0; i < 32; ++i) {
            const char c = static_cast<char>(data[off + i]);
            if (c == '\0') {
                terminated = true;
                break;
            }
            if (c < 0x20 || c > 0x7E) {
                candidate.clear();
                break;
            }
            candidate.push_back(c);
        }
        if ((terminated || !candidate.empty()) &&
            candidate.size() > best.size()) {
            best = candidate;
        }
    }
    return best;
}
bool parseMaterial(
    const std::vector<uint8_t>& data,
    const Chunk& chunk,
    DffMaterial& mat)
{
    ByteReader r(data);
    r.seek(chunk.data);
    Chunk sub;
    if (!nextChunk(r, chunk.end, sub) || sub.type != kStruct)
        return false;
    ByteReader s(data.data() + sub.data, sub.size);
    if (s.remaining() < 28)
        return false;
    mat.flags = s.u32();
    mat.color = s.u32();
    s.u32();
    mat.textured = s.u32() != 0;
    s.f32();
    s.f32();
    s.f32();
    if (!s.ok())
        return false;
    r.seek(sub.end);
    while (r.pos() <= chunk.end && chunk.end - r.pos() >= 12) {
        Chunk c;
        if (!nextChunk(r, chunk.end, c))
            return false;
        Log::info(
            "[dff-material] child type=0x%X size=%u",
            c.type, c.size);
        if (c.type == kExtension) {
            ByteReader extensionReader(data);
            extensionReader.seek(c.data);
            while (extensionReader.pos() <= c.end &&
                   c.end - extensionReader.pos() >= 12) {
                Chunk extensionChild;
                if (!nextChunk(extensionReader, c.end, extensionChild))
                    break;
                Log::info(
                    "[dff-material] extension child type=0x%X size=%u",
                    extensionChild.type, extensionChild.size);
                extensionReader.seek(extensionChild.end);
            }
        }
        if (c.type == kTexture) {
            ByteReader textureReader(data);
            textureReader.seek(c.data);
            Chunk textureStruct;
            if (nextChunk(textureReader, c.end, textureStruct) &&
                textureStruct.type == kStruct &&
                textureStruct.size >= 36) {
                const std::string name =
                    extractName(data.data() + textureStruct.data + 4, 32);
                if (!name.empty()) {
                    if (mat.textureName.empty())
                        mat.textureName = name;
                    else if (mat.alphaTextureName.empty())
                        mat.alphaTextureName = name;
                }
            }
        }
        r.seek(c.end);
    }
    Log::info(
        "[dff-material] parsed textured=%d texture='%s' alpha='%s'",
        mat.textured ? 1 : 0,
        mat.textureName.c_str(),
        mat.alphaTextureName.c_str());
    return true;
}
bool parseMaterialList(
    const std::vector<uint8_t>& data,
    const Chunk& chunk,
    DffGeometry& geo)
{
    ByteReader r(data);
    r.seek(chunk.data);
    Chunk st;
    if (!nextChunk(r, chunk.end, st) || st.type != kStruct)
        return false;
    ByteReader s(data.data() + st.data, st.size);
    if (s.remaining() < 4)
        return false;
    const uint32_t count = s.u32();
    if (count > 65536u)
        return false;
    const size_t indexBytes = static_cast<size_t>(count) * 4;
    if (indexBytes > s.remaining())
        return false;
    std::vector<int32_t> materialIndices(count);
    for (uint32_t i = 0; i < count; ++i)
        materialIndices[i] = s.i32();
    r.seek(st.end);
    std::vector<DffMaterial> parsed;
    while (r.pos() <= chunk.end && chunk.end - r.pos() >= 12) {
        Chunk mc;
        if (!nextChunk(r, chunk.end, mc))
            return false;
        if (mc.type == kMaterial) {
            DffMaterial material;
            if (!parseMaterial(data, mc, material))
                return false;
            parsed.push_back(std::move(material));
        }
        r.seek(mc.end);
    }
    geo.materials = std::move(parsed);
    for (int32_t index : materialIndices) {
        if (index >= 0 &&
            static_cast<size_t>(index) >= geo.materials.size()) {
            Log::warn("DFF: material list contains an invalid reference");
        }
    }
    return true;
}
bool parseGeometry(
    const std::vector<uint8_t>& data,
    const Chunk& chunk,
    DffGeometry& geo)
{
    ByteReader r(data);
    r.seek(chunk.data);
    Chunk st;
    if (!nextChunk(r, chunk.end, st) || st.type != kStruct)
        return false;
    ByteReader s(data.data() + st.data, st.size);
    if (s.remaining() < 16)
        return false;
    geo.flags = s.u32();
    geo.numTriangles = s.u32();
    geo.numVertices = s.u32();
    geo.numMorphTargets = s.u32();
    if (!s.ok())
        return false;
    if (geo.numVertices > 2000000u ||
        geo.numTriangles > 4000000u ||
        geo.numMorphTargets > 64u) {
        Log::warn("DFF: geometry exceeds parser safety limits");
        return false;
    }
    geo.native = (geo.flags & kGeometryNative) != 0;
    geo.numUVLayers = (geo.flags >> 16) & 0xFFu;
    if (geo.numUVLayers == 0) {
        if (geo.flags & kGeometryTextured2)
            geo.numUVLayers = 2;
        else if (geo.flags & kGeometryTextured)
            geo.numUVLayers = 1;
    }
    if (geo.numUVLayers > 8)
        return false;
    const size_t vertexCount = geo.numVertices;
    const size_t triangleCount = geo.numTriangles;
    if (!geo.native) {
        if (geo.flags & kGeometryPrelit) {
            const size_t bytes = vertexCount * 4;
            if (bytes > s.remaining())
                return false;
            s.skip(bytes);
        }
        if (geo.numUVLayers != 0) {
            const size_t uvCount = vertexCount * geo.numUVLayers;
            if (!checkedArrayBytes(uvCount, 8, s.remaining()))
                return false;
            geo.uvs.resize(uvCount * 2);
            for (float& value : geo.uvs)
                value = s.f32();
            if (!s.ok())
                return false;
        }
        if (!checkedArrayBytes(triangleCount, 8, s.remaining()))
            return false;
        geo.indices.resize(triangleCount * 3);
        geo.triMaterial.resize(triangleCount);
        for (size_t i = 0; i < triangleCount; ++i) {
            const uint16_t a = s.u16();
            const uint16_t b = s.u16();
            const uint16_t material = s.u16();
            const uint16_t c = s.u16();
            geo.indices[i * 3 + 0] = a;
            geo.indices[i * 3 + 1] = b;
            geo.indices[i * 3 + 2] = c;
            geo.triMaterial[i] = material;
        }
        if (!s.ok())
            return false;
        for (uint32_t morph = 0;
             morph < geo.numMorphTargets;
             ++morph) {
            if (s.remaining() < 24)
                return false;
            const float cx = s.f32();
            const float cy = s.f32();
            const float cz = s.f32();
            const float radius = s.f32();
            const uint32_t hasPos = s.u32();
            const uint32_t hasNorm = s.u32();
            if (!s.ok())
                return false;
            if (morph == 0) {
                geo.bsCenter[0] = cx;
                geo.bsCenter[1] = cy;
                geo.bsCenter[2] = cz;
                geo.bsRadius = radius;
            }
            const size_t floatCount = vertexCount * 3;
            const size_t arrayBytes =
                floatCount * sizeof(float);
            if (hasPos) {
                if (arrayBytes > s.remaining())
                    return false;
                std::vector<float> positions(floatCount);
                for (float& value : positions)
                    value = s.f32();
                if (!s.ok())
                    return false;
                if (morph == 0)
                    geo.positions = std::move(positions);
            }
            if (hasNorm) {
                if (arrayBytes > s.remaining())
                    return false;
                std::vector<float> normals(floatCount);
                for (float& value : normals)
                    value = s.f32();
                if (!s.ok())
                    return false;
                if (morph == 0)
                    geo.normals = std::move(normals);
            }
        }
        for (uint16_t index : geo.indices) {
            if (index >= geo.numVertices) {
                Log::warn(
                    "DFF: geometry contains an out-of-range vertex index");
                return false;
            }
        }
    } else {
        Log::warn(
            "DFF: native geometry is not decoded by this renderer");
    }
    if (!s.ok())
        return false;
    r.seek(st.end);
    while (r.pos() <= chunk.end &&
           chunk.end - r.pos() >= 12) {
        Chunk sub;
        if (!nextChunk(r, chunk.end, sub))
            return false;
        Log::info(
            "[dff-geometry] child type=0x%X size=%u",
            sub.type, sub.size);
        if (sub.type == kMaterialList) {
            Log::info("[dff-geometry] MaterialList found");
            if (!parseMaterialList(data, sub, geo))
                return false;
            Log::info(
                "[dff-geometry] MaterialList parsed: %zu materials",
                geo.materials.size());
        }
        ++geo.chunkCount;
        r.seek(sub.end);
    }
    return r.ok();
}
bool parseFrameList(
    const std::vector<uint8_t>& data,
    const Chunk& chunk,
    DffClump& out)
{
    ByteReader r(data);
    r.seek(chunk.data);
    Chunk st;
    if (!nextChunk(r, chunk.end, st) || st.type != kStruct)
        return false;
    ByteReader s(data.data() + st.data, st.size);
    if (s.remaining() < 4)
        return false;
    const uint32_t count = s.u32();
    if (count > 100000u)
        return false;
    constexpr size_t kFrameRecordSize = 56;
    if (!checkedArrayBytes(count, kFrameRecordSize, s.remaining()))
        return false;
    out.frames.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        DffFrame frame;
        for (float& v : frame.rotation)
            v = s.f32();
        for (float& v : frame.position)
            v = s.f32();
        frame.parent = s.i32();
        s.u32();
        frame.name = "frame_" + std::to_string(i);
        if (!s.ok())
            return false;
        if (frame.parent >= static_cast<int32_t>(count) ||
            frame.parent < -1) {
            return false;
        }
        out.frames.push_back(std::move(frame));
    }
    return true;
}
bool parseGeometryList(
    const std::vector<uint8_t>& data,
    const Chunk& chunk,
    DffClump& out)
{
    ByteReader r(data);
    r.seek(chunk.data);
    Chunk st;
    if (!nextChunk(r, chunk.end, st) || st.type != kStruct)
        return false;
    ByteReader s(data.data() + st.data, st.size);
    if (s.remaining() < 4)
        return false;
    const uint32_t count = s.u32();
    if (count > 100000u)
        return false;
    r.seek(st.end);
    out.geometries.reserve(count);
    while (r.pos() <= chunk.end && chunk.end - r.pos() >= 12) {
        Chunk gc;
        if (!nextChunk(r, chunk.end, gc))
            return false;
        Log::info(
            "[dff-geometry-list] child type=0x%X size=%u",
            gc.type, gc.size);
        if (gc.type == kGeometry) {
            DffGeometry geo;
            if (!parseGeometry(data, gc, geo)) {
                Log::warn("DFF: failed to parse geometry at index %zu",
                          out.geometries.size());
                return false;
            }
            if (geo.native) {
                Log::warn(
                    "DFF: native geometry is not decoded by this renderer"
                );
            }
            out.geometries.push_back(std::move(geo));
        }
        r.seek(gc.end);
    }
    return true;
}
bool parseAtomic(
    const std::vector<uint8_t>& data,
    const Chunk& chunk,
    DffClump& out)
{
    ByteReader r(data);
    r.seek(chunk.data);
    Chunk st;
    if (!nextChunk(r, chunk.end, st) || st.type != kStruct)
        return false;
    ByteReader s(data.data() + st.data, st.size);
    if (s.remaining() < 16)
        return false;
    DffAtomic atomic;
    atomic.frameIndex = s.u32();
    atomic.geometryIndex = s.u32();
    atomic.flags = s.u32();
    atomic.unused = s.u32();
    if (!s.ok())
        return false;
    out.atomics.push_back(atomic);
    return true;
}
} 
size_t DffClump::totalVertices() const
{
    size_t total = 0;
    for (const auto& g : geometries)
        total += g.numVertices;
    return total;
}
size_t DffClump::totalTriangles() const
{
    size_t total = 0;
    for (const auto& g : geometries)
        total += g.numTriangles;
    return total;
}
bool loadDff(
    const std::vector<uint8_t>& data,
    DffClump& out,
    std::string* err)
{
    out = DffClump{};
    out.fileBytes = data.size();
    auto fail = [&](const char* message) {
        out = DffClump{};
        if (err)
            *err = message;
        return false;
    };
    if (data.size() < 16)
        return fail("buffer too small for a DFF");
    ByteReader r(data);
    Chunk root;
    if (!nextChunk(r, data.size(), root))
        return fail("malformed RenderWare stream header");
    std::fprintf(
        stderr,
        "[dff] root type=0x%02X size=%u version=0x%08X\n",
        root.type,
        root.size,
        root.version);
    if (root.type != kClump)
        return fail("root chunk is not a clump (DFF)");
    if (root.end > data.size())
        return fail("clump chunk exceeds the file boundary");
    out.libraryId = root.version;
    ByteReader clump(data);
    clump.seek(root.data);
    while (clump.pos() <= root.end && root.end - clump.pos() >= 12) {
        Chunk c;
        if (!nextChunk(clump, root.end, c))
            return fail("invalid child chunk inside clump");
       Log::info(
           "[dff-clump] child type=0x%02X size=%u offset=%zu",
           c.type, c.size, c.data);
if (c.type == kStruct) {
            ByteReader s(data.data() + c.data, c.size);
            if (s.remaining() >= 4)
                out.numAtomics = s.u32();
        } else if (c.type == kFrameList) {
            if (!parseFrameList(data, c, out))
                return fail("invalid frame list");
        } else if (c.type == kGeometryList) {
            if (!parseGeometryList(data, c, out))
                return fail("invalid geometry list");
        } else if (c.type == kAtomic) {
            if (!parseAtomic(data, c, out))
                return fail("invalid atomic chunk");
        }
        clump.seek(c.end);
    }
    if (out.geometries.empty())
        return fail("clump contains no decoded renderable geometry");
    for (const auto& atomic : out.atomics) {
        if (atomic.frameIndex >= out.frames.size() ||
            atomic.geometryIndex >= out.geometries.size()) {
            return fail("atomic references an invalid frame or geometry");
        }
    }
    for (const auto& g : out.geometries) {
        for (const auto& m : g.materials) {
            if (!m.textureName.empty() &&
                std::find(
                    out.textureDependencies.begin(),
                    out.textureDependencies.end(),
                    m.textureName) == out.textureDependencies.end()) {
                out.textureDependencies.push_back(m.textureName);
            }
        }
    }
    Log::info(
        "DFF parsed: %zu frames, %zu geometries, %zu atomics, "
        "%zu verts, %zu tris, %zu texture refs",
        out.frames.size(),
        out.geometries.size(),
        out.atomics.size(),
        out.totalVertices(),
        out.totalTriangles(),
        out.textureDependencies.size());
    return true;
}
} 
