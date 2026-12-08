#pragma once

// The port names every path in UTF-8.
//
// The guest is an Android program: its paths are UTF-8, and the shim that
// translates a guest path for the host decodes it with MultiByteToWideChar
// (CP_UTF8). The port's own file API is narrow, and the C runtime reads a
// narrow path in the process' ANSI code page (CP932 on a Japanese Windows),
// so a path with a non-ASCII name has to be decoded before it is handed to
// the file API. Otherwise the port reads and writes a file whose name is
// mojibake, and the guest cannot open the file the port wrote (issue #42).

#include <filesystem>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace Utf8Path {

#ifdef _WIN32

// Decodes a UTF-8 path into the wide string the Windows API expects.
inline std::wstring toWide(const std::string& utf8) {
    if(utf8.empty())
        return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int) utf8.size(), nullptr, 0);
    if(needed <= 0)
        return {};
    std::wstring wide((size_t) needed, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int) utf8.size(), &wide[0], needed);
    return wide;
}

// Encodes a wide string as UTF-8.
inline std::string fromWide(const std::wstring& wide) {
    if(wide.empty())
        return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int) wide.size(), nullptr, 0, nullptr, nullptr);
    if(needed <= 0)
        return {};
    std::string utf8((size_t) needed, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int) wide.size(), &utf8[0], needed, nullptr, nullptr);
    return utf8;
}

#endif

// The path for the file API: decoded on Windows, the native path elsewhere.
inline std::filesystem::path path(const std::string& utf8) {
#ifdef _WIN32
    return std::filesystem::path(toWide(utf8));
#else
    return std::filesystem::path(utf8);
#endif
}

}  // namespace Utf8Path
