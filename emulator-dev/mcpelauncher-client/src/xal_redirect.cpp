#include "xal_redirect.h"

#include <log.h>
#include <mcpelauncher/path_helper.h>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

#include <unistd.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "utf8_path.h"

namespace XalRedirect {

namespace {

#ifdef _WIN32
std::wstring toWide(const std::string& text) {
    if(text.empty())
        return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int) text.size(), nullptr, 0);
    if(size <= 0)
        return {};
    std::wstring result((size_t) size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int) text.size(), result.data(), size);
    return result;
}
#endif

// The path of this program, empty when it cannot be determined.
std::string executablePath() {
#ifdef _WIN32
    std::vector<wchar_t> buffer(1024);
    DWORD length = GetModuleFileNameW(nullptr, buffer.data(), (DWORD) buffer.size());
    if(length == 0)
        return {};
    if(length >= buffer.size() - 1) {
        buffer.resize(32768);
        length = GetModuleFileNameW(nullptr, buffer.data(), (DWORD) buffer.size());
        if(length == 0 || length >= buffer.size())
            return {};
    }
    int size = WideCharToMultiByte(CP_UTF8, 0, buffer.data(), (int) length, nullptr, 0, nullptr, nullptr);
    if(size <= 0)
        return {};
    std::string result((size_t) size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, buffer.data(), (int) length, result.data(), size, nullptr, nullptr);
    return result;
#else
    return {};
#endif
}

void removeFile(const std::string& path) {
    if(path.empty())
        return;
#ifdef _WIN32
    // The path is UTF-8, and the narrow remove() reads it in the ANSI code
    // page, so it would not find a file whose name is not ASCII.
    _wremove(Utf8Path::toWide(path).c_str());
#else
    std::remove(path.c_str());
#endif
}

} // namespace

std::string schemeOf(const std::string& prefix) {
    size_t separator = prefix.find("://");
    if(separator == std::string::npos || separator == 0)
        return {};
    std::string scheme = prefix.substr(0, separator);
    for(char c : scheme) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                  c == '+' || c == '-' || c == '.';
        if(!ok)
            return {};
    }
    return scheme;
}

std::string createInboxPath() {
    // The primary data directory belongs to the user that runs the emulator,
    // so the helper process that the browser starts can write there as well.
    std::string directory = PathHelper::getPrimaryDataDirectory();
    if(directory.empty())
        directory = ".";
    // The path is handed to Windows as part of the protocol command, and the
    // helper process that Windows starts for it does not necessarily inherit
    // the working directory of the running client (a browser started from the
    // Start menu, for example, launches with its own).  A relative path would
    // then point the helper at a different file than the one the client polls,
    // and the redirect would be written where nobody reads it.  Make the path
    // absolute against the client's own working directory instead.
    bool absolute = directory.size() >= 2 && directory[1] == ':';
    if(!absolute && directory.size() >= 2 && directory[0] == '\\' && directory[1] == '\\')
        absolute = true;
    if(!absolute) {
        std::string working = PathHelper::getWorkingDir();
        if(!working.empty()) {
            if(working.back() != '/' && working.back() != '\\')
                working += '/';
            directory = working + directory;
        }
    }
    std::ostringstream path;
    path << directory << "xal-redirect-" << (unsigned long) getpid() << ".txt";
    return path.str();
}

std::string buildCommand(const std::string& scheme, const std::string& inboxPath) {
    std::string executable = executablePath();
    if(executable.empty())
        return {};
    std::ostringstream command;
    // The address contains "?" and "&", so it stays inside the quotes.
    command << "\"" << executable << "\" --xal-redirect \"%1\"";
    if(!inboxPath.empty())
        command << " --xal-inbox \"" << inboxPath << "\"";
    return command.str();
}

bool registerScheme(const std::string& scheme, const std::string& command) {
#ifdef _WIN32
    if(scheme.empty() || command.empty())
        return false;
    std::wstring keyPath = L"Software\\Classes\\" + toWide(scheme);
    std::wstring commandPath = keyPath + L"\\shell\\open\\command";
    HKEY key = nullptr;
    if(RegCreateKeyExW(HKEY_CURRENT_USER, commandPath.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr)
            != ERROR_SUCCESS)
        return false;
    std::wstring wideCommand = toWide(command);
    LONG result = RegSetValueExW(key, nullptr, 0, REG_SZ, (const BYTE*) wideCommand.c_str(),
                                  (DWORD) ((wideCommand.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    if(result != ERROR_SUCCESS) {
        // The command is not there, so the scheme stays unregistered: a key
        // without a command would make Windows ask the user how to open it.
        RegDeleteTreeW(HKEY_CURRENT_USER, (keyPath + L"\\shell").c_str());
        return false;
    }
    // The marker that tells Windows that this key is a protocol handler is
    // written last: a registration that fails halfway is not a half-written
    // handler that Windows would offer the user to open with something.
    if(RegCreateKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr)
            != ERROR_SUCCESS) {
        RegDeleteTreeW(HKEY_CURRENT_USER, (keyPath + L"\\shell").c_str());
        return false;
    }
    // An empty "URL Protocol" value is what tells Windows that this key is a
    // protocol handler and not a file type.
    const wchar_t empty[] = L"";
    LONG marker = RegSetValueExW(key, L"URL Protocol", 0, REG_SZ, (const BYTE*) empty, sizeof(empty));
    RegCloseKey(key);
    if(marker != ERROR_SUCCESS) {
        RegDeleteTreeW(HKEY_CURRENT_USER, (keyPath + L"\\shell").c_str());
        return false;
    }
    return true;
#else
    (void) scheme;
    (void) command;
    return false;
#endif
}

bool unregisterScheme(const std::string& scheme) {
#ifdef _WIN32
    if(scheme.empty())
        return false;
    std::wstring keyPath = L"Software\\Classes\\" + toWide(scheme);
    // The key has a subkey (shell\open\command), so the whole tree has to go:
    // RegDeleteKeyW only removes empty keys.
    LSTATUS status = RegDeleteTreeW(HKEY_CURRENT_USER, keyPath.c_str());
    if(status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND) {
        return true;
    }
    return false;
#else
    (void) scheme;
    return false;
#endif
}

bool writeInbox(const std::string& inboxPath, const std::string& url) {
    if(inboxPath.empty() || url.empty())
        return false;
    // The address is written under a temporary name and moved into place
    // afterwards: the dialog reads the file while it is written otherwise,
    // and half an address would be rejected.
    std::string temporary = inboxPath + ".tmp";
    {
        std::ofstream file(Utf8Path::path(temporary), std::ios::binary | std::ios::trunc);
        if(!file)
            return false;
        file << url << "\n";
        file.flush();
        if(!file) {
            removeFile(temporary);
            return false;
        }
    }
#ifdef _WIN32
    if(!MoveFileExW(toWide(temporary).c_str(), toWide(inboxPath).c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        removeFile(temporary);
        return false;
    }
#else
    if(std::rename(temporary.c_str(), inboxPath.c_str()) != 0) {
        removeFile(temporary);
        return false;
    }
#endif
    return true;
}

std::string readInbox(const std::string& inboxPath) {
    if(inboxPath.empty())
        return {};
    std::ifstream file(Utf8Path::path(inboxPath), std::ios::binary);
    if(!file)
        return {};
    std::ostringstream content;
    content << file.rdbuf();
    std::string url = content.str();
    while(!url.empty() && (url.back() == '\n' || url.back() == '\r'))
        url.pop_back();
    return url;
}

void removeInbox(const std::string& inboxPath) {
    if(inboxPath.empty())
        return;
    removeFile(inboxPath);
    removeFile(inboxPath + ".tmp");
}

bool writeClipboard(const std::string& text) {
#ifdef _WIN32
    if(text.empty())
        return false;
    std::wstring wide = toWide(text);
    // The clipboard belongs to the browser while the sign-in page is open, so
    // the write is retried a few times before it is given up.
    for(int attempt = 0; attempt < 10; attempt++) {
        if(!OpenClipboard(nullptr)) {
            Sleep(50);
            continue;
        }
        EmptyClipboard();
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (wide.size() + 1) * sizeof(wchar_t));
        if(memory) {
            void* target = GlobalLock(memory);
            if(target) {
                memcpy(target, wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
                GlobalUnlock(memory);
                if(SetClipboardData(CF_UNICODETEXT, memory)) {
                    // The system owns the memory after a successful call.
                    CloseClipboard();
                    return true;
                }
            }
            GlobalFree(memory);
        }
        CloseClipboard();
        return false;
    }
    return false;
#else
    (void) text;
    return false;
#endif
}

}
