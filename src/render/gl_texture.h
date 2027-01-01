#pragma once
#include <cstdint>
namespace ws {
class GLTexture {
public:
    GLTexture() = default;
    ~GLTexture();
    GLTexture(const GLTexture&) = delete;
    GLTexture& operator=(const GLTexture&) = delete;
    void upload(int width, int height, const uint8_t* rgba);
    void destroy();
    unsigned int id() const { return m_id; }
    int width() const { return m_width; }
    int height() const { return m_height; }
    bool valid() const { return m_id != 0 && m_uploaded; }
    void* imguiId() const { return reinterpret_cast<void*>(static_cast<intptr_t>(m_id)); }
private:
    unsigned int m_id = 0;
    int m_width = 0;
    int m_height = 0;
    bool m_uploaded = false;
};
} 
