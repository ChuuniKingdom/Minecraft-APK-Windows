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

struct GuestCmsghdr {
    size_t length;
    int level;
    int type;
};

// sizeof(cmsghdr) rounded up to the alignment of size_t.
constexpr size_t kGuestCmsgHeaderSize = 16;
constexpr size_t kGuestCmsgAlign = 8;

} // namespace shim::win32
