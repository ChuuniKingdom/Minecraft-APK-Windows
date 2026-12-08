// T81bd diagnostic (temporary): call the libz shim wrappers directly from the
// host to see the real return codes without the guest/linker in the loop.
#include <cstdio>
#include <cstring>
#include <zlib.h>

// Same layout as libc-shim/win32/libz_shim.cpp GuestZStream (Linux x86_64).
struct GuestZStream {
    const unsigned char* next_in;
    unsigned int avail_in;
    unsigned long long total_in;
    unsigned char* next_out;
    unsigned int avail_out;
    unsigned long long total_out;
    const char* msg;
    void* state;
    void* (*zalloc)(void*, unsigned int, unsigned int);
    void (*zfree)(void*, void*);
    void* opaque;
    int data_type;
    unsigned long long adler;
    unsigned long long reserved;
};

#define SYSV __attribute__((sysv_abi))
namespace shim { namespace win32 { void* lookup_zlib_symbol(const char* name); } }

int main() {
    auto p_version = (const char* (SYSV*)())shim::win32::lookup_zlib_symbol("zlibVersion");
    auto p_bound = (unsigned long long (SYSV*)(unsigned int))shim::win32::lookup_zlib_symbol("compressBound");
    auto p_init = (int (SYSV*)(GuestZStream*, int, const char*, int))shim::win32::lookup_zlib_symbol("deflateInit_");
    auto p_deflate = (int (SYSV*)(GuestZStream*, int))shim::win32::lookup_zlib_symbol("deflate");
    auto p_end = (int (SYSV*)(GuestZStream*))shim::win32::lookup_zlib_symbol("deflateEnd");
    std::printf("version=%s bound(31)=%llu init=%p deflate=%p\n",
                p_version(), p_bound(31), (void*)p_init, (void*)p_deflate);

    static const unsigned char payload[32] = "stage45 zlib round trip payload";
    unsigned char out[256];
    GuestZStream zs;
    std::memset(&zs, 0, sizeof(zs));
    zs.next_in = payload;
    zs.avail_in = 31;
    zs.next_out = out;
    zs.avail_out = sizeof(out);

    int rc = p_init(&zs, 9, "1", (int)sizeof(zs));
    std::printf("deflateInit_ rc=%d (expect 0) state=%p\n", rc, zs.state);
    rc = p_deflate(&zs, 4 /* Z_FINISH */);
    std::printf("deflate rc=%d (expect 1=Z_STREAM_END) avail_out=%u total_in=%llu total_out=%llu msg=%s\n",
                rc, zs.avail_out, zs.total_in, zs.total_out, zs.msg ? zs.msg : "(null)");
    rc = p_end(&zs);
    std::printf("deflateEnd rc=%d (expect 0)\n", rc);
    return 0;
}
