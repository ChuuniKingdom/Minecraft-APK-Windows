# MCEmulator Stage 5 - mcpelauncher-client + game-window on Windows (BETA)
# DRAFT: refine target names/paths after emulator-dev\external\ is populated
#   (tools\beta-fetch-externals.ps1). Extends the stage4 superproject stack.
cmake_minimum_required(VERSION 3.15)
project(MCEmulatorStage5 C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- Stage 1-4 runtime stack (identical to stage4\CMakeLists.txt) ----
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-linker mcpelauncher-linker)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../libc-shim libc-shim)
# ARGENT 2026-12-02: the logger has to be added BEFORE jnivm.  jnivm's own
# CMakeLists only wires HAVE_LOGGER + the logger library when the `logger`
# target already exists (`if(TARGET logger)`); adding logger afterwards left
# jnivm on its plain-printf fallback, which is block-buffered and loses the
# last lines of a run.  The logger target itself has no dependencies, so
# moving it up is safe.
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../logger logger)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../jnivm jnivm-build)
# ARGENT 2026-12-02: temporary sign-in measurement - jnivm's FindClass /
# unresolved-symbol trace (the fix23 faillog) without editing jnivm sources.
# NOTE: the trace code lives in the `jnivm` library itself
# (src/jnivm/internal/method.cpp, internal/findclass.cpp, vm.cpp) - NOT in the
# `baron` target, which is a single file (src/baron/jvm.cpp) with no JNI_TRACE
# blocks.  Defining JNI_TRACE on `baron` therefore produced no trace output at
# all, which made an earlier "JNIVM unresolved 0 lines" measurement worthless.
target_compile_definitions(jnivm PRIVATE JNI_TRACE)
# jnivm's `baron` target (its combined baron/fake-jni flavor, what the client's
# <baron/baron.h> + <fake-jni/*.h> resolve against) sets no PUBLIC includes, so
# point it at jnivm's header dir. NOTE: the standalone baron/ and fake-jni/
# repos in the tree define the SAME target names - never add them here
# (stage4 also builds from jnivm alone).
target_include_directories(baron PUBLIC ${CMAKE_CURRENT_LIST_DIR}/../jnivm/include)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/base64 base64)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/rapidxml rapidxml)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../file-util file-util)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-common mcpelauncher-common)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../minecraft-imported-symbols minecraft-imported-symbols)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-core mcpelauncher-core)

# ---- client-side support from the tree ----
# (baron comes from jnivm's own `baron` target - see note above)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-apkinfo apkinfo)

# ---- windowing ----
set(GAMEWINDOW_SYSTEM GLFW CACHE STRING "" FORCE)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../game-window gamewindow)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/glfw glfw-build)
# game-window links plain "glfw3"; upstream CMake exports "glfw" (+ alias on some versions)
if(NOT TARGET glfw3)
    add_library(glfw3 ALIAS glfw)
endif()

# ---- fetched client dependencies (minecraft-linux submodules) ----
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/android-support-headers android-support-headers)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/argparser argparser)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/properties-parser properties-parser)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/axml-parser axml-parser)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/filepicker filepicker)

# ---- audio (guest libfmod.so output via SDL3) ----
set(USE_SDL3_AUDIO ON CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/sdl3 sdl3)

# ---- MSA stack dependencies (for Xbox Live sign-in) ----
# msa library only (no daemon - we'll implement Windows-compatible auth in client)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/nlohmann-json nlohmann-json)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/msa msa)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../external/cll-telemetry cll-telemetry)
# simpleipc, daemon-utils, msa-daemon, msa-daemon-client are Unix-only - not built on Windows

# ---- lite-build switches (BETA patch series; flip OFF when ports mature) ----
set(MCPELAUNCHER_NO_XBOXLIVE OFF CACHE BOOL "" FORCE)
set(MCPELAUNCHER_NO_DAEMON  ON CACHE BOOL "" FORCE)
set(XAL_WEBVIEW_USE_QT      OFF CACHE BOOL "" FORCE)
# The web view implementation is picked by the factory in this order:
# QT -> CLI -> WIN32.  The CLI variant prints the sign-in URL to stdout and
# reads the final URL back from stdin, which does not work for a release
# build that is started from a .bat file without a console.  Windows has the
# native implementation instead (system browser + a paste dialog), so the CLI
# variant is only forced on the platforms that have no better option.
if (WIN32)
    set(XAL_WEBVIEW_USE_CLI    OFF CACHE BOOL "" FORCE)
    set(XAL_WEBVIEW_USE_WIN32  ON  CACHE BOOL "" FORCE)
    # ARGENT 2026-12-04: when the WebView2 SDK is fetched (tools/beta-fetch-externals.ps1),
    # the sign-in page is embedded in an app-owned window (the flow a normal
    # APK has). WIN32 stays ON as the compile-time base for the run-time
    # fallback (a machine without the WebView2 runtime signs in through its
    # browser); the factory prefers WEBVIEW2 when both are compiled in.
    if (EXISTS "${CMAKE_CURRENT_LIST_DIR}/../external/webview2-sdk/include/WebView2.h")
        set(XAL_WEBVIEW_USE_WEBVIEW2 ON CACHE BOOL "" FORCE)
    endif()
else()
    set(XAL_WEBVIEW_USE_CLI    ON  CACHE BOOL "" FORCE)
endif()
set(ENABLE_ERROR_WINDOW     OFF CACHE BOOL "" FORCE)
# OpenSSL is wired now (msys2 clang64 libssl.a/libcrypto.a; msa already links it).
# jni_support.cpp guards Ecdsa/EcdsaPublicKey/ShaHasher with the same define -
# with OFF they register the guest XAL crypto surface (com/microsoft/xal/crypto/*).
set(NO_OPENSSL OFF CACHE BOOL "" FORCE)

# mcpelauncher-client\CMakeLists.txt calls git_commit_hash() from the upstream
# manifest's cmake modules; provide a minimal stand-in for this standalone build.
# build_info.h.in consumes BOTH hashes (main.cpp:215 prints them).
function(git_commit_hash dir out_var)
    set(${out_var} "stage5-local" PARENT_SCOPE)
endfunction()
set(MANIFEST_GIT_COMMIT_HASH "stage5-local")

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../mcpelauncher-client client)

# The real client changes CWD to the game directory, so a top-level build-tree
# bridge is not a runtime deployment. Cross-emit both SysV variadic bridges and
# copy them beside the client after every build; the core loader checks appDir
# explicitly before the game-data and CWD fallbacks.
find_file(STAGE5_CLANG_EXE clang.exe PATHS C:/msys64/clang64/bin ENV CLANG64_ROOT)
if(NOT STAGE5_CLANG_EXE)
    message(FATAL_ERROR "clang.exe not found - install MSYS2 CLANG64")
endif()

set(STAGE5_SONAMES liblog.so;libmcpelauncher_mod.so;libc.so)
foreach(STAGE5_SONAME ${STAGE5_SONAMES})
    set(STAGE5_DUMMY ${CMAKE_CURRENT_BINARY_DIR}/dummy-${STAGE5_SONAME})
    add_custom_command(
        OUTPUT ${STAGE5_DUMMY}
        COMMAND ${STAGE5_CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
                -fPIC -shared -fuse-ld=lld -Wl,-soname,${STAGE5_SONAME}
                -o ${STAGE5_DUMMY}
                ${CMAKE_CURRENT_LIST_DIR}/../stage4/dummy-soname.c
        DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../stage4/dummy-soname.c
        COMMENT "Cross-emitting Stage 5 dummy ${STAGE5_SONAME}"
    )
    list(APPEND STAGE5_DUMMIES ${STAGE5_DUMMY})
endforeach()

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/bridge.so
    COMMAND ${STAGE5_CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
            -ffreestanding -fno-builtin -fno-stack-protector -O2 -fPIC -shared
            -fuse-ld=lld -Wl,-soname,bridge.so -Wl,--no-as-needed
            -Wl,${CMAKE_CURRENT_BINARY_DIR}/dummy-liblog.so
            -Wl,${CMAKE_CURRENT_BINARY_DIR}/dummy-libmcpelauncher_mod.so
            -I ${CMAKE_CURRENT_LIST_DIR}/../jnivm/include
            -o ${CMAKE_CURRENT_BINARY_DIR}/bridge.so
            ${CMAKE_CURRENT_LIST_DIR}/../stage4/bridge.c
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../stage4/bridge.c ${STAGE5_DUMMIES}
    COMMENT "Cross-emitting Stage 5 SysV launcher bridge.so"
)

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/bridge-libc.so
    COMMAND ${STAGE5_CLANG_EXE} -target x86_64-unknown-linux-gnu -nostdlib
            -ffreestanding -fno-builtin -fno-stack-protector -O2 -fPIC -shared
            -fuse-ld=lld -Wl,-soname,bridge-libc.so -Wl,--no-as-needed
            -I ${CMAKE_CURRENT_LIST_DIR}/../libc-shim/win32
            -Wl,${CMAKE_CURRENT_BINARY_DIR}/dummy-libc.so
            -o ${CMAKE_CURRENT_BINARY_DIR}/bridge-libc.so
            ${CMAKE_CURRENT_LIST_DIR}/../libc-shim/win32/bridge-libc.c
    DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../libc-shim/win32/bridge-libc.c
            ${CMAKE_CURRENT_BINARY_DIR}/dummy-libc.so
    COMMENT "Cross-emitting Stage 5 SysV libc bridge-libc.so"
)

add_custom_target(stage5guestbridges ALL
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/bridge.so
            ${CMAKE_CURRENT_BINARY_DIR}/bridge-libc.so)
add_dependencies(mcpelauncher-client stage5guestbridges)

# A separate ALL target also refreshes the deployed copies when only a bridge
# source changes and the client executable itself does not need to be relinked.
add_custom_target(stage5runtimebridges ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_BINARY_DIR}/bridge.so
            $<TARGET_FILE_DIR:mcpelauncher-client>/bridge.so
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_BINARY_DIR}/bridge-libc.so
            $<TARGET_FILE_DIR:mcpelauncher-client>/bridge-libc.so
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/bridge.so
            ${CMAKE_CURRENT_BINARY_DIR}/bridge-libc.so
    COMMENT "Deploying both guest bridges beside mcpelauncher-client"
)
add_dependencies(stage5runtimebridges mcpelauncher-client)
