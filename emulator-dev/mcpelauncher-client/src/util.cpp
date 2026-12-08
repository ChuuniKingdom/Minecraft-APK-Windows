//
// Created by adrian on 8/15/20.
//

#include "util.h"
#include <cstdlib> // getenv (mingw unistd.h does not declare it - T81bd 2026-11-29)
#include <fstream>
#include <vector>

#include "utf8_path.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

bool ReadEnvFlag(const char* name, bool def) {
    auto val = getenv(name);
    if(!val) {
        return def;
    }
    std::string sval = val;
    return sval == "true" || sval == "1" || sval == "on";
}

int ReadEnvInt(const char* name, int def) {
    auto val = getenv(name);
    if(!val) {
        return def;
    }
    std::string sval = val;
    return std::stoi(sval);
}

// ---------------------------------------------------------------------------
// TLS trust.
//
// The libcurl this client ships is the MSYS2 OpenSSL build.  It cannot use
// the Windows certificate store (CURLSSLOPT_NATIVE_CA needs a Schannel build)
// and the trust store it falls back to is not a file that exists in the
// release layout - the CA path it resolves to is relative to the working
// directory (…/etc/ssl/certs/ca-bundle.crt).  Every https:// request then
// fails with CURLE_SSL_CACERT_BADFILE (77) "Problem with the SSL CA cert
// (path? access rights?)" before a single byte is exchanged, the guest is
// handed an empty "Error" message and the Xbox Live bootstrap stops with no
// visible cause.
//
// Measured 2026-12-03 with the shipped libcurl-4.dll:
//   from the release directory, default options -> ret=77 (Problem with the
//   SSL CA cert), every request
//   same request with CURLOPT_CAINFO set to a CA bundle -> ret=0, HTTP 200
//   client run in the release directory, before/after this change ->
//   50 failing requests vs 302 successful ones and 0 failures
//
// The release zip therefore ships a CA bundle next to the executable and this
// function points libcurl at it.  Development machines are searched as well,
// so a plain source build keeps working, and MCPELAUNCHER_CA_BUNDLE overrides
// everything for a measurement run.
// ---------------------------------------------------------------------------

static bool CaBundleFileExists(const std::string& path) {
    if(path.empty()) {
        return false;
    }
    std::ifstream file(Utf8Path::path(path), std::ios::binary);
    return file.good();
}

// Directory that holds the running executable, or "" when it cannot be
// determined.  The release zip keeps the CA bundle next to the executable.
static std::string ExecutableDirectory() {
#ifdef _WIN32
    // The wide API keeps a directory whose name is not ASCII: the narrow one
    // reads it in the ANSI code page, and the release directory of a Japanese
    // user is not ASCII (issue #42).
    wchar_t buffer[MAX_PATH];
    DWORD length = GetModuleFileNameW(nullptr, buffer, (DWORD) (sizeof(buffer) / sizeof(buffer[0])));
    if(length == 0 || length >= sizeof(buffer) / sizeof(buffer[0])) {
        return std::string();
    }
    std::string path = Utf8Path::fromWide(std::wstring(buffer, length));
    size_t separator = path.find_last_of("\\/");
    return separator == std::string::npos ? std::string() : path.substr(0, separator);
#elif defined(__linux__)
    char buffer[4096];
    ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if(length <= 0) {
        return std::string();
    }
    buffer[length] = '\0';
    std::string path(buffer);
    size_t separator = path.find_last_of('/');
    return separator == std::string::npos ? std::string() : path.substr(0, separator);
#else
    return std::string();
#endif
}

std::string FindCaBundlePath() {
    static const std::string path = []() -> std::string {
        // An explicit override wins and is never silently replaced: when the
        // file it names does not exist the caller has to say so instead of
        // quietly using a different bundle.
        const char* override = getenv("MCPELAUNCHER_CA_BUNDLE");
        if(override != nullptr && *override != '\0') {
            return CaBundleFileExists(override) ? std::string(override) : std::string();
        }
        std::vector<std::string> candidates;
        std::string directory = ExecutableDirectory();
        if(!directory.empty()) {
            candidates.push_back(directory + "/cacert.pem");
            candidates.push_back(directory + "/ca-bundle.crt");
        }
#ifdef _WIN32
        // Development machines: the MSYS2 and Git for Windows bundles.
        candidates.push_back("C:/msys64/etc/ssl/certs/ca-bundle.crt");
        candidates.push_back("C:/msys64/usr/ssl/certs/ca-bundle.crt");
        candidates.push_back("C:/Program Files/Git/mingw64/etc/ssl/certs/ca-bundle.crt");
        candidates.push_back("C:/Program Files/Git/usr/ssl/certs/ca-bundle.crt");
#else
        candidates.push_back("/etc/ssl/certs/ca-certificates.crt");
        candidates.push_back("/etc/pki/tls/certs/ca-bundle.crt");
        candidates.push_back("/etc/ssl/cert.pem");
#endif
        for(const auto& candidate : candidates) {
            if(CaBundleFileExists(candidate)) {
                return candidate;
            }
        }
        return std::string();
    }();
    return path;
}