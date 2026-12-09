#include <cstdio>
#include <cstring>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <type_traits>
#include <FileUtil.h>
#include <sys/types.h>
#include <dirent.h>
#include <log.h>
#include <libc_shim.h>
#include <android/compat.h>
#include <jni.h>
#include "fake_assetmanager.h"
#include "guest_abi.h"
#ifdef _WIN32
#include <windows.h>
#endif

namespace {

// Android LP64 uses a 64-bit off_t for both legacy and *64 asset entry
// points. Win64's off_t is only 32-bit, so never expose that host type.
using GuestAssetOffset = std::conditional_t<sizeof(void *) == 8, int64_t, int32_t>;
static_assert(sizeof(off64_t) == 8, "The asset backing offset must be 64-bit");

#ifdef _WIN32
std::wstring utf8ToWide(std::string const &text) {
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
    if(size <= 0)
        return {};
    // The API size includes the terminator. Allocate all of it, then remove
    // the terminator from the C++ string's logical size.
    std::wstring result(static_cast<size_t>(size), L'\0');
    if(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, result.data(), size) != size)
        return {};
    result.pop_back();
    return result;
}

std::string wideToUtf8(const wchar_t *text) {
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if(size <= 0)
        return {};
    std::string result(static_cast<size_t>(size), '\0');
    if(WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr) != size)
        return {};
    result.pop_back();
    return result;
}
#endif

}  // namespace

struct AAsset {
    std::string buffer;
    off64_t offset = 0;
};
struct AAssetDir {
#ifdef _WIN32
    _WDIR *dir;
    struct _wdirent *ent;
#else
    DIR *dir;
    dirent *ent;
#endif
    std::string dirname;
    std::string currentFileName;
};

FakeAssetManager::FakeAssetManager(std::string rootDir) {
    if(!rootDir.empty() && *rootDir.rbegin() != '/')
        rootDir += '/';
    this->rootDir = std::move(rootDir);
}

namespace fake_assetmanager {

MCPE_CLIENT_GUEST_ABI AAssetManager *AAssetManager_fromJava(JNIEnv *env, jobject javaAssetManager) {
    return (AAssetManager *)javaAssetManager;
}

MCPE_CLIENT_GUEST_ABI AAsset *AAssetManager_open(FakeAssetManager *amgr, const char *filename, int mode) {
    std::string fullPath;
    if(filename == NULL) {
#ifndef NDEBUG
        Log::trace("AAssetManager", "Opening file NULLPTR failed.\n");
#endif
        return nullptr;
    }

    if(filename[0] != '/') {
        fullPath = amgr->rootDir + filename;
    } else {
        // Ignore full paths, the game tries to open user data files with the AAssetManager
        return nullptr;
    }

#ifndef NDEBUG
    Log::trace("AAssetManager", "Opening file '%s' as '%s'\n", filename, fullPath.c_str());
#endif

    std::string content;
    if(!FileUtil::readFile(fullPath, content))
        return nullptr;

    auto ret = new AAsset;
    ret->buffer = content;
    return ret;
}

MCPE_CLIENT_GUEST_ABI AAssetDir *AAssetManager_openDir(FakeAssetManager *amgr, const char *dirname) {
    if(dirname == NULL) {
#ifndef NDEBUG
        Log::trace("AAssetManager", "Opening directory NULLPTR failed.\n");
#endif
        return nullptr;
    }

    std::string fullPath;
    if(dirname[0] != '/') {
        fullPath = amgr->rootDir + dirname;
    } else {
        // Ignore full paths, the game tries to open user data files with the AAssetManager
        return nullptr;
    }

#ifndef NDEBUG
    Log::trace("AAssetManager", "Opening directory '%s' as '%s'\n", dirname, fullPath.c_str());
#endif

#ifdef _WIN32
    std::wstring widePath = utf8ToWide(fullPath);
    if(widePath.empty())
        return nullptr;
    auto *d = _wopendir(widePath.c_str());
#else
    auto *d = opendir(fullPath.c_str());
#endif
    if(!d)
        return nullptr;

    auto ret = new AAssetDir;
    ret->dir = d;
    ret->ent = nullptr;
    ret->dirname = dirname;
    return ret;
}

MCPE_CLIENT_GUEST_ABI void AAsset_close(AAsset *asset) {
    delete asset;
}

MCPE_CLIENT_GUEST_ABI int AAsset_isAllocated(AAsset *asset) {
    return true;
}

MCPE_CLIENT_GUEST_ABI int AAsset_read(AAsset *asset, void *buf, size_t count) {
    if(asset->offset > asset->buffer.size()) {
        return 0;
    }
    size_t max_len = asset->buffer.size() - asset->offset;
    if(count > max_len) {
        count = max_len;
    }
    // AAsset_read returns int, unlike read(2)'s ssize_t.
    if(count > static_cast<size_t>(INT_MAX))
        count = static_cast<size_t>(INT_MAX);
    if(count == 0) {
        return 0;
    }
    memcpy(buf, &asset->buffer[asset->offset], count);
    asset->offset += count;
    return (int)count;
}

MCPE_CLIENT_GUEST_ABI off64_t AAsset_seek64(AAsset *asset, off64_t offset, int whence) {
    off64_t cur_pos = asset->offset;
    off64_t max_pos = asset->buffer.size();
    off64_t new_offset;

    if(whence == SEEK_SET) {
        new_offset = offset;
    } else if(whence == SEEK_CUR) {
        new_offset = cur_pos + offset;
    } else if(whence == SEEK_END) {
        new_offset = max_pos + offset;
    } else {
        return -1;
    }
    if(new_offset < 0 || new_offset > max_pos)
        return -1;
    asset->offset = new_offset;
    return new_offset;
}

MCPE_CLIENT_GUEST_ABI GuestAssetOffset AAsset_seek(AAsset *asset, GuestAssetOffset offset, int whence) {
    return AAsset_seek64(asset, offset, whence);
}

MCPE_CLIENT_GUEST_ABI off64_t AAsset_getLength64(AAsset *asset) {
    return (off64_t)asset->buffer.size();
}

// ARGENT (2026-12-09, issue #47): game 1.26.70.3 imports
// AAsset_openFileDescriptor64 as a strong undefined symbol; without a
// registration dlopen of libminecraftpe.so fails. The port's AAsset is
// memory-backed (asset->buffer), so - like Android for a compressed or
// merge-generated asset - there is no file descriptor to hand out and the
// documented -1 return is the honest answer.
MCPE_CLIENT_GUEST_ABI int AAsset_openFileDescriptor64(AAsset *asset, off64_t *outStart, off64_t *outLength) {
    (void)asset;
    (void)outStart;
    (void)outLength;
    return -1;
}

MCPE_CLIENT_GUEST_ABI GuestAssetOffset AAsset_getLength(AAsset *asset) {
    return (int64_t)asset->buffer.size();
}

MCPE_CLIENT_GUEST_ABI off64_t AAsset_getRemainingLength64(AAsset *asset) {
    return (off64_t)(asset->buffer.size() - asset->offset);
}

MCPE_CLIENT_GUEST_ABI GuestAssetOffset AAsset_getRemainingLength(AAsset *asset) {
    return (int64_t)(asset->buffer.size() - asset->offset);
}

MCPE_CLIENT_GUEST_ABI const void *AAsset_getBuffer(AAsset *asset) {
    return asset->buffer.c_str();
}

MCPE_CLIENT_GUEST_ABI void AAssetDir_close(AAssetDir *assetDir) {
    if(assetDir) {
#ifdef _WIN32
        _wclosedir(assetDir->dir);
#else
        closedir(assetDir->dir);
#endif
    }
    delete assetDir;
}

MCPE_CLIENT_GUEST_ABI void AAssetDir_rewind(AAssetDir *assetDir) {
#ifdef _WIN32
    _wrewinddir(assetDir->dir);
#else
    rewinddir(assetDir->dir);
#endif
}

MCPE_CLIENT_GUEST_ABI const char *AAssetDir_getNextFileName(AAssetDir *assetDir) {
    if(!assetDir)
        return nullptr;
#ifdef _WIN32
    assetDir->ent = _wreaddir(assetDir->dir);
#else
    assetDir->ent = readdir(assetDir->dir);
#endif
    if(!assetDir->ent)
        return nullptr;
#ifdef _WIN32
    std::string cname = wideToUtf8(assetDir->ent->d_name);
#else
    std::string cname = assetDir->ent->d_name;
#endif
    if(cname.empty() || cname == "." || cname == "..") {
        return AAssetDir_getNextFileName(assetDir);
    }
    assetDir->currentFileName = cname;
#ifndef NDEBUG
    Log::trace("AAssetDir", "'%s' getNextFileName '%s'\n", assetDir->dirname.data(), assetDir->currentFileName.data());
#endif
    return assetDir->currentFileName.data();
}

}  // namespace fake_assetmanager

void FakeAssetManager::initHybrisHooks(std::unordered_map<std::string, void *> &syms) {
    using namespace fake_assetmanager;
    syms["AAssetManager_fromJava"] = (void *)AAssetManager_fromJava;
    syms["AAssetManager_open"] = (void *)AAssetManager_open;
    syms["AAssetManager_openDir"] = (void *)AAssetManager_openDir;
    syms["AAsset_close"] = (void *)AAsset_close;
    syms["AAsset_isAllocated"] = (void *)AAsset_isAllocated;
    syms["AAsset_read"] = (void *)AAsset_read;
    syms["AAsset_seek64"] = (void *)AAsset_seek64;
    syms["AAsset_seek"] = (void *)AAsset_seek;
    syms["AAsset_getLength64"] = (void *)AAsset_getLength64;
    syms["AAsset_openFileDescriptor64"] = (void *)AAsset_openFileDescriptor64;
    syms["AAsset_getLength"] = (void *)AAsset_getLength;
    syms["AAsset_getRemainingLength64"] = (void *)AAsset_getRemainingLength64;
    syms["AAsset_getRemainingLength"] = (void *)AAsset_getRemainingLength;
    syms["AAsset_getBuffer"] = (void *)AAsset_getBuffer;
    syms["AAssetDir_close"] = (void *)AAssetDir_close;
    syms["AAssetDir_rewind"] = (void *)AAssetDir_rewind;
    syms["AAssetDir_getNextFileName"] = (void *)AAssetDir_getNextFileName;
}
