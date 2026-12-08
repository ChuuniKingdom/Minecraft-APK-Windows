#pragma once

// Android x86_64 code uses the SysV AMD64 ABI, including when Windows host
// code calls a function pointer supplied by the guest.
#if defined(_WIN32) && (defined(__clang__) || defined(__GNUC__))
#define MCPE_CLIENT_GUEST_ABI __attribute__((sysv_abi))
#else
#define MCPE_CLIENT_GUEST_ABI
#endif

// Older client/core code uses this spelling. Avoid redefining core headers
// that already provide the equivalent annotation.
#ifndef MCE_GUEST_ABI
#define MCE_GUEST_ABI MCPE_CLIENT_GUEST_ABI
#endif
