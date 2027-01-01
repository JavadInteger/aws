#include "render/gl_texture.h"
#if defined(_WIN32)
#  include <windows.h>
#endif
#include <GL/gl.h>
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#include <cstdio>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <limits>
namespace ws {
GLTexture::~GLTexture() { destroy(); }
void GLTexture::destroy()
{
    if (m_id != 0) {
        GLuint id = m_id;
        glDeleteTextures(1, &id);
        m_id = 0;
    }
    m_width = 0;
    m_height = 0;
    m_uploaded = false;
}
void GLTexture::upload(int width, int height, const uint8_t* rgba)
{
    m_uploaded = false;
    m_width = 0;
    m_height = 0;
    if (width <= 0 || height <= 0 || !rgba) {
        std::fprintf(stderr, "[gl_tex] upload refused w=%d h=%d data=%p\n",
                     width, height, static_cast<const void*>(rgba));
        return;
    }
    if (m_id == 0) {
        GLuint id = 0;
        glGenTextures(1, &id);
        if (id == 0) {
            m_width = 0;
            m_height = 0;
            std::fprintf(stderr, "[gl_tex] glGenTextures failed\n");
            return;
        }
        m_id = id;
    }
    while (glGetError() != GL_NO_ERROR) {}
    glBindTexture(GL_TEXTURE_2D, m_id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    const GLenum uploadErr = glGetError();
    GLint gpuWidth = 0;
    GLint gpuHeight = 0;
    glGetTexLevelParameteriv(
        GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &gpuWidth);
    glGetTexLevelParameteriv(
        GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &gpuHeight);
    const GLenum dimensionErr = glGetError();
    GLint oldPackAlignment = 4;
    GLint oldPackRowLength = 0;
    glGetIntegerv(GL_PACK_ALIGNMENT, &oldPackAlignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &oldPackRowLength);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    std::vector<uint8_t> readback;
    const size_t maxSize = std::numeric_limits<size_t>::max();
    if (gpuWidth > 0 && gpuHeight > 0 &&
        static_cast<size_t>(gpuWidth) <=
            maxSize / 4 / static_cast<size_t>(gpuHeight)) {
        readback.resize(
            static_cast<size_t>(gpuWidth) *
            static_cast<size_t>(gpuHeight) * 4);
        glGetTexImage(
            GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE,
            readback.data());
    }
    const GLenum readbackErr = glGetError();
    glPixelStorei(GL_PACK_ALIGNMENT, oldPackAlignment);
    glPixelStorei(GL_PACK_ROW_LENGTH, oldPackRowLength);
    if (!readback.empty()) {
        const size_t count = readback.size() / 4;
        const size_t samples[] = {0, count / 2, count - 1};
        unsigned int lo[4] = {255, 255, 255, 255};
        unsigned int hi[4] = {0, 0, 0, 0};
        uint64_t nonzeroRGB = 0;
        uint64_t nonOpaqueAlpha = 0;
        for (size_t i = 0; i < count; ++i) {
            const uint8_t* px = readback.data() + i * 4;
            for (int c = 0; c < 4; ++c) {
                lo[c] = std::min(
                    lo[c], static_cast<unsigned int>(px[c]));
                hi[c] = std::max(
                    hi[c], static_cast<unsigned int>(px[c]));
            }
            if (px[0] || px[1] || px[2]) ++nonzeroRGB;
            if (px[3] != 255) ++nonOpaqueAlpha;
        }
        std::fprintf(stderr,
            "[gl_tex-inspect] id=%u gpu=%dx%d "
            "R=%u..%u G=%u..%u B=%u..%u A=%u..%u "
            "nonzeroRGB=%llu nonOpaqueA=%llu\n",
            m_id, gpuWidth, gpuHeight,
            lo[0], hi[0], lo[1], hi[1], lo[2], hi[2],
            lo[3], hi[3],
            static_cast<unsigned long long>(nonzeroRGB),
            static_cast<unsigned long long>(nonOpaqueAlpha));
        for (size_t i : samples) {
            const uint8_t* px = readback.data() + i * 4;
            std::fprintf(stderr,
                "[gl_tex-inspect] gpu sample[%zu]=(%u,%u,%u,%u)\n",
                i, px[0], px[1], px[2], px[3]);
        }
    }
    std::fprintf(stderr,
        "[gl_tex-inspect] uploadErr=0x%04X "
        "dimensionErr=0x%04X readbackErr=0x%04X "
        "requested=%dx%d actual=%dx%d\n",
        uploadErr, dimensionErr, readbackErr,
        width, height, gpuWidth, gpuHeight);
    glBindTexture(GL_TEXTURE_2D, 0);
    const GLenum err = uploadErr != GL_NO_ERROR
        ? uploadErr
        : (dimensionErr != GL_NO_ERROR
            ? dimensionErr : readbackErr);
    if (err != GL_NO_ERROR || m_id == 0) {
        std::fprintf(stderr, "[gl_tex] upload FAILED id=%u %dx%d err=0x%04X\n",
                     m_id, width, height, err);
        m_width = 0;
        m_height = 0;
        return;
        m_uploaded = false;
    }
    m_width = width;
    m_height = height;
    m_uploaded = true;
    std::fprintf(stderr, "[gl_tex] uploaded id=%u %dx%d\n", m_id, width, height);
}
} 
