#include "abi.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <unordered_map>
#include <windows.h>

namespace shim::win32 {
namespace {

// This mirrors the private ShimFILE layout in stdio.cpp. Process streams use
// the same 16-byte guest FILE object as every other libc stream, so the
// ordinary fread/fwrite/fileno paths can consume them without conversion.
enum ProcessFileFlags : uint32_t {
    kProcessReadable = 1,
    kProcessWritable = 2,
};

struct ProcessShimFILE {
    uint32_t flags;
    int fd;
    int ungetch;
    uint32_t ungetwch;
};

static_assert(sizeof(ProcessShimFILE) == 16, "private ShimFILE layout");

constexpr uint32_t kGuestWEOF = 0xffffffffu;

std::mutex g_process_stream_mutex;
std::unordered_map<int, FILE*> g_process_streams;

std::wstring utf8_wide(const char* text) {
    if (!text) return {};
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1,
                                   nullptr, 0);
    if (size <= 0) return {};
    std::wstring wide(static_cast<size_t>(size - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide.data(),
                        size);
    return wide;
}

SHIM_SYSV void* api_popen(const char* command, const char* mode) {
    if (!command || !mode) {
        errno = EINVAL;
        return nullptr;
    }

    bool read = false;
    bool write = false;
    bool update = false;
    for (const char* cursor = mode; *cursor; ++cursor) {
        switch (*cursor) {
            case 'r':
                if (read || write) {
                    errno = EINVAL;
                    return nullptr;
                }
                read = true;
                break;
            case 'w':
                if (read || write) {
                    errno = EINVAL;
                    return nullptr;
                }
                write = true;
                break;
            case '+':
                update = true;
                break;
            case 'b':
            case 't':
                break;
            default:
                errno = EINVAL;
                return nullptr;
        }
    }
    if ((!read && !write) || (read && write)) {
        errno = EINVAL;
        return nullptr;
    }
    // Windows CRT pipes are one-directional. Bionic's r+ mode requires a
    // socketpair, so fail explicitly instead of returning a half-duplex
    // stream whose behaviour differs from the guest ABI.
    if (update) {
        errno = EINVAL;
        return nullptr;
    }

    std::wstring wide_command = utf8_wide(command);
    if (wide_command.empty()) {
        errno = EINVAL;
        return nullptr;
    }

    FILE* stream = _wpopen(wide_command.c_str(), read ? L"r" : L"w");
    if (!stream) return nullptr;
    int fd = _fileno(stream);
    if (fd < 0) {
        int saved_errno = errno;
        _pclose(stream);
        errno = saved_errno;
        return nullptr;
    }

    auto* file = static_cast<ProcessShimFILE*>(
        std::malloc(sizeof(ProcessShimFILE)));
    if (!file) {
        _pclose(stream);
        errno = ENOMEM;
        return nullptr;
    }

    {
        std::lock_guard<std::mutex> lock(g_process_stream_mutex);
        g_process_streams[fd] = stream;
    }
    *file = {read ? kProcessReadable : kProcessWritable, fd, -1, kGuestWEOF};
    return file;
}

SHIM_SYSV int api_pclose(void* handle) {
    auto* file = static_cast<ProcessShimFILE*>(handle);
    if (!file || file->fd < 0) {
        errno = EBADF;
        return -1;
    }

    FILE* stream = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_process_stream_mutex);
        auto found = g_process_streams.find(file->fd);
        if (found != g_process_streams.end()) {
            stream = found->second;
            g_process_streams.erase(found);
        }
    }
    if (!stream) {
        errno = EINVAL;
        return -1;
    }

    file->fd = -1;
    file->flags = 0;
    file->ungetch = -1;
    file->ungetwch = kGuestWEOF;

    // _pclose closes the pipe descriptor and waits for the child process.
    int result = _pclose(stream);
    if (result < 0) {
        int saved_errno = errno;
        std::free(file);
        errno = saved_errno;
        return -1;
    }
    std::free(file);
    return result;
}

} // namespace

void add_process_stdio_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"popen", (void*)api_popen},
        {"popen64", (void*)api_popen},
        {"pclose", (void*)api_pclose},
    });
}

} // namespace shim::win32
