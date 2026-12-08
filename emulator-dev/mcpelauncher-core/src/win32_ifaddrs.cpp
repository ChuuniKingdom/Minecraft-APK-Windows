// LYRA 2026-12-02: Windows getifaddrs/freeifaddrs for the guest.
//
// The guest's webrtc::getifaddrs() (libminecraftpe.so) speaks Linux netlink
// and can therefore never enumerate a local interface on Windows, which
// leaves the guest's ICE (connection establishment) without a local
// candidate.  The port hooks the two webrtc symbols and points them here.
//
// The list produced here follows bionic's own semantics (mcpelauncher-linker
// bionic/libc/bionic/ifaddrs.cpp is the reference):
//
//   * one entry per (interface, address) pair,
//   * ifa_addr holds the *local* address,
//   * ifa_netmask holds the netmask derived from the prefix length,
//   * ifa_broadaddr / ifa_dstaddr share one slot (a union in bionic) and hold
//     the IPv4 broadcast address resp. the IPv6 destination address,
//   * ifa_flags carries the Linux IFF_* bits,
//   * ifa_data is always null.
//
// The address family numbers written into the guest-visible sockaddrs are the
// *Linux* ones (AF_INET == 2, AF_INET6 == 10).  Windows uses 23 for
// AF_INET6, and the guest's webrtc compares the family against its own
// netinet/in.h, so the Windows value would be rejected.
//
// Compiled in its own CMake target because <winsock2.h> cannot be combined
// with the linker's winport socket type shims (mcpelauncher-core compiles
// every translation unit with -include compat.h).

#ifdef _WIN32

#include <mcpelauncher/win32_ifaddrs.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>

#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

// bionic's `struct ifaddrs` for x86-64 (<ifaddrs.h>):
//
//   struct ifaddrs {
//       struct ifaddrs  *ifa_next;
//       char            *ifa_name;
//       unsigned int     ifa_flags;
//       struct sockaddr *ifa_addr;
//       struct sockaddr *ifa_netmask;
//       union {
//           struct sockaddr *ifa_broadaddr;
//           struct sockaddr *ifa_dstaddr;
//       };
//       void            *ifa_data;
//   };
//
// The guest parses exactly this layout, so it is spelled out here instead of
// relying on a host header.
struct GuestIfAddrs {
    GuestIfAddrs* ifa_next;
    char* ifa_name;
    unsigned int ifa_flags;
    struct sockaddr* ifa_addr;
    struct sockaddr* ifa_netmask;
    union {
        struct sockaddr* ifa_broadaddr;
        struct sockaddr* ifa_dstaddr;
    };
    void* ifa_data;
};

// Linux's address families (bionic's <sys/socket.h>).  Windows agrees on
// AF_INET (2) but uses 23 for AF_INET6 where Linux uses 10.
constexpr unsigned short kAfInet = 2;
constexpr unsigned short kAfInet6 = 10;

// Linux's IFF_* flags (bionic's <net/if.h>).
constexpr unsigned int kIffUp = 0x1;
constexpr unsigned int kIffBroadcast = 0x2;
constexpr unsigned int kIffLoopback = 0x8;
constexpr unsigned int kIffRunning = 0x40;
constexpr unsigned int kIffMulticast = 0x1000;

using GetAdaptersAddressesFn = ULONG(WINAPI*)(ULONG, ULONG, PVOID, IP_ADAPTER_ADDRESSES*, PULONG);

GetAdaptersAddressesFn resolveGetAdaptersAddresses() {
    // Resolved at run time so that the build does not have to link against
    // iphlpapi.lib (the port keeps its link line untouched for that reason).
    static GetAdaptersAddressesFn fn = []() -> GetAdaptersAddressesFn {
        HMODULE module = LoadLibraryW(L"iphlpapi.dll");
        if(module == nullptr) {
            return nullptr;
        }
        return reinterpret_cast<GetAdaptersAddressesFn>(
                GetProcAddress(module, "GetAdaptersAddresses"));
    }();
    return fn;
}

char* duplicateString(const char* value) {
    if(value == nullptr) {
        value = "";
    }
    size_t length = strlen(value) + 1;
    char* copy = (char*) malloc(length);
    if(copy != nullptr) {
        memcpy(copy, value, length);
    }
    return copy;
}

// Converts a wide string to UTF-8 (the guest treats interface names as
// opaque byte strings).
char* duplicateWideString(const wchar_t* value) {
    if(value == nullptr || value[0] == 0) {
        return duplicateString("");
    }
    int needed = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
    if(needed <= 1) {
        return duplicateString("");
    }
    char* copy = (char*) malloc((size_t) needed);
    if(copy == nullptr) {
        return nullptr;
    }
    WideCharToMultiByte(CP_UTF8, 0, value, -1, copy, needed, nullptr, nullptr);
    return copy;
}

// Builds the bionic netmask for a prefix length (bionic's SetNetmask).
void fillIpv4Netmask(struct sockaddr_in* netmask, unsigned char prefixLength) {
    memset(netmask, 0, sizeof(*netmask));
    netmask->sin_family = kAfInet;
    uint8_t* bytes = (uint8_t*) &netmask->sin_addr;
    unsigned int fullBytes = prefixLength / 8;
    for(unsigned int i = 0; i < fullBytes && i < 4; i++) {
        bytes[i] = 0xff;
    }
    if((prefixLength % 8) != 0 && fullBytes < 4) {
        bytes[fullBytes] = (uint8_t) (0xff << (8 - (prefixLength % 8)));
    }
}

void fillIpv6Netmask(struct sockaddr_in6* netmask, unsigned char prefixLength) {
    memset(netmask, 0, sizeof(*netmask));
    netmask->sin6_family = kAfInet6;
    // Winsock's in6_addr is a union without an operator[]; the bytes are
    // accessed through a plain byte pointer (same layout as bionic's).
    uint8_t* bytes = (uint8_t*) &netmask->sin6_addr;
    for(unsigned int i = 0; i < prefixLength && i < 128; i++) {
        bytes[i / 8] |= (uint8_t) (0x80u >> (i % 8));
    }
}

} // namespace

extern "C" int MCE_IFADDRS_ABI mceWin32GetIfAddrs(void** result) {
    if(result == nullptr) {
        return -1;
    }
    // bionic terminates the list before doing anything else, so a caller that
    // ignores the return value still sees an empty list instead of garbage.
    *result = nullptr;

    auto fn = resolveGetAdaptersAddresses();
    if(fn == nullptr) {
        return -1;
    }

    ULONG size = 16 * 1024;
    std::vector<unsigned char> buffer;
    ULONG status = ERROR_BUFFER_OVERFLOW;
    for(int attempt = 0; attempt < 4 && status == ERROR_BUFFER_OVERFLOW; attempt++) {
        buffer.assign(size, 0);
        status = fn(AF_UNSPEC,
                    GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                    nullptr,
                    reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()),
                    &size);
    }
    if(status != NO_ERROR) {
        return -1;
    }

    GuestIfAddrs* head = nullptr;
    GuestIfAddrs* tail = nullptr;
    for(auto* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
            adapter != nullptr; adapter = adapter->Next) {
        bool isLoopback = adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK;
        bool isUp = adapter->OperStatus == IfOperStatusUp;

        unsigned int flags = 0;
        if(isUp) {
            flags |= kIffUp | kIffRunning;
        }
        if(isLoopback) {
            flags |= kIffLoopback;
        } else {
            flags |= kIffMulticast;
            if(isUp) {
                flags |= kIffBroadcast;
            }
        }

        char* name = duplicateWideString(adapter->FriendlyName);
        if(name == nullptr || name[0] == 0) {
            free(name);
            name = duplicateString(adapter->AdapterName != nullptr ? adapter->AdapterName : "");
        }

        for(auto* unicast = adapter->FirstUnicastAddress; unicast != nullptr;
                unicast = unicast->Next) {
            auto* address = unicast->Address.lpSockaddr;
            if(address == nullptr) {
                continue;
            }
            if(address->sa_family != AF_INET && address->sa_family != AF_INET6) {
                continue;
            }
            // Skip addresses that are not usable yet (duplicate address
            // detection in progress).
            if(unicast->DadState == IpDadStateTentative || unicast->DadState == IpDadStateDuplicate) {
                continue;
            }

            auto* node = (GuestIfAddrs*) calloc(1, sizeof(GuestIfAddrs));
            if(node == nullptr) {
                continue;
            }
            node->ifa_name = duplicateString(name);
            node->ifa_flags = flags;

            if(address->sa_family == AF_INET) {
                auto* in = (struct sockaddr_in*) calloc(1, sizeof(struct sockaddr_in));
                auto* mask = (struct sockaddr_in*) calloc(1, sizeof(struct sockaddr_in));
                if(in == nullptr || mask == nullptr) {
                    free(in);
                    free(mask);
                    free(node->ifa_name);
                    free(node);
                    continue;
                }
                memcpy(in, address, sizeof(struct sockaddr_in));
                in->sin_family = kAfInet;
                fillIpv4Netmask(mask, unicast->OnLinkPrefixLength);
                node->ifa_addr = (struct sockaddr*) in;
                node->ifa_netmask = (struct sockaddr*) mask;

                if((flags & kIffBroadcast) != 0) {
                    // bionic reports the IPv4 broadcast address; Windows does
                    // not expose one per address, so it is derived from the
                    // address and the netmask.  The bytes are handled
                    // individually so that the translation unit does not have
                    // to pull in ws2_32's ntohl/htonl.
                    auto* broadcast = (struct sockaddr_in*) calloc(1, sizeof(struct sockaddr_in));
                    if(broadcast != nullptr) {
                        memcpy(broadcast, in, sizeof(struct sockaddr_in));
                        const uint8_t* addrBytes = (const uint8_t*) &in->sin_addr;
                        const uint8_t* maskBytes = (const uint8_t*) &mask->sin_addr;
                        uint8_t* broadcastBytes = (uint8_t*) &broadcast->sin_addr;
                        for(unsigned int i = 0; i < 4; i++) {
                            broadcastBytes[i] = (uint8_t) (addrBytes[i] | (uint8_t) ~maskBytes[i]);
                        }
                        node->ifa_broadaddr = (struct sockaddr*) broadcast;
                    }
                }
            } else {
                auto* in6 = (struct sockaddr_in6*) calloc(1, sizeof(struct sockaddr_in6));
                auto* mask6 = (struct sockaddr_in6*) calloc(1, sizeof(struct sockaddr_in6));
                auto* dst6 = (struct sockaddr_in6*) calloc(1, sizeof(struct sockaddr_in6));
                if(in6 == nullptr || mask6 == nullptr || dst6 == nullptr) {
                    free(in6);
                    free(mask6);
                    free(dst6);
                    free(node->ifa_name);
                    free(node);
                    continue;
                }
                memcpy(in6, address, sizeof(struct sockaddr_in6));
                in6->sin6_family = kAfInet6;
                // bionic fills sin6_scope_id for link-local addresses only.
                const uint8_t* addressBytes = (const uint8_t*) &in6->sin6_addr;
                bool isLinkLocal = addressBytes[0] == 0xfe && (addressBytes[1] & 0xc0) == 0x80;
                if(isLinkLocal) {
                    in6->sin6_scope_id = adapter->IfIndex;
                }
                fillIpv6Netmask(mask6, unicast->OnLinkPrefixLength);
                node->ifa_addr = (struct sockaddr*) in6;
                node->ifa_netmask = (struct sockaddr*) mask6;

                // bionic puts the IFA_ADDRESS value into ifa_dstaddr, which
                // shares its slot with ifa_broadaddr.  For an ordinary
                // interface the destination address equals the local one.
                memcpy(dst6, in6, sizeof(struct sockaddr_in6));
                node->ifa_dstaddr = (struct sockaddr*) dst6;
            }

            if(head == nullptr) {
                head = node;
            } else {
                tail->ifa_next = node;
            }
            tail = node;
        }
        free(name);
    }

    *result = head;
    return 0;
}

extern "C" void MCE_IFADDRS_ABI mceWin32FreeIfAddrs(void* ifa) {
    auto* node = (GuestIfAddrs*) ifa;
    while(node != nullptr) {
        GuestIfAddrs* next = node->ifa_next;
        free(node->ifa_name);
        free(node->ifa_addr);
        free(node->ifa_netmask);
        // ifa_broadaddr and ifa_dstaddr share one slot.
        free(node->ifa_broadaddr);
        free(node);
        node = next;
    }
}

#endif // _WIN32
