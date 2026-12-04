// dump_shim_symbols.cpp
//
// Prints every symbol name the production shim registers, in registration
// order, by calling shim::get_shimmed_symbols() from the real runtime.cpp
// object (no stubs - the full archive links in).  This is the exact table
// the guest's dynamic linker resolves against, so it is the authoritative
// "what the port provides" side of the import census.
//
// Build (from emulator-dev):
//   /c/msys64/clang64/bin/clang++ -std=c++17 -I libc-shim/include -I libc-shim/win32 \
//       tools/dump_shim_symbols.cpp build-stage5/libc-shim/liblibc-shim.a \
//       -lpthread -lbcrypt -lws2_32 -lz \
//       -o build-stage5/dump_shim_symbols.exe
// Run:
//   PATH=/c/msys64/clang64/bin:$PATH ./build-stage5/dump_shim_symbols.exe > symbols.txt

#include "abi.h"

#include <cstdio>

int main() {
    for (const shim::shimmed_symbol& s : shim::get_shimmed_symbols()) {
        if (s.name != nullptr)
            std::printf("%s\n", s.name);
    }
    return 0;
}
