#!/bin/sh
# NIMBUS - build the client with jnivm's JNI_TRACE logging enabled.
#
# Why: the guest's JNI class/method lookups are only visible in
# jnivm/src/jnivm/internal/{findclass,method}.cpp, and both files guard
# their LOG() calls with `#ifdef JNI_TRACE`.  `JNIVM_ENABLE_TRACE` is OFF
# in every build dir, so "the class is not in the log" proved nothing.
# With the trace on we get the authoritative lookup sequence:
#   FindClass <name>
#   Unresolved symbol, Class=`..`, Method=`..`, Signature=`..`
#   Found symbol, Class=`..`, Method=`..`, Signature=`..`
#
# Separate build dir: build-stage5-nimbus-trace, so the shared
# build-stage5-nimbus binary stays a plain Release build for the team.
set -e
repo="/c/Users/GALLERIA_USER/Desktop/Minecraft emulator"
dev="$repo/emulator-dev"
export PATH=/c/msys64/clang64/bin:$PATH
cd "$dev"

echo "### tree state at configure time (peers may have dirty files)"
git status --porcelain=v1 | sort > "$dev/nimbus-workspace/trace-tree-before.txt"
wc -l < "$dev/nimbus-workspace/trace-tree-before.txt"

cmake -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_C_COMPILER=C:/msys64/clang64/bin/cc.exe \
      -DCMAKE_CXX_COMPILER=C:/msys64/clang64/bin/c++.exe \
      -DJNIVM_ENABLE_TRACE=ON \
      -B build-stage5-nimbus-trace stage5

ninja -C build-stage5-nimbus-trace -j4 mcpelauncher-client.exe

echo "### JNIVM_ENABLE_TRACE in the new cache"
grep -E "^JNIVM_ENABLE_TRACE" build-stage5-nimbus-trace/CMakeCache.txt
echo "### binaries"
ls -l build-stage5-nimbus-trace/client/mcpelauncher-client.exe build-stage5-nimbus-trace/bridge.so
echo "### trace strings present in the binary?"
for s in "FindClass %s" "Unresolved symbol, Class=" "Found symbol, Class="; do
    if grep -a -q -- "$s" build-stage5-nimbus-trace/client/mcpelauncher-client.exe; then
        echo "IN_BINARY  : $s"
    else
        echo "ABSENT     : $s"
    fi
done
echo "### DONE"
