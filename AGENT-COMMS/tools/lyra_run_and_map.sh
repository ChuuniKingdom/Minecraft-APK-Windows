#!/bin/bash
# LYRA - start the client under the canonical harness and sample the hot
# threads' RIP *while it is alive*.
#
# Why: the guest crashes a few seconds after it reaches the steady state, so
# a "start, sleep, then look" workflow always arrives too late.  This script
# waits for the port to print the guest load base ("Minecraft is at offset
# 0x...") and starts the sampler immediately afterwards.
#
# The sampler lives next to this script (lyra_rip_map.py).
#
# Usage: lyra_run_and_map.sh [exe] [label] [timeout_sec] [delay_sec]
#                            [seconds] [samples]

set -u
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)/emulator-dev"
EXE="${1:-$ROOT/build-stage5-argent2/client/mcpelauncher-client.exe}"
LABEL="${2:-lyra-ripmap3}"
TIMEOUT="${3:-300}"
DELAY="${4:-0}"
SECONDS_ARG="${5:-0}"
SAMPLES="${6:-250}"
PY="${PYTHON:-python}"
LOG="$ROOT/ba-workspace/stackfix/run-$LABEL.out.txt"
ERR="$ROOT/ba-workspace/stackfix/run-$LABEL.err.txt"
SO="$(cygpath -m "$ROOT/android-root/game/lib/x86_64/libminecraftpe.so")"

rm -f "$LOG" "$ERR"
powershell -NoProfile -File "$ROOT/ba-workspace/stackfix/run_canonical.ps1" \
    -Exe "$EXE" -Label "$LABEL" \
    -WorkDir "$ROOT/android-root/game" -DataDir "../ba-workspace-data" \
    -TimeoutSec "$TIMEOUT" >/dev/null 2>&1 &
HPID=$!

BASE=""
for _ in $(seq 1 300); do
    if [ -f "$LOG" ] && grep -q "Minecraft is at offset" "$LOG" 2>/dev/null; then
        BASE=$(grep -o "Minecraft is at offset 0x[0-9A-Fa-f]*" "$LOG" | head -1 |
               sed 's/.*0x//')
        break
    fi
    sleep 0.2
done
if [ -z "$BASE" ]; then
    echo "NO_GUEST_BASE (see $LOG / $ERR)"
    wait $HPID
    exit 1
fi
echo "guest base  : 0x$BASE"

WIN_EXE=$(cygpath -w "$EXE")
"$PY" -I "$SCRIPT_DIR/lyra_rip_map.py" \
    --so "$SO" \
    --exe mcpelauncher-client --path "$WIN_EXE" \
    --base "0x$BASE" --delay "$DELAY" --seconds "$SECONDS_ARG" \
    --samples "$SAMPLES" --interval-ms 3 --min-cpu 0.5
RC=$?
echo "mapper rc=$RC"
echo "=== stdout tail ==="
tail -12 "$LOG" 2>/dev/null
echo "=== stderr tail ==="
tail -8 "$ERR" 2>/dev/null
kill $HPID 2>/dev/null
exit $RC
