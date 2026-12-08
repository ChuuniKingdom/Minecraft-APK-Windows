// sys/mman.h for the Windows build: glibc has it, mingw-w64 does not.
// All needed declarations and constants live in the winport shim, which is
// force-included into every TU already.
#pragma once
#include "../../winport_shim.h"
