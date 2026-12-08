#include <FileUtil.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#ifndef _WIN32
#include <unistd.h>
#else
// mingw-w64: the POSIX-named CRT entry points are either absent or take a
// different arity; map the handful FileUtil uses onto the UCRT forms.
#include <io.h>
#include <direct.h>
#include <windows.h>
#define access(path, mode) _access((path), (mode) == F_OK ? 0 : (mode))
#define open _open
#define read _read
#define close _close
#define lseek _lseek
#define fstat _fstat
// stat: mingw's sys/stat.h already maps both struct stat and stat() to the
// UCRT _stat forms, so leave it alone here.
#define mkdir(path, mode) _mkdir(path)
#endif
#include <stdexcept>
#ifdef HAVE_LOGGER
#include <log.h>
#endif

#ifdef _WIN32
// UCRT char file APIs go through the ANSI code page (CP932 on this machine),
// which cannot represent this project's directory, so files that exist stat
// as ENOENT. Same rule as path_helper.cpp / winport: convert UTF-8 -> wide
// and call the W entry points.
static std::wstring toWide(std::string const& path) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    if (wlen <= 0)
        return std::wstring();
    std::wstring wpath(static_cast<size_t>(wlen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wlen);
    return wpath;
}
#endif

bool FileUtil::exists(std::string const& path) {
#ifdef _WIN32
    return _waccess(toWide(path).c_str(), 0) == 0;
#else
    return access(path.c_str(), F_OK) == 0;
#endif
}

#ifdef __linux__
// Workaround for linux/aarch64 (ubuntu 20.04, 5.4.0-1021-raspi) running armhf version
// Failed to detect if some dirs are a directory
#define stat stat64
#endif
bool FileUtil::isDirectory(std::string const& path) {
#ifdef _WIN32
    struct _stat64 s;
    return _wstat64(toWide(path).c_str(), &s) == 0 && S_ISDIR(s.st_mode);
#else
    struct stat s;
    return !stat(path.c_str(), &s) && S_ISDIR(s.st_mode);
#endif
}
#ifdef __linux__
#undef stat
#endif


std::string FileUtil::getParent(std::string const& path) {
    auto iof = path.rfind('/');
    if (iof == std::string::npos)
        return std::string();
    bool endsWithSlash = iof == path.length() - 1;
    while (iof > 0 && path[iof - 1] == '/')
        iof--;
    auto ret = path.substr(0, iof);
    if(endsWithSlash) {
        return FileUtil::getParent(ret);
    }
    return ret;
}

void FileUtil::mkdirRecursive(std::string const& path) {
    if (isDirectory(path))
        return;
    if (exists(path))
        throw std::runtime_error(std::string("File exists and is not a directory: ") + path);
    mkdirRecursive(getParent(path));
#ifdef _WIN32
    if (_wmkdir(toWide(path).c_str()) != 0)
#else
    if (mkdir(path.c_str(), 0744) != 0)
#endif
        throw std::runtime_error(std::string("mkdir failed, path = ") + path);
}

bool FileUtil::readFile(std::string const &path, std::string &out) {
#ifdef _WIN32
    // _O_BINARY: raw bytes, no CRLF translation (POSIX open semantics).
    int fd = _wopen(toWide(path).c_str(), _O_RDONLY | _O_BINARY);
#else
    int fd = open(path.c_str(), O_RDONLY);
#endif
    if (fd < 0) {
#if defined(HAVE_LOGGER) && !defined(NDEBUG)
        Log::error("FileUtil", "readFile: not found: %s\n", path.c_str());
#endif
        return false;
    }
#ifdef _WIN32
    // mingw's struct stat / fstat mappings disagree (stat is _stat64 while
    // fstat resolves to _fstat64i32); pair the explicit 64-bit forms.
    struct _stat64 sr;
    if (_fstat64(fd, &sr) < 0 || (sr.st_mode & S_IFDIR)) {
#else
    struct stat sr;
    if (fstat(fd, &sr) < 0 || (sr.st_mode & S_IFDIR)) {
#endif
        close(fd);
#if defined(HAVE_LOGGER) && !defined(NDEBUG)
        Log::error("FileUtil", "readFile: opening a directory: %s\n", path.c_str());
#endif
        return false;
    }
    auto size = lseek(fd, 0, SEEK_END);
    if (size == (off_t) -1) {
#ifdef HAVE_LOGGER
        Log::error("FileUtil", "readFile: lseek error\n");
#endif
        close(fd);
        return false;
    }
    out.resize((size_t) size);
    lseek(fd, 0, SEEK_SET);
    for (size_t o = 0; o < (size_t) size; ) {
        int res = read(fd, &out[o], size - o);
        if (res < 0) {
#ifdef HAVE_LOGGER
            Log::error("FileUtil", "readFile: read error\n");
#endif
            close(fd);
            return false;
        }
        o += res;
    }
    close(fd);
    return true;
}