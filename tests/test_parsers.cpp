#include "core/aws_file_integrity.h"
#include "formats/txd.h"
#include "formats/image_resampler.h"
#include "formats/dxt.h"
#include "formats/dff.h"
#include "formats/img_archive.h"
#include <cstdio>
#include <cctype>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
int main(int argc, char** argv)
{
    if (argc == 2 && std::string(argv[1]) == "--self-test") {
        std::vector<uint8_t> rgba;
        const uint8_t dxt1[8] = {};
        const uint8_t dxt3[16] = {};
        const uint8_t dxt5[16] = {};
        bool ok = true;
        {
            const std::string input = "abc";
            const std::string digest = ws::integrity::sha256(
                reinterpret_cast<const uint8_t*>(input.data()),
                input.size());
            if (digest !=
                "ba7816bf8f01cfea414140de5dae2223"
                "b00361a396177a9cb410ff61f20015ad") {
                std::printf("FAIL: AWS SHA-256 known-answer test\n");
                ok = false;
            }
        }
        {
            std::vector<uint8_t> source = {
                255, 0, 0, 255,
                0, 255, 0, 255,
                0, 0, 255, 255,
                255, 255, 255, 255
            };
            std::vector<uint8_t> scaled;
            std::string error;
            if (!ws::resample::resize(
                    source, 2, 2, 4, 4,
                    ws::resample::Algorithm::Scale2x,
                    true, scaled, &error) ||
                scaled.size() != 4u * 4u * 4u) {
                std::printf(
                    "FAIL: Scale2x failed: %s\n",
                    error.c_str());
                ok = false;
            }
            if (!ws::resample::resize(
                    source, 2, 2, 6, 6,
                    ws::resample::Algorithm::Scale3x,
                    true, scaled, &error) ||
                scaled.size() != 6u * 6u * 4u) {
                std::printf(
                    "FAIL: Scale3x failed: %s\n",
                    error.c_str());
                ok = false;
            }
            if (!ws::resample::resize(
                    source, 2, 2, 4, 4,
                    ws::resample::Algorithm::EDI2x,
                    true, scaled, &error) ||
                scaled.size() != 4u * 4u * 4u) {
                std::printf(
                    "FAIL: EDI-2x failed: %s\n",
                    error.c_str());
                ok = false;
            }
            const ws::resample::Algorithm filters[] = {
                ws::resample::Algorithm::Nearest,
                ws::resample::Algorithm::Bilinear,
                ws::resample::Algorithm::Bicubic,
                ws::resample::Algorithm::CatmullRom,
                ws::resample::Algorithm::MitchellNetravali,
                ws::resample::Algorithm::Lanczos2,
                ws::resample::Algorithm::Lanczos3,
                ws::resample::Algorithm::Lanczos4,
                ws::resample::Algorithm::Area,
                ws::resample::Algorithm::Gaussian
            };
            for (const auto filter : filters) {
                if (!ws::resample::resize(
                        source, 2, 2, 5, 5,
                        filter, true, scaled, &error) ||
                    scaled.size() != 5u * 5u * 4u) {
                    std::printf(
                        "FAIL: %s resize failed: %s\n",
                        ws::resample::name(filter),
                        error.c_str());
                    ok = false;
                }
            }
            if (ws::resample::resize(
                    source, 2, 2, 5, 5,
                    ws::resample::Algorithm::Scale2x,
                    true, scaled, &error)) {
                std::printf(
                    "FAIL: Scale2x accepted invalid output dimensions\n");
                ok = false;
            }
            std::vector<uint8_t> alphaSource = {
                255, 0, 255, 0,
                0, 0, 255, 255
            };
            if (!ws::resample::resize(
                    alphaSource, 2, 1, 4, 1,
                    ws::resample::Algorithm::Bilinear,
                    true, scaled, &error) ||
                scaled.size() != 16u) {
                std::printf(
                    "FAIL: premultiplied-alpha resize failed: %s\n",
                    error.c_str());
                ok = false;
            } else {
                for (size_t i = 0; i < scaled.size(); i += 4) {
                    if (scaled[i + 3] > 0 && scaled[i] > 8) {
                        std::printf(
                            "FAIL: transparent magenta contaminated visible pixels\n");
                        ok = false;
                        break;
                    }
                }
            }
        }
        if (ws::dxt::decodeDXT1(dxt1, 7, 4, 4, rgba) || !rgba.empty()) {
            std::printf("FAIL: truncated DXT1 was accepted\n");
            ok = false;
        }
        if (ws::dxt::decodeDXT3(dxt3, 15, 4, 4, rgba) || !rgba.empty()) {
            std::printf("FAIL: truncated DXT3 was accepted\n");
            ok = false;
        }
        if (ws::dxt::decodeDXT5(dxt5, 15, 4, 4, rgba) || !rgba.empty()) {
            std::printf("FAIL: truncated DXT5 was accepted\n");
            ok = false;
        }
        if (!ws::dxt::decodeDXT1(dxt1, sizeof(dxt1), 4, 4, rgba) ||
            rgba.size() != 4u * 4u * 4u) {
            std::printf("FAIL: valid DXT1 block was rejected\n");
            ok = false;
        }
        if (!ws::dxt::decodeDXT3(dxt3, sizeof(dxt3), 4, 4, rgba) ||
            rgba.size() != 4u * 4u * 4u) {
            std::printf("FAIL: valid DXT3 block was rejected\n");
            ok = false;
        }
        if (!ws::dxt::decodeDXT5(dxt5, sizeof(dxt5), 4, 4, rgba) ||
            rgba.size() != 4u * 4u * 4u) {
            std::printf("FAIL: valid DXT5 block was rejected\n");
            ok = false;
        }
        if (ok) std::printf("DXT self-test: PASS\n");
        return ok ? 0 : 3;
    }
    if (argc < 2) {
        std::printf("Usage: %s <file.txd|file.dff|file.img> | --self-test\n",
                    argv[0]);
        return 1;
    }
    std::string path = argv[1];
    std::ifstream f(path, std::ios::binary);
    if (!f) { std::printf("Cannot open %s\n", path.c_str()); return 1; }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::printf("File: %s (%zu bytes)\n", path.c_str(), data.size());
    auto dot = path.find_last_of('.');
    std::string ext = (dot == std::string::npos) ? "" : path.substr(dot + 1);
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
    if (ext == "txd") {
        ws::TxdFile txd; std::string err;
        if (!txd.load(data, &err)) { std::printf("TXD FAILED: %s\n", err.c_str()); return 2; }
        std::printf("TXD OK: %zu textures\n", txd.textures.size());
        for (size_t i = 0; i < txd.textures.size() && i < 15; ++i) {
            const auto& t = txd.textures[i];
            std::printf("  [%zu] %s  %ux%u  %s  decoded=%s",
                i, t.name.c_str(), t.width, t.height, ws::txdFormatName(t.format),
                t.decoded ? "yes" : "NO");
            if (!t.mips.empty()) {
                const size_t bx = (static_cast<size_t>(t.width) + 3) / 4;
                const size_t by = (static_cast<size_t>(t.height) + 3) / 4;
                const size_t expected =
                    bx * by * ((t.format == ws::TxdPixelFormat::DXT1) ? 8 : 16);
                std::printf(" raw=%zu expected=%zu",
                            t.mips[0].raw.size(), expected);
            }
            std::printf("\\n");
        }
        return 0;
    }
    if (ext == "dff") {
        ws::DffClump dff; std::string err;
        if (!ws::loadDff(data, dff, &err)) { std::printf("DFF FAILED: %s\n", err.c_str()); return 2; }
        std::printf("DFF OK: %zu geoms, %zu verts, %zu tris\n",
            dff.geometries.size(), dff.totalVertices(), dff.totalTriangles());
        return 0;
    }
    if (ext == "img") {
        ws::ImgArchive img; std::string err;
        if (!img.open(path, &err)) { std::printf("IMG FAILED: %s\n", err.c_str()); return 2; }
        std::printf("IMG OK: %zu entries, %s\n", img.entries().size(),
            img.version() == ws::ImgVersion::Ver2 ? "VER2" : "VER1");
        for (size_t i = 0; i < img.entries().size() && i < 10; ++i)
            std::printf("  [%zu] %s  %u B\n", i, img.entries()[i].name.c_str(),
                img.entries()[i].byteSize());
        return 0;
    }
    std::printf("Unknown ext: %s\n", ext.c_str());
    return 1;
}
