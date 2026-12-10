#include "LocalFileStore.h"
#include "Util.h"
#include <system_error>

namespace nppis {

namespace fs = std::filesystem;

bool LocalFileStore::available()
{
    std::error_code ec;
    return fs::is_directory(_root, ec);
}

static bool isIgnoredRel(const std::wstring& rel)
{
    for (const auto& part : fs::path(rel)) {
        const std::wstring n = part.wstring();
        if (n == L".conflicts" || n == L".stfolder" || n == L".stignore"
            || n == L".stversions" || n.rfind(L".syncthing.", 0) == 0)
            return true;
    }
    return false;
}

bool LocalFileStore::list(std::vector<FileEntry>& out)
{
    out.clear();
    std::error_code ec;
    if (!fs::is_directory(_root, ec)) return false;

    fs::recursive_directory_iterator it(_root, fs::directory_options::skip_permission_denied, ec), end;
    while (it != end) {
        std::wstring rel = fs::relative(it->path(), _root, ec).generic_wstring();
        if (ec) { ec.clear(); }

        if (it->is_directory(ec)) {
            // sync-internal folders — never descend or sync them
            if (isIgnoredRel(rel)) it.disable_recursion_pending();
        } else if (it->is_regular_file(ec)) {
            if (!isIgnoredRel(rel)) {
                uint64_t size = it->file_size(ec);
                if (ec) { ec.clear(); }
                else {
                    FileEntry e;
                    e.relPath = rel;
                    e.size = size;
                    e.mtimeNs = fileTimeNs(it->path());
                    out.push_back(std::move(e));
                }
            }
        }
        it.increment(ec);
        if (ec) ec.clear();
    }
    return true;
}

static bool copyPreservingTime(const fs::path& src, const fs::path& dst)
{
    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    if (!fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec))
        return false;
    auto t = fs::last_write_time(src, ec);
    if (!ec) fs::last_write_time(dst, t, ec);
    return true;
}

bool LocalFileStore::readToLocal(const std::wstring& rel, const std::wstring& destAbs)
{
    return copyPreservingTime(absPath(rel), fs::path(destAbs));
}

bool LocalFileStore::writeFromLocal(const std::wstring& srcAbs, const std::wstring& rel)
{
    return copyPreservingTime(fs::path(srcAbs), absPath(rel));
}

bool LocalFileStore::remove(const std::wstring& rel)
{
    std::error_code ec;
    return fs::remove(absPath(rel), ec) && !ec;
}

std::wstring LocalFileStore::describe() const
{
    return _root.wstring();
}

std::filesystem::path LocalFileStore::absPath(const std::wstring& rel) const
{
    return _root / fs::path(rel);
}

} // namespace nppis
