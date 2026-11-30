cmake_minimum_required (VERSION 2.6...4.0.0)

project(mcpelauncher-core LANGUAGES CXX)

if (NOT APPLE)
    find_package(PNG)
endif()

add_library(mcpelauncher-core include/mcpelauncher/hook.h include/mcpelauncher/mod_loader.h include/mcpelauncher/hybris_utils.h include/mcpelauncher/patch_utils.h include/mcpelauncher/crash_handler.h include/mcpelauncher/minecraft_utils.h src/hook.cpp src/mod_loader.cpp src/hybris_utils.cpp src/hybris_android_log_hook.cpp src/crash_handler.cpp src/patch_utils.cpp src/minecraft_utils.cpp src/guest_abi.cpp include/mcpelauncher/minecraft_version.h include/mcpelauncher/guest_abi.h src/minecraft_version.cpp include/mcpelauncher/fmod_utils.h src/fmod_utils.cpp)
target_include_directories(mcpelauncher-core PUBLIC include/)
target_link_libraries(mcpelauncher-core PUBLIC mcpelauncher-common logger linker libc-shim minecraft-imported-symbols file-util jnivm ${CMAKE_DL_LIBS})
# Not working
#target_link_libraries(mcpelauncher-core PRIVATE linker_private)
#workaround
target_include_directories(mcpelauncher-core PRIVATE ../mcpelauncher-linker/ ../mcpelauncher-linker/include ../mcpelauncher-linker/core/base/include ../mcpelauncher-linker/core/liblog/include ../mcpelauncher-linker/core/libcutils/include)
target_compile_definitions(mcpelauncher-core PRIVATE PATH_MAX=256 _GNU_SOURCE)
target_compile_options(mcpelauncher-core PRIVATE -include compat.h)
if (APPLE)
    target_link_libraries(mcpelauncher-core PRIVATE osx-elf-header)
endif()
if (FREEBSD)
    target_link_libraries(mcpelauncher-core PRIVATE execinfo)
endif()

if (IS_ARMHF_BUILD AND NOT IS_64BIT)
    target_compile_definitions(mcpelauncher-core PRIVATE USE_BIONIC_LIBC)
endif()

if (WIN32)
    # SysV shims for the OS libm (see src/win32_os_shims.cpp). The file
    # needs the SysV x87 80-bit long double so the `l` math family matches
    # the guest ABI; everything else in the target keeps the platform
    # default (long double == double on Win64). libz comes from libc-shim's
    # win32/libz_shim.cpp instead.
    target_sources(mcpelauncher-core PRIVATE src/win32_os_shims.cpp)
    set_source_files_properties(src/win32_os_shims.cpp PROPERTIES COMPILE_OPTIONS "-mlong-double-80")
endif()

if (PNG_FOUND)
    target_compile_definitions(mcpelauncher-core PRIVATE HAS_LIBPNG)
    target_include_directories(mcpelauncher-core PRIVATE ${PNG_INCLUDE_DIRS})
    target_link_libraries(mcpelauncher-core PRIVATE ${PNG_LIBRARIES})
endif()
