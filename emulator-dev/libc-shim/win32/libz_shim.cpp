// T81bd (Stage 4.5): libz.so SysV shims for the guest.
//
// libmaesdk.so and libPlayFabMultiplayer.so DT_NEEDED libz.so, and the guest
// imports exactly ten zlib entry points (see
// minecraft-imported-symbols/include/minecraft/imported/libz_symbols.h).
// The host zlib here is clang64's zlib1.dll (-lz) with Win64 types, where
// uLong is 32-bit - but the Android x86_64 z_stream carries uLong total_in /
// total_out / adler as 64-bit fields, so the guest's 112-byte z_stream does
// NOT match the host's. Every stream-taking wrapper therefore translates
// between GuestZStream (Linux x86_64 layout) and the host z_stream field by
// field, including the `state` pointer zlib keeps across calls.
//
// Guest custom zalloc/zfree are NOT forwarded (they would be guest SysV code
// called through the Win64 ABI); every host stream uses zlib's default
// allocator, which is what Android callers pass anyway (Z_NULL).
#include "abi.h"

#include <cstddef>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <zlib.h>

namespace shim::win32 {
namespace {

// Linux x86_64 z_stream (zlib.h with 64-bit uLong).
struct GuestZStream {
    const unsigned char* next_in;      // 0
    unsigned int avail_in;             // 8
    unsigned long long total_in;       // 16 (guest unsigned long)
    unsigned char* next_out;           // 24
    unsigned int avail_out;            // 32
    unsigned long long total_out;      // 40
    const char* msg;                   // 48
    void* state;                       // 56 (internal_state*)
    void* (*zalloc)(void*, unsigned int, unsigned int); // 64
    void (*zfree)(void*, void*);       // 72
    void* opaque;                      // 80
    int data_type;                     // 88
    unsigned long long adler;          // 96
    unsigned long long reserved;       // 104
};

static_assert(offsetof(GuestZStream, avail_in) == 8, "guest z_stream layout");
static_assert(offsetof(GuestZStream, total_in) == 16, "guest z_stream layout");
static_assert(offsetof(GuestZStream, next_out) == 24, "guest z_stream layout");
static_assert(offsetof(GuestZStream, total_out) == 40, "guest z_stream layout");
static_assert(offsetof(GuestZStream, msg) == 48, "guest z_stream layout");
static_assert(offsetof(GuestZStream, state) == 56, "guest z_stream layout");
static_assert(offsetof(GuestZStream, data_type) == 88, "guest z_stream layout");
static_assert(offsetof(GuestZStream, adler) == 96, "guest z_stream layout");
static_assert(sizeof(GuestZStream) == 112, "guest z_stream layout");

// zlib's internal_state keeps a back-pointer to the z_stream it was given
// (state->strm) and dereferences it inside deflate()/inflate() (read_buf in
// fill_window, tree flushes). The host stream must therefore live at a STABLE
// address for the lifetime of the guest stream - a stack local per wrapper
// call leaves state->strm dangling into a dead frame after the init call
// returns (observed: deflate() silently reading garbage and returning Z_OK).
// Keep one heap z_stream per live guest stream, keyed by the guest pointer.
struct HostStream {
    z_stream stream;
};

std::unordered_map<const GuestZStream*, std::unique_ptr<HostStream>>& host_streams() {
    static std::unordered_map<const GuestZStream*, std::unique_ptr<HostStream>> map;
    return map;
}

HostStream* find_host_stream(const GuestZStream* guest) {
    auto& map = host_streams();
    auto it = map.find(guest);
    return it == map.end() ? nullptr : it->second.get();
}

HostStream& open_host_stream(const GuestZStream* guest) {
    auto& map = host_streams();
    auto it = map.find(guest);
    if (it != map.end()) return *it->second; // re-init without End: reuse
    auto entry = std::make_unique<HostStream>();
    HostStream* ptr = entry.get();
    std::memset(ptr, 0, sizeof(*ptr));
    map.emplace(guest, std::move(entry));
    return *ptr;
}

void close_host_stream(const GuestZStream* guest) {
    host_streams().erase(guest);
}

// Only refreshes the per-call data fields; zalloc/zfree/opaque stay whatever
// the host init set (deflateStateCheck rejects a stream whose zalloc/zfree
// are NULL, so this must never clear them), and the backing z_stream is
// zeroed exactly once at open_host_stream time.
void copy_in(z_stream& host, const GuestZStream* guest) {
    host.next_in = const_cast<unsigned char*>(guest->next_in);
    host.avail_in = guest->avail_in;
    host.next_out = guest->next_out;
    host.avail_out = guest->avail_out;
    host.state = static_cast<internal_state*>(guest->state);
}

// Note: the host uLong total_in/total_out are 32-bit on Windows and wrap at
// 4 GiB per stream; the guest fields widen to 64-bit. Single streams that
// large are not expected from libmaesdk/libPlayFab (network payload sizes).
void copy_out(GuestZStream* guest, const z_stream& host) {
    guest->next_in = host.next_in;
    guest->avail_in = host.avail_in;
    guest->total_in = host.total_in;
    guest->next_out = host.next_out;
    guest->avail_out = host.avail_out;
    guest->total_out = host.total_out;
    guest->msg = host.msg;
    guest->state = host.state;
    guest->data_type = host.data_type;
    guest->adler = host.adler;
}

SHIM_SYSV const char* api_zlibVersion() { return zlibVersion(); }

// compressBound returns the guest's 64-bit uLong; compute the zlib formula in
// 64-bit so lengths near the uInt limit do not overflow the host 32-bit uLong.
SHIM_SYSV unsigned long long api_compressBound(unsigned int sourceLen) {
    unsigned long long len = sourceLen;
    return len + (len >> 12) + (len >> 14) + (len >> 25) + 13;
}

SHIM_SYSV unsigned long long api_crc32(unsigned long long crc, const unsigned char* buffer, unsigned int len) {
    return (unsigned long long)(unsigned int)crc32((uLong)crc, buffer, (uInt)len);
}

// T5d9a: libmaesdk.so imports deflateBound from libz.so and sizes its
// output buffer with it. The guest's uLong is 64-bit, so the host zlib's
// 32-bit uLong entry point cannot carry the length; deflateBound_z (zlib
// 1.2.12+) takes and returns a 64-bit size_t.
SHIM_SYSV unsigned long long api_deflateBound(GuestZStream* guest, unsigned long long sourceLen) {
    if (!guest) return 0;
    HostStream* hs = find_host_stream(guest);
    if (hs) {
#if ZLIB_VERNUM >= 0x12c0
        return (unsigned long long)deflateBound_z(&hs->stream, (z_size_t)sourceLen);
#else
        if (sourceLen <= 0xffffffffull)
            return (unsigned long long)deflateBound(&hs->stream, (unsigned long)sourceLen);
#endif
    }
    // No host stream yet, so zlib's parameters are unknown. This is the same
    // conservative bound zlib itself returns when its state check fails.
    unsigned long long len = sourceLen;
    return len + ((len + 7) >> 3) + ((len + 63) >> 6) + 5 + 6;
}

SHIM_SYSV int api_deflate(GuestZStream* guest, int flush) {
    if (!guest) return Z_STREAM_ERROR;
    HostStream* hs = find_host_stream(guest);
    if (!hs) return Z_STREAM_ERROR; // deflate before Init
    copy_in(hs->stream, guest);
    int ret = deflate(&hs->stream, flush);
    copy_out(guest, hs->stream);
    return ret;
}

SHIM_SYSV int api_deflateEnd(GuestZStream* guest) {
    if (!guest) return Z_STREAM_ERROR;
    HostStream* hs = find_host_stream(guest);
    if (!hs) return Z_STREAM_ERROR;
    copy_in(hs->stream, guest);
    int ret = deflateEnd(&hs->stream);
    copy_out(guest, hs->stream);
    // Z_DATA_ERROR leaves the host state alive (stream still usable), so the
    // map entry stays; only a real end frees and drops it.
    if (ret == Z_OK) close_host_stream(guest);
    return ret;
}

SHIM_SYSV int api_inflate(GuestZStream* guest, int flush) {
    if (!guest) return Z_STREAM_ERROR;
    HostStream* hs = find_host_stream(guest);
    if (!hs) return Z_STREAM_ERROR;
    copy_in(hs->stream, guest);
    int ret = inflate(&hs->stream, flush);
    copy_out(guest, hs->stream);
    return ret;
}

SHIM_SYSV int api_inflateEnd(GuestZStream* guest) {
    if (!guest) return Z_STREAM_ERROR;
    HostStream* hs = find_host_stream(guest);
    if (!hs) return Z_STREAM_ERROR;
    copy_in(hs->stream, guest);
    int ret = inflateEnd(&hs->stream);
    copy_out(guest, hs->stream);
    if (ret == Z_OK) close_host_stream(guest);
    return ret;
}

// The guest passes sizeof(GuestZStream) == 112 as stream_size; the host
// z_stream is smaller, so the init calls must use the host's own size or zlib
// fails the sanity check with Z_VERSION_ERROR. The version string is kept
// (zlib only compares the major-version character).
SHIM_SYSV int api_inflateInit_(GuestZStream* guest, const char* version, int stream_size) {
    (void)stream_size;
    if (!guest) return Z_VERSION_ERROR;
    HostStream& hs = open_host_stream(guest);
    copy_in(hs.stream, guest);
    int ret = inflateInit_(&hs.stream, version, (int)sizeof(z_stream));
    if (ret != Z_OK) { close_host_stream(guest); return ret; }
    copy_out(guest, hs.stream);
    return ret;
}

SHIM_SYSV int api_inflateInit2_(GuestZStream* guest, int windowBits, const char* version, int stream_size) {
    (void)stream_size;
    if (!guest) return Z_VERSION_ERROR;
    HostStream& hs = open_host_stream(guest);
    copy_in(hs.stream, guest);
    int ret = inflateInit2_(&hs.stream, windowBits, version, (int)sizeof(z_stream));
    if (ret != Z_OK) { close_host_stream(guest); return ret; }
    copy_out(guest, hs.stream);
    return ret;
}

SHIM_SYSV int api_deflateInit_(GuestZStream* guest, int level, const char* version, int stream_size) {
    (void)stream_size;
    if (!guest) return Z_VERSION_ERROR;
    HostStream& hs = open_host_stream(guest);
    copy_in(hs.stream, guest);
    int ret = deflateInit_(&hs.stream, level, version, (int)sizeof(z_stream));
    if (ret != Z_OK) { close_host_stream(guest); return ret; }
    copy_out(guest, hs.stream);
    return ret;
}

SHIM_SYSV int api_deflateInit2_(GuestZStream* guest, int level, int method, int windowBits,
                                int memLevel, int strategy, const char* version, int stream_size) {
    (void)stream_size;
    if (!guest) return Z_VERSION_ERROR;
    HostStream& hs = open_host_stream(guest);
    copy_in(hs.stream, guest);
    int ret = deflateInit2_(&hs.stream, level, method, windowBits, memLevel, strategy, version,
                            (int)sizeof(z_stream));
    if (ret != Z_OK) { close_host_stream(guest); return ret; }
    copy_out(guest, hs.stream);
    return ret;
}

SHIM_SYSV int api_deflateParams(GuestZStream* guest, int level, int strategy) {
    if (!guest) return Z_STREAM_ERROR;
    HostStream* hs = find_host_stream(guest);
    if (!hs) return Z_STREAM_ERROR; // deflateParams before Init
    copy_in(hs->stream, guest);
    int ret = deflateParams(&hs->stream, level, strategy);
    copy_out(guest, hs->stream);
    return ret;
}

SHIM_SYSV int api_deflateReset(GuestZStream* guest) {
    if (!guest) return Z_STREAM_ERROR;
    HostStream* hs = find_host_stream(guest);
    if (!hs) return Z_STREAM_ERROR;
    copy_in(hs->stream, guest);
    int ret = deflateReset(&hs->stream);
    copy_out(guest, hs->stream);
    return ret;
}

SHIM_SYSV int api_deflateResetKeep(GuestZStream* guest) {
    if (!guest) return Z_STREAM_ERROR;
    HostStream* hs = find_host_stream(guest);
    if (!hs) return Z_STREAM_ERROR;
    copy_in(hs->stream, guest);
    int ret = deflateResetKeep(&hs->stream);
    copy_out(guest, hs->stream);
    return ret;
}

SHIM_SYSV int api_inflateReset(GuestZStream* guest) {
    if (!guest) return Z_STREAM_ERROR;
    HostStream* hs = find_host_stream(guest);
    if (!hs) return Z_STREAM_ERROR;
    copy_in(hs->stream, guest);
    int ret = inflateReset(&hs->stream);
    copy_out(guest, hs->stream);
    return ret;
}

SHIM_SYSV int api_inflateReset2(GuestZStream* guest, int windowBits) {
    if (!guest) return Z_STREAM_ERROR;
    HostStream* hs = find_host_stream(guest);
    if (!hs) return Z_STREAM_ERROR;
    copy_in(hs->stream, guest);
    int ret = inflateReset2(&hs->stream, windowBits);
    copy_out(guest, hs->stream);
    return ret;
}

struct ZlibSymbol {
    const char* name;
    void* value;
};

const ZlibSymbol kZlibSymbols[] = {
    {"zlibVersion", (void*)api_zlibVersion},
    {"compressBound", (void*)api_compressBound},
    {"crc32", (void*)api_crc32},
    {"deflateBound", (void*)api_deflateBound},
    {"deflate", (void*)api_deflate},
    {"deflateEnd", (void*)api_deflateEnd},
    {"deflateInit_", (void*)api_deflateInit_},
    {"deflateInit2_", (void*)api_deflateInit2_},
    {"deflateParams", (void*)api_deflateParams},
    {"deflateReset", (void*)api_deflateReset},
    {"deflateResetKeep", (void*)api_deflateResetKeep},
    {"inflate", (void*)api_inflate},
    {"inflateEnd", (void*)api_inflateEnd},
    {"inflateInit_", (void*)api_inflateInit_},
    {"inflateInit2_", (void*)api_inflateInit2_},
    {"inflateReset", (void*)api_inflateReset},
    {"inflateReset2", (void*)api_inflateReset2},
};

} // namespace

// Registered by HybrisUtils::loadLibraryOS when the guest asks for libz.so.
void add_zlib_symbols(std::vector<shimmed_symbol>& list) {
    for (const ZlibSymbol& symbol : kZlibSymbols)
        list.push_back({symbol.name, symbol.value});
}

// Symbol lookup for HybrisUtils::loadLibraryOS's per-name resolution.
void* lookup_zlib_symbol(const char* name) {
    if (!name) return nullptr;
    for (const ZlibSymbol& symbol : kZlibSymbols)
        if (std::strcmp(symbol.name, name) == 0)
            return symbol.value;
    return nullptr;
}

} // namespace shim::win32
