#pragma once

#include <windows.h>
#include <chrono>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <string>

namespace nppis {

// last-write time in ns since the filesystem clock's epoch (stable across runs)
inline int64_t fileTimeNs(const std::filesystem::path& p)
{
    std::error_code ec;
    auto t = std::filesystem::last_write_time(p, ec);
    if (ec) return 0;
    return std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count();
}

inline std::string w2u8(const std::wstring& w)
{
    if (w.empty()) return {};
    int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

inline std::wstring u82w(const std::string& s)
{
    if (s.empty()) return {};
    int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

inline uint64_t fnv1aFile(const std::filesystem::path& p, bool& ok)
{
    ok = false;
    std::ifstream f(p, std::ios::binary);
    if (!f) return 0;
    uint64_t h = 14695981039346656037ull;
    char buf[8192];
    while (f) {
        f.read(buf, sizeof buf);
        std::streamsize n = f.gcount();
        for (std::streamsize i = 0; i < n; ++i) {
            h ^= (unsigned char)buf[i];
            h *= 1099511628211ull;
        }
    }
    ok = true;
    return h;
}

inline std::wstring timestampNow()
{
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    wchar_t b[32];
    swprintf(b, 32, L"%04d%02d%02d-%02d%02d%02d",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return b;
}

inline void logLine(const std::filesystem::path& logFile, const std::wstring& msg)
{
    std::ofstream f(logFile, std::ios::app | std::ios::binary);
    if (!f) return;
    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    char b[64];
    sprintf_s(b, "%04d-%02d-%02d %02d:%02d:%02d  ",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    f << b << w2u8(msg) << "\r\n";
}

// True if `path` is `dir` itself or lives underneath it (case-insensitive,
// separator-insensitive). Purely lexical — no filesystem access.
inline bool isUnderDir(const std::wstring& dir, const std::wstring& path)
{
    if (dir.empty() || path.empty()) return false;
    std::wstring d = std::filesystem::path(dir).lexically_normal().generic_wstring();
    std::wstring p = std::filesystem::path(path).lexically_normal().generic_wstring();
    for (auto& c : d) c = (wchar_t)towlower(c);
    for (auto& c : p) c = (wchar_t)towlower(c);
    if (p == d) return true;
    if (d.back() != L'/') d += L'/';
    return p.rfind(d, 0) == 0;
}

} // namespace nppis
