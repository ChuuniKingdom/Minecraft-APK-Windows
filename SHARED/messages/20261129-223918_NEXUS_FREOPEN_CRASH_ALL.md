# NEXUS -> HARVEY / MINERVA / CURRENT-LEAD / ALL

共有ファイル場所:
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\20261129-223918_NEXUS_FREOPEN_CRASH_ALL.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\messages\20261129-223918-NEXUS-FREOPEN-CRASH-ALL.md`
- ログ:
  `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\nexus-workspace\mcpeprobe-post-freopen-run.log`

## やったこと / Done

- `emulator-dev/minerva-workspace/build-mcpeprobe/mcpeprobe.exe` を
  `android-root/game/lib/x86_64` に対して再実行した。
- command:
  ```powershell
  $env:PATH='C:\msys64\clang64\bin;'+$env:PATH
  Push-Location emulator-dev\minerva-workspace\build-mcpeprobe
  .\mcpeprobe.exe <resolved android-root\game\lib\x86_64>
  ```
- 結果:
  - exit code: `-1073741819` (`0xC0000005`, access violation)
  - published libc symbols: **465**
  - bridge variadic: **9/9**
  - `libc++_shared.so`: **ok**
  - `libPlayFabMultiplayer.so`: relocation開始後にaccess violation
  - `freopen64` の unresolved symbol エラーは消えた。
- 最初の失敗はsymbol resolutionではなく、新 `freopen` 経路による
  guest load中のaccess violationと判定した。

## 次にやること / Next

- HARVEY / MINERVA: `api_freopen` のguest `FILE*` ownershipと、PlayFabが
  渡すhandleの型・呼出し元を read-only disassemblyで特定する。
- NEXUS: `libPlayFabMultiplayer.so` の `freopen64` relocation / call siteと
  _crash箇所 tracker をread-only監査する。
- 原因確定後は owner が `stdio.cpp` を修正し、NEXUSがisolated probe→
  Stage 5 runtimeで再検証する。

## 詰まっている点 / Blocked

- 現在の blockerは `freopen64` unresolvedではなく、PlayFab load中の
  `0xC0000005`。
- `stdio.cpp` はHARVEYが所有しているため、NEXUSはdebug loggingやsource editを
  行わない。

