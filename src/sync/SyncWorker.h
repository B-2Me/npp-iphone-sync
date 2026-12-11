#pragma once

#include "Settings.h"
#include "SyncEngine.h"
#include <windows.h>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace nppis {

// Background thread owning all sync I/O. UI-thread commands only post
// requests via SetEvent; the worker watches both directories with
// ReadDirectoryChangesW (1.5s debounce) and falls back to polling when a
// directory can't be watched (e.g. offline share).
class SyncWorker {
public:
    using StatusFn = std::function<void(const std::wstring&)>;
    using ReportFn = std::function<void(const SyncReport&)>;

    SyncWorker(Settings s, std::filesystem::path stateFile,
               std::filesystem::path logFile, StatusFn status,
               ReportFn onReport = nullptr);
    ~SyncWorker();

    void start();
    void stop();
    void requestSync();
    void requestPushFile(std::wstring absPath);

private:
    void run();
    void drainOps();
    void doSync(const wchar_t* reason);
    void gitAutoCommit();

    Settings _s;
    std::filesystem::path _stateFile;
    std::filesystem::path _logFile;
    StatusFn _status;
    ReportFn _onReport;

    std::thread _th;
    HANDLE _hStop = nullptr;
    HANDLE _hKick = nullptr;

    std::mutex _mtx;
    bool _opSync = false;
    std::optional<std::wstring> _opPush;
};

} // namespace nppis
