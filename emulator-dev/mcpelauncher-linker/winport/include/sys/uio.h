// sys/uio.h for the Windows build: the wp_iovec type and the writev rename
// already live in the winport shim, which is force-included into every TU.
#pragma once

#include "../../winport_shim.h"
