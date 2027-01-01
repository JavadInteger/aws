#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <GL/gl.h>
#include "formats/png_io.h"
#include "formats/image_resampler.h"
#include "gui/txd_editor.h"
#include "core/aws_file_integrity.h"
#include "core/log.h"
#include "gui/theme.h"
#include "gui/widgets.h"
#include "imgui.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
namespace ws::gui {
namespace {
constexpr float kSplitter = 8.0f;
int nextPowerOfTwo(int value)
{
    if (value <= 1) return 1;
    int result = 1;
    while (result < value && result < 8192)
        result *= 2;
    return result;
}
int formatToIndex(TxdPixelFormat format)
{
    switch (format) {
    case TxdPixelFormat::DXT1: return 0;
    case TxdPixelFormat::DXT5: return 1;
    case TxdPixelFormat::A8R8G8B8: return 2;
    case TxdPixelFormat::R5G6B5: return 3;
    default: return 1;
    }
}
TxdPixelFormat indexToFormat(int index)
{
    switch (index) {
    case 0: return TxdPixelFormat::DXT1;
    case 1: return TxdPixelFormat::DXT5;
    case 2: return TxdPixelFormat::A8R8G8B8;
    case 3: return TxdPixelFormat::R5G6B5;
    default: return TxdPixelFormat::DXT5;
    }
}
bool resizeRgba(
    const std::vector<uint8_t>& input,
    int inputW,
    int inputH,
    int outputW,
    int outputH,
    bool bilinear,
    std::vector<uint8_t>& output)
{
    if (inputW <= 0 || inputH <= 0 ||
        outputW <= 0 || outputH <= 0 ||
        inputW > 8192 || inputH > 8192 ||
        outputW > 8192 || outputH > 8192)
        return false;
    const size_t inputPixels =
        static_cast<size_t>(inputW) * static_cast<size_t>(inputH);
    const size_t outputPixels =
        static_cast<size_t>(outputW) * static_cast<size_t>(outputH);
    if (inputPixels > SIZE_MAX / 4 ||
        outputPixels > SIZE_MAX / 4 ||
        input.size() != inputPixels * 4)
        return false;
    if (inputW == outputW && inputH == outputH) {
        output = input;
        return true;
    }
    output.resize(outputPixels * 4);
    for (int y = 0; y < outputH; ++y) {
        for (int x = 0; x < outputW; ++x) {
            uint8_t* dst = output.data() +
                (static_cast<size_t>(y) * outputW + x) * 4;
            if (!bilinear) {
                const int sx = std::min(
                    inputW - 1,
                    static_cast<int>(
                        static_cast<int64_t>(x) * inputW / outputW));
                const int sy = std::min(
                    inputH - 1,
                    static_cast<int>(
                        static_cast<int64_t>(y) * inputH / outputH));
                const uint8_t* src = input.data() +
                    (static_cast<size_t>(sy) * inputW + sx) * 4;
                std::copy(src, src + 4, dst);
                continue;
            }
            const float fx = std::max(
                0.0f,
                std::min(
                    static_cast<float>(inputW - 1),
                    (x + 0.5f) * inputW / outputW - 0.5f));
            const float fy = std::max(
                0.0f,
                std::min(
                    static_cast<float>(inputH - 1),
                    (y + 0.5f) * inputH / outputH - 0.5f));
            const int x0 = static_cast<int>(fx);
            const int y0 = static_cast<int>(fy);
            const int x1 = std::min(inputW - 1, x0 + 1);
            const int y1 = std::min(inputH - 1, y0 + 1);
            const float tx = fx - x0;
            const float ty = fy - y0;
            const uint8_t* p00 = input.data() +
                (static_cast<size_t>(y0) * inputW + x0) * 4;
            const uint8_t* p10 = input.data() +
                (static_cast<size_t>(y0) * inputW + x1) * 4;
            const uint8_t* p01 = input.data() +
                (static_cast<size_t>(y1) * inputW + x0) * 4;
            const uint8_t* p11 = input.data() +
                (static_cast<size_t>(y1) * inputW + x1) * 4;
            for (int c = 0; c < 4; ++c) {
                const float top =
                    p00[c] * (1.0f - tx) + p10[c] * tx;
                const float bottom =
                    p01[c] * (1.0f - tx) + p11[c] * tx;
                dst[c] = static_cast<uint8_t>(std::max(
                    0.0f,
                    std::min(
                        255.0f,
                        std::round(
                            top * (1.0f - ty) + bottom * ty))));
            }
        }
    }
    return true;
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
bool savePngSimple(const std::string& path, int w, int h, const std::vector<uint8_t>& rgba)
{
    std::string err;
    if (!png::saveRGBA(path, w, h, rgba, &err)) {
        std::fprintf(stderr, "[txd] save png failed: %s\n", err.c_str());
        return false;
    }
    return true;
}
void inspectPixels(const char* stage, int w, int h,
                   const std::vector<uint8_t>& pixels)
{
    if (w <= 0 || h <= 0 || pixels.size() < 4) {
        std::fprintf(stderr,
            "[txd-inspect] %s invalid: %dx%d bytes=%zu\n",
            stage, w, h, pixels.size());
        return;
    }
    const size_t count = std::min(
        static_cast<size_t>(w) * static_cast<size_t>(h),
        pixels.size() / 4);
    unsigned int lo[4] = {255, 255, 255, 255};
    unsigned int hi[4] = {0, 0, 0, 0};
    uint64_t nonzeroRGB = 0;
    uint64_t nonOpaqueAlpha = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* px = pixels.data() + i * 4;
        for (int c = 0; c < 4; ++c) {
            lo[c] = std::min(lo[c], static_cast<unsigned int>(px[c]));
            hi[c] = std::max(hi[c], static_cast<unsigned int>(px[c]));
        }
        if (px[0] || px[1] || px[2]) ++nonzeroRGB;
        if (px[3] != 255) ++nonOpaqueAlpha;
    }
    const size_t samples[] = {0, count / 2, count ? count - 1 : 0};
    std::fprintf(stderr,
        "[txd-inspect] %s %dx%d pixels=%zu "
        "R=%u..%u G=%u..%u B=%u..%u A=%u..%u "
        "nonzeroRGB=%llu nonOpaqueA=%llu\n",
        stage, w, h, count,
        lo[0], hi[0], lo[1], hi[1], lo[2], hi[2],
        lo[3], hi[3],
        static_cast<unsigned long long>(nonzeroRGB),
        static_cast<unsigned long long>(nonOpaqueAlpha));
    for (size_t i : samples) {
        if (i >= count) continue;
        const uint8_t* px = pixels.data() + i * 4;
        std::fprintf(stderr,
            "[txd-inspect] %s sample[%zu]=(%u,%u,%u,%u)\n",
            stage, i, px[0], px[1], px[2], px[3]);
    }
}
}
bool TxdEditor::openFile(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::fprintf(stderr, "[txd] cannot open '%s'\n", path.c_str());
        return false;
    }
    std::vector<uint8_t> bytes(
        (std::istreambuf_iterator<char>(f)),
        std::istreambuf_iterator<char>());
    return openBytes(bytes, path, "Loaded from file");
}
bool TxdEditor::openBytes(
    const std::vector<uint8_t>& bytes,
    const std::string& sourceName,
    const std::string& sourceStatus)
{
    TxdFile candidate;
    std::string err;
    if (!candidate.load(bytes, &err)) {
        std::fprintf(stderr, "[txd] parse failed (%s): %s\n",
                     sourceName.c_str(), err.c_str());
        return false;
    }
    m_file = std::move(candidate);
    m_textures = m_file.textures;
    m_filePath = sourceName;
    m_sourceStatus = sourceStatus;
    m_selected = m_textures.empty() ? -1 : 0;
    m_edits.assign(m_textures.size(), TextureEdit{});
    if (m_pimgNoReset && m_hasPimgTemplate) {
        for (auto& edit : m_edits)
            copyPimgSettings(edit, m_pimgTemplate);
    }
    m_glTex.destroy();
    m_glTexStamp++;
    m_viewPixels.clear();
    refreshFilter();
    std::fprintf(stderr, "[txd] opened %s: %zu textures (%s)\n",
                 sourceName.c_str(), m_textures.size(),
                 m_sourceStatus.c_str());
    if (m_selected >= 0) {
        rebuildPreview(m_selected);
        uploadPreview(m_selected);
    }
    return true;
}
void TxdEditor::refreshFilter()
{
    m_filtered.clear();
    const std::string needle(m_filterBuf);
    for (size_t i = 0; i < m_textures.size(); ++i)
        if (needle.empty() || icontains(m_textures[i].name, needle))
            m_filtered.push_back(static_cast<int>(i));
}
void TxdEditor::rebuildPreview(int index)
{
    if (index < 0 || index >= static_cast<int>(m_textures.size()))
        return;
    auto& edit = m_edits[static_cast<size_t>(index)];
    const auto& tex = m_textures[static_cast<size_t>(index)];
    if (!tex.decoded || tex.width == 0 || tex.height == 0 ||
        tex.rgba.empty()) {
        edit.previewRgba.clear();
        edit.previewW = 0;
        edit.previewH = 0;
        edit.previewDirty = false;
        return;
    }
    if (edit.outputFormat < 0)
        edit.outputFormat = formatToIndex(tex.format);
    edit.previewRgba = tex.rgba;
    edit.previewW = static_cast<int>(tex.width);
    edit.previewH = static_cast<int>(tex.height);
    imgfx::apply(
        edit.previewRgba,
        edit.previewW,
        edit.previewH,
        edit.effects);
    int targetW = edit.targetWidth > 0
        ? edit.targetWidth : edit.previewW;
    int targetH = edit.targetHeight > 0
        ? edit.targetHeight : edit.previewH;
    targetW = std::max(1, std::min(8192, targetW));
    targetH = std::max(1, std::min(8192, targetH));
    const auto algorithm =
        static_cast<ws::resample::Algorithm>(edit.resampleAlgorithm);
    const bool fixedScale =
        algorithm == ws::resample::Algorithm::Scale2x ||
        algorithm == ws::resample::Algorithm::Scale3x ||
        algorithm == ws::resample::Algorithm::EDI2x;
    if (fixedScale) {
        const int factor =
            algorithm == ws::resample::Algorithm::Scale3x ? 3 : 2;
        if (edit.previewW > 8192 / factor ||
            edit.previewH > 8192 / factor) {
            edit.previewRgba.clear();
            edit.previewW = 0;
            edit.previewH = 0;
            edit.previewDirty = false;
            return;
        }
        targetW = edit.previewW * factor;
        targetH = edit.previewH * factor;
    }
    if (edit.powerOfTwo) {
        targetW = nextPowerOfTwo(targetW);
        targetH = nextPowerOfTwo(targetH);
    }
    if (targetW > 8192 || targetH > 8192) {
        edit.previewRgba.clear();
        edit.previewW = 0;
        edit.previewH = 0;
        edit.previewDirty = false;
        return;
    }
    std::vector<uint8_t> resized;
    std::string error;
    if (fixedScale) {
        const int factor =
            algorithm == ws::resample::Algorithm::Scale3x ? 3 : 2;
        const int exactW = edit.previewW * factor;
        const int exactH = edit.previewH * factor;
        if (!ws::resample::resize(
                edit.previewRgba,
                edit.previewW,
                edit.previewH,
                exactW,
                exactH,
                algorithm,
                edit.alphaAwareResampling,
                resized,
                &error)) {
            Log::error("PIMG upscaling failed: %s", error.c_str());
            edit.previewRgba.clear();
            edit.previewW = 0;
            edit.previewH = 0;
            edit.previewDirty = false;
            return;
        }
        if (targetW != exactW || targetH != exactH) {
            std::vector<uint8_t> adjusted;
            if (!ws::resample::resize(
                    resized,
                    exactW,
                    exactH,
                    targetW,
                    targetH,
                    ws::resample::Algorithm::Bilinear,
                    edit.alphaAwareResampling,
                    adjusted,
                    &error)) {
                Log::error("PIMG dimension adjustment failed: %s",
                           error.c_str());
                edit.previewRgba.clear();
                edit.previewW = 0;
                edit.previewH = 0;
                edit.previewDirty = false;
                return;
            }
            resized = std::move(adjusted);
        }
    } else {
        if (!ws::resample::resize(
                edit.previewRgba,
                edit.previewW,
                edit.previewH,
                targetW,
                targetH,
                algorithm,
                edit.alphaAwareResampling,
                resized,
                &error)) {
            Log::error("PIMG resampling failed: %s", error.c_str());
            edit.previewRgba.clear();
            edit.previewW = 0;
            edit.previewH = 0;
            edit.previewDirty = false;
            return;
        }
    }
    edit.previewRgba = std::move(resized);
    edit.previewW = targetW;
    edit.previewH = targetH;
    edit.previewDirty = false;
}
void TxdEditor::rebuildAllPreviews()
{
    for (size_t i = 0; i < m_edits.size(); ++i) {
        m_edits[i].previewDirty = true;
        rebuildPreview(static_cast<int>(i));
    }
}
void TxdEditor::uploadPreview(int index)
{
    if (index < 0 || index >= static_cast<int>(m_textures.size())) return;
    auto& edit = m_edits[static_cast<size_t>(index)];
    if (edit.previewDirty) rebuildPreview(index);
    if (edit.previewW <= 0 || edit.previewH <= 0 || edit.previewRgba.empty()) {
        m_glTex.destroy();
        m_viewPixels.clear();
        return;
    }
    m_viewW = edit.previewW;
    m_viewH = edit.previewH;
    m_viewPixels.resize(edit.previewRgba.size());
    const size_t pixels = static_cast<size_t>(m_viewW) * m_viewH;
    for (size_t i = 0; i < pixels; ++i) {
        const uint8_t* s = edit.previewRgba.data() + i * 4;
        uint8_t* d = m_viewPixels.data() + i * 4;
        switch (m_viewMode) {
        case TxdViewMode::RGB: d[0]=s[0]; d[1]=s[1]; d[2]=s[2]; d[3]=255; break;
        case TxdViewMode::Alpha: d[0]=s[3]; d[1]=s[3]; d[2]=s[3]; d[3]=255; break;
        case TxdViewMode::Red: d[0]=s[0]; d[1]=0; d[2]=0; d[3]=255; break;
        case TxdViewMode::Green: d[0]=0; d[1]=s[1]; d[2]=0; d[3]=255; break;
        case TxdViewMode::Blue: d[0]=0; d[1]=0; d[2]=s[2]; d[3]=255; break;
        case TxdViewMode::Luminance: {
            const uint8_t l = static_cast<uint8_t>(0.299f * s[0] + 0.587f * s[1] + 0.114f * s[2]);
            d[0] = d[1] = d[2] = l;
            d[3] = 255;
            break;
        }
        case TxdViewMode::RGBA:
        default: d[0]=s[0]; d[1]=s[1]; d[2]=s[2]; d[3]=s[3]; break;
        }
    }
    inspectPixels("view-before-gl-upload",
                  m_viewW, m_viewH, m_viewPixels);
    m_glTex.upload(m_viewW, m_viewH, m_viewPixels.data());
    m_glTexStamp++;
}
void TxdEditor::doImportPng()
{
    if (!onRequestFile || m_selected < 0 ||
        m_selected >= static_cast<int>(m_textures.size()))
        return;
    const int target = m_selected;
    onRequestFile(
        "Import image into texture",
        [this, target](const std::string& path) {
            doImportInto(target, path);
        });
}
void TxdEditor::doImportInto(
    int textureIndex,
    const std::string& path)
{
    if (textureIndex < 0 ||
        textureIndex >= static_cast<int>(m_textures.size())) {
        Log::error("import rejected: invalid texture index");
        return;
    }
    auto& edit = m_edits[static_cast<size_t>(textureIndex)];
    if (edit.outputFormat < 0)
        edit.outputFormat =
            formatToIndex(m_textures[static_cast<size_t>(textureIndex)].format);
    TxdImportOptions options;
    options.width = edit.targetWidth;
    options.height = edit.targetHeight;
    options.resizeFilter = edit.resizeFilter == 0
        ? TxdResizeFilter::Nearest
        : TxdResizeFilter::Bilinear;
    options.powerOfTwo = edit.powerOfTwo;
    options.generateMipmaps = edit.generateMipmaps;
    TxdTexture candidate =
        m_textures[static_cast<size_t>(textureIndex)];
    std::string error;
    if (!candidate.importFromFile(
            path,
            indexToFormat(edit.outputFormat),
            options,
            &error)) {
        Log::error("import failed: %s", error.c_str());
        return;
    }
    m_textures[static_cast<size_t>(textureIndex)] = std::move(candidate);
    m_file.textures = m_textures;
    edit.effects.reset();
    edit.pendingChanges = false;
    edit.previewDirty = true;
    rebuildPreview(textureIndex);
    if (textureIndex == m_selected)
        uploadPreview(textureIndex);
    refreshFilter();
    const auto& imported =
        m_textures[static_cast<size_t>(textureIndex)];
    Log::info(
        "imported %s into '%s' (%ux%u, %u mip levels)",
        path.c_str(),
        imported.name.c_str(),
        imported.width,
        imported.height,
        imported.numLevels);
}
void TxdEditor::doExportPng()
{
    if (m_selected < 0 ||
        m_selected >= static_cast<int>(m_textures.size()) ||
        !onRequestSaveFile)
        return;
    auto& edit = m_edits[static_cast<size_t>(m_selected)];
    if (edit.previewDirty) rebuildPreview(m_selected);
    const auto& tex = m_textures[static_cast<size_t>(m_selected)];
    const std::string suggested =
        (tex.name.empty() ? "texture" : tex.name) + ".png";
    const int target = m_selected;
    onRequestSaveFile(
        "Export texture as PNG",
        suggested,
        {"png"},
        [this, target](const std::string& path) {
            if (target < 0 ||
                target >= static_cast<int>(m_textures.size()))
                return;
            auto& currentEdit = m_edits[static_cast<size_t>(target)];
            if (currentEdit.previewDirty)
                rebuildPreview(target);
            std::string error;
            if (!m_textures[static_cast<size_t>(target)].exportToPng(
                    path,
                    &currentEdit.previewRgba,
                    currentEdit.previewW,
                    currentEdit.previewH,
                    &error)) {
                Log::error("export failed: %s", error.c_str());
                return;
            }
            Log::info("exported to %s", path.c_str());
        });
}
void TxdEditor::doSavePimg()
{
    if (m_textures.empty() || m_edits.size() != m_textures.size())
        return;
    std::vector<TxdTexture> candidates = m_textures;
    std::vector<size_t> committed;
    static std::atomic<unsigned long long> sequence{0};
    for (size_t i = 0; i < m_edits.size(); ++i) {
        auto& edit = m_edits[i];
        if (!edit.pendingChanges)
            continue;
        if (edit.previewDirty)
            rebuildPreview(static_cast<int>(i));
        if (edit.previewW <= 0 || edit.previewH <= 0 ||
            edit.previewRgba.empty()) {
            Log::error(
                "PIMG batch save rejected: invalid preview for texture %s",
                m_textures[i].name.c_str());
            return;
        }
        const size_t pixels =
            static_cast<size_t>(edit.previewW) *
            static_cast<size_t>(edit.previewH);
        if (pixels > SIZE_MAX / 4 ||
            edit.previewRgba.size() != pixels * 4) {
            Log::error(
                "PIMG batch save rejected: RGBA size mismatch for %s",
                m_textures[i].name.c_str());
            return;
        }
        std::error_code fsError;
        const auto tempDir =
            std::filesystem::temp_directory_path(fsError);
        if (fsError) {
            Log::error("PIMG cannot locate temporary directory");
            return;
        }
        const auto tempPath =
            tempDir /
            ("aws_pimg_2.15_" +
             std::to_string(sequence.fetch_add(1)) + ".png");
        std::string error;
        if (!png::saveRGBA(
                tempPath.string(),
                edit.previewW,
                edit.previewH,
                edit.previewRgba,
                &error)) {
            Log::error("PIMG temporary PNG failed: %s", error.c_str());
            return;
        }
        TxdTexture candidate = candidates[i];
        TxdImportOptions options;
        options.width = 0;
        options.height = 0;
        options.powerOfTwo = false;
        options.generateMipmaps = edit.generateMipmaps;
        const bool encoded = candidate.importFromFile(
            tempPath.string(),
            indexToFormat(edit.outputFormat),
            options,
            &error);
        std::filesystem::remove(tempPath, fsError);
        if (!encoded) {
            Log::error(
                "PIMG batch encoding failed for '%s': %s",
                candidate.name.c_str(),
                error.c_str());
            return;
        }
        candidates[i] = std::move(candidate);
        committed.push_back(i);
    }
    if (committed.empty()) {
        Log::info("PIMG: there are no pending changes to commit");
        return;
    }
    m_textures = std::move(candidates);
    m_file.textures = m_textures;
    if (m_pimgNoReset &&
        m_selected >= 0 &&
        m_selected < static_cast<int>(m_edits.size())) {
        copyPimgSettings(
            m_pimgTemplate,
            m_edits[static_cast<size_t>(m_selected)]);
        m_hasPimgTemplate = true;
    }
    for (size_t i : committed) {
        auto& edit = m_edits[i];
        edit.effects.reset();
        edit.targetWidth = 0;
        edit.targetHeight = 0;
        edit.resizeFilter = 1;
        edit.resampleAlgorithm = 1;
        edit.alphaAwareResampling = true;
        edit.powerOfTwo = true;
        edit.generateMipmaps = true;
        edit.pendingChanges = false;
        edit.previewDirty = true;
    }
    rebuildAllPreviews();
    if (m_selected >= 0)
        uploadPreview(m_selected);
    refreshFilter();
    Log::info(
        "PIMG batch committed: %zu texture(s)",
        committed.size());
}
void TxdEditor::doSaveTxd()
{
    if (m_filePath.empty()) {
        Log::error("save TXD rejected: no destination path");
        return;
    }
    for (size_t i = 0; i < m_edits.size(); ++i) {
        if (m_edits[i].pendingChanges) {
            Log::warn(
                "Save PIMG first: texture '%s' has uncommitted PIMG changes",
                m_textures[i].name.c_str());
            return;
        }
    }
    m_file.textures = m_textures;
    std::string backupError;
    if (!integrity::backupBeforeSave(m_filePath, &backupError)) {
        Log::error(
            "save TXD rejected: AWSBK creation failed: %s",
            backupError.c_str());
        return;
    }
    std::string error;
    if (!m_file.save(m_filePath, &error)) {
        Log::error("save TXD failed: %s", error.c_str());
        return;
    }
    std::string metadataError;
    if (!integrity::recordSaved(m_filePath, &metadataError)) {
        Log::error(
            "TXD saved, but AWSMETA update failed: %s",
            metadataError.c_str());
        return;
    }
    Log::info(
        "TXD saved with AWSBK and updated AWSMETA: %s",
        m_filePath.c_str());
}
void TxdEditor::drawToolbar()
{
    ImGui::PushStyleVar(
        ImGuiStyleVar_FramePadding,
        ImVec2(10, 6));
    if (ImGui::Button("Import PNG..."))
        doImportPng();
    ImGui::SameLine();
    if (ImGui::Button("Export PNG..."))
        doExportPng();
    ImGui::SameLine();
    if (ImGui::Button("Save TXD"))
        doSaveTxd();
    ImGui::SameLine();
    ImGui::Checkbox("PIMG", &m_showEffects);
    ImGui::SameLine();
    if (ImGui::Checkbox("PIMG No Reset", &m_pimgNoReset)) {
        if (!m_pimgNoReset) {
            m_hasPimgTemplate = false;
        } else if (m_selected >= 0 &&
                   m_selected < static_cast<int>(m_edits.size())) {
            copyPimgSettings(
                m_pimgTemplate,
                m_edits[static_cast<size_t>(m_selected)]);
            m_hasPimgTemplate = true;
        }
    }
    ImGui::SameLine();
    ImGui::Checkbox("Checker", &m_showChecker);
    ImGui::SameLine();
    ImGui::Checkbox("Grid", &m_gridOverlay);
    ImGui::PopStyleVar();
    ImGui::Separator();
    ImGui::Spacing();
}
void TxdEditor::draw()
{
    if (m_textures.empty()) { drawEmptyState(); return; }
    drawToolbar();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float leftW = avail.x * m_hSplit.ratio - kSplitter * 0.5f;
    const float rightW = avail.x - leftW - kSplitter;
    ImGui::BeginChild("txd.left", ImVec2(leftW, avail.y), ImGuiChildFlags_Border);
    drawList();
    ImGui::EndChild();
    ImGui::SameLine(0.0f, 0.0f);
    verticalSplitter("txd.split", m_hSplit, avail.x, avail.y, kSplitter);
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::BeginChild(
        "txd.right",
        ImVec2(rightW, avail.y),
        ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);
    {
        const ImVec2 inner = ImGui::GetContentRegionAvail();
        const float previewH = inner.y * m_vRight.ratio - kSplitter * 0.5f;
        const float effectsW = m_showEffects ? 260.0f : 0.0f;
        const float previewW = inner.x - effectsW - (m_showEffects ? 8.0f : 0.0f);
        ImGui::BeginChild(
            "txd.preview",
            ImVec2(previewW, previewH),
            ImGuiChildFlags_Border,
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse
        );
        drawPreview();
        ImGui::EndChild();
        if (m_showEffects) {
            ImGui::SameLine(0.0f, 8.0f);
            ImGui::BeginChild("txd.effects", ImVec2(effectsW, previewH), ImGuiChildFlags_Border);
            drawEffectsPanel();
            ImGui::EndChild();
        }
        horizontalSplitter("txd.split_right", m_vRight, inner.y, inner.x, kSplitter);
        ImGui::BeginChild("txd.meta", ImVec2(0, 0), ImGuiChildFlags_Border);
        drawMetadata();
        ImGui::EndChild();
    }
    ImGui::EndChild();
}
void TxdEditor::drawEmptyState()
{
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    ImGui::SetCursorPos(ImVec2(avail.x * 0.5f - 200.0f, avail.y * 0.35f));
    ImGui::BeginGroup();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.94f, 0.98f, 1.0f));
    ImGui::SetWindowFontScale(1.25f);
    ImGui::TextUnformatted("TXD workspace");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::TextDisabled("Open a RenderWare texture dictionary (.txd)");
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, accentVec4(0.95f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentVec4(1.0f));
    if (ImGui::Button("  Open TXD file...  ", ImVec2(260, 38))) {
        if (onRequestOpen) onRequestOpen();
    }
    ImGui::PopStyleColor(2);
    ImGui::EndGroup();
}
void TxdEditor::drawList()
{
    paneHeader("Textures", m_filePath.empty() ? nullptr : m_filePath.c_str());
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##txdfilter", "Filter...", m_filterBuf, sizeof(m_filterBuf)))
        refreshFilter();
    ImGui::TextDisabled("%zu textures", m_textures.size());
    ImGui::Spacing();
    ImGui::BeginChild("##txdlist", ImVec2(0, 0), ImGuiChildFlags_None);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(m_filtered.size()));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const int idx = m_filtered[static_cast<size_t>(row)];
            const TxdTexture& t = m_textures[static_cast<size_t>(idx)];
            ImGui::PushID(idx);
            char label[192];
            std::snprintf(label, sizeof(label), "%-22s %ux%u  %s",
                          t.name.c_str(), t.width, t.height, txdFormatName(t.format));
            if (ImGui::Selectable(label, idx == m_selected)) {
                if (idx != m_selected && m_pimgNoReset) {
                    const TextureEdit* source = nullptr;
                    if (m_hasPimgTemplate) {
                        source = &m_pimgTemplate;
                    } else if (m_selected >= 0 &&
                               m_selected < static_cast<int>(m_edits.size())) {
                        source = &m_edits[static_cast<size_t>(m_selected)];
                    }
                    if (source)
                        copyPimgSettings(
                            m_edits[static_cast<size_t>(idx)],
                            *source);
                }
                m_selected = idx;
                m_zoom = 1.0f;
                m_panX = 0.0f;
                m_panY = 0.0f;
                rebuildPreview(idx);
                uploadPreview(idx);
            }
            if (ImGui::BeginPopupContextItem("##ctx")) {
                if (ImGui::MenuItem("Export PNG...")) doExportPng();
                if (ImGui::MenuItem("Import PNG...")) doImportPng();
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}
void TxdEditor::drawPreview()
{
    paneHeader("Preview");
    if (m_selected < 0) { ImGui::TextDisabled("Select a texture."); return; }
    ImGui::SetNextItemWidth(160.0f);
    int mode = static_cast<int>(m_viewMode);
    const char* modes[] = {"RGBA", "RGB", "Alpha", "Red", "Green", "Blue", "Luminance"};
    if (ImGui::Combo("##viewmode", &mode, modes, IM_ARRAYSIZE(modes))) {
        m_viewMode = static_cast<TxdViewMode>(mode);
        uploadPreview(m_selected);
    }
    ImGui::SameLine();
    if (ImGui::Button("Fit")) {
        m_zoom = 1.0f;
        m_panX = 0.0f;
        m_panY = 0.0f;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(140.0f);
    ImGui::SliderFloat("##zoom", &m_zoom, 0.1f, 8.0f, "%.2fx");
    const TxdTexture& t = m_textures[static_cast<size_t>(m_selected)];
    if (!t.decoded) { ImGui::TextDisabled("Decoding failed for this texture."); return; }
    if (!m_glTex.valid() ||
        m_glTex.width() <= 0 ||
        m_glTex.height() <= 0) {
        ImGui::TextDisabled("Texture not uploaded.");
        return;
    }
    ImGui::BeginChild(
        "##txd.image.viewport",
        ImVec2(0, 0),
        ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoBackground
    );
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (avail.x <= 1.0f || avail.y <= 1.0f) {
        ImGui::TextDisabled("Preview area is too small.");
        ImGui::EndChild();
        return;
    }
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (m_showChecker) {
        drawCheckerboard(
            dl,
            origin,
            ImVec2(origin.x + avail.x, origin.y + avail.y)
        );
    }
    ImGui::InvisibleButton("##txd.viewport.input", avail);
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
        m_zoom *= std::pow(1.15f, ImGui::GetIO().MouseWheel);
        m_zoom = std::max(0.1f, std::min(8.0f, m_zoom));
    }
    if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        const ImVec2 delta = ImGui::GetIO().MouseDelta;
        m_panX += delta.x;
        m_panY += delta.y;
    }
    const float tw = static_cast<float>(m_glTex.width());
    const float th = static_cast<float>(m_glTex.height());
    const float scale = std::min(
        avail.x / tw,
        avail.y / th
    );
    if (scale <= 0.0f || !std::isfinite(scale)) {
        ImGui::TextDisabled("Invalid preview scale.");
        ImGui::EndChild();
        return;
    }
    const float zoom = std::max(0.1f, std::min(8.0f, m_zoom));
    const ImVec2 imageSize(
        tw * scale * zoom,
        th * scale * zoom
    );
    const ImVec2 imagePos(
        origin.x + (avail.x - imageSize.x) * 0.5f + m_panX,
        origin.y + (avail.y - imageSize.y) * 0.5f + m_panY
    );
    const ImVec2 imageEnd(
        imagePos.x + imageSize.x,
        imagePos.y + imageSize.y
    );
    dl->PushClipRect(
        origin,
        ImVec2(origin.x + avail.x, origin.y + avail.y),
        true
    );
    if (m_gridOverlay) {
        const float cell = std::max(1.0f, 16.0f * scale * zoom);
        for (float x = imagePos.x; x < imageEnd.x; x += cell) {
            dl->AddLine(
                ImVec2(x, imagePos.y),
                ImVec2(x, imageEnd.y),
                IM_COL32(255, 255, 255, 40)
            );
        }
        for (float y = imagePos.y; y < imageEnd.y; y += cell) {
            dl->AddLine(
                ImVec2(imagePos.x, y),
                ImVec2(imageEnd.x, y),
                IM_COL32(255, 255, 255, 40)
            );
        }
    }
    dl->AddImage(
        m_glTex.imguiId(),
        imagePos,
        imageEnd,
        ImVec2(0, 0),
        ImVec2(1, 1),
        IM_COL32(255, 255, 255, 255)
    );
    dl->AddRect(
        imagePos,
        imageEnd,
        IM_COL32(255, 255, 255, 40)
    );
    dl->PopClipRect();
    ImGui::EndChild();
}
void TxdEditor::copyPimgSettings(
    TextureEdit& destination,
    const TextureEdit& source)
{
    destination.effects = source.effects;
    destination.outputFormat = source.outputFormat;
    destination.targetWidth = source.targetWidth;
    destination.targetHeight = source.targetHeight;
    destination.resizeFilter = source.resizeFilter;
    destination.resampleAlgorithm = source.resampleAlgorithm;
    destination.alphaAwareResampling = source.alphaAwareResampling;
    destination.powerOfTwo = source.powerOfTwo;
    destination.generateMipmaps = source.generateMipmaps;
    destination.pendingChanges = source.pendingChanges;
    destination.previewDirty = true;
}
void TxdEditor::drawEffectsPanel()
{
    paneHeader("PIMG — Process Image");
    if (m_selected < 0 ||
        m_selected >= static_cast<int>(m_textures.size())) {
        ImGui::TextDisabled("Select a texture.");
        return;
    }
    auto& edit = m_edits[static_cast<size_t>(m_selected)];
    auto& e = edit.effects;
    bool changed = false;
    ImGui::PushItemWidth(-1.0f);
    ImGui::Checkbox("Apply-to-All", &m_applyToAll);
    ImGui::TextDisabled(
        m_applyToAll
            ? "Changes are previewed on every texture."
            : "Changes affect the selected texture only.");
    ImGui::Separator();
    ImGui::TextDisabled("Image processing");
    changed |= ImGui::SliderFloat(
        "##bright", &e.brightness, -1.0f, 1.0f, "Brightness %.2f");
    changed |= ImGui::SliderFloat(
        "##contrast", &e.contrast, 0.0f, 2.0f, "Contrast   %.2f");
    changed |= ImGui::SliderFloat(
        "##gamma", &e.gamma, 0.5f, 2.0f, "Gamma      %.2f");
    changed |= ImGui::SliderFloat(
        "##sat", &e.saturation, 0.0f, 2.0f, "Saturation %.2f");
    changed |= ImGui::SliderFloat(
        "##hue", &e.hue, -180.0f, 180.0f, "Hue        %.0f deg");
    changed |= ImGui::SliderFloat(
        "##sharpen", &e.sharpen, 0.0f, 2.0f, "Sharpen    %.2f");
    changed |= ImGui::SliderFloat(
        "##alpha", &e.alphaScale, 0.0f, 1.0f, "Alpha      %.2f");
    ImGui::Spacing();
    ImGui::TextDisabled("Tint");
    changed |= ImGui::SliderFloat(
        "##tintR", &e.tintR, 0.0f, 2.0f, "R %.2f");
    changed |= ImGui::SliderFloat(
        "##tintG", &e.tintG, 0.0f, 2.0f, "G %.2f");
    changed |= ImGui::SliderFloat(
        "##tintB", &e.tintB, 0.0f, 2.0f, "B %.2f");
    ImGui::Spacing();
    ImGui::TextDisabled("Transforms");
    changed |= ImGui::Checkbox("Flip H", &e.flipH);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Flip V", &e.flipV);
    changed |= ImGui::Checkbox("Invert", &e.invertColors);
    ImGui::TextDisabled("Rotate");
    if (ImGui::Button(" 0 ", ImVec2(42, 0))) {
        e.rotate90 = 0;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(" 90", ImVec2(42, 0))) {
        e.rotate90 = 1;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("180", ImVec2(42, 0))) {
        e.rotate90 = 2;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("270", ImVec2(42, 0))) {
        e.rotate90 = 3;
        changed = true;
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("Resize / Upscaling algorithm");
    static const char* algorithms[] = {
        "Nearest Neighbor",
        "Bilinear",
        "Bicubic (Keys, a = -0.75)",
        "Catmull-Rom",
        "Mitchell-Netravali",
        "Lanczos 2",
        "Lanczos 3",
        "Lanczos 4",
        "Area / Box",
        "Gaussian",
        "Scale2x — Pixel Art",
        "Scale3x — Pixel Art",
        "EDI-2x — Local Diagonal Gradient"
    };
    edit.resampleAlgorithm = std::max(
        0, std::min(12, edit.resampleAlgorithm));
    changed |= ImGui::Combo(
        "Algorithm",
        &edit.resampleAlgorithm,
        algorithms,
        IM_ARRAYSIZE(algorithms));
    static const char* descriptions[] = {
        "Nearest Neighbor: preserves exact source pixels. Useful for pixel art and hard-edged textures.",
        "Bilinear: smooth interpolation using the nearest 2x2 neighborhood. Fast and simple.",
        "Bicubic: Keys cubic convolution (a = -0.75). Sharper reconstruction with a wider neighborhood.",
        "Catmull-Rom: cubic interpolation (a = -0.5). A sharper cubic filter for general textures.",
        "Mitchell-Netravali: balanced cubic reconstruction designed to reduce ringing and excessive softness.",
        "Lanczos 2: windowed-sinc reconstruction with a 2-lobe window.",
        "Lanczos 3: windowed-sinc reconstruction with a 3-lobe window. A useful general-purpose high-quality filter.",
        "Lanczos 4: wider windowed-sinc reconstruction. More detail retention, with a higher chance of ringing.",
        "Area / Box: coverage-based averaging. Particularly useful when reducing image dimensions.",
        "Gaussian: smooth Gaussian-weighted reconstruction.",
        "Scale2x: exact 2x edge-aware pixel-art enlargement using the classic Scale2x neighborhood rules.",
        "Scale3x: exact 3x edge-aware pixel-art enlargement using the classic Scale3x neighborhood rules.",
        "EDI-2x: deterministic local diagonal-gradient variant. It selects a diagonal interpolation direction from neighboring color gradients."
    };
    ImGui::TextWrapped(
        "%s",
        descriptions[edit.resampleAlgorithm]);
    ImGui::Spacing();
    ImGui::TextDisabled("Output / Resolution");
    const char* formats[] = {
        "DXT1",
        "DXT5",
        "A8R8G8B8",
        "R5G6B5"
    };
    if (edit.outputFormat < 0)
        edit.outputFormat =
            formatToIndex(m_textures[static_cast<size_t>(m_selected)].format);
    changed |= ImGui::Combo(
        "Output format",
        &edit.outputFormat,
        formats,
        IM_ARRAYSIZE(formats));
    int width = edit.targetWidth;
    int height = edit.targetHeight;
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputInt("Width (0 = source)", &width)) {
        edit.targetWidth = std::max(0, std::min(8192, width));
        changed = true;
    }
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputInt("Height (0 = source)", &height)) {
        edit.targetHeight = std::max(0, std::min(8192, height));
        changed = true;
    }
    if (edit.resampleAlgorithm >= 10) {
        ImGui::TextDisabled(
            "Pixel-art algorithms use their fixed 2x or 3x scale.");
    }
    changed |= ImGui::Checkbox(
        "Power-of-two dimensions",
        &edit.powerOfTwo);
    changed |= ImGui::Checkbox(
        "Premultiplied-alpha resampling",
        &edit.alphaAwareResampling);
    changed |= ImGui::Checkbox(
        "Generate mipmaps",
        &edit.generateMipmaps);
    if (changed) {
        edit.pendingChanges = true;
        edit.previewDirty = true;
        if (m_pimgNoReset) {
            copyPimgSettings(m_pimgTemplate, edit);
            m_hasPimgTemplate = true;
        }
        if (m_applyToAll) {
            for (size_t i = 0; i < m_edits.size(); ++i) {
                if (static_cast<int>(i) == m_selected)
                    continue;
                copyPimgSettings(m_edits[i], edit);
                m_edits[i].pendingChanges = true;
            }
            rebuildAllPreviews();
        } else {
            rebuildPreview(m_selected);
        }
        uploadPreview(m_selected);
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled(
        "Preview: %d x %d",
        edit.previewW,
        edit.previewH);
    ImGui::TextDisabled(
        "Source: %u x %u",
        m_textures[static_cast<size_t>(m_selected)].width,
        m_textures[static_cast<size_t>(m_selected)].height);
    if (edit.pendingChanges)
        ImGui::TextColored(
            ImVec4(1.0f, 0.72f, 0.25f, 1.0f),
            "Uncommitted PIMG changes");
    ImGui::PushStyleColor(
        ImGuiCol_Button,
        accentVec4(0.85f));
    ImGui::PushStyleColor(
        ImGuiCol_ButtonHovered,
        accentVec4(1.0f));
    if (ImGui::Button("Save PIMG", ImVec2(-1, 34)))
        doSavePimg();
    ImGui::PopStyleColor(2);
    if (ImGui::Button("Reset PIMG", ImVec2(-1, 28))) {
        e.reset();
        edit.targetWidth = 0;
        edit.targetHeight = 0;
        edit.resizeFilter = 1;
        edit.resampleAlgorithm = 1;
        edit.alphaAwareResampling = true;
        edit.powerOfTwo = true;
        edit.generateMipmaps = true;
        edit.pendingChanges = true;
        edit.previewDirty = true;
        rebuildPreview(m_selected);
        uploadPreview(m_selected);
    }
    ImGui::PopItemWidth();
}
void TxdEditor::drawMetadata()
{
    paneHeader("Texture data");
    if (m_selected < 0) { ImGui::TextDisabled("Nothing selected."); return; }
    const TxdTexture& t = m_textures[static_cast<size_t>(m_selected)];
    ImGui::BeginChild("##txdmeta", ImVec2(0, 0), ImGuiChildFlags_None);
    keyValue("Name", "%s", t.name.c_str());
    if (!t.maskName.empty()) keyValue("Mask", "%s", t.maskName.c_str());
    keyValue("Dimensions", "%u x %u", t.width, t.height);
    keyValue("Format", "%s (d3d 0x%08X)", txdFormatName(t.format), t.d3dFormat);
    keyValue("Raster format", "0x%08X", t.rasterFormat);
    keyValue("Depth / levels", "%u bpp / %u", t.depth, t.numLevels);
    keyValue("Platform", "%u", t.platformId);
    keyValue("Flags", "0x%02X (alpha: %s)", t.flags, t.hasAlphaChannel ? "yes" : "no");
    keyValue("Preview", "%dx%d", m_edits[static_cast<size_t>(m_selected)].previewW,
             m_edits[static_cast<size_t>(m_selected)].previewH);
    ImGui::Spacing();
    ImGui::TextDisabled("Mip chain");
    for (size_t i = 0; i < t.mips.size(); ++i)
        ImGui::BulletText("L%zu  %ux%u  %s", i, t.mips[i].width, t.mips[i].height,
                          formatBytes(t.mips[i].raw.size()).c_str());
    ImGui::EndChild();
}
} 
