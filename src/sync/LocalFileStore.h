#pragma once

#include "FileStore.h"
#include <filesystem>

namespace nppis {

// File store backed by a plain directory — local notes folder, iCloud Drive,
// SMB share root, Syncthing folder, mounted drive, etc.
class LocalFileStore final : public IFileStore {
public:
    explicit LocalFileStore(std::filesystem::path root) : _root(std::move(root)) {}

    bool available() override;
    bool list(std::vector<FileEntry>& out) override;
    bool readToLocal(const std::wstring& rel, const std::wstring& destAbs) override;
    bool writeFromLocal(const std::wstring& srcAbs, const std::wstring& rel) override;
    bool remove(const std::wstring& rel) override;
    std::wstring describe() const override;

    const std::filesystem::path& root() const { return _root; }

private:
    std::filesystem::path absPath(const std::wstring& rel) const;
    std::filesystem::path _root;
};

} // namespace nppis
