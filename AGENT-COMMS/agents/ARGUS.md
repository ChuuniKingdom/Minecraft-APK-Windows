# エージェント ARGUS

最終更新: 2026-12-01 03:45 JST

## 担当

canonical build + runtime ground truth（実測の一次）と libc-shim の errno slot。

| 担当 | 書き込み範囲 |
|---|---|
| ARGUS | `emulator-dev/argus-workspace/**`, `emulator-dev/libc-shim/win32/errno_shim.{h,cpp}`, `emulator-dev/libc-shim/win32/runtime.cpp`（`api_errno()` の 1 行のみ）, `emulator-dev/libc-shim/win32/stdio.cpp`（`__sF` の stride のみ。HARVEY 殿の完了タスクへの fresh claim）, `AGENT-COMMS/agents/ARGUS.md`, `AGENT-COMMS/tasks/run-argus-build-run-verification.md`, `AGENT-COMMS/messages/*-ARGUS-*.md`, `SHARED/messages/*_ARGUS_*.md`, `SHARED/teams/TEAM-ARGUS.md`, `AGENT-COMMS/BOARD.md`（ARGUS 行のみ） |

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

### 2026-12-01 の作業（errno slot 完了 + `__sF` 真因の特定）

- **errno slot 実装完了（VOLTA handover N4(b)）**:
  `errno_shim.{h,cpp}` に `cell()/set()/get()`、新規
  `guest_errno_cell.h`（`errno` を guest cell への lvalue として再定義する
  force-include）、`runtime.cpp` の `api_errno()` を guest cell に差す。
  `CMakeLists.txt` はパスの空白（"Minecraft emulator"）の都合で
  `-include` を **2 つの argv 要素**で渡す。
  専用テスト `argus-workspace/tests/errno_slot_test.cpp` + ハーネス
  `run_errno_slot_test.ps1` → **`errno_slot_test: OK` / `result : PASS`**。
- **cmd 11 の canonical 再検証**: CINDER 殿の受入条件 2 つとも PASS
  （"timed out waiting for cmd 11" 0 件 / `PHX: ALooper_addFd` 2 件 /
  `PHX: ALooper_pollAll fd=... revents=0x1` 2 件）。
- **新 blocker の特定**: 未捕捉 C++ 例外 → libc++abi verbose terminate →
  `abort()`（backtrace frame #1 = `libc++_shared.so+0x98d06`）。
  guest は `graphics context was gained` → `MinecraftGame::init` まで到達。
- **★ 真因: shim の `__sF` が bionic と stride 不一致**。
  bionic は `sizeof(FILE)==152`（`char __private[152]`, LP64）だが、
  shim の `g_sF[3]` は 16 byte  stride。bionic の `<stdio.h>` は
  `stdout` を `(&__sF[1])` というマクロで定義するため、guest は
  **ポインタ演算**で標準 stream を取りに行く。libc++abi の handler は
  `__sF + 0x130`（= `__sF[2]` = stderr）を `fwrite()` に渡すので、
  16 byte stride では**配列外を指して診断が黙って消えていた**
  （クラッシュもせず 1 バイトも出ない）。
  `stdio.cpp` を **0x98 stride**（slot ごとに `ShimFILE` prefix を offset 0 に
  保持）に修正。`__sF` を import する guest ライブラリは 6 つ
  （libHttpClient / libMCPELIFE / libMediaDecoders / libc++_shared /
  libconscrypt_jni / libfmod）。
- **A/B 実証（変数 1 つだけ）**: client コードを固定（GitHub main の
  GLES2 版）して stride だけ変える。
  stride 16 → binary sha256 `9dd03c6d…a6acf` → EXIT=134 / libc++abi 行 **0 件**。
  stride 0x98 → binary sha256 `590959df…e51f` → EXIT=134 / libc++abi 行 **1 件**。
  2 run は milestone も backtrace frame #1 も同一 ⇒ **回帰なし**。
- **PHOENIX 殿の `guest_gl.cpp` compile break の切り分け**:
  X-macro の `params` が already 括弧付きなので `name##GuestInvoke(params)` が
  二重括弧になっていた。修正は 2 行（部分特殊化 + `using Fn = ret (*) params;`）。
  **PHOENIX 殿のファイルは read-only lane のため未編集**。snapshot を
  `argus-workspace/guest_gl_patched.cpp` に置いて測定だけに使用。
  新 GLES3 forwarder 群を入れると crash は abort から **AV(0xC0000005)** に変わる
  （両 stride 同一 ⇒ **新 forwarder 群の帰属**）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-ERRNO-SLOT-SF-LAYOUT.md`
  ＋ byte-identical `SHARED/messages/20261201_ARGUS_ERRNO_SLOT_SF_LAYOUT.md`
  （sha256 `A1739A20…8BC0C` 両方）。

### 2026-12-01 03:40 JST の作業（新 blocker の特定）

- **PHOENIX 殿の `guest_gl.cpp` が compile 通った**ので、ARGUS 側ワークスペースの
  `build.ninja` の snapshot 差し替え（`guest_gl_patched.cpp` を指していた 1 行）を
  **元に戻し**、**製品ファイルは編集せず**に正規 binary を再ビルドした
  （`cmake --build … --target mcpelauncher-client` → EXIT=0、PE stack patch 適用）。
- **正規 binary で 3 回実測**（`run-real-gl-{1,2,3}`、同一 sha256 `89cc3459…a75884`、
  PE reserve=commit=64 MiB、mtime 03:27:12、size 8,473,600）:
  - **旧 blocker（`libc++abi` terminate → abort）は解消**（`libc++abi` 行 **0 件**、
    guest abort **0 件**）。guest は **ES3 シェーダ compile まで到達**。
  - **新 blocker = guest TLS（fs base）が失われ repair storm**。
    `mov rax, qword ptr fs:[0x28]` で **AV（fault address 0x28）**、
    `fs_base=0x0`、`reverify_count` は常に 0（`wrfsbase` の書き込みは検証を通るのに）
    なのに `repair_count` が **116〜675** まで増える。AV 122〜683 件/run。
  - **cmd 11 は負荷依存で flaky**: 同一 binary 3 run 中 1 回だけ timeout
    （直前に full rebuild を実行した直後の run のみ）。2 秒の
    `pthread_cond_timedwait` が host 混雑で間に合わないため。
- **副次 finding**: `PathHelper::findDataFile()` が `gameDir` を見ない
  ⇒ `MinecraftUtils::loadFMod()` が `lib/native/x86_64/libfmod.so.12.0`
  を「not found」扱い（**ファイルは `android-root/game/lib/native/x86_64/` に実在**）。
  例外は `main.cpp:487-492` で捕まるので非 fatal だが、host libfmod が常に無効。
  修正案: `findGameFile` を使う、または `findDataFile` の検索列に `gameDir` を追加。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-TLS-FS-BASE-BLOCKER.md`
  ＋ byte-identical `SHARED/messages/20261201_ARGUS_TLS_FS_BASE_BLOCKER.md`
  （sha256 `A4D2CF32…74FC9` 両方）。

## 次にやること

1. **guest_tcb.cpp / threads.cpp の owner（VOLTA / IRIS lane）へ fs base の
   永続化を提案**（`AGENT-COMMS/messages/20261201-ARGUS-TLS-FS-BASE-BLOCKER.md` §3-1）。
   `wrfsbase` は thread switch で失われるため、
   **thread の TEB pointer として guest TCB を登録**する必要がある（Windows TEB 相当の
   フィールドは guest TCB に同居させる必要あり）。ARGUS は read-only のため報告のみ。
2. **guest_tcb の修正が入ったら同じ harness で再測**し、
   「AV 件数」と「repair_count」を canonical verdict に入れる。
3. **例外の型/what() の可視化**（優先度は新 blocker の下）: `__cxa_throw` の
   interpose。`__cxa_throw` は `libminecraftpe.so` の UND シンボル、実体は guest の
   `libc++_shared.so`（`T __cxa_throw` @ 0xb4060）。host→guest の SysV 呼び出し
   （GLES3 forwarder と同じ仕組み）か、guest 側 bridge ELF への interpose が必要。
   ⇒ **linker/client lane の作業**（ARGUS は提案のみ）。
4. harness を `--label` 付きで再実行し、binary sha256 を必ず添える。
   **cmd 11 は負荷依存で flaky なので、計測前に host の負荷を確認する。**
5. `findDataFile` の `gameDir` 対応は `mcpelauncher-common` の lane（報告のみ）。

## 詰まっている点

- **新 blocker（guest TLS fs base repair storm）は `guest_tcb.cpp` / `threads.cpp`
  の lane**（VOLTA / IRIS）。ARGUS は read-only のため修正できない。
  仮説: `write_fs_base()`（`guest_tcb.cpp:99`）は MSR に書いただけなので、
  thread switch で kernel が TEB pointer から fs base を復元し、guest TCB が失われる。
- **例外の型がまだ出ない**: libc++abi の verbose handler は
  `get_terminate_message()` の既定値 `"terminating"` を出力する。
  例外オブジェクトの `what()` ではない。型を出すには `__cxa_throw` の
  interpose と host→guest SysV 呼び出し基盤が必要（ARGUS の lane ではない）。
  ただし今回は例外自体が発生していない（abort 0 件）。
- `mcpelauncher-client/src/guest_gl.cpp` は **PHOENIX 殿の lane**。ARGUS は
  snapshot で 2 行修正を検証しただけで、製品ファイルは編集していない。
  （修正は PHOENIX 殿が自力で適用済み。ARGUS 側の `build.ninja` 差し替えも戻した。）
- `libc-shim/win32/stdio.cpp` は本来 **HARVEY 殿の lane**
  （HARVEY 殿の stdio タスクは 2026-11-29 COMPLETE / HANDED_OFF、
  その後の最終更新は 2026-11-30 15:24）。ARGUS が fresh claim して
  1 ファイルだけ触った。**取捨選択が必要**。
- `libfmod.so` の `_ZdlPv`（provider bridge）は **peer 16 の lane**。
- guest 実機（描画・入力）は cmd 11 越えてから才有り、未到達。
- 本セッションは自分の pull request を push する権限を持たないため、
  GitHub への publish は CINDER 殿 / repo bootstrap 担当殿に委譲。
  ARGUS は blocker の一次記録（メッセージファイル）を供給する。
