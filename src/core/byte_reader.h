#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
namespace ws {
class ByteReader {
public:
    ByteReader() = default;
    ByteReader(const uint8_t* data, size_t size) : m_data(data), m_size(size) {}
    explicit ByteReader(const std::vector<uint8_t>& buf)
        : m_data(buf.data()), m_size(buf.size()) {}
    void reset(const uint8_t* data, size_t size)
    {
        m_data = data;
        m_size = size;
        m_pos = 0;
        m_ok = true;
    }
    const uint8_t* data() const { return m_data; }
    size_t size() const { return m_size; }
    size_t pos() const { return m_pos; }
    size_t remaining() const { return m_pos <= m_size ? m_size - m_pos : 0; }
    bool ok() const { return m_ok; }
    bool eof() const { return m_pos >= m_size; }
    void seek(size_t p)
    {
        if (p > m_size) {
            m_pos = m_size;
            m_ok = false;
        } else {
            m_pos = p;
        }
    }
    void skip(size_t n)
    {
        if (n > remaining()) {
            m_pos = m_size;
            m_ok = false;
            return;
        }
        m_pos += n;
    }
    bool require(size_t n)
    {
        if (n > remaining() || (n > 0 && m_data == nullptr)) {
            m_ok = false;
            return false;
        }
        return true;
    }
    uint8_t u8()
    {
        if (!require(1)) return 0;
        return m_data[m_pos++];
    }
    int8_t i8() { return static_cast<int8_t>(u8()); }
    uint16_t u16()
    {
        if (!require(2)) return 0;
        const uint16_t v = static_cast<uint16_t>(m_data[m_pos]) |
                           static_cast<uint16_t>(m_data[m_pos + 1] << 8);
        m_pos += 2;
        return v;
    }
    int16_t i16() { return static_cast<int16_t>(u16()); }
    uint32_t u32()
    {
        if (!require(4)) return 0;
        const uint32_t v = static_cast<uint32_t>(m_data[m_pos]) |
                           (static_cast<uint32_t>(m_data[m_pos + 1]) << 8) |
                           (static_cast<uint32_t>(m_data[m_pos + 2]) << 16) |
                           (static_cast<uint32_t>(m_data[m_pos + 3]) << 24);
        m_pos += 4;
        return v;
    }
    int32_t i32() { return static_cast<int32_t>(u32()); }
    float f32()
    {
        const uint32_t v = u32();
        float f = 0.0f;
        std::memcpy(&f, &v, sizeof(f));
        return f;
    }
    bool read(void* dst, size_t n)
    {
        if (!require(n)) return false;
        if (n > 0 && dst == nullptr) {
            m_ok = false;
            return false;
        }
        if (n > 0)
            std::memcpy(dst, m_data + m_pos, n);
        m_pos += n;
        return true;
    }
    bool readVec(std::vector<uint8_t>& out, size_t n)
    {
        if (!require(n)) return false;
        out.assign(m_data + m_pos, m_data + m_pos + n);
        m_pos += n;
        return true;
    }
    std::string fixedString(size_t n)
    {
        if (!require(n)) return {};
        std::string s;
        s.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            const char c = static_cast<char>(m_data[m_pos + i]);
            if (c == '\0') break;
            s.push_back((c >= 0x20 && c <= 0x7E) ? c : '.');
        }
        m_pos += n;
        return s;
    }
private:
    const uint8_t* m_data = nullptr;
    size_t m_size = 0;
    size_t m_pos = 0;
    bool m_ok = true;
};
} 
