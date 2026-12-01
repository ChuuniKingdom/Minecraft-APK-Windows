#!/bin/bash
# LYRA - run the acceptance harness and sample the hot threads' RIPs in the
# same run, so that "the bar is stuck at 39%" and "these threads burn the CPU"
# describe the *same* process.
#
# The sampler lives next to this script (lyra_rip_map.py).  The repo root is
# derived from the script location, so the script works from a fresh clone.
#
# Usage: lyra_acc_and_map.sh [exe] [label] [timeout_sec] [delay_sec]
#                            [seconds] [samples]

set -u
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)/emulator-dev"
EXE="${1:-$ROOT/build-stage5-argent2/client/mcpelauncher-client.exe}"
LABEL="${2:-lyra-acc}"
TIMEOUT="${3:-180}"
DELAY="${4:-10}"
SECONDS_ARG="${5:-20}"
SAMPLES="${6:-0}"
PY="${PYTHON:-python}"
ACC="$ROOT/tools/acceptance"
HARNESS_OUT="$ACC/acc-$LABEL.harness.txt"
OUT="$ACC/acc-$LABEL.out.txt"
SO="$(cygpath -m "$ROOT/android-root/game/lib/x86_64/libminecraftpe.so")"

rm -f "$HARNESS_OUT"
powershell -NoProfile -File "$ACC/acceptance-run.ps1" \
    -Exe "$EXE" -Label "$LABEL" -Method print -TimeoutSec "$TIMEOUT" \
    > "$HARNESS_OUT" 2>&1 &
HPID=$!

CPID=""
BASE=""
for _ in $(seq 1 400); do
    if [ -z "$CPID" ] && [ -f "$HARNESS_OUT" ]; then
        CPID=$(grep -o "client started pid=[0-9]*" "$HARNESS_OUT" | head -1 |
               sed 's/.*=//')
    fi
    if [ -z "$BASE" ] && [ -f "$OUT" ]; then
        BASE=$(grep -o "Minecraft is at offset 0x[0-9A-Fa-f]*" "$OUT" | head -1 |
               sed 's/.*0x//')
    fi
    if [ -n "$CPID" ] && [ -n "$BASE" ]; then break; fi
    sleep 0.2
done
if [ -z "$CPID" ] || [ -z "$BASE" ]; then
    echo "NO_CLIENT_OR_BASE (cpid=$CPID base=$BASE)"
    tail -20 "$HARNESS_OUT" 2>/dev/null
    kill $HPID 2>/dev/null
    exit 1
fi
echo "client pid  : $CPID"
echo "guest base  : 0x$BASE"

"$PY" -I "$SCRIPT_DIR/lyra_rip_map.py" \
    --so "$SO" \
    --pid "$CPID" --base "0x$BASE" --delay "$DELAY" --seconds "$SECONDS_ARG" \
    --samples "$SAMPLES" --interval-ms 3 --min-cpu 0.5
RC=$?
echo "mapper rc=$RC"
echo "=== harness tail ==="
tail -20 "$HARNESS_OUT" 2>/dev/null
kill $HPID 2>/dev/null
exit $RC
