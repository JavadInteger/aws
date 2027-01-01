#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace ws::integrity {
enum class CheckStatus {
    Untracked,
    Unchanged,
    Changed
};
struct CheckResult {
    CheckStatus status = CheckStatus::Untracked;
    std::string recordedHash;
    std::string currentHash;
    std::string recordedMessage;
    std::string recordedDate;
    bool backupExists = false;
};
enum class ChangeKind {
    Modified,
    Added,
    Removed
};
struct DiffRun {
    uint64_t offset = 0;
    uint64_t length = 0;
    ChangeKind kind = ChangeKind::Modified;
};
struct DiffSummary {
    uint64_t modifiedBytes = 0;
    uint64_t addedBytes = 0;
    uint64_t removedBytes = 0;
    bool identical = true;
    bool truncated = false;
};
std::string sha256(const uint8_t* data, size_t size);
bool inspect(
    const std::string& path,
    CheckResult& result,
    std::string* err);
bool recordOpened(const std::string& path, std::string* err);
bool recordSaved(const std::string& path, std::string* err);
bool acceptCurrent(const std::string& path, std::string* err);
bool restoreBackup(const std::string& path, std::string* err);
bool backupBeforeSave(const std::string& path, std::string* err);
bool sameContent(
    const std::string& first,
    const std::string& second,
    bool& same,
    std::string* err);
bool compareFiles(
    const std::string& baseline,
    const std::string& other,
    DiffSummary& summary,
    std::vector<DiffRun>& runs,
    std::string* err);
} 
