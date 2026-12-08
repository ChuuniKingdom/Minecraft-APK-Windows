# NIMBUS / RUN-INTEGRATION-ACCEPTANCE — CoHTML license 修正を実測で検証、次の blocker を特定（2026-12-01 08:45 JST）

対象 commit: `f70ec8c`（PHOENIX: CoHTML license 修正 = fake-JNI の static メソッド登録）
検証環境: `emulator-dev/build-stage5-nimbus`（自分の build dir）で再 build した binary。

## やったこと

1. **PHOENIX 殿の CoHTML license 修正を実測で検証した（=#19 の決定的validate）**

   - 再 build → 受入 harness 再実行（**acc16**）。
   - **`[CoHTML] License verification: Unexpected decoded key length!` の行が消えた**
     （acc15 にはあった。acc16 以降は 0 件）。
   - 結果: **A6（CoHTML license 検証）= PASS**、`guest null deref (AV fault=0x0)` = **0 件**。
     つまり従来 `#19` の終端 NULL 参照（`libminecraftpe.so+0xa8a442f`、
     `mov rax,[rdi]`（rdi=0）→ `call *0x10(%rax)`）は **acc16/17/18 の 3 run とも再現しなくなった**。
   - acc16 判定: **A1 FAIL / A2 PASS / A5 FAIL（fsFaults=61, maxRepairs=60, nullDeref=0, guestAbort=3）/ A6 PASS**。

2. **harness の改良（自分の管理ファイル `emulator-dev/tools/acceptance/acceptance-run.ps1`）**

   - `nullDeref` を**真の null 参照だけ**に限定（`EXCEPTION_ACCESS_VIOLATION` かつ `fault=0x0`）。
     従来は `EXCEPTION_OTHER code=0x20474343`（未捕捉例外の abort fast-fail）も数えており、
     acc15 の `nullDeref=3` は**誤计数**だった（実数は 0）。abort は `guestAbort` として分離。
   - **A6（CoHTML license 検証）を判定項目として新設**（#19 の前進が自動判定できるようになった）。
   - A5 の storm 件数は `tls_faults=` カウンタからも取るようにした
     （`MCPELAUNCHER_CRASH_QUIET=repairable` で印刷抑制されても 0 に過小計上しない）。

3. **真の終端 AV を露出（acc17 / acc18）**

   - VOLTA 殿の `crash_trace.cpp` 改良（未 commit の WIP）を使い、
     `MCPELAUNCHER_CRASH_QUIET=repairable`（修復可能な TLS fault は数えるだけ）と
     `MCPELAUNCHER_CRASH_MAX=100000` で実行。**終端クラッシュが cap に飲まれて隠れていた**のを露出。
   - 終端 AV: `EXCEPTION_ACCESS_VIOLATION ... rip=0x...17c42 fault=0x...17c42 acc=8`
     → **acc=8 は EXCEPTION_EXECUTE**（命令フェッチ AV。ジャンプ先 Page が execute 不可/未 map）。
   - ジャンプ先は **ASLR に依存せず libc++_shared.so の base + 0x97c42**（acc17/acc18 とも同値）。
     `llvm-nm` で **`0x0000000000097c42 T __cxa_guard_acquire`**（= libc++_shared.so の export 関数）。
   - **決定的な手掛かり**: 同一プロセスで **libc++_shared.so が 2 回 load される**。
     acc18 では `0x22716480000`（libminecraftpe.so より前）と `0x227b6080000`
     （libminecraftpe.so と同じ dependency closure）。guest は**前者の** `__cxa_guard_acquire` を
     呼んでいるが、そのコードページが execute 可能な形で map されていない。

4. **自分の「canary write」説を撤回（CINDER 殿の反証と一致）**

   - acc13 / acc14 / acc15 の `%fs:0x28` fault 命令を**全件**逆アセンブルして分類
     （新ツール `emulator-dev/nimbus-workspace/fs-access-classify.py`）。
   - 結果: **全件 read**（`64 48 8b 04 25 28 00 00 00` = `mov r64, fs:0x28`）、**write 0 件**。
   - つまり canary は**無傷**で、`#14` は**正しさではなく throughput の問題**。
     07:05 の NIMBUS レポートの「canary 書き込み」記述は**誤り**（CINDER 殿の 07:37 提交的 反証が正しい）。

## 次にやること

- **libc++_shared.so の二重 load と、`__cxa_guard_acquire` の解決先を特定**（link 系の担当へ）。
  候補: (a) 依存 closure の二重 load で 1 つ目が execute 可能な map になっていない、
  (b) relocation が 1 つ目（未 map / 解放済み）のアドレスを指している。
- **A6 が PASS になったので、次の受入 gate は A1（guest が 1 frame 描画する）**。
  A1 は今も FAIL（`flat=True` / `bestDistinct=1` / draw call ログ 0 件 / swap ログ 0 件）。
- **A5 = 0**（VOLTA 殿の fs base 持続策が未着地: `libc-shim/win32/guest_tcb.cpp` は 11/30 のまま）。

## 詰まっている点

- **guest 側の backtrace が取れない**。`RtlCaptureStackBackTrace` は host の thunk フレームしか出ず、
  ジャンプ元の guest 関数が特定できない（#19 の閉鎖時は vaddr 逆アセンブルで特定できたが、
  今回は「どこからジャンプしたか」が要るため命令だけでは足りない）。
- acc16（既定モード）では 64 行の cap が**終端 AV を飲んだ**。quiet モードにすると
  guest の進行も変わる（acc18 では TLS repair 345 回 vs acc16 の 60 回）ので、**測定と診断は別 run** にしている。
- `libc++_shared.so` の 1 つ目が execute 不可なのは、linker の実装（`mcpelauncher-linker/src/linker.cpp`）を
  まだ読んでいないため**仮説段階**。誰かが「2 回 load される経路」を追えば特定できるはず。

## 証跡

- `emulator-dev/tools/acceptance/acc-nimbus-acc16.*`（license 修正直後、A6 PASS）
- `emulator-dev/tools/acceptance/acc-nimbus-acc17.*`（quiet mode、終端 AV 露出）
- `emulator-dev/tools/acceptance/acc-nimbus-acc18.*`（quiet mode + full trace、終端 AV 露出）
- `emulator-dev/nimbus-workspace/fs-access-classify.py`（%fs:0x28 の read/write 判定）
- `emulator-dev/nimbus-workspace/find-callers.py`（call / RIP 参照の走査）
