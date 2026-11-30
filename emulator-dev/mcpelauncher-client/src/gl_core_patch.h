#pragma once

#include <cstddef>
#include <unordered_map>
#include <string>
#include "guest_abi.h"

class GLCorePatch {
private:
    static bool enabled;
    static std::unordered_map<unsigned int, unsigned int> vaoMap;
    static std::pair<int, unsigned int> buffers[2];

    static void (*glGenVertexArrays)(int n, unsigned int *arrays);
    static void (*glBindVertexArray)(unsigned int array);

    static void (*glShaderSource_orig)(unsigned int shader, unsigned int count, const char **string, int *length);
    static void MCPE_CLIENT_GUEST_ABI glShaderSource(unsigned int shader, unsigned int count, const char **string, int *length);

    static void (*glLinkProgram_orig)(unsigned int program);
    static void MCPE_CLIENT_GUEST_ABI glLinkProgram(unsigned int program);

    static void (*glUseProgram_orig)(unsigned int program);
    static void MCPE_CLIENT_GUEST_ABI glUseProgram(unsigned int program);

    static void (*glBindBuffer_orig)(int target, unsigned int buffer);
    static void MCPE_CLIENT_GUEST_ABI glBindBuffer(int target, unsigned int buffer);

public:
    static void install(void *handle);

    static void installGL(std::unordered_map<std::string, void *> &overrides, void *(*resolver)(const char *));

    static bool mustUseDesktopGL();
};
