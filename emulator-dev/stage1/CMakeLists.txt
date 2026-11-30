# MCEmulator Stage 1 - superproject
# Builds the mcpelauncher ELF linker (with the Windows winport backend) plus a
# harness that loads a test Android ELF .so and calls functions in it.
cmake_minimum_required(VERSION 3.15)
project(MCEmulatorStage1 C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-linker mcpelauncher-linker)

# test.so is cross-emitted as an x86_64 Linux ELF using the same clang.
find_file(CLANG_EXE clang.exe PATHS C:/msys64/clang64/bin ENV CLANG64_ROOT)
if(NOT CLANG_EXE)
    message(FATAL_ERROR "clang.exe not found - install MSYS2 CLANG64 (see Stage1-Build.ps1)")
endif()
message(STATUS "clang for test.so: ${CLANG_EXE}")

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/test.so
    COMMAND ${CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
            -fPIC -shared -fuse-ld=lld -Wl,-soname,test.so
            -o ${CMAKE_CURRENT_BINARY_DIR}/test.so
            ${CMAKE_CURRENT_LIST_DIR}/testlib.c
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/testlib.c
    COMMENT "Cross-emitting test.so (x86_64 Linux ELF)"
)
add_custom_target(testso ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/test.so)

add_executable(stage1 harness.cpp)
add_dependencies(stage1 testso)
# our dlfcn.h stub wins over any system one
target_include_directories(stage1 PRIVATE ${CMAKE_CURRENT_LIST_DIR}/compat-include)
# shell32: CommandLineToArgvW (wide argv -> UTF-8 path for the winport layer)
target_link_libraries(stage1 PRIVATE linker shell32)
