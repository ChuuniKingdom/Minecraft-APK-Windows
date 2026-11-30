#pragma once

namespace fake_egl {

// Convert one raw host GL pointer into the ABI expected by Android guest code.
// Returns nullptr for unavailable functions and for unknown signatures on Win64.
void *resolveGuestGLSymbol(const char *name, void *host);

}
