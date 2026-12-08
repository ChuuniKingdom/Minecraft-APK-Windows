// Self test for the guest's virtual /dev/null, /dev/zero and the random
// aliases (/dev/srandom, /dev/hwrng).
//
// The guest references /dev/null (libmaesdk and bionic's libc_init_common)
// and carries /dev/srandom + /dev/hwrng strings in libminecraftpe.so.  On
// Windows an open of those paths used to go looking for a literal file next
// to the executable ("dev\null"), which fails - and for a write mode may
// even create junk.  The devices are emulated in libc-shim/win32/
// dev_random.cpp on top of the host's "NUL" device.  This test calls the
// shim's own entry points (through the symbol table the guest's libc is
// built from) and checks the behaviour the guest depends on:
//
//   * open/fopen/__open_2 of /dev/null succeed and report a character device
//   * writes to /dev/null are discarded (write returns the byte count and
//     nothing appears on disk)
//   * reads from /dev/null report end of file
//   * lseek on any of the devices is accepted and reports position 0
//   * open of /dev/zero succeeds and every read is a run of zero bytes
//   * /dev/srandom and /dev/hwrng behave like /dev/urandom (fresh entropy)
//   * freopen("/dev/null", "w", stream) redirects and discards
//   * a near-miss path ("/dev/nullx") still gets a normal file open
//   * a descriptor number handed out again after close is not hijacked by a
//     stale registration
//
// Build and run (MSYS2 clang64, from emulator-dev):
//   clang++ -std=c++17 -I libc-shim/include \
//           tools/dev_null_selftest.cpp \
//           build-stage5/libc-shim/liblibc-shim.a \
//           -lbcrypt -lws2_32 -lz -lpthread -o dev_null_selftest.exe
//   ./dev_null_selftest.exe
//
// Expected output: DEV_NULL_SELFTEST_OK

#include <libc_shim.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// The shim's entry points use the System V AMD64 ABI (the guest's ABI), not
// the Win64 one, so every function pointer that is built from the symbol
// table has to carry the attribute as well.
#define SYSV_ABI __attribute__((sysv_abi))

namespace shim::win32 {
void add_file_symbols(std::vector<shim::shimmed_symbol>& list);
void add_misc_symbols(std::vector<shim::shimmed_symbol>& list);
void add_fortify_symbols(std::vector<shim::shimmed_symbol>& list);
void add_stdio_symbols(std::vector<shim::shimmed_symbol>& list);
}  // namespace shim::win32

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if(condition) {
        printf("ok   - %s\n", what);
    } else {
        printf("FAIL - %s\n", what);
        failures++;
    }
}

// The Android x86_64 struct stat layout (the shim's own copy).
struct bionic_timespec {
    int64_t tv_sec;
    int64_t tv_nsec;
};

struct bionic_stat {
    uint64_t st_dev;
    uint64_t st_ino;
    uint64_t st_nlink;
    uint32_t st_mode;
    uint32_t st_uid;
    uint32_t st_gid;
    uint32_t pad0;
    uint64_t st_rdev;
    int64_t st_size;
    int64_t st_blksize;
    int64_t st_blocks;
    bionic_timespec st_atim;
    bionic_timespec st_mtim;
    bionic_timespec st_ctim;
    int64_t reserved[3];
};

constexpr uint32_t kSIfChr = 0020000;

// The symbol table of the guest's libc.
std::vector<shim::shimmed_symbol> g_symbols;

void* lookup(const char* name) {
    for(const auto& symbol : g_symbols) {
        if(symbol.name && strcmp(symbol.name, name) == 0) return symbol.value;
    }
    return nullptr;
}

// A void* cannot be cast straight to a function pointer with a different
// calling convention, so the address travels through an integer.
template <typename Fn>
Fn* as_function(void* address) {
    return reinterpret_cast<Fn*>(reinterpret_cast<uintptr_t>(address));
}

typedef int OpenFn(const char*, int, int) SYSV_ABI;
typedef int Open2Fn(const char*, int) SYSV_ABI;
typedef int CloseFn(int) SYSV_ABI;
typedef intptr_t ReadFn(int, void*, size_t) SYSV_ABI;
typedef intptr_t WriteFn(int, const void*, size_t) SYSV_ABI;
typedef int64_t LseekFn(int, int64_t, int) SYSV_ABI;
typedef int StatFn(const char*, bionic_stat*) SYSV_ABI;
typedef int FstatFn(int, bionic_stat*) SYSV_ABI;
typedef int AccessFn(const char*, int) SYSV_ABI;
typedef int UnlinkFn(const char*) SYSV_ABI;
typedef void* FopenFn(const char*, const char*) SYSV_ABI;
typedef void* FreopenFn(const char*, const char*, void*) SYSV_ABI;
typedef int FcloseFn(void*) SYSV_ABI;
typedef size_t FreadFn(void*, size_t, size_t, void*) SYSV_ABI;
typedef size_t FwriteFn(const void*, size_t, size_t, void*) SYSV_ABI;

// A byte pattern that no zero fill and no entropy read can be confused with.
void make_pattern(unsigned char* buffer, size_t size) {
    for(size_t i = 0; i < size; ++i) buffer[i] = static_cast<unsigned char>((i * 37 + 11) & 0xff);
}

bool all_zero(const unsigned char* buffer, size_t size) {
    for(size_t i = 0; i < size; ++i) {
        if(buffer[i] != 0) return false;
    }
    return true;
}

const char* kTempName = "argent-dev-null-selftest.tmp";

}  // namespace

int main() {
    shim::win32::add_file_symbols(g_symbols);
    shim::win32::add_misc_symbols(g_symbols);
    shim::win32::add_fortify_symbols(g_symbols);
    shim::win32::add_stdio_symbols(g_symbols);

    auto open = as_function<OpenFn>(lookup("open"));
    auto open2 = as_function<Open2Fn>(lookup("__open_2"));
    auto close = as_function<CloseFn>(lookup("close"));
    auto read = as_function<ReadFn>(lookup("read"));
    auto write = as_function<WriteFn>(lookup("write"));
    auto lseek = as_function<LseekFn>(lookup("lseek"));
    auto stat = as_function<StatFn>(lookup("stat"));
    auto fstat = as_function<FstatFn>(lookup("fstat"));
    auto access = as_function<AccessFn>(lookup("access"));
    auto unlink = as_function<UnlinkFn>(lookup("unlink"));
    auto fopen = as_function<FopenFn>(lookup("fopen"));
    auto freopen = as_function<FreopenFn>(lookup("freopen"));
    auto fclose = as_function<FcloseFn>(lookup("fclose"));
    auto fread = as_function<FreadFn>(lookup("fread"));
    auto fwrite = as_function<FwriteFn>(lookup("fwrite"));

    check(open && close && read && write && lseek, "the shim exports open/close/read/write/lseek");
    check(stat && fstat && access && unlink, "the shim exports stat/fstat/access/unlink");
    check(open2 && fopen && freopen && fclose, "the shim exports __open_2/fopen/freopen/fclose");
    check(fread && fwrite, "the shim exports fread/fwrite");
    if(failures != 0) {
        printf("DEV_NULL_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }

    // ---------------------------------------------------------- /dev/null
    int null_fd = open("/dev/null", 2 /* O_RDWR */, 0);
    check(null_fd >= 0, "open(\"/dev/null\", O_RDWR) succeeds");
    if(null_fd < 0) {
        printf("DEV_NULL_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }

    bionic_stat info = {};
    check(fstat(null_fd, &info) == 0, "fstat(/dev/null) succeeds");
    check((info.st_mode & 0170000) == kSIfChr, "fstat(/dev/null) reports a character device");
    check((info.st_mode & 0777) == 0666, "fstat(/dev/null) reports mode 0666");
    check(info.st_size == 0, "fstat(/dev/null) reports size 0");

    bionic_stat path_info = {};
    check(stat("/dev/null", &path_info) == 0, "stat(\"/dev/null\") succeeds");
    check((path_info.st_mode & 0170000) == kSIfChr, "stat(\"/dev/null\") reports a character device");

    check(access("/dev/null", 0) == 0 && access("/dev/null", 2) == 0,
          "access(\"/dev/null\") succeeds for read and write");

    // A write is discarded: the byte count comes back and nothing lands on
    // the disk (the path must not resolve to a file called "dev\null").
    unsigned char payload[32];
    make_pattern(payload, sizeof(payload));
    check(write(null_fd, payload, sizeof(payload)) == static_cast<intptr_t>(sizeof(payload)),
          "write(/dev/null) reports every byte as written");

    // A read reports end of file, like Linux's /dev/null.
    unsigned char sink[16] = {1};
    check(read(null_fd, sink, sizeof(sink)) == 0, "read(/dev/null) reports end of file");

    check(lseek(null_fd, 10, 0 /* SEEK_SET */) == 0, "lseek(/dev/null) is accepted and reports 0");

    check(close(null_fd) == 0, "close(/dev/null) succeeds");

    // Nothing may have been created on the disk, and a near-miss path still
    // gets the normal (failing) file open.
    check(access("dev", 0) != 0, "no \"dev\" directory was created next to the test");
    check(open("/dev/nullx", 0 /* O_RDONLY */, 0) < 0, "open(\"/dev/nullx\") is not hijacked");

    // The fortified open that bionic's init uses.
    int open2_fd = open2("/dev/null", 2 /* O_RDWR */);
    check(open2_fd >= 0, "__open_2(\"/dev/null\") succeeds");
    if(open2_fd >= 0) close(open2_fd);

    // ---------------------------------------------------------- stdio side
    void* null_out = fopen("/dev/null", "w");
    check(null_out != nullptr, "fopen(\"/dev/null\", \"w\") succeeds");
    if(null_out) {
        unsigned char block[100];
        make_pattern(block, sizeof(block));
        check(fwrite(block, 1, sizeof(block), null_out) == sizeof(block),
              "fwrite to /dev/null reports every byte as written");
        check(fclose(null_out) == 0, "fclose(/dev/null) succeeds");
    }
    check(access("dev", 0) != 0, "fwrite to /dev/null created nothing on the disk");

    void* null_in = fopen("/dev/null", "r");
    check(null_in != nullptr, "fopen(\"/dev/null\", \"r\") succeeds");
    if(null_in) {
        unsigned char sink2[16] = {1};
        check(fread(sink2, 1, sizeof(sink2), null_in) == 0, "fread(/dev/null) returns 0 items");
        check(fclose(null_in) == 0, "fclose(/dev/null reader) succeeds");
    }

    // freopen: the classic "silence a stream" redirect must not fall into the
    // literal file open.
    void* temp = fopen(kTempName, "w");
    check(temp != nullptr, "fopen of the temp file succeeds");
    if(temp) {
        const char* junk = "junk";
        check(fwrite(junk, 1, 4, temp) == 4, "the temp file received its bytes");
        void* redirected = freopen("/dev/null", "w", temp);
        check(redirected != nullptr, "freopen(\"/dev/null\", \"w\", stream) succeeds");
        if(redirected) {
            unsigned char block[50];
            make_pattern(block, sizeof(block));
            check(fwrite(block, 1, sizeof(block), redirected) == sizeof(block),
                  "fwrite after the freopen(/dev/null) is discarded");
            check(fclose(redirected) == 0, "fclose after the freopen succeeds");
        }
    }
    bionic_stat temp_info = {};
    check(stat(kTempName, &temp_info) == 0 && temp_info.st_size == 4,
          "the temp file kept its 4 bytes (nothing was appended after the redirect)");
    unlink(kTempName);

    // ---------------------------------------------------------- /dev/zero
    int zero_fd = open("/dev/zero", 0 /* O_RDONLY */, 0);
    check(zero_fd >= 0, "open(\"/dev/zero\", O_RDONLY) succeeds");
    if(zero_fd >= 0) {
        unsigned char zeros[32];
        make_pattern(zeros, sizeof(zeros));
        intptr_t got = read(zero_fd, zeros, sizeof(zeros));
        check(got == static_cast<intptr_t>(sizeof(zeros)),
              "read(/dev/zero) fills the whole buffer");
        check(all_zero(zeros, sizeof(zeros)), "read(/dev/zero) fills zero bytes");
        intptr_t got2 = read(zero_fd, zeros, sizeof(zeros));
        check(got2 == static_cast<intptr_t>(sizeof(zeros)) && all_zero(zeros, sizeof(zeros)),
              "a second read(/dev/zero) still fills zero bytes (no end of file)");
        bionic_stat zero_info = {};
        check(fstat(zero_fd, &zero_info) == 0 && (zero_info.st_mode & 0170000) == kSIfChr,
              "fstat(/dev/zero) reports a character device");
        check(lseek(zero_fd, 5, 0) == 0, "lseek(/dev/zero) is accepted and reports 0");
        check(close(zero_fd) == 0, "close(/dev/zero) succeeds");
    }

    void* zero_in = fopen("/dev/zero", "r");
    check(zero_in != nullptr, "fopen(\"/dev/zero\", \"r\") succeeds");
    if(zero_in) {
        unsigned char zeros[8] = {1};
        check(fread(zeros, 1, sizeof(zeros), zero_in) == sizeof(zeros),
              "fread(/dev/zero) returns the requested items");
        check(all_zero(zeros, sizeof(zeros)), "fread(/dev/zero) fills zero bytes");
        check(fclose(zero_in) == 0, "fclose(/dev/zero) succeeds");
    }

    // --------------------------------------- /dev/srandom and /dev/hwrng
    // Both are aliases of the random device: every read returns fresh
    // entropy, the device reports itself as a character device.
    const char* aliases[] = {"/dev/srandom", "/dev/hwrng"};
    for(const char* alias : aliases) {
        int fd = open(alias, 0 /* O_RDONLY */, 0);
        std::string label = std::string("open(\"") + alias + "\") succeeds";
        check(fd >= 0, label.c_str());
        if(fd >= 0) {
            unsigned char first[16] = {0};
            unsigned char second[16] = {0};
            check(read(fd, first, sizeof(first)) == static_cast<intptr_t>(sizeof(first)),
                  (std::string("read(") + alias + ") fills the whole buffer").c_str());
            check(read(fd, second, sizeof(second)) == static_cast<intptr_t>(sizeof(second)),
                  (std::string("a second read(") + alias + ") fills again (no end of file)").c_str());
            check(std::memcmp(first, second, sizeof(first)) != 0,
                  (std::string("reads from ") + alias + " return fresh entropy").c_str());
            bionic_stat alias_info = {};
            check(fstat(fd, &alias_info) == 0 && (alias_info.st_mode & 0170000) == kSIfChr,
                  (std::string("fstat(") + alias + ") reports a character device").c_str());
            check(close(fd) == 0, (std::string("close(") + alias + ") succeeds").c_str());
        }
    }

    // ------------------------------------ no stale registration after close
    // The descriptor number of a closed device is handed out again by the
    // CRT; a stale registration would hijack the reads of the next file that
    // reuses the number.  Open /dev/zero, close it, open a real file on the
    // same number and make sure the read comes from the file.
    int doomed = open("/dev/zero", 0, 0);
    check(doomed >= 0, "open(\"/dev/zero\") for the reuse check succeeds");
    if(doomed >= 0) {
        check(close(doomed) == 0, "close for the reuse check succeeds");
        int real_fd = open(kTempName, 0x41 /* O_WRONLY|O_CREAT */, 0644);
        check(real_fd >= 0, "the reused descriptor opens a real file");
        if(real_fd >= 0) {
            const char* marker = "REAL";
            check(write(real_fd, marker, 4) == 4, "the write to the real file succeeds");
            check(close(real_fd) == 0, "the real file closes");
            int back_fd = open(kTempName, 0 /* O_RDONLY */, 0);
            check(back_fd >= 0, "the real file reopens");
            if(back_fd >= 0) {
                unsigned char back[8] = {0};
                check(read(back_fd, back, 4) == 4, "the read from the real file succeeds");
                check(std::memcmp(back, "REAL", 4) == 0,
                      "the reused descriptor is not hijacked by a stale registration");
                check(close(back_fd) == 0, "the reopened file closes");
            }
        }
        unlink(kTempName);
    }

    if(failures != 0) {
        printf("DEV_NULL_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }
    printf("DEV_NULL_SELFTEST_OK\n");
    return 0;
}
