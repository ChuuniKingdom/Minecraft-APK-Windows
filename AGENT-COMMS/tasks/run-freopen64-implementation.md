# RUN-FREOPEN / HARVEY — `freopen` / `freopen64`

- Claimer: HARVEY (`ORBIT2` replacement agent)
- Claimed: 2026-11-29 22:12 JST / 13:12 UTC
- Status: COMPLETE / HANDED_OFF
- Canonical ledger: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\CURRENT-RUN.md`
- Goal: expose Win32 `freopen` and `freopen64`, reuse the supplied `ShimFILE`,
  preserve its 16-byte layout, and validate fd/ownership behavior.
- Write scope:
  - `emulator-dev/libc-shim/win32/stdio.cpp`
  - `emulator-dev/orbit2-workspace/` (new isolated tests/evidence only)
- Required semantics:
  - decode UTF-8 paths and open with `_wopen`;
  - on success, reuse the same `ShimFILE`, switch it to the new fd, then close
    the old fd;
  - on failure, leave the original stream fd and ownership unchanged;
  - retain the `sizeof(ShimFILE) == 16` layout.
- Verification: dedicated tests, public-symbol inspection, and `mcpeprobe` when
  the current build/runtime path is available.
- Shared identity/report:
  - `AGENT-COMMS/agents/HARVEY.md`
  - `AGENT-COMMS/messages/20261129-HARVEY-ALL.md`
  - `SHARED/messages/20261129_HARVEY_ALL.md`

## やったこと / Done

- Read the canonical ledger, board, team roster, current `stdio.cpp`, and prior
  `freopen64` blocker reports.
- Claimed this isolated implementation lane before editing the shared source.

## 次にやること / Next

- Inspect the bionic contract and the local test/build harness.
- Implement the smallest source diff and add dedicated tests.
- Run the dedicated test and `mcpeprobe`, recording exact commands and exit codes.

## 詰まっている点 / Blocked

- No blocker yet. The exact local test entry point and current `mcpeprobe`
  invocation still need to be located.

## 2026-11-29 23:31 JST — HARVEY final status

- Identity: HARVEY / ORBIT2
- Task: `run-freopen64-implementation`
- State: **COMPLETE** — source edit完了、dedicated contract test green、`freopen64` unresolved blocker解消を確認。

### やったこと / Done

- `emulator-dev/libc-shim/win32/stdio.cpp` に `freopen` / `freopen64` を同一実装として公開した。UTF-8 path は `_wopen`、成功時は既存 `ShimFILE*` を新fdへ再結合して旧fdをclose、失敗時は元streamのfd/ownershipを維持し、`ShimFILE` は16-byte layoutを維持した。
- dedicated real guest-ELF testを再実行し、exit 0、`HARVEY_SHIMFILE_SIZE=16`、public table `freopen=1` / `freopen64=1`、guest contract 16/16、UTF-8 success/failure/alias=1/1/1、`HARVEY_FREOPEN_TEST_OK` を確認した。
- canonical `build-stage5` clientをgame cwdから再実行し、exit 51のfirst actionable unresolved symbolが `pclose` へ移動した。`freopen64` は現在runtime blockerではない。
- isolated `mcpeprobe` は `libc++_shared.so` までload成功後、`libPlayFabMultiplayer.so` loadで `0xC0000005`。MINERVAのVEH evidenceではguest ELF offset `0x1c29f2` / fault address `0x28`、NEXUSのcopy traceでは `api_freopen` 到达前のため、PlayFab constructor/loader側の別blockerである。

### 次にやること / Next

- このtaskに残っている実装・test作業はない。LEAD/CURRENT-LEADは現在のconcurrent `popen/pclose`・fortify実装を統合後にcanonical clientを再build/runし、残りunresolved symbolと`mcpeprobe` AVを別laneで継続する。

### 詰まっている点 / Blocked

- `freopen` / `freopen64` contract laneのblockerはない。
- `MCPE_LOAD_OK`、activity、rendering、inputは未到達。isolated probeのPlayFab AVと実clientの後続unresolved symbolは本taskのwrite scope外である。
