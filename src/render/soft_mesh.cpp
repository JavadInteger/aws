#include "render/soft_mesh.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>
namespace ws {
namespace {
struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator-(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b)
{ return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V3 normalize(const V3& v)
{
    const float len = std::sqrt(dot(v, v));
    if (len < 1e-6f) return {0, 0, 0};
    return {v.x / len, v.y / len, v.z / len};
}
void mul(const float a[16], const float b[16], float out[16])
{
    float tmp[16];
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            tmp[c * 4 + r] = a[0 * 4 + r] * b[c * 4 + 0] + a[1 * 4 + r] * b[c * 4 + 1] +
                             a[2 * 4 + r] * b[c * 4 + 2] + a[3 * 4 + r] * b[c * 4 + 3];
    std::copy(tmp, tmp + 16, out);
}
void perspective(float fovy, float aspect, float znear, float zfar, float m[16])
{
    std::fill(m, m + 16, 0.0f);
    const float f = 1.0f / std::tan(fovy * 0.5f);
    m[0] = f / (aspect > 1e-4f ? aspect : 1.0f);
    m[5] = f;
    m[10] = (zfar + znear) / (znear - zfar);
    m[11] = -1.0f;
    m[14] = (2.0f * zfar * znear) / (znear - zfar);
}
void lookAt(V3 eye, V3 center, V3 up, float m[16])
{
    const V3 f = normalize(center - eye);
    const V3 s = normalize(cross(f, up));
    const V3 u = cross(s, f);
    m[0] = s.x;  m[4] = s.y;  m[8]  = s.z;  m[12] = -dot(s, eye);
    m[1] = u.x;  m[5] = u.y;  m[9]  = u.z;  m[13] = -dot(u, eye);
    m[2] = -f.x; m[6] = -f.y; m[10] = -f.z; m[14] = dot(f, eye);
    m[3] = 0.0f; m[7] = 0.0f; m[11] = 0.0f; m[15] = 1.0f;
}
struct TriOut {
    ImVec2 p[3];
    ImVec2 uv[3];
    ImU32 color;
    float depth;
    ImTextureID texture{};
};
std::string normalizedTextureName(std::string value)
{
    for (char& ch : value)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const size_t dot = value.find_last_of('.');
    if (dot != std::string::npos)
        value.resize(dot);
    return value;
}
ImU32 shade(uint32_t rgba, float ndl)
{
    const float ambient = 0.38f;
    const float k = std::min(1.0f, ambient + (1.0f - ambient) * std::max(0.0f, ndl));
    const int r = static_cast<int>(((rgba >> 0) & 0xFF) * k);
    const int g = static_cast<int>(((rgba >> 8) & 0xFF) * k);
    const int b = static_cast<int>(((rgba >> 16) & 0xFF) * k);
    const int a = static_cast<int>((rgba >> 24) & 0xFF);
    return IM_COL32(std::min(255, r), std::min(255, g), std::min(255, b), a);
}
} 
void SoftMeshView::reset()
{
    yaw = 0.9f; pitch = 0.35f; distance = 3.2f; wireframe = false;
}
void SoftMeshView::frame(const DffClump& clump)
{
    float maxRadius = 0.0f;
    for (const auto& g : clump.geometries) maxRadius = std::max(maxRadius, g.bsRadius);
    if (maxRadius < 1e-4f) maxRadius = 1.0f;
    distance = maxRadius * 2.6f;
    pitch = 0.35f; yaw = 0.9f;
}
size_t SoftMeshView::draw(ImDrawList* dl, const ImVec2& pos, const ImVec2& size,
                          const DffClump& clump,
                          const std::vector<DffTextureView>& textures)
{
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    dl->PushClipRect(pos, end, true);
    dl->AddRectFilled(pos, end, IM_COL32(14, 16, 21, 255), 8.0f);
    if (clump.geometries.empty()) { dl->PopClipRect(); return 0; }
    V3 center{0, 0, 0};
    float radius = 0.0f;
    {
        V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
        for (const auto& g : clump.geometries)
            for (size_t i = 0; i + 2 < g.positions.size(); i += 3) {
                const V3 p{g.positions[i], g.positions[i + 1], g.positions[i + 2]};
                mn.x = std::min(mn.x, p.x); mn.y = std::min(mn.y, p.y); mn.z = std::min(mn.z, p.z);
                mx.x = std::max(mx.x, p.x); mx.y = std::max(mx.y, p.y); mx.z = std::max(mx.z, p.z);
            }
        if (mn.x > mx.x) { dl->PopClipRect(); return 0; }
        center = {(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, (mn.z + mx.z) * 0.5f};
        radius = std::sqrt(dot(mx - mn, mx - mn)) * 0.5f;
        if (radius < 1e-4f) radius = 1.0f;
    }
    const float dist = std::max(distance, radius * 1.05f);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const V3 eye{center.x + dist * cp * std::sin(yaw),
                 center.y + dist * sp,
                 center.z + dist * cp * std::cos(yaw)};
    float proj[16], view[16], vp[16];
    perspective(0.9f, size.x / std::max(1.0f, size.y), radius * 0.02f, radius * 40.0f, proj);
    lookAt(eye, center, {0, 1, 0}, view);
    mul(proj, view, vp);
    const V3 light = normalize({lightDir[0], lightDir[1], lightDir[2]});
    auto project = [&](const float p[3], ImVec2& out) -> bool {
        const float x = vp[0] * p[0] + vp[4] * p[1] + vp[8] * p[2] + vp[12];
        const float y = vp[1] * p[0] + vp[5] * p[1] + vp[9] * p[2] + vp[13];
        const float w = vp[3] * p[0] + vp[7] * p[1] + vp[11] * p[2] + vp[15];
        if (w <= 1e-5f) return false;
        const float inv = 1.0f / w;
        out.x = pos.x + (x * inv * 0.5f + 0.5f) * size.x;
        out.y = pos.y + (1.0f - (y * inv * 0.5f + 0.5f)) * size.y;
        return true;
    };
    std::vector<TriOut> tris;
    tris.reserve(4096);
    for (const auto& g : clump.geometries) {
        const size_t requiredPositions =
            static_cast<size_t>(g.numVertices) * 3;
        if (g.positions.size() < requiredPositions)
            continue;
        const size_t numTris = g.indices.size() / 3;
        for (size_t t = 0; t < numTris; ++t) {
            if (tris.size() >= triangleBudget) break;
            const uint16_t ia = g.indices[t * 3 + 0];
            const uint16_t ib = g.indices[t * 3 + 1];
            const uint16_t ic = g.indices[t * 3 + 2];
            if (ia >= g.numVertices || ib >= g.numVertices || ic >= g.numVertices) continue;
            const float* pa = &g.positions[static_cast<size_t>(ia) * 3];
            const float* pb = &g.positions[static_cast<size_t>(ib) * 3];
            const float* pc = &g.positions[static_cast<size_t>(ic) * 3];
            TriOut out;
            if (!project(pa, out.p[0]) || !project(pb, out.p[1]) || !project(pc, out.p[2])) continue;
            const V3 v0{pa[0], pa[1], pa[2]}, v1{pb[0], pb[1], pb[2]}, v2{pc[0], pc[1], pc[2]};
            const V3 n = normalize(cross(v1 - v0, v2 - v0));
            const float area = (out.p[1].x - out.p[0].x) * (out.p[2].y - out.p[0].y) -
                               (out.p[2].x - out.p[0].x) * (out.p[1].y - out.p[0].y);
            if (area <= 0.0f) continue;
            uint32_t color = 0xFFC8C8C8u;
            if (t < g.triMaterial.size()) {
                const uint16_t mi = g.triMaterial[t];
                if (mi < g.materials.size())
                    color = g.materials[mi].color;
            }
            out.color = shade(color, dot(n, light));
            out.depth = (v0.z + v1.z + v2.z) / 3.0f;
            if (t < g.triMaterial.size() && g.uvs.size() >= requiredPositions / 3 * 2) {
                const uint16_t mi = g.triMaterial[t];
                if (mi < g.materials.size()) {
                    const DffMaterial& material = g.materials[mi];
                    if (!material.textureName.empty()) {
                        const std::string key = normalizedTextureName(material.textureName);
                        for (const DffTextureView& texture : textures) {
                            if (normalizedTextureName(texture.name) == key &&
                                texture.id != ImTextureID{}) {
                                out.texture = texture.id;
                                break;
                            }
                        }
                    }
                }
            }
            if (g.uvs.size() >= static_cast<size_t>(g.numVertices) * 2) {
                const uint16_t uvIndices[3] = {ia, ib, ic};
                for (int corner = 0; corner < 3; ++corner) {
                    const size_t uvOffset = static_cast<size_t>(uvIndices[corner]) * 2;
                    out.uv[corner] = ImVec2(g.uvs[uvOffset], g.uvs[uvOffset + 1]);
                }
            }
            tris.push_back(out);
        }
    }
    std::sort(tris.begin(), tris.end(),
              [](const TriOut& a, const TriOut& b) { return a.depth > b.depth; });
    for (const auto& t : tris) {
        if (wireframe) {
            dl->AddTriangle(t.p[0], t.p[1], t.p[2], t.color, 1.0f);
        } else if (t.texture != ImTextureID{}) {
            dl->AddImageQuad(
                t.texture,
                t.p[0], t.p[1], t.p[2], t.p[2],
                t.uv[0], t.uv[1], t.uv[2], t.uv[2],
                t.color);
        } else {
            dl->AddTriangleFilled(t.p[0], t.p[1], t.p[2], t.color);
        }
    }
    if (showGrid) {
        const ImVec2 o(pos.x + 34.0f, end.y - 34.0f);
        const float len = 26.0f;
        dl->AddLine(o, ImVec2(o.x + len * std::cos(yaw + 1.57f), o.y + len * 0.3f),
                    IM_COL32(230, 80, 80, 200), 2.0f);
        dl->AddLine(o, ImVec2(o.x, o.y - len), IM_COL32(110, 220, 130, 200), 2.0f);
        dl->AddLine(o, ImVec2(o.x + len * std::cos(yaw), o.y + len * 0.3f),
                    IM_COL32(90, 140, 255, 200), 2.0f);
    }
    dl->PopClipRect();
    return tris.size();
}
} 
