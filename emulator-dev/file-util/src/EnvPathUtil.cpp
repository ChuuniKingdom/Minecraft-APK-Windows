#include <EnvPathUtil.h>

#include <stdexcept>
#include <cstring>
#include <climits>
#ifndef _WIN32
#include <unistd.h>
#include <pwd.h>
#else
#include <windows.h>
#include <shlobj.h>
#include <direct.h>
#include <io.h>
#include <unistd.h>
#define getcwd _getcwd
#endif

#ifdef __APPLE__
#include <sys/param.h>
#include <mach-o/dyld.h>
#endif

#ifdef _WIN32
static std::string utf8_from_wide_path(const wchar_t* text) {
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return std::string();
    std::string result(static_cast<size_t>(size - 1), '\0');
    // file-util builds as C++11: no non-const data() yet, so &result[0].
    WideCharToMultiByte(CP_UTF8, 0, text, -1, &result[0], size, nullptr, nullptr);
    for (char& c : result) if (c == '\\') c = '/';
    return result;
}
#endif

std::string EnvPathUtil::getAppDir() {
#ifdef _WIN32
    wchar_t wbuf[MAX_PATH + 1];
    DWORD wlen = GetModuleFileNameW(nullptr, wbuf, MAX_PATH);
    if (wlen <= 0 || wlen >= MAX_PATH)
        return std::string();
    wbuf[wlen] = L'\0';
    std::string self = utf8_from_wide_path(wbuf);
    if (self.empty())
        return std::string();
    size_t slash = self.rfind('/');
    if (slash != std::string::npos)
        self.resize(slash);
    return self;
#elif defined(__APPLE__)
    char buf[MAXPATHLEN];
    char tbuf[MAXPATHLEN];
    uint32_t size = sizeof(tbuf) - 1;
    if (_NSGetExecutablePath(tbuf, &size) || size <= 0)
        return std::string();
    if (!realpath(tbuf, buf))
        return std::string();
    size = strlen(buf);
#else
    char buf[PATH_MAX];
    ssize_t size = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (size <= 0)
        return std::string();
#endif
#ifndef _WIN32
    // Windows branch returned above; buf/size only exist on the other paths.
    buf[size] = '\0';
    char* dirs = strrchr(buf, '/');
    if (dirs != nullptr)
        dirs[0] = '\0';
    return std::string(buf);
#endif
}

std::string EnvPathUtil::getWorkingDir() {
    char _cwd[256];
    getcwd(_cwd, 256);
    return std::string(_cwd);
}

std::string EnvPathUtil::getHomeDir() {
#ifdef _WIN32
    const char* env = getenv("USERPROFILE");
    return env != nullptr ? std::string(env) : std::string();
#else
    char* env = getenv("HOME");
    if (env != nullptr)
        return env;

    struct passwd pwd;
    long int bufsize = sysconf(_SC_GETPW_R_SIZE_MAX);
    if (bufsize == -1)
        bufsize = 16384;
    char* buf = new char[bufsize];
    struct passwd *result;
    getpwuid_r(getuid(), &pwd, buf, (size_t) bufsize, &result);
    if (result == nullptr) {
        delete[] buf;
        throw std::runtime_error("getpwuid failed");
    }
    std::string ret(result->pw_dir);
    delete[] buf;
    return ret;
#endif
}

#if !defined(__APPLE__) && !defined(_WIN32)
std::string EnvPathUtil::getDataHome() {
    char* env = getenv("XDG_DATA_HOME");
    if (env != nullptr)
        return env;
    return getHomeDir() + "/.local/share";
}
#elif defined(_WIN32)
std::string EnvPathUtil::getDataHome() {
    const char* env = getenv("APPDATA");
    if (env != nullptr)
        return env;
    return getHomeDir() + "/AppData/Roaming";
}
#endif

bool EnvPathUtil::findInPath(std::string const& what, std::string& result, const char* path, const char* cwd) {
#ifdef _WIN32
    auto isAbsoluteStart = [](const char* s) {
        return s[0] == '/' || s[0] == '\\' ||
               (((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z')) && s[1] == ':');
    };
#else
    auto isAbsoluteStart = [](const char* s) {
        return s[0] == '/';
    };
#endif
    if (path == nullptr) {
        path = getenv("PATH");
        if (path == nullptr || strlen(path) == 0)
#ifdef _WIN32
            path = ".";
#else
            path = "/bin:/usr/bin";
#endif
    }
    size_t cwdLen = cwd == nullptr ? 0 : strlen(cwd);
    bool willAppendSlashCwd = cwdLen == 0 ? false : cwd[cwdLen -1] != '/';
    size_t cwdWithSlashLen = cwdLen + (willAppendSlashCwd ? 1 : 0);

    std::string buf;
    const char sep =
#ifdef _WIN32
        ';'
#else
        ':'
#endif
        ;
    while (path != nullptr) {
        const char* pathn = strchr(path, sep);
        size_t len = (pathn != nullptr) ? (size_t)(pathn - path) : strlen(path);
        bool willPrefixWithCwd = len == 0 || !isAbsoluteStart(path);
        bool willReplaceWithDot = len == 0 && cwdLen == 0;
#ifdef _WIN32
        bool willAppendSlash = (willReplaceWithDot ? true : (len != 0 && path[len - 1] != '/' && path[len - 1] != '\\'));
#else
        bool willAppendSlash = (willReplaceWithDot ? true : (len != 0 && path[len - 1] != '/'));
#endif
        buf.resize((willPrefixWithCwd ? cwdWithSlashLen : 0) + (willReplaceWithDot ? 1 : len) +
                           (willAppendSlash ? 1 : 0) + what.size());
        size_t o = 0;
        if (willPrefixWithCwd) {
            memcpy(&buf[o], cwd, cwdLen);
            o += cwdLen;
            if (willAppendSlashCwd)
                buf[o++] = '/';
        }
        if (willReplaceWithDot) {
            buf[o++] = '.';
        } else {
            memcpy(&buf[o], path, len);
            o += len;
        }
        if (willAppendSlash)
            buf[o++] = '/';
        memcpy(&buf[o], what.data(), what.size());
#ifdef _WIN32
        if (access(buf.c_str(), F_OK) == 0) {
#else
        if (access(buf.c_str(), X_OK) == 0) {
#endif
            result = std::move(buf);
            return true;
        }
        path = pathn;
        if (path)
            path++;
    }
    return false;
}
