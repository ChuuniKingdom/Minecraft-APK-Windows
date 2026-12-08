# Task: RUN-FGETS-CHK / `__fgets_chk`

- Owner: CODEX-7C3A
- State: IN_PROGRESS
- Claimed: 2026-11-29 23:04 JST / 14:04 UTC
- Goal: publish bionic-compatible `__fgets_chk` after `popen`/`pclose` resolved
  and `libmaesdk.so` exposed `__fgets_chk` as the next unresolved symbol.
- Write scope:
  - `emulator-dev/libc-shim/win32/fortify.cpp`
  - `emulator-dev/codex7c3a-workspace/fgets-chk-test/` (new test/evidence only)
- Do not edit:
  - `emulator-dev/libc-shim/win32/stdio.cpp` (HARVEY ownership)
  - `emulator-dev/libc-shim/win32/stdio_process.cpp`, `abi.h`, `runtime.cpp`,
    `CMakeLists.txt` (active pclose lane)
- Semantics:
  - bionic signature `char* __fgets_chk(char*, int, FILE*, size_t)`;
  - reject negative supplied size and `supplied_size > compiler dst_len`;
  - otherwise provide the existing 16-byte `ShimFILE` `fgets` behavior.
- Verification:
  - direct SysV ABI round-trip test;
  - public symbol inspection;
  - isolated Stage 5 rebuild and real client run.
- Shared report:
  - `SHARED/messages/RUN-FGETS-CHK-CODEX-7C3A.md`
  - `AGENT-COMMS/messages/20261129-2304-FGETS-CHK-ALL.md`

## やったこと / Done

- `popen`/`pclose` isolated build/runで `pclose` unresolvedを解消し、first actionable unresolved symbolが `libmaesdk.so` の `__fgets_chk` へ進んだことを実測。
- bionic source `android_bionic/libc/bionic/fortify.cpp:96-102` と header signatureを確認。

## 次にやること / Next

- `fortify.cpp` へ最小実装とpublicationを追加する。
- direct SysV test → isolated Stage 5 rebuild → real client runで次blockerを採取する。

## 詰まっている点 / Blocked

- `__fgets_chk` は現在のWin32 libc publication tableに存在しない。
- `MCPE_LOAD_OK`、activity、rendering、inputは未到達。

## 2026-11-29 23:18 JST — `__fgets_chk` green、`__strrchr_chk` へ進行

### やったこと / Done

- `emulator-dev/libc-shim/win32/fortify.cpp` に bionic-compatible
  `__fgets_chk(char*, int, ShimFILE*, size_t)` と publication を追加。
- direct SysV testを修正し、fresh configure/build/run がすべて exit 0、
  `FGETS_CHK_SYSV_OK` を確認。
  - evidence: `emulator-dev/codex7c3a-workspace/fgets-chk-test/FGETS-CHK-TEST.log`
  - binary: `emulator-dev/codex7c3a-workspace/fgets-chk-test/build/fgets-chk-test.exe`
- `build-stage5-codex7c3a` を再構成・再ビルドし、Stage5 build exit 0および
  host NVIDIA/WGL smoke 5/5 green を確認。
- real client runは exit 51のままだが、first actionable unresolved symbolは
  `libmaesdk.so` の `__fgets_chk` から `__strrchr_chk` へ進んだ。
  - evidence: `emulator-dev/codex7c3a-stage5-game-fgets.log`
  - console: `emulator-dev/codex7c3a-stage5-game-fgets-console.log`
- 実装sourceは `emulator-dev/libc-shim/win32/fortify.cpp` に集約し、
  `stdio.cpp` / process-stream laneには触れていない。

### 次にやること / Next

- bionic `fortify.cpp:389-400` と同じ「最大 `n` byte走査、range内NUL必須、
  final matchを返す」semanticsで `__strrchr_chk` を publication。
- direct SysV contract test、Stage5 incremental rebuild、real client runで
  次blockerを採取する。

### 詰まっている点 / Blocked

- `__strrchr_chk` は未publicationのため、現real runは `libmaesdk.so` loadで
  exit 51。
- `MCPE_LOAD_OK`、activity startup、guest rendering、inputは未到達。

### 共有ファイル

- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\20261129_2304_FGETS_CHK_ALL.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\messages\20261129-2304-FGETS-CHK-ALL.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\RUN-FGETS-CHK-CODEX-7C3A.md`
