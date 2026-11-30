// sys/un.h for the Windows build of the mcpelauncher ELF linker.
// sockaddr_un layout only; UNIX domain sockets are not implemented here.
#pragma once

#include "socket.h"

#define UNIX_PATH_MAX 108

struct sockaddr_un {
    sa_family_t sun_family;
    char        sun_path[UNIX_PATH_MAX];
};
