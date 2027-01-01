#include "core/aws_file_integrity.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#if defined(_WIN32)
#  include <windows.h>
#endif
namespace ws::integrity {
namespace fs = std::filesystem;
namespace {
constexpr uint32_t K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,
    0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
    0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,
    0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,
    0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
    0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,
    0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,
    0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
    0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
uint32_t rotr(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32 - n));
}
class Sha256State {
public:
    void update(const uint8_t* data, size_t size)
    {
        totalBytes += size;
        while (size != 0) {
            const size_t take = std::min(size, 64 - used);
            std::copy(data, data + take, block.begin());
            used += take;
            data += take;
            size -= take;
            if (used == 64) {
                transform(block.data());
                used = 0;
            }
        }
    }
    std::string finish()
    {
        const uint64_t bitLength = totalBytes * 8;
        block[used++] = 0x80;
        if (used > 56) {
            while (used < 64) block[used++] = 0;
            transform(block.data());
            used = 0;
        }
        while (used < 56) block[used++] = 0;
        for (int i = 7; i >= 0; --i)
            block[used++] =
                static_cast<uint8_t>(bitLength >> (i * 8));
        transform(block.data());
        static const char hex[] = "0123456789abcdef";
        std::string out;
        out.reserve(64);
        for (uint32_t word : h) {
            for (int shift = 28; shift >= 0; shift -= 4)
                out.push_back(hex[(word >> shift) & 0x0f]);
        }
        return out;
    }
private:
    std::array<uint32_t, 8> h = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };
    std::array<uint8_t, 64> block{};
    size_t used = 0;
    uint64_t totalBytes = 0;
    void transform(const uint8_t* p)
    {
        uint32_t w[64] = {};
        for (int i = 0; i < 16; ++i) {
            const int j = i * 4;
            w[i] =
                (static_cast<uint32_t>(p[j]) << 24) |
                (static_cast<uint32_t>(p[j + 1]) << 16) |
                (static_cast<uint32_t>(p[j + 2]) << 8) |
                static_cast<uint32_t>(p[j + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 =
                rotr(w[i - 15], 7) ^
                rotr(w[i - 15], 18) ^
                (w[i - 15] >> 3);
            const uint32_t s1 =
                rotr(w[i - 2], 17) ^
                rotr(w[i - 2], 19) ^
                (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a=h[0], b=h[1], c=h[2], d=h[3];
        uint32_t e=h[4], f=h[5], g=h[6], z=h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t s1 =
                rotr(e,6) ^ rotr(e,11) ^ rotr(e,25);
            const uint32_t ch = (e & f) ^ (~e & g);
            const uint32_t t1 = z + s1 + ch + K[i] + w[i];
            const uint32_t s0 =
                rotr(a,2) ^ rotr(a,13) ^ rotr(a,22);
            const uint32_t maj =
                (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = s0 + maj;
            z=g; g=f; f=e; e=d+t1;
            d=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d;
        h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=z;
    }
};
bool hashFile(const std::string& path, std::string& hash, std::string* err)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (err) *err = "cannot read file for SHA-256: " + path;
        return false;
    }
    Sha256State state;
    std::array<uint8_t, 65536> buffer{};
    while (in) {
        in.read(
            reinterpret_cast<char*>(buffer.data()),
            static_cast<std::streamsize>(buffer.size()));
        const std::streamsize count = in.gcount();
        if (count > 0)
            state.update(buffer.data(), static_cast<size_t>(count));
    }
    if (!in.eof()) {
        if (err) *err = "error while hashing file: " + path;
        return false;
    }
    hash = state.finish();
    return true;
}
std::string sidecar(const std::string& path, const char* suffix)
{
    return path + suffix;
}
bool replacePath(const std::string& source, const std::string& destination)
{
#if defined(_WIN32)
    return MoveFileExA(
        source.c_str(),
        destination.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return std::rename(source.c_str(), destination.c_str()) == 0;
#endif
}
bool atomicCopy(
    const std::string& source,
    const std::string& destination,
    std::string* err)
{
    std::error_code ec;
    if (!fs::is_regular_file(source, ec) || ec) {
        if (err)
            *err = "source is not a readable regular file: " + source;
        return false;
    }
    std::string sourceHash;
    if (!hashFile(source, sourceHash, err))
        return false;
    const uintmax_t sourceSize = fs::file_size(source, ec);
    if (ec) {
        if (err)
            *err = "cannot determine source size: " + ec.message();
        return false;
    }
    const std::string temp = destination + ".aws216.tmp";
    fs::remove(temp, ec);
    ec.clear();
    fs::copy_file(
        source,
        temp,
        fs::copy_options::overwrite_existing,
        ec);
    if (ec) {
        if (err)
            *err = "cannot stage copy: " + ec.message();
        return false;
    }
    std::string tempHash;
    if (!hashFile(temp, tempHash, err)) {
        fs::remove(temp, ec);
        return false;
    }
    const uintmax_t tempSize = fs::file_size(temp, ec);
    if (ec || tempSize != sourceSize || tempHash != sourceHash) {
        fs::remove(temp, ec);
        if (err)
            *err = "staged copy verification failed";
        return false;
    }
    if (!replacePath(temp, destination)) {
        fs::remove(temp, ec);
        if (err)
            *err = "cannot atomically replace destination: " + destination;
        return false;
    }
    std::string destinationHash;
    if (!hashFile(destination, destinationHash, err))
        return false;
    if (destinationHash != sourceHash) {
        if (err)
            *err = "destination verification failed after replacement";
        return false;
    }
    return true;
}
std::string timestampNow()
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char buffer[32] = {};
    std::strftime(
        buffer,
        sizeof(buffer),
        "%Y-%m-%d %H:%M",
        &local);
    return buffer;
}
bool writeMetadata(
    const std::string& path,
    const std::string& message,
    const std::string& hash,
    std::string* err)
{
    const std::string meta = sidecar(path, ".awsmeta");
    const std::string temp = meta + ".aws215.tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (err) *err = "cannot create AWS metadata file";
        return false;
    }
    out << "AWS-META-V1\n";
    out << message << "\n\n";
    out << "Date & Time: " << timestampNow() << "\n\n";
    out << "LAST-FILE-STATUS\n";
    out << "SHA256: " << hash << "\n";
    out.flush();
    const bool good = static_cast<bool>(out);
    out.close();
    if (!good) {
        std::error_code ec;
        fs::remove(temp, ec);
        if (err) *err = "cannot write AWS metadata";
        return false;
    }
    if (!replacePath(temp, meta)) {
        std::error_code ec;
        fs::remove(temp, ec);
        if (err) *err = "cannot atomically update AWS metadata";
        return false;
    }
    return true;
}
} 
std::string sha256(const uint8_t* data, size_t size)
{
    Sha256State state;
    if (data && size)
        state.update(data, size);
    return state.finish();
}
bool inspect(
    const std::string& path,
    CheckResult& result,
    std::string* err)
{
    result = CheckResult{};
    if (!hashFile(path, result.currentHash, err))
        return false;
    const std::string meta = sidecar(path, ".awsmeta");
    std::ifstream in(meta, std::ios::binary);
    result.backupExists =
        fs::exists(sidecar(path, ".awsbk"));
    if (!in) {
        result.status = CheckStatus::Untracked;
        return true;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("SHA256:", 0) == 0)
            result.recordedHash = line.substr(7);
        if (line.rfind("Date & Time:", 0) == 0)
            result.recordedDate = line.substr(12);
        if (line == "This file was opened with AWS last time" ||
            line == "This file was modified and saved last time with AWS")
            result.recordedMessage = line;
    }
    while (!result.recordedHash.empty() &&
           result.recordedHash.front() == ' ')
        result.recordedHash.erase(result.recordedHash.begin());
    while (!result.recordedHash.empty() &&
           result.recordedHash.back() == ' ')
        result.recordedHash.pop_back();
    if (result.recordedHash.size() != 64) {
        result.status = CheckStatus::Untracked;
        return true;
    }
    result.status =
        result.recordedHash == result.currentHash
            ? CheckStatus::Unchanged
            : CheckStatus::Changed;
    return true;
}
bool recordOpened(const std::string& path, std::string* err)
{
    std::string hash;
    if (!hashFile(path, hash, err))
        return false;
    return writeMetadata(
        path,
        "This file was opened with AWS last time",
        hash,
        err);
}
bool recordSaved(const std::string& path, std::string* err)
{
    std::string hash;
    if (!hashFile(path, hash, err))
        return false;
    return writeMetadata(
        path,
        "This file was modified and saved last time with AWS",
        hash,
        err);
}
bool backupBeforeSave(const std::string& path, std::string* err)
{
    std::error_code ec;
    const bool exists = fs::exists(path, ec);
    if (ec) {
        if (err)
            *err = "cannot inspect save destination: " + ec.message();
        return false;
    }
    if (!exists)
        return true;
    if (!fs::is_regular_file(path, ec) || ec) {
        if (err)
            *err = "save destination is not a regular file: " + path;
        return false;
    }
    const std::string backup = sidecar(path, ".awsbk");
    if (!atomicCopy(path, backup, err))
        return false;
    std::string originalHash;
    std::string backupHash;
    if (!hashFile(path, originalHash, err))
        return false;
    if (!hashFile(backup, backupHash, err))
        return false;
    if (originalHash != backupHash) {
        if (err)
            *err = "AWSBK verification failed: backup differs from source";
        return false;
    }
    return true;
}
bool acceptCurrent(const std::string& path, std::string* err)
{
    std::error_code ec;
    fs::remove(sidecar(path, ".awsbk"), ec);
    if (ec) {
        if (err) *err = "cannot remove AWS backup: " + ec.message();
        return false;
    }
    return recordOpened(path, err);
}
bool restoreBackup(const std::string& path, std::string* err)
{
    const std::string backup = sidecar(path, ".awsbk");
    std::error_code ec;
    if (!fs::is_regular_file(backup, ec)) {
        if (err) *err = "AWSBK backup does not exist";
        return false;
    }
    if (fs::exists(path, ec)) {
        if (!atomicCopy(
                path,
                sidecar(path, ".awsreed"),
                err))
            return false;
    }
    if (!atomicCopy(backup, path, err))
        return false;
    return recordOpened(path, err);
}
bool sameContent(
    const std::string& first,
    const std::string& second,
    bool& same,
    std::string* err)
{
    std::string a, b;
    if (!hashFile(first, a, err) ||
        !hashFile(second, b, err))
        return false;
    same = a == b;
    return true;
}
bool compareFiles(
    const std::string& baseline,
    const std::string& other,
    DiffSummary& summary,
    std::vector<DiffRun>& runs,
    std::string* err)
{
    summary = DiffSummary{};
    runs.clear();
    std::error_code ec;
    const uint64_t baseSize = fs::file_size(baseline, ec);
    if (ec) {
        if (err) *err = "cannot determine baseline file size";
        return false;
    }
    const uint64_t otherSize = fs::file_size(other, ec);
    if (ec) {
        if (err) *err = "cannot determine comparison file size";
        return false;
    }
    std::ifstream a(baseline, std::ios::binary);
    std::ifstream b(other, std::ios::binary);
    if (!a || !b) {
        if (err) *err = "cannot open files for comparison";
        return false;
    }
    constexpr size_t BlockSize = 65536;
    constexpr size_t MaxRuns = 8192;
    std::array<uint8_t, BlockSize> ab{};
    std::array<uint8_t, BlockSize> bb{};
    const uint64_t total = std::max(baseSize, otherSize);
    uint64_t offset = 0;
    bool active = false;
    ChangeKind activeKind = ChangeKind::Modified;
    uint64_t activeStart = 0;
    uint64_t activeLength = 0;
    auto flushRun = [&]() {
        if (!active) return;
        if (runs.size() < MaxRuns)
            runs.push_back({activeStart, activeLength, activeKind});
        else
            summary.truncated = true;
        active = false;
        activeLength = 0;
    };
    while (offset < total) {
        const size_t count = static_cast<size_t>(
            std::min<uint64_t>(BlockSize, total - offset));
        const size_t needA = offset < baseSize
            ? static_cast<size_t>(
                std::min<uint64_t>(count, baseSize - offset))
            : 0;
        const size_t needB = offset < otherSize
            ? static_cast<size_t>(
                std::min<uint64_t>(count, otherSize - offset))
            : 0;
        if (needA) {
            a.read(
                reinterpret_cast<char*>(ab.data()),
                static_cast<std::streamsize>(needA));
            if (static_cast<size_t>(a.gcount()) != needA) {
                if (err) *err = "short read from baseline file";
                return false;
            }
        }
        if (needB) {
            b.read(
                reinterpret_cast<char*>(bb.data()),
                static_cast<std::streamsize>(needB));
            if (static_cast<size_t>(b.gcount()) != needB) {
                if (err) *err = "short read from comparison file";
                return false;
            }
        }
        for (size_t i = 0; i < count; ++i) {
            const uint64_t pos = offset + i;
            const bool hasA = pos < baseSize;
            const bool hasB = pos < otherSize;
            bool changed = false;
            ChangeKind kind = ChangeKind::Modified;
            if (!hasA && hasB) {
                changed = true;
                kind = ChangeKind::Added;
                ++summary.addedBytes;
            } else if (hasA && !hasB) {
                changed = true;
                kind = ChangeKind::Removed;
                ++summary.removedBytes;
            } else if (hasA && hasB && ab[i] != bb[i]) {
                changed = true;
                kind = ChangeKind::Modified;
                ++summary.modifiedBytes;
            }
            if (!changed) {
                flushRun();
                continue;
            }
            summary.identical = false;
            if (!active || activeKind != kind ||
                activeStart + activeLength != pos) {
                flushRun();
                active = true;
                activeKind = kind;
                activeStart = pos;
                activeLength = 1;
            } else {
                ++activeLength;
            }
        }
        offset += count;
    }
    flushRun();
    return true;
}
} 
