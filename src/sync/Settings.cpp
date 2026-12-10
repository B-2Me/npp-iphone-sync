#include "Settings.h"
#include "Util.h"
#include <windows.h>
#include <filesystem>
#include <fstream>

namespace nppis {

Settings loadSettings(const std::wstring& iniPath)
{
    Settings s;
    wchar_t buf[4096];
    DWORD n;

    n = ::GetPrivateProfileStringW(L"sync", L"local_dir", L"", buf, _countof(buf), iniPath.c_str());
    s.localDir.assign(buf, n);
    n = ::GetPrivateProfileStringW(L"sync", L"remote_dir", L"", buf, _countof(buf), iniPath.c_str());
    s.remoteDir.assign(buf, n);
    s.autoSync = ::GetPrivateProfileIntW(L"sync", L"auto_sync", 1, iniPath.c_str()) != 0;
    s.syncOnSave = ::GetPrivateProfileIntW(L"sync", L"sync_on_save", 1, iniPath.c_str()) != 0;
    s.pollSeconds = (int)::GetPrivateProfileIntW(L"sync", L"poll_seconds", 30, iniPath.c_str());
    return s;
}

void saveSettings(const std::wstring& iniPath, const Settings& s)
{
    ::WritePrivateProfileStringW(L"sync", L"local_dir", s.localDir.c_str(), iniPath.c_str());
    ::WritePrivateProfileStringW(L"sync", L"remote_dir", s.remoteDir.c_str(), iniPath.c_str());
    ::WritePrivateProfileStringW(L"sync", L"auto_sync", s.autoSync ? L"1" : L"0", iniPath.c_str());
    ::WritePrivateProfileStringW(L"sync", L"sync_on_save", s.syncOnSave ? L"1" : L"0", iniPath.c_str());
    ::WritePrivateProfileStringW(L"sync", L"poll_seconds", std::to_wstring(s.pollSeconds).c_str(), iniPath.c_str());
}

std::wstring defaultLocalDir()
{
    wchar_t prof[MAX_PATH];
    DWORD n = ::ExpandEnvironmentStringsW(L"%USERPROFILE%", prof, _countof(prof));
    std::wstring base = (n && n <= _countof(prof)) ? prof : L"C:\\";
    return base + L"\\Documents\\NppSync";
}

void writeDefaultSettings(const std::wstring& iniPath)
{
    // UTF-16LE + BOM so GetPrivateProfileString reads it regardless of ANSI codepage.
    std::wstring text =
        L"; NppIphoneSync settings\r\n"
        L"[sync]\r\n"
        L"\r\n"
        L"; Folder on this PC whose contents get mirrored to the phone.\r\n"
        L"; Edit files under this folder in Notepad++.\r\n"
        L"local_dir=" + defaultLocalDir() + L"\r\n"
        L"\r\n"
        L"; The folder your iPhone can reach. Pick ONE transport:\r\n"
        L";   iCloud Drive : %USERPROFILE%\\iCloudDrive\\NppSync  (needs iCloud for Windows)\r\n"
        L";   SMB share    : the local folder you share (e.g. C:\\NppSync shared as \\\\PC\\NppSync)\r\n"
        L";   Syncthing    : the Syncthing-shared folder on this PC\r\n"
        L";   OneDrive/etc.: any cloud-drive folder works the same way\r\n"
        L"remote_dir=\r\n"
        L"\r\n"
        L"auto_sync=1       ; 1 = sync on folder-change events / poll\r\n"
        L"sync_on_save=1    ; 1 = sync when you save a file inside local_dir\r\n"
        L"poll_seconds=30   ; fallback interval if dir watching fails; 0 disables\r\n";

    std::filesystem::create_directories(std::filesystem::path(iniPath).parent_path());
    std::ofstream f(iniPath, std::ios::binary | std::ios::trunc);
    const wchar_t bom = 0xFEFF;
    f.write(reinterpret_cast<const char*>(&bom), 2);
    f.write(reinterpret_cast<const char*>(text.data()), (std::streamsize)(text.size() * sizeof(wchar_t)));
}

} // namespace nppis
