#pragma once

// ARGENT (2026-12-04): bionic's socket message ABI.
//
// The guest's msghdr has to be described twice: recvmsg() has to read the
// iovec list out of it, and __cmsg_nxthdr() has to walk the control buffer
// the guest handed to recvmsg().  Both live in different translation units,
// so the layout is kept here once.
//
// bionic on x86_64:
//   struct msghdr {
//     void*         msg_name;
//     socklen_t     msg_namelen;   // uint32_t
//     struct iovec* msg_iov;       // four padding bytes follow msg_namelen
//     size_t        msg_iovlen;
//     void*         msg_control;
//     size_t        msg_controllen;
//     int           msg_flags;
//   };
//   struct iovec   { void* iov_base; size_t iov_len; };
//   struct cmsghdr { size_t cmsg_len; int cmsg_level; int cmsg_type; };
//
// The cmsghdr payload starts 16 bytes into the header and the next header
// starts at the next 8-byte boundary; CMSG_LEN() is 16 + payload length.

#include <cstddef>
#include <cstdint>

namespace shim::win32 {

struct GuestMsghdr {
    void* name;
    uint32_t name_length;
    uint32_t pad;
    void* iov;
    size_t iov_length;
    void* control;
    size_t control_length;
    int flags;
};

struct GuestIovec {
    void* base;
    size_t length;
};

// ARGENT (2026-12-09, issue #47): bionic's struct mmsghdr for
// recvmmsg()/sendmmsg(). On Linux x86_64 it is
//   struct mmsghdr { struct msghdr msg_hdr; unsigned int msg_len; };
// - msg_len is a 32-bit unsigned, but the struct's alignment is 8, so four
// padding bytes follow it (total 64 bytes per entry).
struct GuestMmsghdr {
    GuestMsghdr hdr;
    uint32_t msg_len;
    uint32_t pad;
};

struct GuestCmsghdr {
    size_t length;
    int level;
    int type;
};

// sizeof(cmsghdr) rounded up to the alignment of size_t.
constexpr size_t kGuestCmsgHeaderSize = 16;
constexpr size_t kGuestCmsgAlign = 8;

} // namespace shim::win32
