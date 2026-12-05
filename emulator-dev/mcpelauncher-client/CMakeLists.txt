cmake_minimum_required (VERSION 2.6...4.0.0)

project(mcpelauncher-client LANGUAGES CXX ASM)

find_package(CURL REQUIRED)

git_commit_hash(${CMAKE_CURRENT_SOURCE_DIR} CLIENT_GIT_COMMIT_HASH)
configure_file(src/build_info.h.in ${CMAKE_CURRENT_BINARY_DIR}/build_info/build_info.h)

option(MCPELAUNCHER_NO_XBOXLIVE "build without the Xbox Live / MSA / telemetry chain (offline launch)" OFF)
option(MCPELAUNCHER_NO_DAEMON "build without simpleipc/daemon-utils (file import RPC)" OFF)

set(CLIENT_SOURCES src/main.cpp src/main.h src/glad.c src/guest_gl.cpp src/guest_gl.h src/window_callbacks.cpp src/window_callbacks.h src/splitscreen_patch.cpp src/splitscreen_patch.h src/strafe_sprint_patch.cpp src/strafe_sprint_patch.h src/fake_swappygl.cpp src/fake_swappygl.h src/gl_core_patch.cpp src/gl_core_patch.h src/hbui_patch.cpp src/hbui_patch.h src/utf8_util.h src/shader_error_patch.cpp src/shader_error_patch.h src/jni/jni_descriptors.cpp src/jni/java_types.h src/jni/main_activity.cpp src/jni/main_activity.h src/jni/picked_file.cpp src/jni/picked_file.h src/jni/asset_manager.cpp src/jni/asset_manager.h src/jni/playfab.cpp src/jni/playfab.h src/jni/store.cpp src/jni/store.h src/jni/cert_manager.cpp src/jni/cert_manager.h src/jni/http_stub.cpp src/jni/http_stub.h src/jni/package_source.cpp src/jni/package_source.h src/jni/jni_support.h src/jni/jni_support.cpp src/jni/fmod.h src/jni/fmod.cpp src/fake_looper.cpp src/fake_looper.h src/fake_window.cpp src/fake_window.h src/fake_assetmanager.cpp src/fake_assetmanager.h src/fake_egl.cpp src/fake_egl.h src/fake_inputqueue.cpp src/fake_inputqueue.h src/symbols.cpp src/symbols.h src/text_input_handler.cpp src/text_input_handler.h src/core_patches.cpp src/core_patches.h  src/thread_mover.cpp src/thread_mover.h src/crash_trace.cpp src/jni/lib_http_client.cpp src/jni/lib_http_client.h src/jni/lib_http_client_websocket.cpp src/jni/lib_http_client_websocket.h src/jni/accounts.cpp src/jni/accounts.h src/jni/arrays.cpp src/jni/arrays.h src/jni/jbase64.cpp src/jni/jbase64.h src/jni/locale.cpp src/jni/locale.h src/jni/securerandom.cpp src/jni/securerandom.h src/jni/signature.cpp src/jni/signature.h src/jni/jkeyfactory.cpp src/jni/jkeyfactory.h src/jni/uuid.cpp src/jni/uuid.h src/jni/webview.cpp src/jni/webview.h src/util.cpp src/util.h src/utf8_path.h src/xal_webview_factory.cpp src/xal_webview_factory.h src/xal_webview.h src/xal_redirect.cpp src/xal_redirect.h src/settings.cpp src/settings.h )
if(NOT MCPELAUNCHER_NO_XBOXLIVE)
    list(APPEND CLIENT_SOURCES src/xbox_live_helper.cpp src/xbox_live_helper.h src/cll_upload_auth_step.cpp src/cll_upload_auth_step.h src/jni/xbox_live.cpp src/jni/xbox_live.h)
    if(MCPELAUNCHER_NO_DAEMON)
        # Windows: use msa library directly, no daemon
        list(APPEND CLIENT_SOURCES src/xbox_live_helper_win32.cpp src/xbox_live_helper_win32.h)
    endif()
endif()
add_executable(mcpelauncher-client ${CLIENT_SOURCES})
if(MCPELAUNCHER_NO_XBOXLIVE)
    target_compile_definitions(mcpelauncher-client PRIVATE MCPELAUNCHER_NO_XBOXLIVE)
endif()
if(MCPELAUNCHER_NO_DAEMON)
    target_compile_definitions(mcpelauncher-client PRIVATE MCPELAUNCHER_NO_DAEMON)
endif()
target_link_libraries(mcpelauncher-client logger properties-parser mcpelauncher-core gamewindow filepicker argparser baron android-support-headers libc-shim mcpelauncher-apkinfo ${CURL_LIBRARIES})
if(NOT MCPELAUNCHER_NO_XBOXLIVE)
    if(MCPELAUNCHER_NO_DAEMON)
        # Windows: link against msa library directly
        target_link_libraries(mcpelauncher-client msa cll-telemetry)
    else()
        target_link_libraries(mcpelauncher-client msa-daemon-client cll-telemetry)
    endif()
endif()
if(NOT MCPELAUNCHER_NO_DAEMON)
    target_link_libraries(mcpelauncher-client daemon-server-utils)
endif()
# T81bd 2026-11-29: src/ must always be on the include path (jni_support.cpp does
# #include "fake_looper.h" from src/jni/) - previously it was only added under USE_IMGUI.
target_include_directories(mcpelauncher-client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_BINARY_DIR}/build_info/ ${CURL_INCLUDE_DIRS})
# ARGENT-69 2026-12-04: the host needs the same guest-path mapping the Windows
# shim uses.  The guest names a file it picked on the PC ("C:\dir\skin.png")
# and a file in its own storage ("/data/data/.../skin.png"); both have to be
# mapped to the host path by one rule, otherwise the two sides write to
# different files.
if(WIN32)
    target_include_directories(mcpelauncher-client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../libc-shim/win32)
endif()

option(NO_OPENSSL "disable openssl code" OFF)
if (NO_OPENSSL)
    target_compile_definitions(mcpelauncher-client PRIVATE NO_OPENSSL)
else()
    find_package(OpenSSL REQUIRED)
    target_sources(mcpelauncher-client PRIVATE src/jni/shahasher.cpp src/jni/shahasher.h src/jni/ecdsa.cpp src/jni/ecdsa.h)
    target_link_libraries(mcpelauncher-client OpenSSL::Crypto)
endif()

if (IS_ARM_BUILD)
    if (IS_ARMHF_BUILD AND NOT IS_64BIT)
        target_sources(mcpelauncher-client PRIVATE src/armhf_support.cpp src/armhf_support.h)
        target_compile_definitions(mcpelauncher-client PRIVATE USE_ARMHF_SUPPORT)
    endif()
else()
    target_sources(mcpelauncher-client PRIVATE src/cpuid.cpp src/cpuid.h src/xbox_shutdown_patch.cpp src/xbox_shutdown_patch.h src/texel_aa_patch.cpp src/texel_aa_patch.h)
endif()

if(TARGET SDL3::SDL3)
    message(VERBOSE "USING SDL3")
    target_link_libraries(mcpelauncher-client SDL3::SDL3)
    if (USE_SDL3_AUDIO)
        message(VERBOSE "USING SDL3AUDIO")
        target_sources(mcpelauncher-client PRIVATE src/jni/sdl3audio.cpp src/jni/sdl3audio.h src/fake_audio.cpp src/fake_audio.h)
        target_compile_definitions(mcpelauncher-client PRIVATE HAVE_SDL3AUDIO)
    endif()
endif()

if (NOT USE_SDL3_AUDIO)
    find_package(PulseAudio)
    message(STATUS "USING EXPERIMENTAL PULSEAUDIO BACKEND")
    if (PULSEAUDIO_FOUND AND PULSEAUDIOSIMPLE_FOUND)
        target_sources(mcpelauncher-client PRIVATE src/jni/pulseaudio.cpp src/jni/pulseaudio.h)
        target_link_libraries(mcpelauncher-client ${PULSEAUDIO_LIBRARIES} ${PULSEAUDIOSIMPLE_LIBRARIES})
        target_compile_definitions(mcpelauncher-client PRIVATE HAVE_PULSEAUDIO)
    endif()
endif()

option(XAL_WEBVIEW_USE_CLI "use cli for login to xboxlive" OFF)
if (XAL_WEBVIEW_USE_CLI)
    target_sources(mcpelauncher-client PRIVATE src/xal_webview_cli.cpp src/xal_webview_cli.h)
    target_compile_definitions(mcpelauncher-client PRIVATE XAL_WEBVIEW_USE_CLI)
endif()
if(WIN32)
    # ARGENT 2026-12-04: the sign-in page is embedded in an app-owned window
    # with WebView2 (the flow a normal APK has: one in-app sign-in page that
    # closes itself when done). The SDK (headers + static loader) is fetched
    # into external/webview2-sdk by tools/beta-fetch-externals.ps1. When the
    # SDK is missing the build falls back to the system-browser variant, and
    # the fallback is also the run-time fallback (a machine without the
    # WebView2 runtime still signs in through its browser).
    set(WEBVIEW2_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../external/webview2-sdk")
    find_path(WEBVIEW2_INCLUDE_DIR WebView2.h HINTS "${WEBVIEW2_SDK_DIR}/include" NO_DEFAULT_PATH)
    # The loader is used as a run-time-loaded DLL (WebView2Loader.dll): its
    # static import library is built with the MSVC C++ runtime and cannot be
    # linked into this MinGW build.  The DLL is copied beside the exe.
    # NO_DEFAULT_PATH: a stray copy in a system toolkit directory must never
    # stand in for the SDK's own DLL.
    find_file(WEBVIEW2_LOADER_DLL WebView2Loader.dll HINTS "${WEBVIEW2_SDK_DIR}/lib/x64" NO_DEFAULT_PATH)
    if(WEBVIEW2_INCLUDE_DIR AND WEBVIEW2_LOADER_DLL)
        set(XAL_WEBVIEW_USE_WEBVIEW2_DEFAULT ON)
        set(XAL_WEBVIEW_USE_WIN32_DEFAULT OFF)
    else()
        set(XAL_WEBVIEW_USE_WEBVIEW2_DEFAULT OFF)
        set(XAL_WEBVIEW_USE_WIN32_DEFAULT ON)
    endif()
    set(XAL_WEBVIEW_USE_QT_DEFAULT OFF)
else()
    set(XAL_WEBVIEW_USE_QT_DEFAULT ON)
    set(XAL_WEBVIEW_USE_WIN32_DEFAULT OFF)
    set(XAL_WEBVIEW_USE_WEBVIEW2_DEFAULT OFF)
endif()
option(XAL_WEBVIEW_USE_WIN32 "use the system browser plus a paste dialog for login to xboxlive" ${XAL_WEBVIEW_USE_WIN32_DEFAULT})
if (XAL_WEBVIEW_USE_WIN32)
    target_sources(mcpelauncher-client PRIVATE src/xal_webview_win32.cpp src/xal_webview_win32.h)
    target_compile_definitions(mcpelauncher-client PRIVATE XAL_WEBVIEW_USE_WIN32)
endif()
option(XAL_WEBVIEW_USE_WEBVIEW2 "embed the Microsoft sign-in page in an app window with WebView2 (runtime fallback: system browser)" ${XAL_WEBVIEW_USE_WEBVIEW2_DEFAULT})
if (XAL_WEBVIEW_USE_WEBVIEW2)
    if(NOT WEBVIEW2_INCLUDE_DIR OR NOT WEBVIEW2_LOADER_DLL)
        message(FATAL_ERROR "XAL_WEBVIEW_USE_WEBVIEW2 is ON but the WebView2 SDK was not found - run emulator-dev/tools/beta-fetch-externals.ps1 (expected in ${WEBVIEW2_SDK_DIR})")
    endif()
    target_sources(mcpelauncher-client PRIVATE src/xal_webview_webview2.cpp src/xal_webview_webview2.h)
    target_compile_definitions(mcpelauncher-client PRIVATE XAL_WEBVIEW_USE_WEBVIEW2)
    if(NOT XAL_WEBVIEW_USE_WIN32)
        # The embedded window is the sign-in UI, but the system-browser flow is
        # its safety net: it is used when the WebView2 runtime is missing and
        # when the embedded window is closed without a redirect.  Without it a
        # failed embedded sign-in would leave the user with no way to sign in
        # at all.  The factory still prefers the embedded window.
        target_sources(mcpelauncher-client PRIVATE src/xal_webview_win32.cpp src/xal_webview_win32.h)
        target_compile_definitions(mcpelauncher-client PRIVATE XAL_WEBVIEW_USE_WIN32)
    endif()
    target_include_directories(mcpelauncher-client PRIVATE ${WEBVIEW2_INCLUDE_DIR})
    add_custom_command(TARGET mcpelauncher-client POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WEBVIEW2_LOADER_DLL}" $<TARGET_FILE_DIR:mcpelauncher-client>
        COMMENT "Deploying WebView2Loader.dll beside mcpelauncher-client")
endif()
if(WIN32)
    # The upstream defaults assume a Linux desktop: Qt brings an embedded
    # browser engine and the CLI variant talks to stdout/stdin. Neither works
    # for the Windows port, so the Win32 web view (system browser plus a paste
    # dialog) is the default there unless WebView2 took over above. Both can
    # still be selected explicitly.
    set(XAL_WEBVIEW_USE_QT_DEFAULT OFF)
else()
    set(XAL_WEBVIEW_USE_QT_DEFAULT ON)
endif()
option(XAL_WEBVIEW_USE_QT "use a qtwebengine webview for login to xboxlive" ${XAL_WEBVIEW_USE_QT_DEFAULT})
if (XAL_WEBVIEW_USE_QT)
    target_sources(mcpelauncher-client PRIVATE src/xal_webview_qt.cpp src/xal_webview_qt.h)
    target_compile_definitions(mcpelauncher-client PRIVATE XAL_WEBVIEW_USE_QT)
endif()
option(XAL_WEBVIEW_QT_PATH "Additional paths in which the mcpelauncher-webview should be looked in. Relative to the application directory." )
if (XAL_WEBVIEW_QT_PATH)
    target_compile_definitions(mcpelauncher-client PRIVATE -DMCPELAUNCHER_WEBVIEW_PATH="${XAL_WEBVIEW_QT_PATH}")
endif()
option(ENABLE_ERROR_WINDOW "Use an errorwindow to host certain errormessages" TRUE)
if (ENABLE_ERROR_WINDOW)
    target_link_libraries(mcpelauncher-client mcpelauncher-errorwindow)
    target_compile_definitions(mcpelauncher-client PRIVATE MCPELAUNCHER_ENABLE_ERROR_WINDOW)
endif()

if(USE_SNMALLOC)
    target_link_libraries(mcpelauncher-client PRIVATE snmalloc)
    target_sources(mcpelauncher-client PRIVATE ${snmalloc_ext_SOURCE_DIR}/src/snmalloc/override/new.cc)
endif()
option(USE_IMGUI "use imgui for an overlay ui" ON)
if(USE_IMGUI AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../imgui" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../imgui/imgui.cpp")
    target_sources(mcpelauncher-client PRIVATE 
        ${CMAKE_CURRENT_SOURCE_DIR}/../imgui/imgui.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../imgui/imgui_demo.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../imgui/imgui_draw.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../imgui/imgui_tables.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../imgui/imgui_widgets.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../imgui/backends/imgui_impl_opengl3.cpp
        src/imgui_ui.cpp
        src/imgui_ui.h
    )

    target_include_directories(mcpelauncher-client BEFORE PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../imgui
        ${CMAKE_CURRENT_SOURCE_DIR}/../imgui/backends
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )

    target_compile_definitions(mcpelauncher-client PRIVATE
        IMGUI_IMPL_OPENGL_ES3
        USE_IMGUI
    )
endif()

install(TARGETS mcpelauncher-client RUNTIME COMPONENT mcpelauncher-client DESTINATION bin)
include(CPackSettings.cmake)

# T5d9a 2026-11-30: give the main thread a fully committed stack.
#
# The guest's static initialisers reserve one very large stack frame (a
# single "sub rsp, 0x40018" -- 256 KiB -- for libminecraftpe.so's
# sine-table builder). Windows grows a thread stack one guard page at a
# time and only while the faulting address stays close to the stack
# pointer, so such a frame faults instead of extending the stack; Linux
# grows the stack mapping across a 1 MiB guard gap, which is why the same
# guest code runs on Android.
#
# The main thread is the one that runs the guest's loader: the ported
# bionic linker calls the .init_array constructors on the thread that
# called dlopen, so the guest's deep init chain runs here.
#
# Both linkers used here (lld and bfd) write only the stack *reserve* into
# the PE header and leave SizeOfStackCommit at 4 KiB, so the main thread's
# stack stays commit-on-demand and a large frame still faults. The stack
# fields are therefore patched after the link.
#
# The COMMIT is what matters, not the reserve. Windows commits a stack page
# only when the guard page just below it is touched, and the guest's frame
# sizes (0x89c8 = 35 KiB, 0x40018 = 256 KiB) step over the guard page, so
# the stack pointer ends up in a reserved-but-uncommitted page and the very
# next push faults. Worse, the kernel builds the exception record on that
# thread's own stack, so the fault is never delivered: no VEH, no unhandled
# exception filter, no log line -- the process just dies. IRIS measured the
# threshold: the guest's constructor chain nests seven 35 KiB frames, so
# ~224 KiB of committed stack is the minimum and 1 MiB is comfortable.
# HELIOS measured the same thing independently: reserve 64 MiB with a 4 KiB
# commit still dies, reserve 64 MiB with a 64 MiB commit survives.
#
# The patch therefore sets the commit equal to the reserve: 64 MiB of both.
if(WIN32)
    # Manifest embedding skipped - llvm-mt doesn't support outputresource option.
    # Visual styles will work partially without manifest; font/layout changes are the main improvement.
    # If manifest embedding becomes stable in future, re-enable here.

    add_executable(mcpelauncher-pe-stack-patch tools/pe_stack_patch.cpp)
    if(NOT MSVC)
        # The tool is run by the build system, where the toolchain's DLL
        # directory is not on PATH: link it statically so that it only needs
        # the UCRT, which every Windows has.
        set_property(TARGET mcpelauncher-pe-stack-patch APPEND_STRING PROPERTY LINK_FLAGS " -static")
    endif()
    add_custom_command(TARGET mcpelauncher-client POST_BUILD
        COMMAND mcpelauncher-pe-stack-patch $<TARGET_FILE:mcpelauncher-client> 0x4000000 0x4000000
        VERBATIM)
endif()
