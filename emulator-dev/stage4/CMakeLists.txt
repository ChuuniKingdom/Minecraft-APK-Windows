cmake_minimum_required(VERSION 3.15)
project(MCEmulatorStage4 C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Full runtime stack: linker + libc-shim + jnivm (stages 1-3) plus the
# launcher core and its host-side dependencies (stage 4).
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-linker mcpelauncher-linker)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../libc-shim libc-shim)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../jnivm jnivm-build)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../logger logger)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../file-util file-util)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-common mcpelauncher-common)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../minecraft-imported-symbols minecraft-imported-symbols)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-core mcpelauncher-core)

find_file(CLANG_EXE clang.exe PATHS C:/msys64/clang64/bin ENV CLANG64_ROOT)
if(NOT CLANG_EXE)
    message(FATAL_ERROR "clang.exe not found - install MSYS2 CLANG64")
endif()

# Dummy ELFs carrying the sonames that the bridge and probe ELFs need as
# DT_NEEDED markers - virtual-library symbol resolution matches DT_NEEDED
# sonames only (Stage 2 lesson), so the dummies are explicit link inputs.
set(SONAMES liblog.so;libmcpelauncher_mod.so;libc.so;libm.so;libz.so)
foreach(SONAME ${SONAMES})
    set(DUMMY ${CMAKE_CURRENT_BINARY_DIR}/dummy-${SONAME})
    add_custom_command(
        OUTPUT ${DUMMY}
        COMMAND ${CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
                -fPIC -shared -fuse-ld=lld -Wl,-soname,${SONAME}
                -o ${DUMMY} ${CMAKE_CURRENT_LIST_DIR}/dummy-soname.c
        DEPENDS ${CMAKE_CURRENT_LIST_DIR}/dummy-soname.c
        COMMENT "Cross-emitting dummy ${SONAME} (DT_NEEDED marker only)"
    )
    list(APPEND DUMMIES ${DUMMY})
endforeach()
add_custom_target(stage4dummies ALL DEPENDS ${DUMMIES})

# SysV variadic bridge (Stage 4): real SysV va_start only compiles with a
# Linux target, so the launcher's variadic entry points that guests call
# (__android_log_print, __android_log_assert, mcpelauncher_log) live in this
# guest ELF and forward to the non-variadic SysV shims resolved from the
# liblog.so / libmcpelauncher_mod.so virtual libraries. The Stage 3B JNI
# forwarders ride along unchanged.
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/bridge.so
    COMMAND ${CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
            -ffreestanding -fno-builtin -fno-stack-protector -O2 -fPIC -shared
            -fuse-ld=lld -Wl,-soname,bridge.so
            -Wl,--no-as-needed
            -Wl,dummy-liblog.so -Wl,dummy-libmcpelauncher_mod.so
            -I ${CMAKE_CURRENT_LIST_DIR}/../jnivm/include
            -o ${CMAKE_CURRENT_BINARY_DIR}/bridge.so
            ${CMAKE_CURRENT_LIST_DIR}/bridge.c
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/bridge.c ${DUMMIES}
    COMMENT "Cross-emitting Stage 4 SysV variadic bridge.so"
)
add_custom_target(stage4bridgeso ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/bridge.so)

# Android-ABI probe ELF: calls the variadic launcher entry points exactly the
# way libminecraftpe.so and mods do. The zlib/math probes additionally exercise
# the libz.so / libm.so virtual libraries registered by HybrisUtils (DT_NEEDED
# libc.so covers the probe's own memset/memcmp references).
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/test.so
    COMMAND ${CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
            -ffreestanding -fno-builtin -fno-stack-protector -O2 -fPIC -shared
            -fuse-ld=lld -Wl,-soname,test.so
            -Wl,--no-as-needed
            -Wl,dummy-liblog.so -Wl,dummy-libmcpelauncher_mod.so
            -Wl,dummy-libc.so -Wl,dummy-libm.so -Wl,dummy-libz.so
            -I ${CMAKE_CURRENT_LIST_DIR}/../jnivm/include
            -o ${CMAKE_CURRENT_BINARY_DIR}/test.so
            ${CMAKE_CURRENT_LIST_DIR}/testlib.c
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/testlib.c ${DUMMIES}
    COMMENT "Cross-emitting Stage 4 Android-ABI probe test.so"
)
add_custom_target(stage4testso ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/test.so)

add_executable(stage4 harness.cpp)
add_dependencies(stage4 stage4testso stage4bridgeso)
target_include_directories(stage4 PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../stage1/compat-include)
target_link_libraries(stage4 PRIVATE mcpelauncher-core shell32)
