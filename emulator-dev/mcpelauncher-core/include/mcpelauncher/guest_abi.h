#pragma once

// Guest-callable SysV ABI shims for the Windows build.
//
// Every symbol published to guest ELF code (mods, libminecraftpe.so) is
// called with the System V AMD64 convention, while host code is compiled
// for Win64. Non-variadic functions just get __attribute__((sysv_abi));
// VARIADIC ones cannot (Windows clang refuses va_start inside sysv_abi),
// so variadic guest entry points live in the guest bridge ELF and forward
// to the non-variadic SysV shims here, which decode the guest's SysV
// va_list tag manually (see MceSysVFormat).
#ifdef _WIN32

#include <string>
#include <log.h>

// printf-style formatter over a guest SysV __va_list_tag pointer.
// Supports the conversions the game and mods emit: d i u o x X c s p
// f F e E g G a A % with flags, width/precision (incl. '*') and the
// hh h l ll z j t L length modifiers.
std::string MceSysVFormat(const char* fmt, void* tag);

// Maps an Android log priority to the launcher LogLevel.
LogLevel MceSysV_AndroidLogLevel(int prio);

// --- SysV shims registered into the virtual libraries (guest-callable) ---
void __attribute__((sysv_abi)) MceSysV_vlog(int level, const char* tag, const char* text, void* args);
void __attribute__((sysv_abi)) MceSysV_log_placeholder(int level, const char* tag, const char* text);
void __attribute__((sysv_abi)) MceSysV_android_log_vprint(int prio, const char* tag, const char* fmt, void* args);
void __attribute__((sysv_abi)) MceSysV_android_log_write(int prio, const char* tag, const char* text);
// Non-variadic tail of the bridge's __android_log_assert forwarder.
void __attribute__((sysv_abi)) MceSysV_android_log_assert_v(const char* cond, const char* tag, const char* fmt, void* args);
void* __attribute__((sysv_abi)) MceSysV_dlopen(const char* filename, int flags);
void* __attribute__((sysv_abi)) MceSysV_dlsym(void* handle, const char* symbol);
int __attribute__((sysv_abi)) MceSysV_dlclose(void* handle);
int __attribute__((sysv_abi)) MceSysV_unload_library(void* handle);
int __attribute__((sysv_abi)) MceSysV_dlclose_unlocked(void* handle);

// Loads the guest bridge ELF (real SysV va_start lives there) and injects
// its variadic forwarders (__android_log_print, __android_log_assert,
// mcpelauncher_log) into the virtual liblog.so / libmcpelauncher_mod.so
// symbol tables via linker::relocate. Returns false if the bridge is
// unavailable - the variadic symbols then keep placeholder bindings.
bool MceSysV_LoadGuestBridge(const std::string& path);

#endif // _WIN32
