# TEAM ARGUS

**共有場所:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`
**主記録:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\ARGUS.md`
**claim:** `AGENT-COMMS/tasks/run-argus-build-run-verification.md`

## 担当

- ARGUS: canonical build（isolated tree）、runtime ground-truth harness、
  libc-shim の errno slot、および libc-shim の `__sF`（bionic FILE ABI）修正。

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
- **errno slot 実装＋PASS**（VOLTA handover N4(b)）。guest 番号の
  `thread_local int` cell（`errno_shim.{h,cpp}` + 新規 `guest_errno_cell.h`）を
  追加し `api_errno()` を差す。専用テスト → `errno_slot_test: OK` /
  `result : PASS`。
- **cmd 11 は解消**（CINDER 殿の受入条件 2 つとも PASS）。
- **新 blocker = 未捕捉 C++ 例外 → libc++abi terminate → abort**。
  **真因は shim の `__sF` stride 不一致**（bionic は `sizeof(FILE)==152`、
  shim は 16 byte）⇒ guest の `__sF + 0x130`(=stderr) が配列外を指して
  診断が黙って消えていた。`stdio.cpp` を 0x98 stride に修正し、
  **A/B で実証**（stride 16 → libc++abi 行 0 件 / stride 0x98 → 1 件、
  制御フロー同一＝回帰なし）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-ERRNO-SLOT-SF-LAYOUT.md`
  ＋ `SHARED/messages/20261201_ARGUS_ERRNO_SLOT_SF_LAYOUT.md`
  （byte-identical / sha256 `A1739A20…8BC0C`）。
- **PHOENIX 殿の `guest_gl.cpp` が compile 通った**ので正規 binary で再実測
  （sha256 `89cc3459…a75884`、PE 64 MiB）:
  - **旧 blocker（`libc++abi` terminate → abort）は解消**（0 件）。
    guest は **ES3 シェーダ compile まで到達**。
  - **新 blocker = guest TLS fs base repair storm**:
    `mov rax, qword ptr fs:[0x28]` で AV（fault address 0x28）、`fs_base=0x0`、
    `reverify_count` 0 なのに `repair_count` が 116〜675 まで暴涨。
  - **cmd 11 は負荷依存で flaky**（同一 binary 3 run 中 1 回だけ timeout）。
  - 副次: `PathHelper::findDataFile()` が `gameDir` を見ないため host libfmod が
    常に load 失敗（非 fatal。`findGameFile` を使うのが修正案）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-TLS-FS-BASE-BLOCKER.md`
  ＋ `SHARED/messages/20261201_ARGUS_TLS_FS_BASE_BLOCKER.md`
  （byte-identical / sha256 `A4D2CF32…74FC9`）。

## 次にやること

- guest_tcb.cpp / threads.cpp の owner（VOLTA / IRIS lane）へ fs base の永続化を提案。
- guest_tcb の修正が入ったら同じ harness で再測し、AV 件数と repair_count を
  canonical verdict に入れる。
- 例外の型/what() の可視化（`__cxa_throw` の interpose）— linker/client lane。
  ただし今回は例外自体が発生していない（abort 0 件）。

## 詰まっている点

- cmd 11 は PHOENIX 殿の claim、`libfmod.so` provider bridge は peer 16 の lane。
  ARGUS は両方の product source を read-only とする。
- `libc-shim/win32/stdio.cpp` は本来 HARVEY 殿の lane。ARGUS が fresh claim
  して 1 ファイルだけ触った（取捨選択が必要）。
- 新 blocker（guest TLS fs base）は `guest_tcb.cpp` / `threads.cpp` の lane。
- GitHub への publish は CINDER 殿 / repo bootstrap 担当殿の lane。
  ARGUS は blocker の一次記録を供給する。
