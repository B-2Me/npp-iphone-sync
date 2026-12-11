#pragma once

#include <string>
#include <vector>

namespace nppis {

struct Settings {
    std::wstring localDir;      // folder on this PC whose contents get mirrored
    std::wstring remoteDir;     // folder the phone can reach (iCloud/SMB/Syncthing/...)
    bool autoSync = true;       // sync on watcher events / poll
    bool syncOnSave = true;     // sync right after a file under localDir is saved
    int  pollSeconds = 30;      // fallback poll interval when dir watch is unavailable; 0 = off
    std::vector<std::wstring> exclude; // glob patterns never synced (e.g. *.tmp, build/)
    std::vector<std::wstring> include; // if non-empty, only matching files sync
    bool gitAutoCommit = false;        // commit remote_dir changes when it's a git repo
    bool gitPush = false;              // push after auto-commit
    std::wstring gitCommitMessage;     // empty = default message
};

Settings loadSettings(const std::wstring& iniPath);
void saveSettings(const std::wstring& iniPath, const Settings& s);
void writeDefaultSettings(const std::wstring& iniPath);
std::wstring defaultLocalDir();

} // namespace nppis
