/* GAMMA (Stage 4): guest SysV variadic bridge for the libc.so surface.
 *
 * Cross-compiled with -target x86_64-unknown-linux-gnu, so va_start is legal
 * here and the emitted code is native SysV AMD64.
 *
 * Mechanism (same production pattern as stage4/bridge.c):
 *   - the extern vfprintf/vprintf/... and stdout/stdin below are UNDEFINED on
 *     purpose; the ported linker resolves them from the libc.so virtual
 *     library (registered by the host with the fixed-argument SysV shims and
 *     data symbols from stdio.cpp) when this ELF's DT_NEEDED libc.so is
 *     satisfied.
 *   - after dlopen, the host relocates this ELF's variadic exports
 *     (printf/fprintf/sprintf/snprintf/scanf/fscanf/sscanf/swprintf/asprintf)
 *     over the libc.so virtual table with linker::relocate, so later guest
 *     code lands on a real SysV va_start forwarder.
 *   - __android_log_print / __android_log_assert are NOT here: liblog.so
 *     owns them (stage4/bridge.c already forwards those).
 *
 * Build: gamma-workspace/bridge/build-bridge.ps1
 */
#include "mce-bridge.h"
#include <stddef.h>
#include <stdint.h>

// --- host shims resolved from the libc.so virtual library ----------------
extern int vfprintf(void* stream, const char* fmt, void* args);
extern int vprintf(const char* fmt, void* args);
extern int vsnprintf(char* buffer, unsigned long size, const char* fmt, void* args);
extern int vsprintf(char* buffer, const char* fmt, void* args);
extern int vsscanf(const char* input, const char* fmt, void* args);
extern int vfscanf(void* stream, const char* fmt, void* args);
extern int vswprintf(uint32_t* buffer, unsigned long size,
                     const uint32_t* format, void* args);
extern int vasprintf(char** strp, const char* format, void* args);
extern void* stdout; // data symbol: address of the FILE* variable
extern void* stdin;

int mce_bridge_version(void) {
    return 3; // 3 = libc variadic forwarders, including wide/allocated output
}

int printf(const char* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = vprintf(format, (struct SysVVaTag*)args);
    __builtin_va_end(args);
    return result;
}

int fprintf(void* stream, const char* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = vfprintf(stream, format, (struct SysVVaTag*)args);
    __builtin_va_end(args);
    return result;
}

int sprintf(char* buffer, const char* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = vsprintf(buffer, format, (struct SysVVaTag*)args);
    __builtin_va_end(args);
    return result;
}

int snprintf(char* buffer, unsigned long size, const char* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = vsnprintf(buffer, size, format, (struct SysVVaTag*)args);
    __builtin_va_end(args);
    return result;
}

int scanf(const char* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = vfscanf(stdin, format, (struct SysVVaTag*)args);
    __builtin_va_end(args);
    return result;
}

int fscanf(void* stream, const char* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = vfscanf(stream, format, (struct SysVVaTag*)args);
    __builtin_va_end(args);
    return result;
}

int sscanf(const char* input, const char* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = vsscanf(input, format, (struct SysVVaTag*)args);
    __builtin_va_end(args);
    return result;
}

// Android's wchar_t is UTF-32 (4 bytes).  The Windows shim exposes the
// matching uint32_t-based vswprintf entry point.  Keeping the variadic
// entry point in this Linux-target ELF is essential: Win64 cannot express
// va_start in a sysv_abi function.
int swprintf(uint32_t* buffer, unsigned long size,
             const uint32_t* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = vswprintf(buffer, size, format,
                           (struct SysVVaTag*)args);
    __builtin_va_end(args);
    return result;
}

int asprintf(char** strp, const char* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);
    int result = vasprintf(strp, format, (struct SysVVaTag*)args);
    __builtin_va_end(args);
    return result;
}
