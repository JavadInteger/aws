#include "formats/img_archive.h"
#include "core/byte_reader.h"
#include "core/log.h"
#include "core/aws_file_integrity.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <limits>
#include <filesystem>
#include <fstream>
#include <array>
#if defined(_WIN32)
#  include <windows.h>
#endif
namespace ws {
namespace {
constexpr uint64_t kSectorSize = 2048;
std::string upperCopy(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
} 
ImgVersion imgDetectVersion(const uint8_t* header, size_t size)
{
    if (size < 4) return ImgVersion::Unknown;
    if (std::memcmp(header, "VER2", 4) == 0) return ImgVersion::Ver2;
    if (std::memcmp(header, "VER1", 4) == 0) return ImgVersion::Ver1;
    return ImgVersion::Unknown;
}
bool ImgArchive::open(const std::string& path, std::string* err)
{
    close();
    m_stream.open(path, std::ios::binary);
    if (!m_stream.is_open()) {
        if (err) *err = "cannot open '" + path + "'";
        return false;
    }
    m_stream.seekg(0, std::ios::end);
    const std::streamoff endPos = m_stream.tellg();
    if (endPos < 8) {
        if (err) *err = "file is smaller than the IMG header";
        close();
        return false;
    }
    m_fileSize = static_cast<uint64_t>(endPos);
    m_stream.seekg(0, std::ios::beg);
    uint8_t header[8] = {};
    if (!m_stream.read(reinterpret_cast<char*>(header), 8)) {
        if (err) *err = "file is smaller than the IMG header";
        return false;
    }
    m_version = imgDetectVersion(header, sizeof(header));
    if (m_version == ImgVersion::Unknown) {
        if (err) *err = "not an IMG archive (missing VER1/VER2 signature)";
        return false;
    }
    ByteReader hr(header, sizeof(header));
    hr.skip(4);
    const uint32_t count = hr.u32();
    const uint64_t directoryBytes = 8ull + static_cast<uint64_t>(count) * 32ull;
    if (directoryBytes > m_fileSize ||
        static_cast<uint64_t>(count) > static_cast<uint64_t>(SIZE_MAX / 32u)) {
        if (err) *err = "corrupt IMG directory (entry count exceeds file bounds)";
        close();
        return false;
    }
    std::vector<uint8_t> table(static_cast<size_t>(count) * 32);
    if (!m_stream.read(reinterpret_cast<char*>(table.data()),
                       static_cast<std::streamsize>(table.size()))) {
        if (err) *err = "truncated IMG directory";
        return false;
    }
    m_entries.reserve(count);
    m_modifiedPayloads.clear();
    m_payloadModified.clear();
    ByteReader r(table);
    for (uint32_t i = 0; i < count; ++i) {
        ImgEntry e;
        if (m_version == ImgVersion::Ver2) {
            e.offsetSectors = r.u32();
            e.streamingSectors = r.u16();
            e.sizeSectors = r.u16();
            e.name = r.fixedString(24);
            e.offsetBytes = static_cast<uint64_t>(e.offsetSectors) * kSectorSize;
            const uint16_t effectiveSectors =
                e.sizeSectors != 0 ? e.sizeSectors : e.streamingSectors;
            e.exactByteSize =
                static_cast<uint64_t>(effectiveSectors) * kSectorSize;
        } else {
            const uint32_t offsetBytes = r.u32();
            const uint32_t sizeBytes = r.u32();
            e.offsetBytes = offsetBytes;
            e.exactByteSize = sizeBytes;
            e.offsetSectors = offsetBytes / static_cast<uint32_t>(kSectorSize);
            const uint64_t sectors = (static_cast<uint64_t>(sizeBytes) + kSectorSize - 1) / kSectorSize;
            e.sizeSectors = static_cast<uint16_t>(sectors > UINT16_MAX ? UINT16_MAX : sectors);
            e.streamingSectors = e.sizeSectors;
            e.name = r.fixedString(24);
        }
        if (!r.ok()) {
            if (err) *err = "truncated IMG directory entry";
            close();
            return false;
        }
        m_entries.push_back(std::move(e));
        m_modifiedPayloads.emplace_back();
        m_payloadModified.push_back(false);
    }
    for (const ImgEntry& e : m_entries) {
        if (e.name.empty()) {
            if (err) *err = "IMG directory contains an entry with an empty name";
            close();
            return false;
        }
        if (e.offsetBytes > m_fileSize || e.exactByteSize > m_fileSize - e.offsetBytes) {
            if (err) *err = "IMG entry '" + e.name + "' points outside the archive";
            close();
            return false;
        }
        if (e.exactByteSize != 0 && e.offsetBytes < directoryBytes) {
            if (err) *err = "IMG entry '" + e.name + "' overlaps the directory";
            close();
            return false;
        }
    }
    m_path = path;
    const size_t slash = path.find_last_of("/\\");
    m_fileName = (slash == std::string::npos) ? path : path.substr(slash + 1);
    m_open = true;
    m_dirty = false;
    Log::info("IMG opened: %s (%s, %u entries)", m_fileName.c_str(),
              m_version == ImgVersion::Ver2 ? "VER2" : "VER1",
              static_cast<unsigned>(m_entries.size()));
    return true;
}
void ImgArchive::close()
{
    if (m_stream.is_open()) m_stream.close();
    m_entries.clear();
    m_path.clear();
    m_fileName.clear();
    m_fileSize = 0;
    m_version = ImgVersion::Unknown;
    m_open = false;
    m_dirty = false;
    m_modifiedPayloads.clear();
    m_payloadModified.clear();
}
bool ImgArchive::readEntry(size_t index, std::vector<uint8_t>& out, std::string* err) const
{
    out.clear();
    if (!m_open) {
        if (err) *err = "no archive open";
        return false;
    }
    if (index >= m_entries.size()) {
        if (err) *err = "entry index out of range";
        return false;
    }
    const ImgEntry& e = m_entries[index];
    const uint64_t offset = e.offsetBytes;
    const uint64_t length = e.exactByteSize;
    if (offset > m_fileSize || length > m_fileSize - offset ||
        length > static_cast<uint64_t>(SIZE_MAX) ||
        length > static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max())) {
        if (err) *err = "entry byte range is outside supported archive bounds";
        return false;
    }
    if (index < m_payloadModified.size() && m_payloadModified[index]) {
        out = m_modifiedPayloads[index];
        return true;
    }
    out.resize(static_cast<size_t>(length));
    m_stream.clear();
    m_stream.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (length != 0 &&
        !m_stream.read(reinterpret_cast<char*>(out.data()),
                       static_cast<std::streamsize>(length))) {
        out.clear();
        if (err) *err = "short read while extracting entry";
        return false;
    }
    return true;
}
bool ImgArchive::extractEntry(size_t index, const std::string& outPath, std::string* err) const
{
    std::vector<uint8_t> data;
    if (!readEntry(index, data, err)) return false;
    std::FILE* f = std::fopen(outPath.c_str(), "wb");
    if (!f) {
        if (err) *err = "cannot write '" + outPath + "'";
        return false;
    }
    const size_t written = std::fwrite(data.data(), 1, data.size(), f);
    std::fclose(f);
    if (written != data.size()) {
        if (err) *err = "short write";
        return false;
    }
    Log::info("Extracted %s -> %s (%zu bytes)", m_entries[index].name.c_str(),
              outPath.c_str(), data.size());
    return true;
}
int ImgArchive::findEntry(const std::string& name) const
{
    const std::string needle = upperCopy(name);
    for (size_t i = 0; i < m_entries.size(); ++i) {
        if (upperCopy(m_entries[i].name) == needle) return static_cast<int>(i);
    }
    return -1;
}
namespace {
bool validImgName(const std::string& name, std::string* err)
{
    if (name.empty() || name.size() > 24) {
        if (err) *err = "IMG names must contain 1..24 bytes";
        return false;
    }
    for (unsigned char ch : name) {
        if (ch < 32 || ch == '/' || ch == '\\' || ch == ':') {
            if (err) *err = "IMG name contains an invalid character";
            return false;
        }
    }
    return true;
}
void putU16(uint8_t* p, uint16_t v)
{
    p[0] = static_cast<uint8_t>(v & 0xffu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xffu);
}
void putU32(uint8_t* p, uint32_t v)
{
    p[0] = static_cast<uint8_t>(v & 0xffu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xffu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xffu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xffu);
}
bool writeZeros(std::ofstream& out, uint64_t count)
{
    static const std::array<char, 4096> zeros{};
    while (count != 0) {
        const size_t n = static_cast<size_t>(
            std::min<uint64_t>(count, zeros.size()));
        out.write(zeros.data(), static_cast<std::streamsize>(n));
        if (!out) return false;
        count -= n;
    }
    return true;
}
} 
bool ImgArchive::addEntry(const std::string& name,
                          const std::vector<uint8_t>& bytes,
                          std::string* err)
{
    if (!m_open) {
        if (err) *err = "no archive open";
        return false;
    }
    if (!validImgName(name, err))
        return false;
    if (findEntry(name) >= 0) {
        if (err) *err = "an entry with this name already exists";
        return false;
    }
    ImgEntry entry;
    entry.name = name;
    entry.exactByteSize = bytes.size();
    m_entries.push_back(entry);
    m_modifiedPayloads.push_back(bytes);
    m_payloadModified.push_back(true);
    m_dirty = true;
    return true;
}
bool ImgArchive::replaceEntry(size_t index,
                              const std::vector<uint8_t>& bytes,
                              std::string* err)
{
    if (!m_open || index >= m_entries.size()) {
        if (err) *err = "entry index out of range";
        return false;
    }
    m_modifiedPayloads[index] = bytes;
    m_payloadModified[index] = true;
    m_entries[index].exactByteSize = bytes.size();
    m_dirty = true;
    return true;
}
bool ImgArchive::renameEntry(size_t index,
                             const std::string& newName,
                             std::string* err)
{
    if (!m_open || index >= m_entries.size()) {
        if (err) *err = "entry index out of range";
        return false;
    }
    if (!validImgName(newName, err))
        return false;
    const std::string needle = upperCopy(newName);
    for (size_t i = 0; i < m_entries.size(); ++i) {
        if (i == index) continue;
        if (upperCopy(m_entries[i].name) == needle) {
            if (err) *err = "an entry with this name already exists";
            return false;
        }
    }
    m_entries[index].name = newName;
    m_dirty = true;
    return true;
}
bool ImgArchive::removeEntry(size_t index, std::string* err)
{
    if (!m_open || index >= m_entries.size()) {
        if (err) *err = "entry index out of range";
        return false;
    }
    m_entries.erase(m_entries.begin() + static_cast<std::ptrdiff_t>(index));
    m_modifiedPayloads.erase(
        m_modifiedPayloads.begin() + static_cast<std::ptrdiff_t>(index));
    m_payloadModified.erase(
        m_payloadModified.begin() + static_cast<std::ptrdiff_t>(index));
    m_dirty = true;
    return true;
}
bool ImgArchive::save(std::string* err)
{
    if (!m_open) {
        if (err) *err = "no archive open";
        return false;
    }
    if (m_entries.size() > UINT32_MAX) {
        if (err) *err = "too many IMG entries";
        return false;
    }
    if (m_path.empty()) {
        if (err) *err = "archive path is empty";
        return false;
    }
    if (!m_dirty)
        return true;
    constexpr uint64_t sector = 2048;
    const bool ver2 = m_version == ImgVersion::Ver2;
    if (!ver2 && m_version != ImgVersion::Ver1) {
        if (err) *err = "unsupported IMG version";
        return false;
    }
    const uint64_t directoryBytes =
        8ull + static_cast<uint64_t>(m_entries.size()) * 32ull;
    uint64_t cursor = ver2
        ? ((directoryBytes + sector - 1) / sector) * sector
        : directoryBytes;
    struct OutputEntry {
        uint64_t offset = 0;
        uint64_t size = 0;
        uint32_t offsetSectors = 0;
        uint16_t sizeSectors = 0;
    };
    std::vector<OutputEntry> layout(m_entries.size());
    for (size_t i = 0; i < m_entries.size(); ++i) {
        const uint64_t size = m_entries[i].exactByteSize;
        if (ver2) {
            const uint64_t sectors = (size + sector - 1) / sector;
            if (sectors > UINT16_MAX) {
                if (err) *err = "entry exceeds VER2 16-bit sector size limit";
                return false;
            }
            if (cursor % sector != 0)
                cursor = ((cursor + sector - 1) / sector) * sector;
            const uint64_t offsetSectors = cursor / sector;
            if (offsetSectors > UINT32_MAX) {
                if (err) *err = "VER2 archive exceeds sector offset limit";
                return false;
            }
            layout[i].offset = cursor;
            layout[i].size = size;
            layout[i].offsetSectors = static_cast<uint32_t>(offsetSectors);
            layout[i].sizeSectors = static_cast<uint16_t>(sectors);
            cursor += sectors * sector;
        } else {
            if (cursor > UINT32_MAX || size > UINT32_MAX ||
                size > UINT32_MAX - cursor) {
                if (err) *err = "VER1 archive exceeds 32-bit byte limits";
                return false;
            }
            layout[i].offset = cursor;
            layout[i].size = size;
            cursor += size;
        }
    }
    const std::string tempPath = m_path + ".aws-tmp";
    std::error_code ec;
    std::filesystem::remove(tempPath, ec);
    std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (err) *err = "cannot create temporary IMG file";
        return false;
    }
    uint8_t header[8] = {};
    std::memcpy(header, ver2 ? "VER2" : "VER1", 4);
    putU32(header + 4, static_cast<uint32_t>(m_entries.size()));
    out.write(reinterpret_cast<const char*>(header), sizeof(header));
    for (size_t i = 0; i < m_entries.size(); ++i) {
        uint8_t row[32] = {};
        if (ver2) {
            putU32(row, layout[i].offsetSectors);
            putU16(row + 4, layout[i].sizeSectors);
            putU16(row + 6, layout[i].sizeSectors);
            std::memcpy(row + 8, m_entries[i].name.data(),
                        std::min<size_t>(24, m_entries[i].name.size()));
        } else {
            putU32(row, static_cast<uint32_t>(layout[i].offset));
            putU32(row + 4, static_cast<uint32_t>(layout[i].size));
            std::memcpy(row + 8, m_entries[i].name.data(),
                        std::min<size_t>(24, m_entries[i].name.size()));
        }
        out.write(reinterpret_cast<const char*>(row), sizeof(row));
    }
    if (!out) {
        out.close();
        std::filesystem::remove(tempPath, ec);
        if (err) *err = "failed to write IMG directory";
        return false;
    }
    uint64_t writtenPosition = directoryBytes;
    if (ver2) {
        const uint64_t first = layout.empty()
            ? ((directoryBytes + sector - 1) / sector) * sector
            : layout.front().offset;
        if (!writeZeros(out, first - writtenPosition)) {
            out.close();
            std::filesystem::remove(tempPath, ec);
            if (err) *err = "failed to align VER2 data";
            return false;
        }
        writtenPosition = first;
    }
    for (size_t i = 0; i < m_entries.size(); ++i) {
        const OutputEntry& item = layout[i];
        if (item.offset < writtenPosition ||
            !writeZeros(out, item.offset - writtenPosition)) {
            out.close();
            std::filesystem::remove(tempPath, ec);
            if (err) *err = "failed to position IMG entry data";
            return false;
        }
        std::vector<uint8_t> payload;
        if (!readEntry(i, payload, err)) {
            out.close();
            std::filesystem::remove(tempPath, ec);
            return false;
        }
        if (payload.size() != item.size) {
            out.close();
            std::filesystem::remove(tempPath, ec);
            if (err) *err = "IMG payload size changed during rebuild";
            return false;
        }
        if (!payload.empty()) {
            out.write(reinterpret_cast<const char*>(payload.data()),
                      static_cast<std::streamsize>(payload.size()));
        }
        if (!out) {
            out.close();
            std::filesystem::remove(tempPath, ec);
            if (err) *err = "failed while writing IMG payload";
            return false;
        }
        writtenPosition = item.offset + item.size;
        if (ver2) {
            const uint64_t padded =
                item.offset + static_cast<uint64_t>(item.sizeSectors) * sector;
            if (padded < writtenPosition ||
                !writeZeros(out, padded - writtenPosition)) {
                out.close();
                std::filesystem::remove(tempPath, ec);
                if (err) *err = "failed to pad VER2 entry";
                return false;
            }
            writtenPosition = padded;
        }
    }
    out.flush();
    const bool writeOk = static_cast<bool>(out);
    out.close();
    if (!writeOk) {
        std::filesystem::remove(tempPath, ec);
        if (err) *err = "failed to flush temporary IMG archive";
        return false;
    }
    if (!integrity::backupBeforeSave(m_path, err)) {
        std::filesystem::remove(tempPath, ec);
        return false;
    }
#if defined(_WIN32)
    if (!MoveFileExA(
            tempPath.c_str(),
            m_path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD code = GetLastError();
        std::filesystem::remove(tempPath, ec);
        if (err) {
            *err = "atomic IMG replacement failed (Windows error " +
                   std::to_string(static_cast<unsigned long>(code)) + ")";
        }
        return false;
    }
#else
    std::filesystem::rename(tempPath, m_path, ec);
    if (ec) {
        std::filesystem::remove(tempPath, ec);
        if (err) *err = "atomic IMG replacement failed";
        return false;
    }
#endif
    std::string integrityError;
    if (!integrity::recordSaved(m_path, &integrityError)) {
        Log::error(
            "IMG saved, but AWS metadata update failed: %s",
            integrityError.c_str());
    } else {
        Log::info("IMG AWS metadata updated: Modified and Saved");
    }
    const std::string savedPath = m_path;
    return open(savedPath, err);
}
} 
