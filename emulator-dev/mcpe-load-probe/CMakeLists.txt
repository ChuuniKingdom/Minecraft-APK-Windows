cmake_minimum_required(VERSION 3.15)
project(MCEmulatorMcpeLoadProbe C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ALPHA's Stage 5 core lane: dry-run loader for the real game ELFs.
# Same superproject composition as the stage4 rig (T81bd's), but a separate
# target tree so the two never edit each other's build files.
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

# setupHybris -> hookAndroidLog finds bridge.so beside the executable (with
# data/CWD fallbacks), so this tree cross-emits the stage4 fixture (shared source,
# emitted independently to keep the build trees decoupled).
set(SONAMES liblog.so;libmcpelauncher_mod.so;libc.so)
foreach(SONAME ${SONAMES})
    set(DUMMY ${CMAKE_CURRENT_BINARY_DIR}/dummy-${SONAME})
    add_custom_command(
        OUTPUT ${DUMMY}
        COMMAND ${CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
                -fPIC -shared -fuse-ld=lld -Wl,-soname,${SONAME}
                -o ${DUMMY} ${CMAKE_CURRENT_LIST_DIR}/../stage4/dummy-soname.c
        DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../stage4/dummy-soname.c
        COMMENT "Cross-emitting dummy ${SONAME} (DT_NEEDED marker only)"
    )
    list(APPEND DUMMIES ${DUMMY})
endforeach()
add_custom_target(mcpeprobedummies ALL DEPENDS ${DUMMIES})

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/bridge.so
    COMMAND ${CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
            -ffreestanding -fno-builtin -fno-stack-protector -O2 -fPIC -shared
            -fuse-ld=lld -Wl,-soname,bridge.so
            -Wl,--no-as-needed
            -Wl,dummy-liblog.so -Wl,dummy-libmcpelauncher_mod.so
            -I ${CMAKE_CURRENT_LIST_DIR}/../jnivm/include
            -o ${CMAKE_CURRENT_BINARY_DIR}/bridge.so
            ${CMAKE_CURRENT_LIST_DIR}/../stage4/bridge.c
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../stage4/bridge.c ${DUMMIES}
    COMMENT "Cross-emitting the SysV variadic bridge.so"
)
add_custom_target(mcpeprobebridgeso ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/bridge.so)

# printf/scanf and their variants also need a guest SysV va_list walker. Keep
# this beside mcpeprobe.exe; setupHybris loads bridge.so first and then looks
# for bridge-libc.so in the same runtime directory.
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/bridge-libc.so
    COMMAND ${CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
            -ffreestanding -fno-builtin -fno-stack-protector -O2 -fPIC -shared
            -fuse-ld=lld -Wl,-soname,bridge-libc.so -Wl,--no-as-needed
            -I ${CMAKE_CURRENT_LIST_DIR}/../libc-shim/win32
            -Wl,${CMAKE_CURRENT_BINARY_DIR}/dummy-libc.so
            -o ${CMAKE_CURRENT_BINARY_DIR}/bridge-libc.so
            ${CMAKE_CURRENT_LIST_DIR}/../libc-shim/win32/bridge-libc.c
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../libc-shim/win32/bridge-libc.c
            ${CMAKE_CURRENT_BINARY_DIR}/dummy-libc.so
    COMMENT "Cross-emitting the SysV variadic bridge-libc.so"
)
add_custom_target(mcpeprobebridgelibc ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/bridge-libc.so)

add_executable(mcpeprobe mcpeprobe.cpp)
add_dependencies(mcpeprobe mcpeprobebridgeso mcpeprobebridgelibc)
target_include_directories(mcpeprobe PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../stage1/compat-include)
target_link_libraries(mcpeprobe PRIVATE mcpelauncher-core shell32)
