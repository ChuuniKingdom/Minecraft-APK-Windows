#include "picked_file.h"

#include <fstream>
#include <sstream>

#include <FileUtil.h>

#ifdef _WIN32
// The guest's own file APIs and the host have to agree on where a file is:
// this is the mapping the Windows shim installs for the guest.
#include <path_rewrite.h>
#else
#include <libc_shim.h>
#endif

#include <filesystem>

namespace picked_file {

std::string guest_path_to_host_path(const std::string& path) {
    if(path.empty())
        return path;
#ifdef _WIN32
    return shim::win32::rewrite_path(path.c_str());
#else
    for(auto&& kv : shim::rewrite_filesystem_access) {
        if(path[0] != '/' && kv.first == ".") {
            // A relative path is relative to the game's assets.
            return kv.second + path;
        }
        if(path.size() >= kv.first.size() && path.compare(0, kv.first.size(), kv.first) == 0 &&
           // A mapping onto itself would rewrite the path forever.
           kv.second.compare(0, kv.first.size(), kv.first) != 0) {
            return kv.second + path.substr(kv.first.size());
        }
    }
    return path;
#endif
}

bool copy_file_bytes(const std::string& from, const std::string& to) {
    // ARGENT-69 2026-12-04: the paths are UTF-8.  The narrow file APIs of
    // Windows read them as the ANSI code page, so a file in a directory whose
    // name is not ASCII (a Japanese name, for instance) would not be found.
    // FileUtil::readFile converts the path to UTF-16 on Windows, and
    // u8path does the same for the stream below.
    std::string data;
    if(!FileUtil::readFile(from, data))
        return false;

    auto slash = to.find_last_of("/\\");
    if(slash != std::string::npos && slash > 0) {
        try {
            FileUtil::mkdirRecursive(to.substr(0, slash));
        } catch(const std::exception&) {
            // The write below reports the real problem.
        }
    }
    std::ofstream out(std::filesystem::u8path(to), std::ios::binary | std::ios::trunc);
    if(!out.is_open())
        return false;
    out.write(data.data(), (std::streamsize)data.size());
    out.close();
    return true;
}

}  // namespace picked_file
