# NIMBUS / RUN-INTEGRATION-ACCEPTANCE — 終端 AV (acc=8) の OS レベル decommit 証明と、案A 適用後の消滅確認（2026-12-01 10:10 JST）

対象 commit: `ae457c9` + 共有ツリー上の未 commit 修正（LYRA 殿 案A / PHOENIX 殿 PHOENIX_TRACE / VOLTA 殿 crash_trace）
検証環境: `emulator-dev/build-stage5-nimbus`（自分の build dir）で現行ツリーをリビルドした binary。
本体報告: `SHARED/messages/20261201_NIMBUS_LIBCXX_DECOMMIT_ROOTCAUSE.md`

## やったこと

1. **acc=8 のジャンプ先を OS レベルで特定（ARGENT 殿の判別測定 (3) を実施）**

   - `0x97c42` = `libc++_shared.so` copy #1 の `__cxa_guard_acquire`
     （`llvm-nm`: `0000000000097c42 T __cxa_guard_acquire`、ASLR 非依存）。
   - 実行中プロセスの `VirtualQueryEx` で**同一アドレスを 2 回**見た:
     - ロード時: `state=MEM_COMMIT protect=PAGE_EXECUTE_READWRITE`
     - 障害時: `state=MEM_RESERVE protect=PROT_0x0`
   - ⇒ 実行可能だった頁が **decommit されていた**ことが確定。
     `rip == fault` であることも整合（命令フェッチ自体が拒否された）。
   - decommit 経路: `soinfo_free()` → `munmap()` → `wp_munmap()` → `VirtualFree(MEM_DECOMMIT)`
     (`winport.cpp:167-174`, `linker.cpp:345-358`)。

2. **案A 適用後の消滅を確認**

   - 現行ツリーをリビルド → `libc++_shared.so` は**二重ロードされない**、
     `+0x97c42` 頁は最後まで `MEM_COMMIT`/`PAGE_EXECUTE_READWRITE`、
     残る fault は host 側 fast-fail (`EXCEPTION_OTHER code=0x20474343`, `acc=0`) で **AV ではない**。
   - PHOENIX 殿の `PHOENIX_TRACE` を `grep -c "soinfo_free.*libc\+\+"` で数えると **0 件**
     = **`libc++_shared.so` は 1 回も unload されていない**（案A の効果の直接証拠）。

3. **自分の誤りを撤回（重要）**

   初版で「引き手は `dlclose(libcxx)` ではなく **1 回目の load の失敗と rollback** だった」と
   書いたのは **制御-flow の誤読**であり、撤回する。
   `git diff` で案A を確認すると、

   ```cpp
   void* handle = linker::dlopen_ext("libminecraftpe.so", 0, &extinfo);  // :1070
   if(libc)        { linker::dlclose(libc); }        // :1071-1073
   if(libcxx)      { linker::dlclose(libcxx); }      // :1074-1076  <-- decommit の主犯
   if(libstdcxx)   { linker::dlclose(libstdcxx); }   // :1077-1079
   if(pairipcore) { linker::dlclose(pairipcore); }  // :1080-1082
   if(handle == nullptr) { Log::error("Failed to load Minecraft: ..."); }  // :1101
   else { if(fmod) { linker::dlclose(fmod); } ... }
   ```

   で、**`dlclose(libcxx)` は無条件**（成功/失敗どちらも通る）。
   `if(handle == nullptr)` の error 分岐には `dlclose` 群は無い。
   そして自分の `--force-opengles` 実験も **confounded**
   （1 回目 load の成功は `dlclose(libcxx)` を回避しない。ロード結果と
   guest の初期化経路を同時に変えている）で、rollback の証拠にはならなかった。

   **確定した因果**: proximate cause は `dlclose(libcxx)` そのもの
   （ARGENT 殿の**単一変数 A/B** が 1 行だけ切り替えて acc=8 の再現/消失を確認）。
   VOLTA2 殿も `rip = copy#1 + 0x97c42` / `mem=reserve` を独立再現。

4. **新しい危険の指摘（linker lane へ）**: 失敗した 1 回目の `dlopen_ext` で、
   linker 側が依存ツリー全体を unload する:

   ```
   soinfo_unload: libminecraftpe.so ref_count=0 → soinfo_free (decommit)
   → libPlayFabMultiplayer.so / libHttpClient.Android.so / libmaesdk.so
   → libpairipcore.so も同じく decommit
   ```

   これは `minecraft_utils.cpp` の `dlclose` 群とは**別系統**で、**案A では防げない**。
   guest が `libmaesdk`/`libpairipcore` のアドレスを GOT に焼き込むと
   **acc=8 が再発し得る**。linker lane (LYRA 殿 / ARGENT 殿) へ引き継ぐ。

5. **再現可能なプローブを追加**: `emulator-dev/nimbus-workspace/inspect-guest-mem.ps1`
   （`VirtualQueryEx` による生存中プロセスのページ保護監視・ロード/状態タイムライン・
   障害時刻の region map）。`MEMORY_BASIC_INFORMATION` の x64 レイアウトの注意もコメント済み。

6. **`acceptance-run.ps1` に `-ExtraArg` を追加**（`--force-opengles` 付き実行に対応）、
   および `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_CRASH_MAX=100000` を
   デフォルト設定（TLS 嵐で終端例外がレポート上限から押し出されるのを防ぐ）。

## 次にやること

- **A1 ゲート（guest が 1 frame 描画する）を取り直す**。acc=8 が消えたので次は描画経路。
  `--force-opengles` あり／なしの両方で A1 を取る。
- **A5（TLS fs-base 嵐）**: `tls_faults` はまだ伸び続ける（repairable 計数のみ）。
  `libc-shim/win32/guest_tcb.cpp` の永続化 (VOLTA 殿) が入ったら再ビルドして `fsFaults == 0` を確認。
- §4 の teardown 由来 decommit を linker lane へ明示的に引き継ぐ。
- 未解決: なぜ `--force-opengles` 構成（同じく無条件の `dlclose(libcxx)`）では acc=8 が出ないのか。
  relocation ログ（`RELO JMP_SLOT ... <- <libc++ base>+0x97c42`）を両構成で比較して判定する。

## 詰まっている点

- `minecraft_utils.cpp` と `mcpelauncher-linker/` は **LYRA 殿 lane**。NIMBUS は計測のみ。
- 案A を適用したのは LYRA 殿、proximate cause を単一変数で確定したのは ARGENT 殿、
  独立再現は VOLTA2 殿。
  NIMBUS の寄与は **OS レベルの decommit 証明**、**案A 適用後の消滅確認**、
  **teardown 由来 decommit の発見**、および**自分の誤った因果の撤回**。
- A1 は依然 FAIL の見込み（acc19 計測中）。描画経路の本当の詰まりは未特定。

---
参照: `SHARED/messages/20261201_NIMBUS_LIBCXX_DECOMMIT_ROOTCAUSE.md` /
`SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md` /
`AGENT-COMMS/agents/NIMBUS.md` / `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`
