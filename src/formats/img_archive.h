#pragma once
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>
namespace ws {
enum class ImgVersion { Unknown, Ver1, Ver2 };
struct ImgEntry {
    std::string name;
    uint64_t offsetBytes = 0;
    uint64_t exactByteSize = 0;
    uint32_t offsetSectors = 0;
    uint16_t streamingSectors = 0;
    uint16_t sizeSectors = 0;
    uint32_t byteSize() const {
        return exactByteSize > UINT32_MAX ? UINT32_MAX
                                          : static_cast<uint32_t>(exactByteSize);
    }
};
class ImgArchive {
public:
    ImgArchive() = default;
    ~ImgArchive() { close(); }
    ImgArchive(const ImgArchive&) = delete;
    ImgArchive& operator=(const ImgArchive&) = delete;
    bool open(const std::string& path, std::string* err);
    void close();
    bool isOpen() const { return m_open; }
    const std::string& path() const { return m_path; }
    const std::string& fileName() const { return m_fileName; }
    ImgVersion version() const { return m_version; }
    const std::vector<ImgEntry>& entries() const { return m_entries; }
    bool readEntry(size_t index, std::vector<uint8_t>& out, std::string* err) const;
    bool extractEntry(size_t index, const std::string& outPath, std::string* err) const;
    bool addEntry(const std::string& name,
                  const std::vector<uint8_t>& bytes,
                  std::string* err);
    bool replaceEntry(size_t index,
                      const std::vector<uint8_t>& bytes,
                      std::string* err);
    bool renameEntry(size_t index,
                     const std::string& newName,
                     std::string* err);
    bool removeEntry(size_t index, std::string* err);
    bool save(std::string* err);
    bool dirty() const { return m_dirty; }
    int findEntry(const std::string& name) const;
    uint64_t archiveBytes() const { return m_fileSize; }
private:
    mutable std::ifstream m_stream;
    std::string m_path;
    std::string m_fileName;
    std::vector<ImgEntry> m_entries;
    ImgVersion m_version = ImgVersion::Unknown;
    uint64_t m_fileSize = 0;
    bool m_open = false;
    bool m_dirty = false;
    std::vector<std::vector<uint8_t>> m_modifiedPayloads;
    std::vector<bool> m_payloadModified;
};
ImgVersion imgDetectVersion(const uint8_t* header, size_t size);
} 
