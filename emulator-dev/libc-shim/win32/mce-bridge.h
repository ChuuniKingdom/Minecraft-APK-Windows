// GAMMA (Stage 4): contract between the guest SysV variadic bridge ELF
// (bridge-libc.c) and the Windows libc-shim backend. Shared by the guest
// bridge (C, Linux target) and stdio.cpp (host backend, C++) — keep it plain.
#ifndef MCE_BRIDGE_H
#define MCE_BRIDGE_H

// The SysV AMD64 va_list tag, as the guest lays it out. reg_save_area:
// rdi@0 rsi@8 rdx@16 rcx@24 r8@32 r9@40, then xmm0@48..xmm7@168.
struct SysVVaTag {
    unsigned int gp_offset;          // next GP slot, 0..48
    unsigned int fp_offset;          // next FP slot, 48..176
    void* overflow_arg_area;         // stack args
    void* reg_save_area;             // saved rdi..r9, xmm0..7
};

// Wiring (production pattern, proven in stage4 for liblog.so):
//   1. host registers virtual libc.so with get_shimmed_symbols(): fixed-arg
//      SysV shims (vfprintf/vprintf/vsnprintf/vsprintf/vsscanf/vfscanf) plus
//      data symbols (stdin/stdout/stderr/__sF publish the ADDRESS of the
//      pointer variable; guest loads *(void**)symbol to get the FILE*).
//   2. host dlopens bridge-libc.so; its UND externs (the v* functions and
//      stdout/stdin) resolve from the libc.so virtual table.
//   3. host calls linker::relocate(libc.so, {{"printf", dlsym(bridge,"printf")},
//      ... "fprintf","sprintf","snprintf","scanf","fscanf","sscanf"}) so every
//      later guest resolves the variadic entry points to real SysV va_start.
// __android_log_print / __android_log_assert live in stage4's bridge via
// liblog.so, not here.

#endif // MCE_BRIDGE_H
