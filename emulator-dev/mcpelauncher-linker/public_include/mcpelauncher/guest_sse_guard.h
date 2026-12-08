#pragma once

// MCEmulator: the host->guest SSE ABI boundary.
//
// ---------------------------------------------------------------------------
// The problem
// ---------------------------------------------------------------------------
// The guest libraries are Android/System V AMD64 ELF objects; the host is
// Windows/Microsoft x64. The two ABIs disagree about the vector registers:
//
//   Microsoft x64 : xmm0-xmm5 volatile, xmm6-xmm15 NON-VOLATILE (callee-saved)
//   System V AMD64: xmm0-xmm15 ALL volatile. SysV has no callee-saved xmm.
//
// A guest function is therefore free to destroy xmm6-xmm15, while a Win64
// caller was compiled on the assumption that they survive. If the guest
// pointer carries the HOST ABI, the compiler keeps live values in xmm6-xmm15
// across the call and the guest silently destroys them. The integer argument
// registers differ too (RCX/RDX/R8/R9 vs RDI/RSI/RDX/RCX), so the guest also
// receives the wrong arguments.
//
// ---------------------------------------------------------------------------
// The preferred fix: type the pointer with the guest's ABI
// ---------------------------------------------------------------------------
//   using guest_fn_t = void (MCPELAUNCHER_GUEST_ABI *)(int, char**, char**);
//   guest_fn_t fn = reinterpret_cast<guest_fn_t>(address);
//   fn(argc, argv, envp);
//
// The compiler then knows the callee clobbers xmm0-xmm15 and spills/reloads
// the registers around the call, and passes the arguments in SysV registers.
//
// ---------------------------------------------------------------------------
// The fallback: this guard
// ---------------------------------------------------------------------------
// Use the guard only where the pointer's type cannot be changed (it comes
// from an external header, or the call goes through a generic dispatch).
//
// IMPORTANT: the guard's inline asm MUST declare xmm6-xmm15 as clobbered.
// A "pure" save/restore that does not declare them is NOT sufficient, and
// the reason is worth stating precisely:
//
//   * The save happens at the top of the guard's scope and the restore at
//     the bottom, but the compiler is free to place the restore LATE --
//     after the values have already been used.
//
// The measurement in emulator-dev/helix-workspace/sse_guard/ shows exactly
// that in the generated code:
//
//     movdqu xmm9, [literal]      ; host value in a callee-saved xmm
//     movdqu [rsp+0x20], xmm6      ; guard SAVE
//     call rax                     ; the guest call
//     pcmpeqb xmm9, [const]        ; <-- the value is used HERE ...
//     movdqu xmm6, [rsp+0x20]      ; ... and only restored HERE
//
// Declaring the clobbers removes the problem at the root: the compiler must
// keep anything it would have held in xmm6-xmm15 in memory instead, because
// it now has to assume the guard destroys them.
//
// Measured behaviour (10 rounds x 4 live values, sse_guard_probe):
//
//   plain Win64 pointer                    BROKEN  (0/10 rounds clean)
//   sysv_abi-typed pointer                 SAFE    (10/10)
//   plain pointer + pure save/restore      BROKEN  (0/10)
//   plain pointer + save/restore+clobbers  SAFE    (10/10)

#if defined(_WIN32) && (defined(__clang__) || defined(__GNUC__))
#define MCPELAUNCHER_GUEST_ABI __attribute__((sysv_abi))
#else
#define MCPELAUNCHER_GUEST_ABI
#endif

namespace mcpelauncher {

// Saves xmm6-xmm15 on construction and restores them on destruction.
//
// The registers are declared as clobbered, so the compiler spills anything it
// would otherwise keep in them across the guard's scope. That is what makes
// the guard correct -- see the note above.
//
// The guard is deliberately NOT copyable and has no user-declared copy
// semantics: a copy would restore stale register contents.
class GuestSseGuard {
public:
    GuestSseGuard() {
        __asm__ volatile(
            "movdqu %%xmm6,  %0\n\t"
            "movdqu %%xmm7,  %1\n\t"
            "movdqu %%xmm8,  %2\n\t"
            "movdqu %%xmm9,  %3\n\t"
            "movdqu %%xmm10, %4\n\t"
            "movdqu %%xmm11, %5\n\t"
            "movdqu %%xmm12, %6\n\t"
            "movdqu %%xmm13, %7\n\t"
            "movdqu %%xmm14, %8\n\t"
            "movdqu %%xmm15, %9\n\t"
            : "=m"(saved_[0]), "=m"(saved_[1]), "=m"(saved_[2]), "=m"(saved_[3]),
              "=m"(saved_[4]), "=m"(saved_[5]), "=m"(saved_[6]), "=m"(saved_[7]),
              "=m"(saved_[8]), "=m"(saved_[9])
            :
            : "memory", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11",
              "xmm12", "xmm13", "xmm14", "xmm15");
    }

    ~GuestSseGuard() {
        __asm__ volatile(
            "movdqu %0, %%xmm6\n\t"
            "movdqu %1, %%xmm7\n\t"
            "movdqu %2, %%xmm8\n\t"
            "movdqu %3, %%xmm9\n\t"
            "movdqu %4, %%xmm10\n\t"
            "movdqu %5, %%xmm11\n\t"
            "movdqu %6, %%xmm12\n\t"
            "movdqu %7, %%xmm13\n\t"
            "movdqu %8, %%xmm14\n\t"
            "movdqu %9, %%xmm15\n\t"
            :
            : "m"(saved_[0]), "m"(saved_[1]), "m"(saved_[2]), "m"(saved_[3]),
              "m"(saved_[4]), "m"(saved_[5]), "m"(saved_[6]), "m"(saved_[7]),
              "m"(saved_[8]), "m"(saved_[9])
            : "memory", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11",
              "xmm12", "xmm13", "xmm14", "xmm15");
    }

    GuestSseGuard(const GuestSseGuard&) = delete;
    GuestSseGuard& operator=(const GuestSseGuard&) = delete;

private:
    alignas(16) unsigned char saved_[10][16];
};

}  // namespace mcpelauncher
