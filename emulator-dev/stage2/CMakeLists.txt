cmake_minimum_required(VERSION 3.15)
project(MCEmulatorStage2 C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-linker mcpelauncher-linker)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../libc-shim libc-shim)

find_file(CLANG_EXE clang.exe PATHS C:/msys64/clang64/bin ENV CLANG64_ROOT)
if(NOT CLANG_EXE)
    message(FATAL_ERROR "clang.exe not found - install MSYS2 CLANG64")
endif()

# An empty ELF with soname libc.so is only used at cross-link time so test.so
# gets a DT_NEEDED "libc.so" entry. At runtime the linker matches that name to
# the Windows libc-shim virtual library and never opens this file.
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/liblibc.so
    COMMAND ${CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
            -fPIC -shared -fuse-ld=lld -Wl,-soname,libc.so
            -o ${CMAKE_CURRENT_BINARY_DIR}/liblibc.so
            ${CMAKE_CURRENT_LIST_DIR}/dummy-libc.c
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/dummy-libc.c
    COMMENT "Cross-emitting dummy libc.so (DT_NEEDED marker only)"
)

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/test.so
    COMMAND ${CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
            -ffreestanding -fno-builtin -fno-stack-protector -O2 -fPIC -shared
            -fuse-ld=lld -Wl,-soname,test.so
            -Wl,--no-as-needed -Wl,liblibc.so
            -o ${CMAKE_CURRENT_BINARY_DIR}/test.so
            ${CMAKE_CURRENT_LIST_DIR}/testlib.c
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/testlib.c ${CMAKE_CURRENT_BINARY_DIR}/liblibc.so
    COMMENT "Cross-emitting Stage 2A Android-ABI test.so"
)
add_custom_target(stage2testso ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/test.so)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/probe-data.txt "MCEngine stage2")

add_executable(stage2 harness.cpp)
add_dependencies(stage2 stage2testso)
target_include_directories(stage2 PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../stage1/compat-include)
target_link_libraries(stage2 PRIVATE linker libc-shim shell32)
