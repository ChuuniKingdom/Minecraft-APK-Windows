#pragma once

// The guest's random device.
//
// Windows has no /dev/urandom, so the guest's open() of that path used to
// fail with ENOENT.  That is fatal: the guest's libc++ builds
// std::random_device from a *token* that is the device path, and the
// constructor throws when the open fails.  An exception that nobody catches
// ends the process with SIGABRT (exit code 134).
//
// The guest asks for "/dev/urandom" as the token of its std::random_device
// from three places in libminecraftpe.so: the CLL telemetry
// (cll::CllTenantSettings::getRandomDeviceId and
// cll::GenerateHashedIdBase, which run after the sign-in), the V8 engine
// (v8::base::RandomNumberGenerator, which uses fopen+fread) and the Xbox
// GUID generator (GUIDGenerator::CreateGUID, which uses __open_2+read).
// The CLL one is what killed the sign-in flow with
//
//   libc++abi: terminating due to uncaught exception of type
//   std::__ndk1::system_error: random_device failed to open /dev/urandom:
//   No such file or directory
//
// The device is therefore emulated here.  The descriptor is a real one (the
// Windows "NUL" device, which the CRT reports as a character device), so
// every ordinary descriptor operation still works; only the operations that
// read from the device are answered by the shim.
//
// The other half of the problem is the getrandom(2) system call: bionic's
// getentropy() tries it first and falls back to /dev/urandom, and bionic's
// arc4random_buf() aborts when neither works.  api_syscall() therefore
// answers getrandom as well.

namespace shim::win32::dev_random {

// ARGENT 2026-12-04: the layer grew from the random device into the guest's
// whole /dev area.  libminecraftpe.so carries "/dev/srandom" and "/dev/hwrng"
// strings next to "/dev/urandom", and libmaesdk plus bionic's
// libc_init_common reference "/dev/null"; all of them are answered here with
// the same NUL-backed character device trick that the random device uses.
// /dev/zero has no reference in this guest but is answered anyway: it is two
// lines next to /dev/null and a future APK that asks for it must not fall
// into the "open a literal file called dev\zero" trap.
enum class DeviceKind {
    None,    // not one of ours
    Random,  // /dev/urandom, /dev/random, /dev/srandom, /dev/hwrng
    Null,    // /dev/null
    Zero,    // /dev/zero
};

// True when the guest path names the random device (the four aliases).
//
// Only the exact paths are matched: a guest that opens a file whose name
// merely ends in "urandom" must still get a normal file.
bool is_random_device_path(const char* path);

// True when the guest path names /dev/null.
bool is_null_device_path(const char* path);

// True when the guest path names /dev/zero.
bool is_zero_device_path(const char* path);

// True when the guest path names any of the emulated devices.
bool is_virtual_device_path(const char* path);

// Opens the random device and returns a descriptor for it, or -1 with errno
// set when the descriptor cannot be created.
int open_random_device();

// Opens /dev/null.  Writes are discarded by the host "NUL" device itself;
// reads report end of file through the shim's read hooks.
int open_null_device();

// Opens /dev/zero.  Reads are filled with zero bytes by the shim's read
// hooks; writes are discarded by the host "NUL" device itself.
int open_zero_device();

// The kind of device a descriptor belongs to (None when it is not ours).
DeviceKind device_kind(int fd);

// True when the descriptor is one of ours (any kind).
bool is_virtual_device(int fd);

// True when the descriptor belongs to the random device.
bool is_random_device(int fd);

// Forgets the descriptor.  The caller still owns the underlying descriptor.
void forget_random_device(int fd);
void forget_device(int fd);

// Fills the buffer with random bytes and returns the number of bytes
// written, or -1 when the host's random source failed.
int fill_random(void* buffer, size_t size);

// Fills the buffer with zero bytes and returns the number of bytes written.
int fill_zero(void* buffer, size_t size);

// The ioctl the guest's std::random_device::entropy() uses
// (RNDGETENTROPY) and the value it expects.
constexpr unsigned long long kRndGetEntropy = 0x80045200;

}  // namespace shim::win32::dev_random
