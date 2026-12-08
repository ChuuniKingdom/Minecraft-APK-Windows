// Self test for the guest's virtual random device.
//
// Windows has no /dev/urandom, so the guest's open() of that path used to
// fail with ENOENT.  That is fatal: the guest's libc++ builds
// std::random_device from the *device path* as its token, and the constructor
// throws when the open fails.  An exception that nobody catches ends the
// guest with SIGABRT (exit code 134):
//
//   libc++abi: terminating due to uncaught exception of type
//   std::__ndk1::system_error: random_device failed to open /dev/urandom:
//   No such file or directory
//
// The device is emulated in libc-shim/win32/dev_random.cpp.  This test calls
// the shim's own entry points (through the symbol table the guest's libc is
// built from) and checks the behaviour the guest depends on:
//
//   * open("/dev/urandom") succeeds
//   * fstat() reports a character device
//   * read() fills the buffer with fresh bytes and never reports end of file
//   * ioctl(RNDGETENTROPY) reports an entropy size
//   * stat() and access() succeed
//   * syscall(SYS_getrandom) fills a buffer
//   * __open_2() succeeds too (the fortified open that libminecraftpe uses)
//
// Build and run (MSYS2 clang64, from emulator-dev):
//   clang++ -std=c++17 -I libc-shim/include \
//           tools/dev_random_selftest.cpp \
//           build-stage5-rand/libc-shim/liblibc-shim.a \
//           -lbcrypt -lws2_32 -lz -lpthread -o dev_random_selftest.exe
//   ./dev_random_selftest.exe
//
// Expected output: DEV_RANDOM_SELFTEST_OK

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
typedef int CloseFn(int) SYSV_ABI;
typedef intptr_t ReadFn(int, void*, size_t) SYSV_ABI;
typedef int64_t LseekFn(int, int64_t, int) SYSV_ABI;
typedef int StatFn(const char*, bionic_stat*) SYSV_ABI;
typedef int FstatFn(int, bionic_stat*) SYSV_ABI;
typedef int AccessFn(const char*, int) SYSV_ABI;
typedef int IoctlFn(int, unsigned long long, void*) SYSV_ABI;
typedef int64_t SyscallFn(long, long long, long long, long long, long long, long long) SYSV_ABI;
typedef int Open2Fn(const char*, int) SYSV_ABI;

}  // namespace

int main() {
    shim::win32::add_file_symbols(g_symbols);
    shim::win32::add_misc_symbols(g_symbols);
    shim::win32::add_fortify_symbols(g_symbols);
    shim::win32::add_stdio_symbols(g_symbols);

    auto open = as_function<OpenFn>(lookup("open"));
    auto close = as_function<CloseFn>(lookup("close"));
    auto read = as_function<ReadFn>(lookup("read"));
    auto lseek = as_function<LseekFn>(lookup("lseek"));
    auto stat = as_function<StatFn>(lookup("stat"));
    auto fstat = as_function<FstatFn>(lookup("fstat"));
    auto access = as_function<AccessFn>(lookup("access"));
    auto ioctl = as_function<IoctlFn>(lookup("ioctl"));
    auto syscall = as_function<SyscallFn>(lookup("syscall"));
    auto open2 = as_function<Open2Fn>(lookup("__open_2"));

    check(open != nullptr && close != nullptr && read != nullptr && lseek != nullptr,
          "the shim exports open/close/read/lseek");
    check(stat != nullptr && fstat != nullptr && access != nullptr, "the shim exports stat/fstat/access");
    check(ioctl != nullptr && syscall != nullptr && open2 != nullptr, "the shim exports ioctl/syscall/__open_2");
    if(failures != 0) {
        printf("DEV_RANDOM_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }

    // 1. The open itself: this is the call that used to fail with ENOENT.
    int fd = open("/dev/urandom", 0 /* O_RDONLY */, 0);
    check(fd >= 0, "open(\"/dev/urandom\") succeeds");
    if(fd < 0) {
        printf("DEV_RANDOM_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }

    // 2. The stat: the guest's libc++ checks that the device is a character
    //    device before it reads from it.
    bionic_stat info = {};
    check(fstat(fd, &info) == 0, "fstat() succeeds");
    check((info.st_mode & 0170000) == kSIfChr, "fstat() reports a character device");
    check((info.st_mode & 0777) == 0666, "fstat() reports mode 0666");
    check(info.st_size == 0, "fstat() reports size 0");

    bionic_stat path_info = {};
    check(stat("/dev/urandom", &path_info) == 0, "stat(\"/dev/urandom\") succeeds");
    check((path_info.st_mode & 0170000) == kSIfChr, "stat() reports a character device");

    check(access("/dev/urandom", 0) == 0, "access(\"/dev/urandom\") succeeds");

    // 3. The reads: the guest's random_device::operator() reads four bytes
    //    at a time and throws when a read reports end of file.
    unsigned char first[32] = {};
    unsigned char second[32] = {};
    intptr_t got = read(fd, first, sizeof(first));
    check(got == static_cast<intptr_t>(sizeof(first)), "read() fills the whole buffer");
    intptr_t got_again = read(fd, second, sizeof(second));
    check(got_again == static_cast<intptr_t>(sizeof(second)), "the second read() fills the whole buffer too");
    check(memcmp(first, second, sizeof(first)) != 0, "two reads return different bytes");
    bool any_set = false;
    for(size_t i = 0; i < sizeof(first); i++) {
        if(first[i] != 0) { any_set = true; break; }
    }
    check(any_set, "the bytes are not all zero");

    // 4. The seek: Linux accepts a seek on the device and ignores it.
    check(lseek(fd, 0, 0 /* SEEK_SET */) == 0, "lseek() on the device succeeds");

    // 5. The entropy ioctl: std::random_device::entropy() asks for it and
    //    the guest clamps the answer to 32 bits.
    int entropy = 0;
    check(ioctl(fd, 0x80045200 /* RNDGETENTROPY */, &entropy) == 0, "ioctl(RNDGETENTROPY) succeeds");
    check(entropy >= 32, "ioctl(RNDGETENTROPY) reports at least 32 bits of entropy");

    // 6. The fortified open: libminecraftpe imports __open_2, not open.
    int fd2 = open2("/dev/urandom", 0);
    check(fd2 >= 0, "__open_2(\"/dev/urandom\") succeeds");
    if(fd2 >= 0) {
        unsigned char buffer[8] = {};
        check(read(fd2, buffer, sizeof(buffer)) == static_cast<intptr_t>(sizeof(buffer)),
              "a read from the fortified descriptor works");
        check(close(fd2) == 0, "the fortified descriptor closes");
    }

    // 7. The getrandom system call: the guest's getentropy() tries it first.
    unsigned char syscall_bytes[16] = {};
    int64_t syscall_result = syscall(318 /* SYS_getrandom */, reinterpret_cast<long long>(syscall_bytes),
                                     static_cast<long long>(sizeof(syscall_bytes)), 0, 0, 0);
    check(syscall_result == static_cast<int64_t>(sizeof(syscall_bytes)), "syscall(SYS_getrandom) fills the buffer");

    check(close(fd) == 0, "the descriptor closes");

    // 8. After the close the descriptor number may be handed out again, so
    //    the device must not answer for it any more.
    int fd3 = open("/dev/urandom", 0, 0);
    check(fd3 >= 0, "the device can be opened again");
    if(fd3 >= 0) {
        bionic_stat again = {};
        check(fstat(fd3, &again) == 0, "the new descriptor is the device");
        close(fd3);
    }

    if(failures != 0) {
        printf("DEV_RANDOM_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }
    printf("DEV_RANDOM_SELFTEST_OK\n");
    return 0;
}
