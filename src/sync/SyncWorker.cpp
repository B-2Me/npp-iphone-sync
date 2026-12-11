#include "SyncWorker.h"
#include "SyncEngine.h"
#include "Util.h"
#include <algorithm>
#include <chrono>
#include <vector>

namespace nppis {

namespace {

struct DirWatch {
    HANDLE dir = INVALID_HANDLE_VALUE;
    HANDLE ev = nullptr;
    OVERLAPPED ov{};
    std::vector<BYTE> buf;

    bool open(const std::wstring& path)
    {
        if (path.empty()) return false;
        dir = ::CreateFileW(path.c_str(), FILE_LIST_DIRECTORY,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        if (dir == INVALID_HANDLE_VALUE) return false;
        ev = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!ev) { close(); return false; }
        buf.resize(16384);
        ov.hEvent = ev;
        return issue();
    }
    bool issue()
    {
        DWORD bytes = 0;
        return ::ReadDirectoryChangesW(dir, buf.data(), (DWORD)buf.size(), TRUE,
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE,
            &bytes, &ov, nullptr) != 0;
    }
    void consume()
    {
        DWORD bytes = 0;
        ::GetOverlappedResult(dir, &ov, &bytes, FALSE);
        issue(); // re-arm regardless of result
    }
    void close()
    {
        if (dir != INVALID_HANDLE_VALUE) {
            ::CancelIoEx(dir, &ov);
            ::CloseHandle(dir);
            dir = INVALID_HANDLE_VALUE;
        }
        if (ev) { ::CloseHandle(ev); ev = nullptr; }
    }
    ~DirWatch() { close(); }
};

// Runs a command with no console window; returns the exit code or -1 on failure.
int runHidden(const std::wstring& cmdline, const std::wstring& cwd, DWORD timeoutMs)
{
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> buf(cmdline.begin(), cmdline.end());
    buf.push_back(L'\0');
    if (!::CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, cwd.c_str(), &si, &pi))
        return -1;
    ::WaitForSingleObject(pi.hProcess, timeoutMs);
    DWORD code = DWORD(-1);
    ::GetExitCodeProcess(pi.hProcess, &code);
    ::CloseHandle(pi.hThread);
    ::CloseHandle(pi.hProcess);
    return (int)code;
}

} // namespace

SyncWorker::SyncWorker(Settings s, std::filesystem::path stateFile,
                       std::filesystem::path logFile, StatusFn status,
                       ReportFn onReport)
    : _s(std::move(s))
    , _stateFile(std::move(stateFile))
    , _logFile(std::move(logFile))
    , _status(std::move(status))
    , _onReport(std::move(onReport))
{
    _hStop = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
    _hKick = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
}

SyncWorker::~SyncWorker()
{
    stop();
    if (_hStop) ::CloseHandle(_hStop);
    if (_hKick) ::CloseHandle(_hKick);
}

void SyncWorker::start()
{
    if (_th.joinable()) return;
    _th = std::thread(&SyncWorker::run, this);
}

void SyncWorker::stop()
{
    if (_hStop) ::SetEvent(_hStop);
    if (_th.joinable()) _th.join();
}

void SyncWorker::requestSync()
{
    std::lock_guard<std::mutex> g(_mtx);
    _opSync = true;
    ::SetEvent(_hKick);
}

void SyncWorker::requestPushFile(std::wstring absPath)
{
    std::lock_guard<std::mutex> g(_mtx);
    _opPush = std::move(absPath);
    ::SetEvent(_hKick);
}

void SyncWorker::drainOps()
{
    bool sync = false;
    std::optional<std::wstring> push;
    {
        std::lock_guard<std::mutex> g(_mtx);
        sync = _opSync; _opSync = false;
        push = _opPush; _opPush.reset();
    }

    if (push) {
        auto remote = std::make_unique<LocalFileStore>(_s.remoteDir, _s.exclude, _s.include);
        SyncEngine eng(_s.localDir, std::move(remote), _stateFile,
            [this](const std::wstring& m) { logLine(_logFile, m); });
        std::wstring err;
        std::wstring name = std::filesystem::path(*push).filename().wstring();
        if (eng.pushSingleFile(*push, err)) {
            _status(L"sent to phone: " + name);
            logLine(_logFile, L"manual push: " + *push);
        } else {
            _status(L"push failed: " + err);
            logLine(_logFile, L"manual push FAILED " + *push + L" : " + err);
        }
    }
    if (sync) doSync(L"manual");
}

void SyncWorker::doSync(const wchar_t* reason)
{
    auto remote = std::make_unique<LocalFileStore>(_s.remoteDir, _s.exclude, _s.include);
    SyncEngine eng(_s.localDir, std::move(remote), _stateFile,
        [this](const std::wstring& m) { logLine(_logFile, m); },
        _s.exclude, _s.include);
    SyncReport rep = eng.syncNow();

    logLine(_logFile, std::wstring(L"sync (") + reason + L") " + rep.summary());
    for (auto& m : rep.messages)
        logLine(_logFile, L"   " + m);

    _status(rep.conflicts > 0
        ? rep.summary() + L"  [conflicts: see " + (_s.localDir + L"\\.conflicts") + L"]"
        : rep.summary());
    if (_onReport) _onReport(rep);
    gitAutoCommit();
}

void SyncWorker::gitAutoCommit()
{
    if (!_s.gitAutoCommit || _s.remoteDir.empty()) return;
    std::error_code ec;
    if (!std::filesystem::is_directory(_s.remoteDir + L"\\.git", ec)) return;

    // Check unconditionally: Syncthing may have written phone-side changes
    // even when the report itself was a no-op. add+diff is cheap on a notes
    // repo and --quiet skips the commit when nothing is staged.
    const std::wstring git = L"git -C \"" + _s.remoteDir + L"\" ";
    if (runHidden(git + L"add -A", _s.remoteDir, 30000) != 0) {
        logLine(_logFile, L"git: 'add -A' failed (git on PATH? repo healthy?)");
        return;
    }
    if (runHidden(git + L"diff --cached --quiet", _s.remoteDir, 15000) == 0)
        return;

    std::wstring msg = _s.gitCommitMessage.empty()
        ? std::wstring(L"npp-iphone-sync auto-commit") : _s.gitCommitMessage;
    msg.erase(std::remove(msg.begin(), msg.end(), L'"'), msg.end());
    int rc = runHidden(git + L"commit -m \"" + msg + L"\"", _s.remoteDir, 30000);
    logLine(_logFile, rc == 0 ? std::wstring(L"git: committed remote_dir changes")
                              : L"git: commit failed (rc=" + std::to_wstring(rc) + L")");
    if (rc == 0 && _s.gitPush)
        logLine(_logFile, runHidden(git + L"push", _s.remoteDir, 60000) == 0
            ? std::wstring(L"git: pushed") : L"git: push failed");
}

void SyncWorker::run()
{
    std::error_code ec;
    std::filesystem::create_directories(_s.localDir, ec);

    DirWatch wLocal, wRemote;
    bool localOk = wLocal.open(_s.localDir);
    bool remoteOk = wRemote.open(_s.remoteDir);

    if (!localOk || !remoteOk)
        logLine(_logFile, std::wstring(L"dir watch partial (local=") +
            (localOk ? L"ok" : L"FAIL") + L", remote=" + (remoteOk ? L"ok" : L"FAIL") +
            L") - poll fallback active");

    doSync(L"startup");

    using clock = std::chrono::steady_clock;
    auto pendingAt = clock::time_point::max();
    auto nextPoll = clock::now() + std::chrono::seconds(_s.pollSeconds > 0 ? _s.pollSeconds : 30);
    const bool usePoll = !localOk || !remoteOk;

    std::vector<HANDLE> evts{ _hStop, _hKick };
    if (localOk) evts.push_back(wLocal.ev);
    if (remoteOk) evts.push_back(wRemote.ev);
    HANDLE hLocal = localOk ? wLocal.ev : nullptr;
    HANDLE hRemote = remoteOk ? wRemote.ev : nullptr;

    for (;;) {
        DWORD w = ::WaitForMultipleObjectsEx((DWORD)evts.size(), evts.data(), FALSE, 250, FALSE);
        if (w == WAIT_OBJECT_0) break;

        if (w == WAIT_OBJECT_0 + 1) {
            drainOps();
        } else if (w != WAIT_TIMEOUT && w != WAIT_FAILED) {
            HANDLE h = evts[w - WAIT_OBJECT_0];
            if (h == hLocal) wLocal.consume();
            else if (h == hRemote) wRemote.consume();
            pendingAt = clock::now() + std::chrono::milliseconds(1500);
        }

        auto now = clock::now();
        if (_s.autoSync && pendingAt != clock::time_point::max() && now >= pendingAt) {
            pendingAt = clock::time_point::max();
            doSync(L"file change");
        }
        if (usePoll && _s.autoSync && _s.pollSeconds > 0 && now >= nextPoll) {
            nextPoll = now + std::chrono::seconds(_s.pollSeconds);
            bool changed = false;
            if (!localOk && std::filesystem::is_directory(_s.localDir, ec))
                changed = localOk = wLocal.open(_s.localDir);
            if (!remoteOk && std::filesystem::is_directory(_s.remoteDir, ec))
                changed = remoteOk = wRemote.open(_s.remoteDir);
            if (changed) {
                evts = { _hStop, _hKick };
                if (localOk) evts.push_back(wLocal.ev);
                if (remoteOk) evts.push_back(wRemote.ev);
                hLocal = localOk ? wLocal.ev : nullptr;
                hRemote = remoteOk ? wRemote.ev : nullptr;
                logLine(_logFile, std::wstring(L"dir watch recovered (local=") +
                    (localOk ? L"ok" : L"FAIL") + L", remote=" + (remoteOk ? L"ok" : L"FAIL") + L")");
            }
            doSync(L"poll");
        }
    }
}

} // namespace nppis
