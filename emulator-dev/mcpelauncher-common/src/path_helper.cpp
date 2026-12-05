#include <mcpelauncher/path_helper.h>
#include <unistd.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <pwd.h>
#else
#include <windows.h>
#include <direct.h>
#define getcwd _getcwd
#endif
#include <stdexcept>
#include <cstring>
#include <climits>
#ifdef __APPLE__
#include <sys/param.h>
#include <mach-o/dyld.h>
#endif

std::string const PathHelper::appDirName = "mcpelauncher";

// LYRA 2026-12-01: the Android path of the guest's data directory. The
// guest sees this path and the client's redirect table maps it to the host
// data directory.
std::string const PathHelper::guestDataPath = "/data/data/com.mojang.minecraftpe";
PathHelper::PathInfo PathHelper::pathInfo;

#ifdef _WIN32
// Reads an environment variable as UTF-8.
//
// getenv() hands out the variable in the process' ANSI code page (CP932 on a
// Japanese Windows), so a path with a non-ASCII name - a Japanese user name
// in the profile path, for instance - arrives as mojibake, and every file
// below it is looked for under a name that does not exist (issue #42). The
// wide API keeps the characters.
static std::string getEnvUtf8(const wchar_t* name) {
    wchar_t buffer[4096];
    DWORD length = GetEnvironmentVariableW(name, buffer, (DWORD) (sizeof(buffer) / sizeof(buffer[0])));
    if(length == 0 || length >= sizeof(buffer) / sizeof(buffer[0]))
        return std::string();
    int size = WideCharToMultiByte(CP_UTF8, 0, buffer, -1, nullptr, 0, nullptr, nullptr);
    if(size <= 0)
        return std::string();
    std::string value(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, buffer, -1, &value[0], size, nullptr, nullptr);
    return value;
}
#endif

PathHelper::PathInfo::PathInfo() {
    appDir = findAppDir();
    homeDir = findUserHome();
    // A launcher started from an extracted game directory uses that directory
    // as the game root.  Keep this separate from overrideDataDir: -dd may
    // point the writable data directory somewhere else and must not erase the
    // detected game root.
    const std::string workingDir = getWorkingDir();
    if (fileExists(workingDir + "lib/" + getAbiDir() + "/libminecraftpe.so"))
        gameDir = workingDir;
#ifdef __APPLE__
    findAppleDirectories();
#endif
#ifdef _WIN32
    // Windows layout: roaming app data for data, local app data for cache.
    dataHome = getEnvUtf8(L"APPDATA");
    if (dataHome.empty())
        dataHome = homeDir + "/AppData/Roaming";
    cacheHome = getEnvUtf8(L"LOCALAPPDATA");
    if (cacheHome.empty())
        cacheHome = homeDir + "/AppData/Local";
#else
    char* env = getenv("XDG_DATA_HOME");
    if (env != nullptr)
        dataHome = std::string(env);
    if (dataHome.empty())
        dataHome = homeDir + "/.local/share";
    env = getenv("XDG_DATA_DIRS");
    if (env != nullptr) {
        char* s = env;
        while (true) {
            char* r = strchr(s, ':');
            if (r == nullptr){
                if (strlen(s) > 0)
                    dataDirs.push_back(std::string(s));
                break;
            }
            dataDirs.push_back(std::string(s, r - s));
            s = r + 1;
        }
    } else {
        dataDirs.push_back("/usr/local/share/");
        dataDirs.push_back("/usr/share/");
    }
    env = getenv("XDG_CACHE_HOME");
    if (env != nullptr)
        cacheHome = std::string(env);
    if (cacheHome.empty())
        cacheHome = homeDir + "/.cache";
#endif
}

std::string PathHelper::findAppDir() {
#ifdef _WIN32
    wchar_t wbuf[4096];
    DWORD wlen = GetModuleFileNameW(nullptr, wbuf, 4095);
    if (wlen <= 0)
        return std::string();
    wbuf[wlen] = L'\0';
    int size = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0)
        return std::string();
    std::string self(static_cast<size_t>(size - 1), '\0');
    // mcpelauncher-common builds as C++11: no non-const data() yet.
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, &self[0], size, nullptr, nullptr);
    for (char& c : self) if (c == '\\') c = '/';
    size_t slash = self.rfind('/');
    if (slash == std::string::npos)
        return std::string();
    return self.substr(0, slash);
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

std::string PathHelper::findUserHome() {
#ifdef _WIN32
    return getEnvUtf8(L"USERPROFILE");
#else
    char* env = getenv("HOME");
    if (env != nullptr)
        return env;

    struct passwd pwd;
    int bufsize = sysconf(_SC_GETPW_R_SIZE_MAX);
    if (bufsize == -1)
        bufsize = 16384;
    char* buf = new char[bufsize];
    struct passwd *result;
    getpwuid_r(getuid(), &pwd, buf, (size_t) bufsize, &result);
    if (result == NULL)
        throw std::runtime_error("getpwuid failed");
    std::string ret(result->pw_dir);
    delete[] buf;
    return ret;
#endif
}

std::string PathHelper::getWorkingDir() {
#ifdef _WIN32
    // DELTA fix: _getcwd returns ANSI bytes; use the wide API + CP_UTF8 so
    // the result round-trips paths with non-ANSI characters (winport rule).
    wchar_t _wcwd[2048];
    if (_wgetcwd(_wcwd, 2048) == nullptr)
        return std::string("/");
    int len = WideCharToMultiByte(CP_UTF8, 0, _wcwd, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0)
        return std::string("/");
    std::string cwd(static_cast<size_t>(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, _wcwd, -1, &cwd[0], len, nullptr, nullptr);
    for (char& c : cwd) if (c == '\\') c = '/';
    return cwd + "/";
#else
    char _cwd[4096];
    if (getcwd(_cwd, sizeof(_cwd)) == nullptr)
        _cwd[0] = '\0';
    return std::string(_cwd) + "/";
#endif
}

std::string PathHelper::makeAbsolute(std::string const& path) {
    if (path.empty()) return path;

    std::string absolute = path;
#ifdef _WIN32
    // Windows callers hand out backslash separated paths, but the rest of the
    // code - and the guest - work with forward slashes.
    for (char& c : absolute) if (c == '\\') c = '/';
#endif

    // A relative path is relative to the process working directory.
    const bool hasDrive = absolute.size() >= 2 && absolute[1] == ':';
    const bool hasRoot = !absolute.empty() && absolute[0] == '/';
    if (!hasDrive && !hasRoot) absolute = getWorkingDir() + absolute;

    // Split off the prefix: a drive letter, a UNC share or a POSIX root.
    std::string prefix;
    size_t start = 0;
    if (absolute.size() >= 2 && absolute[1] == ':') {
        prefix = absolute.substr(0, 2);
        start = 2;
    } else if (absolute.size() >= 2 && absolute[0] == '/' && absolute[1] == '/') {
        prefix = "//";
        start = 2;
    } else if (!absolute.empty() && absolute[0] == '/') {
        prefix = "/";
        start = 1;
    }

    // Fold the segments, so the result is a plain path without any "." or
    // ".." left in it.
    std::vector<std::string> segments;
    while (start <= absolute.size()) {
        size_t end = absolute.find('/', start);
        if (end == std::string::npos) end = absolute.size();
        std::string segment = absolute.substr(start, end - start);
        if (segment == "..") {
            // ".." above the root stays at the root.
            if (!segments.empty()) segments.pop_back();
        } else if (!segment.empty() && segment != ".") {
            segments.push_back(segment);
        }
        if (end == absolute.size()) break;
        start = end + 1;
    }

    std::string result = prefix;
    // A drive letter is not a separator on its own: "C:" plus "Users" would
    // still be a drive relative path.
    if (!result.empty() && result[result.size() - 1] != '/') result += '/';
    for (size_t i = 0; i < segments.size(); ++i) {
        result += segments[i];
        if (i + 1 < segments.size()) result += '/';
    }
    if (!result.empty() && result[result.size() - 1] != '/') result += '/';
    return result;
}

std::string PathHelper::getParentDir(std::string const& path) {
    auto i = path.rfind('/', path.length() - 1); // we don't want to get the last / if the string ends up with a slash
    if (i == std::string::npos)
        return std::string();
    return path.substr(0, i);
}

bool PathHelper::fileExists(std::string const& path) {
#ifdef _WIN32
    // DELTA fix: plain stat() is UCRT ANSI (CP932 here), so UTF-8 paths that
    // contain characters outside the ANSI codepage (this project's own
    // directory does) always fail to stat. mcpelauncher-common is not built
    // with the winport shim, so do the Stage 1 thing here: W-APIs + CP_UTF8.
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    if (wlen > 0) {
        std::wstring wpath(static_cast<size_t>(wlen), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);
        DWORD attrs = GetFileAttributesW(wpath.c_str());
        return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
    }
    return false;
#else
    struct stat sb;
    return !stat(path.c_str(), &sb);
#endif
}

std::string PathHelper::findDataFile(std::string const& path) {
    std::string p;
    if (!pathInfo.overrideDataDir.empty()) {
        p = pathInfo.overrideDataDir + path;
        if (fileExists(p))
            return p;
    } else {
        p = pathInfo.appDir + "/" + path;
        if (fileExists(p))
            return p;
        p = pathInfo.dataHome + "/" + appDirName + "/" + path;
        if (fileExists(p))
            return p;
    }
#ifdef DEV_EXTRA_PATHS
    for (const char* p = DEV_EXTRA_PATHS, *pn = p; pn != nullptr; p = pn + 1) {
        pn = strchr(p, ':');
        std::string s (p, (pn != nullptr ? (size_t) (pn - p) : strlen(p)));
        s.push_back('/');
        s.append(path);
        if (fileExists(s))
            return s;
    }
#endif
    for (const auto& dir : pathInfo.dataDirs) {
        p = dir + "/" + appDirName + "/" + path;
        if (fileExists(p))
            return p;
    }
    p = getParentDir(pathInfo.appDir) + "/share/mcpelauncher/" + path;
    if (fileExists(p))
        return p;
    throw std::runtime_error("Failed to find data file: " + path);
}

void PathHelper::findAllDataFiles(std::string const& path, std::function<void(std::string)> f) {
    std::string p;
    if (!pathInfo.overrideDataDir.empty()) {
        p = pathInfo.overrideDataDir + path;
        if (fileExists(p))
            f(p);
    } else {
        p = pathInfo.appDir + "/" + path;
        if (fileExists(p))
            f(p);
        p = pathInfo.dataHome + "/" + appDirName + "/" + path;
        if (fileExists(p))
            f(p);
    }
#ifdef DEV_EXTRA_PATHS
    for (const char *p = DEV_EXTRA_PATHS, *pn = p; pn != nullptr; p = pn + 1) {
        pn = strchr(p, ':');
        std::string s(p, (pn != nullptr ? (size_t) (pn - p) : strlen(p)));
        s.push_back('/');
        s.append(path);
        if (fileExists(s))
            f(s);
    }
#endif
    for (const auto& dir : pathInfo.dataDirs) {
        p = dir + "/" + appDirName + "/" + path;
        if (fileExists(p))
            f(p);
    }
    p = getParentDir(pathInfo.appDir) + "/share/mcpelauncher/" + path;
    if (fileExists(p))
        f(p);
}

const char *PathHelper::getAbiDir() {
#if defined(__x86_64__)
    return "x86_64";
#elif defined(__i386__)
    return "x86";
#elif defined(__aarch64__)
    return "arm64-v8a";
#elif defined(__arm__)
    return "armeabi-v7a";
#else
    return "unsupported";
#endif
}
