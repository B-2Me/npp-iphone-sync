#include "SyncEngine.h"
#include "Util.h"
#include <unordered_set>

namespace nppis {

namespace fs = std::filesystem;

// SMB/FAT can carry 2-second timestamp granularity; anything within this
// window counts as "same mtime" for change detection.
static constexpr int64_t kMtimeToleranceNs = 4'000'000'000LL;

static bool mtimeClose(int64_t a, int64_t b)
{
    return (a > b ? a - b : b - a) <= kMtimeToleranceNs;
}

static bool differs(const FileEntry& e, const FileState& s)
{
    return e.size != s.size || !mtimeClose(e.mtimeNs, s.mtimeNs);
}

static std::wstring flattenRel(std::wstring rel)
{
    for (auto& c : rel)
        if (c == L'/' || c == L'\\') c = L'_';
    return rel;
}

std::wstring SyncReport::summary() const
{
    wchar_t b[128];
    swprintf(b, _countof(b), L"+%d sent  -%d recv  x%d del  !%d conflicts  ?%d errors",
        pushed, pulled, removedLocal + removedRemote, conflicts, errors);
    return b;
}

SyncEngine::SyncEngine(fs::path localRoot, std::unique_ptr<IFileStore> remote,
                       fs::path stateFile, std::function<void(const std::wstring&)> log,
                       std::vector<std::wstring> exclude, std::vector<std::wstring> include)
    : _localRoot(std::move(localRoot))
    , _local(_localRoot, std::move(exclude), std::move(include))
    , _remote(std::move(remote))
    , _stateFile(std::move(stateFile))
    , _log(std::move(log))
{
}

std::filesystem::path SyncEngine::localAbs(const std::wstring& rel) const
{
    return _localRoot / fs::path(rel);
}

void SyncEngine::loadState()
{
    _state.clear();
    std::ifstream f(_stateFile, std::ios::binary);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        auto t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        FileState s;
        s.size = strtoull(line.c_str(), nullptr, 10);
        s.mtimeNs = strtoll(line.c_str() + t1 + 1, nullptr, 10);
        _state[u82w(line.substr(t2 + 1))] = s;
    }
}

void SyncEngine::saveState() const
{
    std::error_code ec;
    fs::create_directories(_stateFile.parent_path(), ec);
    std::ofstream f(_stateFile, std::ios::binary | std::ios::trunc);
    if (!f) return;
    f << "# nppsync state v1\n";
    for (auto& [rel, s] : _state)
        f << s.size << '\t' << s.mtimeNs << '\t' << w2u8(rel) << '\n';
}

bool SyncEngine::push(const FileEntry& local)
{
    if (_remote->writeFromLocal(localAbs(local.relPath).wstring(), local.relPath)) {
        ++_rep->pushed;
        _rep->messages.push_back(L"-> phone : " + local.relPath);
        return true;
    }
    ++_rep->errors;
    _rep->messages.push_back(L"push FAILED : " + local.relPath);
    return false;
}

bool SyncEngine::pull(const FileEntry& remote)
{
    if (_remote->readToLocal(remote.relPath, localAbs(remote.relPath).wstring())) {
        ++_rep->pulled;
        _rep->messages.push_back(L"<- phone : " + remote.relPath);
        return true;
    }
    ++_rep->errors;
    _rep->messages.push_back(L"pull FAILED : " + remote.relPath);
    return false;
}

bool SyncEngine::sameContent(const FileEntry& local, const FileEntry& remote)
{
    bool okL = false, okR = false, okT = false;
    uint64_t hL = fnv1aFile(localAbs(local.relPath), okL);

    std::error_code ec;
    fs::path tmpDir = _stateFile.parent_path() / L"tmp";
    fs::create_directories(tmpDir, ec);
    fs::path tmp = tmpDir / L"dl.tmp";

    uint64_t hR = 0;
    okT = _remote->readToLocal(remote.relPath, tmp.wstring());
    if (okT) hR = fnv1aFile(tmp, okR);
    return okL && okT && okR && hL == hR;
}

void SyncEngine::resolveConflict(const std::wstring& rel, const FileEntry& local,
                                 const FileEntry& remote,
                                 std::unordered_map<std::wstring, FileState>& newState)
{
    ++_rep->conflicts;
    fs::path cdir = _localRoot / L".conflicts";
    std::error_code ec;
    fs::create_directories(cdir, ec);
    std::wstring stamp = timestampNow();
    std::wstring flat = flattenRel(rel);

    if (local.mtimeNs >= remote.mtimeNs) {
        fs::path keep = cdir / (flat + L".iphone-" + stamp);
        if (_remote->readToLocal(rel, keep.wstring()) && push(local)) {
            newState[rel] = { local.size, local.mtimeNs };
            _rep->messages.push_back(L"conflict, kept PC copy (newer): " + rel);
        } else ++_rep->errors;
    } else {
        fs::path keep = cdir / (flat + L".pc-" + stamp);
        bool kept = _local.readToLocal(rel, keep.wstring());
        if (kept && pull(remote)) {
            newState[rel] = { remote.size, remote.mtimeNs };
            _rep->messages.push_back(L"conflict, kept iPhone copy (newer): " + rel);
        } else ++_rep->errors;
    }
}

SyncReport SyncEngine::syncNow()
{
    SyncReport rep;
    _rep = &rep;

    // pointing remote at the local dir would feed the conflict loop forever
    if (auto* lfs = dynamic_cast<LocalFileStore*>(_remote.get())) {
        auto norm = [](const fs::path& p) {
            std::wstring s = p.lexically_normal().generic_wstring();
            for (auto& c : s) c = (wchar_t)towlower(c);
            return s;
        };
        if (norm(lfs->root()) == norm(_localRoot)) {
            rep.messages.push_back(L"remote_dir == local_dir; nothing to sync");
            _rep = nullptr;
            return rep;
        }
    }

    if (_localRoot.empty() || !_remote->available()) {
        ++rep.errors;
        rep.messages.push_back(L"remote unavailable: " + _remote->describe());
        _rep = nullptr;
        return rep;
    }
    std::error_code ec;
    fs::create_directories(_localRoot, ec);

    std::vector<FileEntry> lv, rv;
    if (!_local.list(lv)) {
        ++rep.errors;
        rep.messages.push_back(L"cannot list local dir: " + _localRoot.wstring());
        _rep = nullptr;
        return rep;
    }
    if (!_remote->list(rv)) {
        ++rep.errors;
        rep.messages.push_back(L"cannot list remote dir: " + _remote->describe());
        _rep = nullptr;
        return rep;
    }

    std::unordered_map<std::wstring, FileEntry> curL, curR;
    for (auto& e : lv) curL.emplace(e.relPath, e);
    for (auto& e : rv) curR.emplace(e.relPath, e);

    loadState();

    std::unordered_set<std::wstring> keys;
    for (auto& kv : curL) keys.insert(kv.first);
    for (auto& kv : curR) keys.insert(kv.first);

    std::unordered_map<std::wstring, FileState> newState;

    for (const std::wstring& rel : keys) {
        auto li = curL.find(rel), ri = curR.find(rel);
        bool inL = li != curL.end(), inR = ri != curR.end();
        auto si = _state.find(rel);
        bool had = si != _state.end();

        if (inL && inR) {
            const FileEntry& L = li->second;
            const FileEntry& R = ri->second;
            bool lCh = had && differs(L, si->second);
            bool rCh = had && differs(R, si->second);
            if (!had) {
                // present on both sides but never synced: identical, or conflict
                if (sameContent(L, R)) newState[rel] = { L.size, L.mtimeNs };
                else resolveConflict(rel, L, R, newState);
            } else if (!lCh && !rCh) {
                newState[rel] = { L.size, L.mtimeNs };
            } else if (lCh && !rCh) {
                if (push(L)) newState[rel] = { L.size, L.mtimeNs };
            } else if (!lCh && rCh) {
                if (pull(R)) newState[rel] = { R.size, R.mtimeNs };
            } else {
                resolveConflict(rel, L, R, newState);
            }
        } else if (inL) {
            const FileEntry& L = li->second;
            if (!had || differs(L, si->second)) {
                if (push(L)) newState[rel] = { L.size, L.mtimeNs };
            } else {
                // gone from remote, unchanged locally -> propagate deletion
                std::error_code ec2;
                if (fs::remove(localAbs(rel), ec2)) {
                    ++rep.removedLocal;
                    rep.messages.push_back(L"del local (removed on phone): " + rel);
                } else {
                    ++rep.errors;
                    rep.messages.push_back(L"del local FAILED: " + rel);
                }
            }
        } else { // remote only
            const FileEntry& R = ri->second;
            if (!had || differs(R, si->second)) {
                if (pull(R)) newState[rel] = { R.size, R.mtimeNs };
            } else {
                if (_remote->remove(rel)) {
                    ++rep.removedRemote;
                    rep.messages.push_back(L"del phone (removed locally): " + rel);
                } else {
                    ++rep.errors;
                    rep.messages.push_back(L"del phone FAILED: " + rel);
                }
            }
        }
    }

    _state = std::move(newState);
    saveState();
    _rep = nullptr;
    return rep;
}

bool SyncEngine::pushSingleFile(const fs::path& absPath, std::wstring& err)
{
    if (!_remote->available()) {
        err = L"remote unavailable: " + _remote->describe();
        return false;
    }
    std::error_code ec;
    if (!fs::is_regular_file(absPath, ec)) {
        err = L"not a file: " + absPath.wstring();
        return false;
    }
    std::wstring rel = absPath.filename().wstring();
    if (!_remote->writeFromLocal(absPath.wstring(), rel)) {
        err = L"copy to remote failed";
        return false;
    }
    loadState();
    _state[rel] = { (uint64_t)fs::file_size(absPath, ec), fileTimeNs(absPath) };
    saveState();
    return true;
}

} // namespace nppis
