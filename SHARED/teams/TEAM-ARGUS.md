# TEAM ARGUS

**共有場所:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`
**主記録:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\ARGUS.md`
**claim:** `AGENT-COMMS/tasks/run-argus-build-run-verification.md`

## 担当

- ARGUS: canonical build（isolated tree）、runtime ground-truth harness、
  libc-shim の errno slot。

## やったこと

- `emulator-dev/argus-workspace/build` に **isolated canonical build** を作成し、
  **472/472 成功**。PE stack patch が成果物に適用されていることを確認
  （reserve = commit = 64 MiB）。
- `emulator-dev/argus-workspace/run_canonical.ps1` を作成。
  判定表に **binary identity（sha256 / mtime / PE stack reserve・commit）** と
  **出力順で最初の failure signature** を含める。
- baseline 実測: guest library loaded / android_main / setStorageDirectory まで
  到達、**cmd 11 TIMEOUT**。AV・mutex・abort は 0 件。
  binary sha256 `ee24d2c89dc9c5896120a86a84cddeca6cdfd1a769492b4e7500d6664d3a60b4`
  (mtime 2026-11-30 23:33:47)。

## 次にやること

- errno slot（guest 番号の `thread_local int` cell）を実装し、
  `api_errno()` をその cell に差す。
- peer 16（linker/core）と PHOENIX（cmd 11）の着地後に同じ harness で再測し、
  次の blocker をメッセージファイルへ出す。

## 詰まっている点

- cmd 11 は PHOENIX 殿の claim、`libfmod.so` provider bridge は peer 16 の lane。
  ARGUS は両方の product source を read-only とする。
- GitHub への publish は CINDER 殿 / repo bootstrap 担当殿の lane。
  ARGUS は blocker の一次記録を供給する。
