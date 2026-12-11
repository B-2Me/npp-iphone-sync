#pragma once

#include "FileStore.h"
#include "LocalFileStore.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace nppis {

struct FileState {
    uint64_t size = 0;
    int64_t mtimeNs = 0;
};

struct SyncReport {
    int pushed = 0, pulled = 0, removedLocal = 0, removedRemote = 0;
    int conflicts = 0, errors = 0;
    std::vector<std::wstring> messages;
    std::wstring summary() const;
};

// Two-way merge between a local root directory and any IFileStore.
// Change detection is (size, mtime) vs. recorded state at last sync;
// conflicts are resolved last-writer-wins with the losing copy preserved
// under <localRoot>/.conflicts/.
class SyncEngine {
public:
    SyncEngine(std::filesystem::path localRoot,
               std::unique_ptr<IFileStore> remote,
               std::filesystem::path stateFile,
               std::function<void(const std::wstring&)> log,
               std::vector<std::wstring> exclude = {},
               std::vector<std::wstring> include = {});

    SyncReport syncNow();
    // Copy a single file (by absolute local path) into the remote root by name.
    bool pushSingleFile(const std::filesystem::path& absPath, std::wstring& err);

private:
    bool push(const FileEntry& local);
    bool pull(const FileEntry& remote);
    bool sameContent(const FileEntry& local, const FileEntry& remote);
    void resolveConflict(const std::wstring& rel, const FileEntry& local,
                         const FileEntry& remote,
                         std::unordered_map<std::wstring, FileState>& newState);
    void loadState();
    void saveState() const;
    std::filesystem::path localAbs(const std::wstring& rel) const;

    std::filesystem::path _localRoot;
    LocalFileStore _local;
    std::unique_ptr<IFileStore> _remote;
    std::filesystem::path _stateFile;
    std::unordered_map<std::wstring, FileState> _state;
    std::function<void(const std::wstring&)> _log;
    SyncReport* _rep = nullptr; // report being filled by the in-flight sync
};

} // namespace nppis
