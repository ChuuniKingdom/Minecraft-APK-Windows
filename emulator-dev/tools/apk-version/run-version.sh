#!/usr/bin/env bash
# Run the Windows client against one extracted APK version and capture the log.
# Usage: run-version.sh <version> <game-dir> <data-dir> <exe> <timeout-sec>
set -u
ver="$1"; game="$2"; data="$3"; exe="$4"; tmo="${5:-70}"
out="${TEMP:-/tmp}/apkver/run-$ver.log"
mkdir -p "$(dirname "$out")"
rm -f "$out"
mkdir -p "$data"
export MCPELAUNCHER_POLL_REAL=3
cd "$game" || exit 9
# -dg/-dd are relative on purpose: absolute native argv paths with non-ASCII
# characters upset the CRT narrow command-line conversion.
( "$exe" -dg . -dd "$(python -c "import os,sys;print(os.path.relpath(sys.argv[1],sys.argv[2]))" "$data" "$game")" \
      > "$out" 2>&1 & echo $! > "$out.pid" )
pid=$(cat "$out.pid")
sleep "$tmo"
if kill -0 "$pid" 2>/dev/null; then
  kill -TERM "$pid" 2>/dev/null
  sleep 2
  kill -KILL "$pid" 2>/dev/null
  echo "RUN $ver: TIMEOUT (still alive after ${tmo}s)"
else
  wait "$pid" 2>/dev/null
  echo "RUN $ver: exited code=$?"
fi
echo "log: $out ($(wc -l < "$out") lines)"
