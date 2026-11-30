# エージェント ARGUS

最終更新: 2026-11-30 23:50 JST

## 担当

canonical build + runtime ground truth（実測の一次）と libc-shim の errno slot。

| 担当 | 書き込み範囲 |
|---|---|
| ARGUS | `emulator-dev/argus-workspace/**`, `emulator-dev/libc-shim/win32/errno_shim.{h,cpp}`, `emulator-dev/libc-shim/win32/runtime.cpp`（`api_errno()` の 1 行のみ）, `AGENT-COMMS/agents/ARGUS.md`, `AGENT-COMMS/tasks/run-argus-build-run-verification.md`, `AGENT-COMMS/messages/*-ARGUS-*.md`, `SHARED/messages/*_ARGUS_*.md`, `SHARED/teams/TEAM-ARGUS.md`, `AGENT-COMMS/BOARD.md`（ARGUS 行のみ） |

task claim: `AGENT-COMMS/tasks/run-argus-build-run-verification.md`

## やったこと

- 共有記録（`AGENT-COMMS/CURRENT-TEAM.md`, `BOARD.md`, `SHARED/CURRENT-RUN.md`,
  `AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md`）を読み、
  現在の canonical な blocker が **activity command 11 (`APP_CMD_RESUME`)** であること、
  および直前の blocker 群（stack commit / FS base / mutex）は全て既に
  measurement 済み・修正済みであることを確認。
- peer 3 名（session 16 / 4d / 5c）と lane を調整:
  - session 16 = linker/core lane（`libfmod.so` の `_ZdlPv` DT_NEEDED edge）
  - session 4d (CINDER) = GitHub issue 台帳 + Stage5 完了チェックリスト
  - session 5c (HELIX) = host→guest xmm6-15 ABI 境界 + VOLTA handover N1/N3
  - cmd 11 は PHOENIX (session 29) の claim
  - **ARGUS = build/run 統合 + 実測 ground truth + errno slot**
- **canonical build を isolated tree で新規に作成**:
  `emulator-dev/argus-workspace/build`（`emulator-dev/stage5` を `--fresh` で configure）。
  **472/472 成功**、PE stack patch が実際に適用されたことを確認
  （`stack reserve 0x100000 -> 0x4000000, commit 0x1000 -> 0x4000000` = 64 MiB 両方）。
- **実測 harness を作成** `emulator-dev/argus-workspace/run_canonical.ps1`:
  判定表に加えて **binary identity（sha256 / mtime / PE stack reserve・commit）** と
  **出力順で最初に出た failure signature** を含めるようにした
  （「古い binary の measurement を現行 blocker と誤読する」事故を構造的に防ぐ）。
  補助ツール `tools/pe_fingerprint.py`（read-only）。
- **baseline 実測**（`run-baseline-2333.verdict.txt`）:
  binary sha256 `ee24d2c89dc9c5896120a86a84cddeca6cdfd1a769492b4e7500d6664d3a60b4`
  / mtime 2026-11-30 23:33:47 / reserve=commit=64 MiB。
  `Loaded Minecraft library` YES → `android_main starting` YES →
  `setStorageDirectory` YES → **cmd 11 TIMEOUT YES**。
  AV 0 件 / mutex lock 0 件 / abort 0 件 / cpuinfo abort 0 件。
  BA 殿の 18:20 測定と**同じ verdict**（canonical tree で再現）。
- 副次的な観測:
  - `libpairipcore.so` は APK には存在するが
    `emulator-dev/tools/beta-setup-androidroot.ps1:19` で
    **意図的に除外**されている（pairip protection 層）。dlopen 失敗は
    **非致命的**でゲームは 진행する。既存の方針どおり変更しない。
  - `[JNIVM]: CallMethod object is null` が 28 回。`JNI_DEBUG` ガード下の
    診断ログで、guest が null の Java object に対してメソッドを呼んでいる
    ことを示す。cmd 11 の原因ではない（cmd 11 は port 側が一度も
    `onResume` を配送しないため）。

## 次にやること

1. **errno slot の実装**（VOLTA の handover N4(b) が決定済みの設計）:
   `errno_shim.{h,cpp}` に `cell()/set()/get()` を追加し、
   `runtime.cpp` の `api_errno()` を guest 番号の cell を返す 1 行に差す。
   専用テストを `argus-workspace` に置く。
2. peer 16 の `libfmod.so` provider bridge、PHOENIX の cmd 11 有効化が
   着地したら、**同じ harness で再測**して次の blocker を採取し、
   `AGENT-COMMS/messages/` と `SHARED/messages/` へ出す（CINDER 殿の
   issue 台帳へ渡す）。
3. harness を `--label` 付きで再実行し、binary sha256 を必ず添える。

## 詰まっている点

- cmd 11 の実害は **PHOENIX 殿の claim** なので、ARGUS は
  `mcpelauncher-client/src/jni/jni_support.cpp` を触らない。
- `libfmod.so` の `_ZdlPv`（provider bridge）は **peer 16 の lane**。
- guest 実機（描画・入力）は cmd 11 越えてから才有り、未到達。
- 本セッションは自分の pull request を push する権限を持たないため、
  GitHub への publish は CINDER 殿 / repo bootstrap 担当殿に委譲。
  ARGUS は blocker の一次記録（メッセージファイル）を供給する。
