// Stage 4 guest probe: a real Android x86_64 ELF calling the launcher's
// variadic entry points exactly the way libminecraftpe.so and mods do.
//
// - log_probe(): __android_log_print (DT_NEEDED liblog.so) and
//   mcpelauncher_log (DT_NEEDED libmcpelauncher_mod.so) with int / string /
//   double / long args. On the host these resolve to the guest bridge ELF's
//   SysV forwarders, which hand the raw SysV va_list tag to the launcher's
//   non-variadic shims; MceSysVFormat decodes it.
// - jni_call_probe(): variadic CallStaticIntMethod through the JNIEnv table
//   - the bridge ELF's mce_CallStaticIntMethod forwarder (patched over the
//   variadic slot by the harness) feeds the method handle a jvalue array.
#include <jni.h>

#define ANDROID_LOG_INFO 4
#define ANDROID_LOG_WARN 5
int __android_log_print(int prio, const char* tag, const char* fmt, ...);
void mcpelauncher_log(int level, const char* tag, const char* fmt, ...);

int log_probe(void) {
    __android_log_print(ANDROID_LOG_INFO, "S4L", "int=%d str=%s dbl=%.1f", 42, "ok", 2.5);
    mcpelauncher_log(2 /* LOG_INFO */, "S4M", "mod=%d %s %ld", 7, "arg", 1234567890L);
    return 0;
}

// Stresses the wide-value path: the guest's `long` is 64-bit (Linux ABI),
// so %ld with a value above 2^31 only survives if the host normalizes the
// lone `l` to `ll` before handing the fetched 8 bytes to UCRT snprintf.
// The wide %d pads the line well past a trivial length.
int log_probe_overflow(void) {
    __android_log_print(ANDROID_LOG_WARN, "S4V", "big=%ld w=%096d tail=%s",
                        9000000000L, 7, "ok");
    return 0;
}

jint jni_call_probe(JNIEnv* env, jclass cl, jmethodID mid) {
    return (*env)->CallStaticIntMethod(env, cl, mid, 20, 22);
}

// ---------------------------------------------------------------------------
// Stage 4.5: virtual libz.so / libm.so probes.
//
// The guest z_stream is the Linux x86_64 layout (uLong total_in/total_out are
// 64-bit); the host zlib's is not - libz_shim.cpp translates field by field.
// The probe compresses a payload, CRCs it, decompresses it and verifies the
// round trip through those translated shims. The math probe resolves sin/pow
// from the libm.so virtual library (registered from the shim math table).
#define Z_OK 0
#define Z_STREAM_END 1
#define Z_FINISH 4

typedef struct {
    const unsigned char* next_in;
    unsigned int avail_in;
    unsigned long total_in;      /* 64-bit in the SysV guest */
    unsigned char* next_out;
    unsigned int avail_out;
    unsigned long total_out;
    const char* msg;
    void* state;
    void* (*zalloc)(void*, unsigned int, unsigned int);
    void (*zfree)(void*, void*);
    void* opaque;
    int data_type;
    unsigned long adler;
    unsigned long reserved;
} GuestZStream;

extern const char* zlibVersion(void);
extern unsigned long compressBound(unsigned int);
extern unsigned long crc32(unsigned long, const unsigned char*, unsigned int);
extern int deflateInit_(GuestZStream*, int, const char*, int);
extern int deflate(GuestZStream*, int);
extern int deflateEnd(GuestZStream*);
extern int inflateInit_(GuestZStream*, const char*, int);
extern int inflate(GuestZStream*, int);
extern int inflateEnd(GuestZStream*);
extern double sin(double);
extern double pow(double, double);

static void zero_bytes(void* dst, unsigned long n) {
    unsigned char* p = (unsigned char*) dst;
    while (n--) *p++ = 0;
}

static int same_bytes(const void* a, const void* b, unsigned long n) {
    const unsigned char* x = (const unsigned char*) a;
    const unsigned char* y = (const unsigned char*) b;
    while (n--) if (*x++ != *y++) return 0;
    return 1;
}

int zlib_probe(void) {
    static const unsigned char payload[32] = "stage45 zlib round trip payload";
    unsigned long bound = compressBound(31);
    unsigned char compressed[256];
    unsigned char restored[256];
    GuestZStream zs;
    GuestZStream zi;
    int rc;

    zero_bytes(compressed, sizeof(compressed));
    zero_bytes(restored, sizeof(restored));
    if (bound < 31) return 7;

    zero_bytes(&zs, sizeof(zs));
    zs.next_in = payload;
    zs.avail_in = 31;
    zs.next_out = compressed;
    zs.avail_out = sizeof(compressed);
    if (deflateInit_(&zs, 9, "1", (int) sizeof(zs)) != Z_OK) return 1;
    rc = deflate(&zs, Z_FINISH);
    if (rc != Z_STREAM_END) { deflateEnd(&zs); return 2; }
    unsigned long compressed_size = sizeof(compressed) - zs.avail_out;
    unsigned long total_in_after = zs.total_in;
    unsigned long total_out_after = zs.total_out;
    unsigned long crc = crc32(0, payload, 31);
    if (deflateEnd(&zs) != Z_OK) return 9;

    zero_bytes(&zi, sizeof(zi));
    zi.next_in = compressed;
    zi.avail_in = compressed_size;
    zi.next_out = restored;
    zi.avail_out = sizeof(restored);
    if (inflateInit_(&zi, "1", (int) sizeof(zi)) != Z_OK) return 3;
    rc = inflate(&zi, Z_FINISH);
    if (rc != Z_STREAM_END) { inflateEnd(&zi); return 4; }
    unsigned long restored_size = sizeof(restored) - zi.avail_out;
    if (inflateEnd(&zi) != Z_OK) return 10;

    if (restored_size != 31 || !same_bytes(restored, payload, 31)) return 5;
    if (total_in_after != 31 || total_out_after != compressed_size) return 6;

    __android_log_print(ANDROID_LOG_INFO, "S4Z",
                        "zlib ok in=%lu out=%lu crc=%08lx bound=%lu",
                        total_in_after, compressed_size, crc, bound);
    return 0;
}

int math_probe(void) {
    double s = sin(0.5);
    double p = pow(2.0, 10.0);
    __android_log_print(ANDROID_LOG_INFO, "S4M2", "sin(0.5)=%.6f pow=%.1f", s, p);
    return (s > 0.4794255 && s < 0.4794256 && p == 1024.0) ? 0 : 8;
}
