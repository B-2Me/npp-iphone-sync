#pragma once

#include <string>

namespace nppis {

struct Settings {
    std::wstring localDir;      // folder on this PC whose contents get mirrored
    std::wstring remoteDir;     // folder the phone can reach (iCloud/SMB/Syncthing/...)
    bool autoSync = true;       // sync on watcher events / poll
    bool syncOnSave = true;     // sync right after a file under localDir is saved
    int  pollSeconds = 30;      // fallback poll interval when dir watch is unavailable; 0 = off
};

Settings loadSettings(const std::wstring& iniPath);
void saveSettings(const std::wstring& iniPath, const Settings& s);
void writeDefaultSettings(const std::wstring& iniPath);
std::wstring defaultLocalDir();

} // namespace nppis
