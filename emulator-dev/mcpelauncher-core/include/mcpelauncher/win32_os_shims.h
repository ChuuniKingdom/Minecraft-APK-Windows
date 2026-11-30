#pragma once

// Windows-only SysV shims for the "OS library" libm that guest (Android,
// SysV ABI) code resolves through the virtual libm.so registered by
// MinecraftUtils::setupHybris(). The host UCRT is Win64, so every
// guest-facing function is a thin __attribute__((sysv_abi)) forwarder
// (see AGENT-COMMS tasks/libm-libz-shims.md).
//
// libz is handled by shim::win32::lookup_zlib_symbol in libc-shim
// (win32/libz_shim.cpp) instead.
//
// win32_os_shims.cpp is compiled with -mlong-double-80 so that `long double`
// is the SysV x87 80-bit type, matching the guest ABI for the `l` math
// functions; all library calls inside convert to double first.

#include <string>
#include <unordered_map>

namespace MceWinShims {

// Symbol map keyed by the guest-visible name; register with
// linker::load_library("libm.so", libMSymbols()).
std::unordered_map<std::string, void*> libMSymbols();

}
