#pragma once

// ARGENT-69 2026-12-04
//
// The port does not interpret the guest's Java code, so the natives that move
// the file the user picked (the custom skin import) are answered by the host.
//
// Both the guest's own file APIs and the host have to agree on where a file
// is: the guest names a file in its own storage
// ("/data/data/com.mojang.minecraftpe/files/custom.png"), while the user
// picked a file on the PC ("C:\Users\me\skin.png").  One rule maps both onto
// the host path that stands for them, and that rule is the rewrite table the
// libc-shim installs for the guest.
//
// The helpers live in their own file so that they can be tested without the
// whole client: see emulator-dev/tools/picked_file_copy_probe.cpp.

#include <string>

namespace picked_file {

// Maps a path the guest names onto the host path that stands for it.  A path
// that matches no entry of the rewrite table is returned unchanged.
std::string guest_path_to_host_path(const std::string& path);

// Copies a file byte for byte.  The directory that holds the destination is
// created when it is missing: the guest names a file in its own storage and
// that directory does not exist yet on a fresh install.
// Returns false when the source cannot be read or the destination cannot be
// written.
bool copy_file_bytes(const std::string& from, const std::string& to);

}  // namespace picked_file
