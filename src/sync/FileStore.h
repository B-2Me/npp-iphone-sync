#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nppis {

struct FileEntry {
    std::wstring relPath;   // path relative to store root, '/' separators
    uint64_t size = 0;
    int64_t  mtimeNs = 0;   // last-write time in ns (consistent epoch per store type)
};

// Abstraction over "a place files live".
//  - LocalFileStore covers any filesystem path: the local notes folder, an
//    SMB-shared folder, iCloud Drive, OneDrive, a Syncthing folder, a mounted
//    drive — same implementation, different root.
//  - A WebDavStore (phase 2) implements the same interface over
//    PROPFIND/GET/PUT/DELETE via WinHTTP.
class IFileStore {
public:
    virtual ~IFileStore() = default;
    virtual bool available() = 0;
    virtual bool list(std::vector<FileEntry>& out) = 0;
    // Fetch `rel` into a local file at `destAbs` (creating parent dirs),
    // preserving the source mtime on the destination.
    virtual bool readToLocal(const std::wstring& rel, const std::wstring& destAbs) = 0;
    // Store local file `srcAbs` as `rel`, preserving mtime.
    virtual bool writeFromLocal(const std::wstring& srcAbs, const std::wstring& rel) = 0;
    virtual bool remove(const std::wstring& rel) = 0;
    virtual std::wstring describe() const = 0;
};

} // namespace nppis
