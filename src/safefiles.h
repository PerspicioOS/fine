#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <sys/stat.h>

namespace SafeFiles {

// Exceptions never cross the worker-thread boundary. The caller reports the
// error and leaves the current item uncommitted (or reports a completed copy).
// Stable diagnostic key, optional errno and recovery path. The Qt layer
// translates these without interpreting a concatenated exception string.
class Error : public std::runtime_error {
public:
    explicit Error(std::string key, int systemError = 0, std::string detail = {}, std::string path = {})
        : std::runtime_error(key + (detail.empty() ? "" : ": " + detail)),
          m_key(std::move(key)), m_systemError(systemError), m_detail(std::move(detail)), m_path(std::move(path)) {}
    const std::string &key() const noexcept { return m_key; }
    int systemError() const noexcept { return m_systemError; }
    const std::string &detail() const noexcept { return m_detail; }
    const std::string &path() const noexcept { return m_path; }
private:
    std::string m_key;
    int m_systemError;
    std::string m_detail, m_path;
};
class SpecialFile : public Error {
public:
    SpecialFile(std::string path, mode_t mode)
        : Error("unsupported special file", 0, std::move(path)), m_mode(mode) {}
    mode_t mode() const noexcept { return m_mode; }
private:
    mode_t m_mode;
};
using SpecialHandler = std::function<bool(const SpecialFile &)>;
struct TransferResult { bool published = false; std::size_t skipped = 0; };
class Cancelled : public std::runtime_error {
public:
    Cancelled() : std::runtime_error("cancelled") {}
};
using Cancel = std::atomic<bool>;
using Progress = std::function<void(std::uint64_t)>;
struct Identity {
    struct stat status{};
    bool exists = false;
};

bool validName(const std::string &name);
std::string canonicalDirectory(const std::string &path);
std::string canonicalEntry(const std::string &path);
Identity identity(const std::string &path);
bool sameObject(const Identity &a, const Identity &b);
bool within(const std::string &path, const std::string &directory);
std::uint64_t measure(const std::string &source, const Cancel &cancel, bool allowSpecial = false);
void validateTransfer(const std::string &source, const std::string &target, bool allowSpecial = false);
TransferResult transfer(const std::string &source, const std::string &target, bool move,
              const Identity &expectedTarget, const Cancel &cancel,
              const Progress &progress = {}, const SpecialHandler &special = {});
void remove(const std::string &path, const Cancel &cancel, bool makeWritable = false);
void renameNew(const std::string &source, const std::string &target);

// Trash roots and their files/info children must be real, user-owned,
// private directories. All paths below a trash root are checked without
// following intermediate symlinks.
bool sameMount(const std::string &a, const std::string &b);
bool privateDirectory(const std::string &path);
bool stickyDirectory(const std::string &path);
void ensureDirectories(const std::string &path);
// Initialize or migrate a trash root and only its two direct children.
// When createRoot is false, an absent root is never created.
void initializeTrash(const std::string &path, bool createRoot);
bool trashMember(const std::string &filesDir, const std::string &path, bool topOnly);
std::string readPrivateFile(const std::string &path, std::size_t maxBytes);
void writePrivateFile(const std::string &path, const std::string &data);
void unlinkRegular(const std::string &path);

} // namespace SafeFiles
