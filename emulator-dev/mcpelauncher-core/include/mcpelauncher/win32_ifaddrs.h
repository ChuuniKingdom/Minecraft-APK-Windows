#pragma once

// LYRA 2026-12-02: Windows implementation of getifaddrs/freeifaddrs for the
// guest.
//
// Background
// ----------
// The guest (Android x86_64, Minecraft PE 1.26.62.1) reaches local interface
// enumeration through webrtc::getifaddrs(), which libminecraftpe.so implements
// itself on top of Linux netlink sockets
// (socket(AF_NETLINK) + sendto/recvfrom).  That can never work on Windows,
// so the port installs hooks for
//
//     _ZN6webrtc10getifaddrsEPP7ifaddrs
//     _ZN6webrtc11freeifaddrsEP7ifaddrs
//
// and points them at the functions implemented in src/win32_ifaddrs.cpp.
//
// The interface is intentionally void*-based: the guest passes a
// `struct ifaddrs**`, the layout of which is bionic's, and no socket header
// has to leak into the callers.  minecraft_utils.cpp is compiled with the
// linker's winport socket type shims (mcpelauncher-linker
// winport/winport_shim.h declares its own `struct sockaddr` and `socklen_t`),
// which clash with <winsock2.h> -- hence src/win32_ifaddrs.cpp lives in its
// own CMake target that does not force-include compat.h.

#if defined(_WIN32) && (defined(__clang__) || defined(__GNUC__))
// The guest calls these through the PLT, i.e. with the System V ABI: the
// first argument arrives in RDI, not in RCX.  A Win64 replacement would read
// the pointer from RCX and see garbage.
#define MCE_IFADDRS_ABI __attribute__((sysv_abi))
#else
#define MCE_IFADDRS_ABI
#endif

#ifdef _WIN32

// Builds a bionic-compatible `struct ifaddrs` chain and stores it in *result.
// Returns 0 on success and -1 on failure (bionic's getifaddrs convention).
extern "C" int MCE_IFADDRS_ABI mceWin32GetIfAddrs(void** result);

// Frees a chain produced by mceWin32GetIfAddrs.
extern "C" void MCE_IFADDRS_ABI mceWin32FreeIfAddrs(void* ifa);

#else

inline int mceWin32GetIfAddrs(void** result) {
    if(result != nullptr) {
        *result = nullptr;
    }
    return -1;
}

inline void mceWin32FreeIfAddrs(void* ifa) {
    (void) ifa;
}

#endif
