#pragma once

// The guest speaks Android paths, the host speaks Windows paths. The client
// publishes the mapping between the two (see
// mcpelauncher-client/src/main.cpp):
//
//   "/data/data/com.mojang.minecraftpe" -> the data directory
//   "/data/data"                        -> the data directory
//   "."                                 -> the game's assets directory
//   "/proc"                             -> the fake procfs in the data dir
//   "/sys"                              -> the fake sysfs in the data dir
//
// The generic libc-shim does this in src/iorewrite.cpp. The Windows shim has
// its own implementation of every file API, so it needs its own copy: without
// it the guest's "/proc/cpuinfo" is looked up as "C:\proc\cpuinfo", the
// guest's cpuinfo parser fails, and the guest aborts.
//
// The first matching entry wins, exactly like the generic implementation.

#include <libc_shim.h>

#include <cstring>
#include <string>

namespace shim::win32 {

// Rewrites a guest path into the host path that stands for it. A path that
// matches no entry is returned unchanged.
inline std::string rewrite_path(const char* path) {
    if (!path) return {};
    const size_t length = std::strlen(path);
    if (length == 0) return {};
    for (const auto& entry : shim::rewrite_filesystem_access) {
        const std::string& from = entry.first;
        const std::string& to = entry.second;
        if (path[0] != '/' && from == ".") {
            // A relative path is relative to the game's assets.
            return to + path;
        }
        if (length >= from.size() &&
            std::memcmp(path, from.data(), from.size()) == 0 &&
            // A mapping onto itself would rewrite the path forever.
            to.compare(0, from.size(), from) != 0) {
            return to + std::string(path + from.length());
        }
    }
    return path;
}

}  // namespace shim::win32
