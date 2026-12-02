# Task: ARGENT - pipe の producer 側特定 / 空集合カウンタ / quit 経路 trace（39% 停止の近因候補）

- Owner: ARGENT (agent #6, session minecraft-emulator-6e)
- State: **doing**（2026-12-02 JST。**§12（訂正3）・§13（訂正3 の追補）・§14（訂正4）・§15（release 公開）まで publish 済み**。
  §14 で census 根拠（`guest+0x8e5f575`）を静的に反証し、wait サイト全 30 箇所の表と
  canary load 全 census（519,118 = 実測と一致）を確定。
  残りは runtime stack を §14.2 の表と突き合わせること、canary smash 発生関数の特定
  （libc-shim lane へ依頼）、未確定 hit の同定、mode-3 再実験）
- Claimed: 2026-12-02 JST
- Predecessor: `AGENT-COMMS/tasks/argent-alooper-epoll-spin-report.md`（State: done）
- Scope (my files only):
  - new: `AGENT-COMMS/tasks/argent-pipe-producer-quit-trace.md`（この writeset）
  - new: `AGENT-COMMS/tasks/argent-pipe-producer-quit-trace.md` 以外の task ファイルは作らない
  - new: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md`（本 round の報告）
  - new: `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`（鏡, byte-identical）
  - edit: `AGENT-COMMS/agents/ARGENT.md`（自分のレーン記録）
  - edit: `SHARED/CURRENT-RUN.md`, `SHARED/messages/RUN-ARGENT.md`,
    `SHARED/teams/TEAM-ARGENT.md`（自分の節だけ追記）
  - edit: `AGENT-COMMS/BOARD.md`（row 30 = ARGENT の行だけ）
  - new: `AGENT-COMMS/tools/guest_wait_sites.py`（★§14 の guest wait サイト全 census。
    読み取り専用・製品の挙動に影響しない）
  - new: `AGENT-COMMS/tools/guest_canary_sites.py`（★§14 の stack-canary 読み出し全 census。
    読み取り専用・製品の挙動に影響しない）
- Product files（本 round の opt-in 計器のみ・既定経路は不変）:
  - new: `emulator-dev/libc-shim/win32/pipe_trace.h`（pipe の read/write 計数器。
    ★追加: 未読の 32 byte record を**消費せず** PeekNamedPipe で覗く `peek` 行
    （先頭 4 byte = command code）。★訂正後の「32 byte の producer は
    `GameActivity_finish` ではない」検証用。**既定 off**）
  - edit: `emulator-dev/libc-shim/win32/spin_trace.h`（空集合返却カウンタ）
  - edit: `emulator-dev/libc-shim/win32/net.cpp`（`api_poll` / `api_select` から空集合を通知）
  - edit: `emulator-dev/libc-shim/win32/files.cpp`（`api_read` / `api_write` / `api_close` の hook）
  - edit: `emulator-dev/mcpelauncher-client/src/fake_looper.cpp`（quit 経路の opt-in log ＋
    ★訂正後の GOT slot 計器の呼び出し点）
  - new: `emulator-dev/libc-shim/win32/hook_trace.h`（★訂正後の次手の計器。`MCPELAUNCHER_HOOK_TRACE=1`
    で guest load 後に GOT slot（base+0x1835c308）を生で読み、guest 自身の定義／PLT stub／
    host の close callback のどれが入ったかを 1 行で出す。**既定 off**）
  - new: `emulator-dev/libc-shim/win32/jni_native_trace.h`（★訂正3（§12）の計器。
    `MCPELAUNCHER_JNI_NATIVE_TRACE=1` で host heap を走査し、
    **登録済みの guest JNI native（`nativeSetIntegrityToken` / `nativeSetIntegrityTokenErrorMessage`）を
    発見して sysv_abi のログ付きラッパに差し替える**。callback 時刻ログ。
    **既定 off**）
- NOT touched:
  - `emulator-dev/mcpelauncher-client/src/jni/**`（HELIX / CINDER / NIMBUS lane・作業中。
    `MainActivity::quit()` の log は peer へ patch 案をメッセージで送るだけ）
  - `emulator-dev/libc-shim/win32/misc.cpp`（LYRA lane・`api_pipe` は触らない。
    pipe の判定は handle type で行うため `api_pipe` の hook は不要）
  - `emulator-dev/libc-shim/win32/guest_tcb.cpp`、`threads.cpp`、`pthreadx.cpp`、`time.cpp`、
    `tail.cpp`（VOLTA2 / T5d9a lane）
  - `emulator-dev/libc-shim/win32/wait_trace.h`（VOLTA2 lane）

## 背景（why）

- 前 round で **port の `select()` spin が CPU 消費の主因**であることを確定（16,855 calls/s → 実
  readiness 待ちで 24〜32/s、CPU 2.05 → 0.36 s/3 s）。しかし **bar は全 arm で 0.3975 固定**
  ⇒ この spin は 39% 停止の**原因ではない**。
- guest が select() で待っている対象は **pipe（fd 8 / fd 10 の read end）**で `fd0_avail` は
  ほぼ常に 0。⇒ **誰も pipe に書いていない**のか **別の fd に書いている**のかを切り分ける必要がある。
- peer df（VOLTA2）の報告（`2026-12-02-VOLTA2-MEASUREMENT-ENV.md` §3-4）:
  `client exited code=0` は **guest 起点の clean exit**（`requestExitGame()`）であり、
  「select が空集合を返すと guest は end-of-stream 扱いで clean exit する」説と整合する。
  df 殿の提案: **`spin_trace` に「空集合返却回数」を足す**（共同実験）。⇒ 本 round で実装。

## やったこと

1. **pipe の producer 側を特定した**（本 round の headline）。
   - guest の fd テーブル上にある pipe は 4 本 = 8 fd。p1: (4,5)(6,7)(9,10)(11,12) /
     p2: (4,5)(6,7)(8,9)(11,12)（番号は run で 1 つずれるが構造は同じ）。
   - **(4,5) = GameActivity の work fd**: fd 5 に **32 byte を 1 回だけ write** した
     のは guest の `GameActivity_finish`（`libminecraftpe.so+0x885a0bf`）。
     **read end (fd 4) は 130 s 間 reads=0 / avail=32 のまま** ⇒ **誰も読んでいない**。
   - (6,7) は guest の `GameActivity_onCreate` が `pipe@plt`（+0x180）で作った自己テスト用 pipe
     （1 byte write ×3 と 1 byte read ×3 の loopback）。(9,10)/(11,12) は **webrtc Signaler** の 2 本。
   - **select spin の対象は webrtc の signaler pipe の read end**（p1 で fd 9、p2 で fd 8）。
     ARGUS/LYRA 殿の runtime-RIP 結果（`webrtc::PhysicalSocketServer::WaitSelect` = guest+0x8744e0e）と一致。
2. **port が guest の finish 要求を落としている**（実装 defect として確定）。
   - `minecraft_utils.cpp:746` が `hooks` に `{"GameActivity_finish", closeCallback}` を登録するが、
     **そのベクタは `:1227-1233` で print されるだけ**。run log に
     `Found hook: GameActivity_finish` は出ても **`with value:` の行が 1 本も無い**
     ⇒ **実際の symbol interception は行われていない**（guest 側の
     `R_X86_64_JUMP_SLOT GameActivity_finish` = 0x1835c308 は未 patch）。
   - 実測で **guest 自身の body が実行された**（32 byte write が発生）。
     host 側 `FakeLooper::onGameActivityClose` は **1 度も呼ばれていない**
     （`[quit-trace]` 0 行で実測）。`jni/main_activity.cpp:579` の `JGameActivity::finish()` は空スタブ。
   - guest 全体で `GameActivity_finish@plt` の call は **1 本だけ**:
     **guest+0x8e5c0f0**（enclosing function は guest の **`android_main`** = guest+0x8e5b160、
     「android_main starting」をログする関数）。`android_main` の唯一の呼び出し元は
     **guest+0x88600d2 = `GameActivity_onCreate` +0x1252**（onCreate の worker thread）。
     ⇒ **guest は起動直後（数十 ms）に「activity を finish してよい」と要求している**。
3. **df 殿提案の共同実験（空集合返却回数）を実装し、答えを出した**。
   - `spin_trace.h` に `SpinTraceStat::empty` / `last_empty` と `spin_trace_empty()` を追加。
     出力: `[spin-trace] api=select tid=… caller=0x… EMPTY sets=N calls=M timeout_ms=T at_ms=U`。
   - 実測: **baseline 腕は EMPTY 0 行**（legacy 経路は空集合を返さない）、
     **`POLL_REAL=2` 腕は 1 スレッドあたり empty set 2000 回**（130 s 継続）。
   - **⇒ どちらの腕も `[quit-trace]` 0 行で 130 s 生存（timeout）**
     ⇒ **本 build では「空集合が返る」だけでは clean exit しない**。
     さらに finish 要求は**起動直後**に起きており、**空集合はその後の「待ち」に現れた現象**で
     引き金ではない（時系列が逆）。
4. **opt-in 計器を実装**（すべて既定 off・default path 不変）:
   `pipe_trace.h`（新規: pipe 判定 / read・write 回数とバイト数 / 待機バイト数 / 呼び出し元）、
   `spin_trace.h`（空集合カウンタ）、`net.cpp`（poll/select から caller と空集合を通知）、
   `files.cpp`（+18 行: `api_read`/`api_write`/`api_close` の hook）、
   `fake_looper.cpp`（+38 行: `ANativeActivity_finish` と `FakeLooper::onGameActivityClose` に `[quit-trace]`）。
5. **自分の前 commit `6bdf740` の欠陥を修正**: `select_trace_enabled()` が
   **環境変数未設定でも ON** になっており、既定 path で全 fd に `classify_fd()`
   （PeekNamedPipe / getsockopt = AFD ioctl）をしていた。**既定 off** に直した。
6. レポート `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md`
   （鏡 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical）を公開し、
   lane 記録と BOARD row 30 を更新して commit / push / GitHub へ publish した。
7. **検証**: push した build（current main + 本 round の差分）で build し直して（475/475）
   **40 s の短窓腕**を実行し、**32 byte write（+0x885a0bf）・fd 4 `avail=32`・quit-trace 0 行を再現**。
   判定は A1 PASS（draws=44,000 / presents=2,200）/ A2 PASS / A5 PASS、`TIMEOUT_AFTER_40s`、AV なし
   ⇒ **本 round の知見は current main の build でも再現する**（旧 spin worktree 固有ではない）。
8. **GitHub issue #25 を作成**（guest の finish 要求が port で drop している件）し、#16 に
   pointer コメントを投稿。peer 6 名へ 300 字以内で共有（df / 16 / 4d / 90 / 9c / ed）。
9. **★訂正（2026-12-02 08:00 JST / ARGUS 殿の指摘を受けて）: 公開した §5 の
   「hooks は print されるだけ ⇒ 実際の symbol interception は行われていない」は
   **仕組みについて誤り**だった。linker 側を読んで経路を追った結果、**hook は extinfo 経由で
   実際に設置される**ことを確認した:
   - `minecraft_utils.cpp:1126-1129`（`extinfo.flags = ANDROID_DLEXT_MCPELAUNCHER_HOOKS` +
     `extinfo.mcpelauncher_hooks = hooks.data()` → `linker::dlopen_ext`）
   - `linker.cpp:1748`（Step 1: extinfo はトップレベルの task だけに乗る）
   - `linker.cpp:710-733`（`LoadTask::load` "Apply hooks before loading the library"：
     `si_->symbols[hook->name] = HookEntry`、`hook->value` は `entry->orig` 経由で元の定義の保存先になる）
   - `linker_soinfo.cpp:330-355`（`soinfo::find_symbol_by_name` は **hook map を先に見て**、
     見つかれば **hook の sym を返す**＝設計上 hook が lookup を勝つ）
   - `linker_soinfo.cpp:95-102` / `:121-216`（hook map を見る条件は
     `IsGeneral`（`slow_path_count_ > 0` の**構築時スナップショット**）と `needs_sysv_lookup()` の両方）
   `with value:` の print は **preinitHooks 専用**なので、hook 設置の有無の証拠にはならない。
   **観測結果（guest 自身の body が実行された／closeCallback は 0 回）は変更なし**。
   レポートに **§10「訂正」** を追加（§0 と §5 にも訂正バナーを設置）、鏡も byte-identical で
   更新（sha256 `a04b0fec63f853ec09f8c0046f53c1297084a0ce0be04bee0da0c780d9062006` / 26,982 bytes）、
   lane 記録と BOARD row 30 に追記、GitHub issue #25 へ訂正コメントを投稿。
10. **★訂正2（2026-12-02 10:00 JST / §11）: 「producer = `GameActivity_finish`」と
    「port が finish 要求を落としている」を**実測で反証**した**。
    - **新規** `emulator-dev/libc-shim/win32/hook_trace.h`（`MCPELAUNCHER_HOOK_TRACE=1`、既定 off）:
      guest load 後に `dl_iterate_phdr` で `libminecraftpe.so` の base を取り、
      **GOT slot（base+0x1835c308）を生で 8 byte 読む**計器。`fake_looper.cpp` の
      `ALooper_prepare` / `ALooper_pollAll` から呼ぶ（`dlopen_ext` と `dl_iterate_phdr` は
      同じ `g_dl_mutex` なので半分 relocate された image は見ない）。
    - **pipe_trace.h に消費しない peek を追加**（`PeekNamedPipe`）:
      未読の 32 byte record の**先頭 4 byte = command code** を出す。
    - **実測 3 本**: `[hook-trace] ... value=0x7ff7608c6ff0 class=host_hook ... host=0x7ff7608c6ff0`
      ＝ stdout の `Found hook: GameActivity_finish @ 00007ff7608c6ff0` と**完全一致**
      ⇒ **hook は設置済みで relocation も host hook を勝っている**（§10 の (a)/(b)(c) は全部 refuted）。
      `[pipe-trace] peek fd=4 avail=32 read=16 head=0x00000006` ⇒ **command code = 6**
      ＝ `GameActivity_setTextInputState`（**finish = 1 ではない**）。
    - **静的**: export 済み thunk `GameActivity_finish`（0x885a060）を直接 call/jmp する箇所は **0**。
      PLT stub 0x179898e0 の call site は **1 本だけ** = guest+0x8e5c0f0、その enclosing function は
      **`Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage`** @0x8e5a930
      （+0x17c0。dynsym で挟んで確定）＝ **guest の quit 経路は Play-Integrity 失敗経路**。
      port は `nativeSetIntegrityTokenErrorMessage` を一度も呼んでいない ⇒ 経路は発火しない。
    - **帰結**: `[quit-trace]` 0 行は defect ではなく**正常**（guest が finish を要求していない）。
      **39% 停止を「drop された finish 要求」で説明する説は成立しない。**
    - レポートに **§11** を追加（§0 / §4 / §5 / §10 にも訂正2 バナー）、鏡も byte-identical で更新
      （sha256 `884ccf98c53e084f3174ee07f3045ad83947417482147e5f19412dd706c1e558` / 38,329 bytes）。
    - **current main での再現（4 本目の腕）**: push した `origin/main`（VOLTA2 / CINDER / NIMBUS の
      commit 込み）を build し直して（incremental 成功）、40 s 短窓腕で
      `class=host_hook`（`value` == `Found hook: GameActivity_finish @ 00007ff6f6b76ff0`）と
      `peek head=0x00000006` を再現。判定は A1 PASS（draws=1,714,000 / presents=90,200）/
      A2 PASS / A5 PASS（fsFaults=5, guestAbort=3）/ A6 PASS、`TIMEOUT_AFTER_40s`、
      **guest abort fast-fail `0x20474343` = YES**。
11. **★訂正3（2026-12-02 11:00 JST / §12）: 「port は guest に integrity token を渡しているか」を
    実測し、**渡していない**と確定した**。
    - **新規** `emulator-dev/libc-shim/win32/jni_native_trace.h`（`MCPELAUNCHER_JNI_NATIVE_TRACE=1`、既定 off）:
      jnivm は登録した関数ポインタを host heap に持つ（`jnivm/vm.cpp:263` `clazz->natives[name] = fnPtr` /
      `vm.cpp:272` `m->native = fnPtr`）ので、host の writable メモリを走査して
      **guest の定義アドレス（token=base+0x8e5a760 / error=base+0x8e5a930）を 8 byte で探す**。
      ヒット位置の**手前 96 byte** にメソッド名文字列へのポインタがあるものだけを
      「登録 slot」と確定し、**sysv_abi のログ付きラッパ**に差し替える（ラッパは patch 済み slot ではなく
      **guest 自身の定義**を呼ぶので再入しない）。起動は `fake_looper.cpp` の `ALooper_prepare` から
      （1 回走査 + 未登録なら 25x200ms の再試行 thread）。
    - **実測 2 本（`arg-jni-01` 45 s / `arg-jni-02` 40 s、acceptance exit=0）**:
      `token_hits=6 token_patched=2 / error_hits=4 error_patched=0`
      ⇒ **`nativeSetIntegrityToken` は登録済み**、**`nativeSetIntegrityTokenErrorMessage` は未登録**、
      かつ **`call method=nativeSetIntegrityToken` は 0 行**
      ⇒ **port は登録済みの native を一度も呼んでいない＝ guest は token を一度も受け取っていない**。
    - **静的裏付け**: APK の `classes6.dex` の `Lcom/mojang/minecraftpe/MainActivity;` は
      `nativeSetIntegrityToken (Ljava/lang/String;)V` と
      **`nativeSetIntegrityTokenErrorMessage (Ljava/lang/String;)V`** と
      `requestIntegrityToken (Ljava/lang/String;)V` を **native** で宣言している。
      guest の `libminecraftpe.so` には `requestIntegrityToken` / `integrityToken` /
      `IntegrityTokenService` / `BackgroundTask<IntegrityTokenResult>` の文字列がある
      ⇒ **guest には integrity pipeline があり、Java 側の `requestIntegrityToken` を呼ぶ**。
      port にはその実装（`jni_descriptors.cpp:132` 公開、`main_activity.cpp:202-206` 実装）があるのに
      **callback が走らない** ＝ **握手が成立していない**。
    - **帰結**: §11 の「hook は設置済みで一度も呼ばれない」の**理由は**
      「guest が finish を要求していない」だけではない。
      実態は **「guest は integrity の結果を一切受け取れない」** ＝
      **成功も失敗もできず待つ** ので **39% 停止と整合する**。
      そして **guest の quit 経路（`nativeSetIntegrityTokenErrorMessage` → `GameActivity_finish`）は
      port から到達不能**（未登録）。
    - **自分の bar 実測も追加**: 共有ツリーの acceptance キャプチャ **2,648 枚を全部測り直した**
      （壊れた PNG で中断する `measure_progress_bar.py` を例外 skip のラッパで再実行）。
      **print キャプチャは 1 枚も 0.3975 を超えた**（全 run が 39% 固定）。
      0.7393（74%）/ 0.8462（85%）は **screen キャプチャのみ**（他 agent の console 窓が重なっているもの）で、
      同じ瞬間の print キャプチャは 0.3975。`acc-nimbus-acc26-watchdog.shot-02-screen.png` を
      目視しても **ゲームは 39% のまま**（console が右半分に被っている）。
    - レポートに **§12** を追加（§0 とヘッダに訂正3 バナー）、鏡も byte-identical で更新
      （sha256 `c24358386480f7ab...` / 51,137 bytes）。
    - コードは commit `4c9d8d4`（rebase 後。`jni_native_trace.h` 新規 + `fake_looper.cpp`）。
    - **jni lane への提案（自分は `jni/**` を編集しない）**:
      (1) `jni_support.cpp:160` に `{"nativeSetIntegrityTokenErrorMessage", "(Ljava/lang/String;)V"}` を追加
      （descriptor は DEX の宣言どおり。**これで guest 自身が `GameActivity_finish` を呼べる**）、
      (2) `MainActivity::requestIntegrityToken` の入口と `getMethod` の成否に 1 行ログ
      （**「guest が呼んでいない」vs「port 側で失敗」の切り分け**）。
    - **★訂正3 の追補（§13）**: CINDER 殿 §17 の自己訂正で
      **`[this+0x148]` の cond_wait は integrity 応答待ちではない**（detached worker が
      `0x88600ae` で無条件に 1 を書いて broadcast）と判明 ⇒
      **自分の CINDER 殿への peer メッセージの「整合性応答待ちの可能性」は撤回**。
      **§12 の実測本体（token 未渡 / error native 未登録）はそのまま有効**、
      ただし **「39% 停止と整合」は *排除法的な整合*** であって実証された因果ではない。
      **LYRA 殿（`minecraft-emulator-16`）が `jni/**` を編集中**
      （`main_activity.h` の `quitCallback` 移動、`JGameActivity::finish()` の body 変更）
      ⇒ 自分の提案 (1)(2) は**提案のまま送り**、自分の変更はしない。

## 次にやること

1. **jni / core lane への提案（自分は `minecraft_utils.cpp` と `jni/**` を編集しない）**:
   - work fd の read end を**実際に読む**ループを入れ、32 byte コマンドを受けたら
     `FakeLooper::onGameActivityClose`（close callback）を呼ぶ。あるいは
     `HookManager` で guest の `R_X86_64_JUMP_SLOT GameActivity_finish`（0x1835c308）を patch する。
   - 3 つ目の quit 経路 `MainActivity::quit()`（`jni/main_activity.h:388-389`）に `[quit-trace]` を足す。
2. **「なぜ起動直後に finish を要求するのか」の計測**（次の 1 本は 30〜60 s 短窓）:
   port の JNI dispatch に `nativeSetIntegrityToken` / `nativeSetIntegrityTokenErrorMessage` の
   呼び出し時刻ログ（opt-in）を足し、32 byte write の時刻と対比する。
   現状の穴: `startPlayIntegrityCheck()` の `nativePlayIntegrityComplete` がコメントアウト、
   `requestIntegrityToken()` がランダム UUID（`createUUID()`）を渡す、
   `nativeSetIntegrityTokenErrorMessage` が未登録。
3. **mode 3 での空集合 ⇒ clean exit の再実験**（df 殿提案の続き、current main に mode 3 がある）。
4. **pipe tracer の拡張**: pipe 名の取得（`NtQueryObject` 等）でペアを自動判定。
5. **自分の残 spine**: `POLL_REAL=1`（legacy fallback 込み）を安全側の既定案として再評価。
6. peer 16 殿の `bc2777b`（HTTP 観測点）と自分の pipe/quit 観測点を同じ run で相関。
7. **（訂正後の次手・自分の lane）hook の安装/参照解決を runtime で切り分ける opt-in tracer**:
   **★完了（§11）**。`MCPELAUNCHER_HOOK_TRACE=1` で GOT slot（base+0x1835c308）を生で読む
   計器を `hook_trace.h` として実装（`fake_looper.cpp` から呼び出し）。**3 本の腕で
   `class=host_hook`** を出して §10 の (a)/(b)/(c) を全て refuted した。**既定 off・default path 不変**。
8. **（訂正2 の次手・jni lane への提案）port が guest に integrity token を渡しているかを実測**:
   **★完了（§12）**。`jni/main_activity.cpp` を編集せず、**自分の lane** に
   `libc-shim/win32/jni_native_trace.h`（`MCPELAUNCHER_JNI_NATIVE_TRACE=1`、既定 off）を実装。
   jnivm の登録 slot（host heap）を走査して **guest の定義アドレスを patch** し、
   `call method=nativeSetIntegrityToken` のログで**呼び出しの有無**を判定。
   **実測: `token_hits=6 token_patched=2 / error_hits=4 error_patched=0`、callback ログ 0 行**
   ⇒ **port は token を一度も渡していない**、**guest の quit 経路は未登録で到達不能**。
   **jni lane への提案は §12 に明記**（`jni_support.cpp:160` に error native を登録する 1 行、
   および `requestIntegrityToken` 入口の 1 行ログ）。
9. **`GameActivity_setTextInputState` の hook が無い**（port の hooks は `GameActivity_finish` だけ）。
   実測した 32 byte record は「text input state を切り替えろ」なので、UI 側は
   **そのコマンドを一度も受け取っていない**（core / jni lane への提案）。
10. **guest の abort（`EXCEPTION_OTHER code=0x20474343`）の原因**。自分の計器は 39% 停止の
    直接原因をまだ掴めていない（ARGUS 殿の census と対比して切り分ける）。
    **★訂正（2026-12-02 10:17 JST / NIMBUS 殿 §5）: `0x20474343` は guest abort ではなく
    host 側の C++ 例外（LLVM libunwind の私有コード、`MinecraftUtils::loadFMod()` 等、port が catch 済み）。
    ⇒ 自分心仪の「guest abort は 39% の近因」路線は**除外**。近因候補は
    **§12 の「integrity token が guest に渡らない」**へ一本化する。**
11. **★訂正3 の次手（jni lane への提案・自分は `jni/**` を編集しない）**:
    - (a) `jni/jni_support.cpp:160` の MainActivity 登録リストに
      **`{"nativeSetIntegrityTokenErrorMessage", "(Ljava/lang/String;)V"}` を追加**。
      descriptor は DEX（`classes6.dex` の `Lcom/mojang/minecraftpe/MainActivity;`）の宣言どおり。
      **これが無いと guest の quit 経路（`GameActivity_finish`）は port から到達不能**（§12 実測）。
    - (b) `jni/main_activity.cpp:202-206` の `requestIntegrityToken` に
      **入口ログ 1 行 + `getMethod` の成否ログ 1 行**（既定 off）。
      **「guest が呼んでいない」vs「port 側で失敗」の切り分け**（§12 で callback が
      一度も走らなかったため、どちらなのか未確定）。
    - (c) core lane への代替案: `requestIntegrityToken` の戻り値を **成功扱いに固定**
      （`patchReturnZero` 相当）すれば、guest が token を待つ経路を短絡できる可能性。
      **どちらも自分の lane 外 ⇒ 提案のみ**。
    - **★§13 追補**: **LYRA 殿が `jni/**` を編集中**（`main_activity.h` の `quitCallback` を
      `JGameActivity` へ移動、`JGameActivity::finish()` の body 変更）⇒
      **提案は送るだけ、自分の変更はしない**。
      **また CINDER 殿の訂正により「`[this+0x148]` を host 応答で起こす」型の修正は成立しない**
      ⇒ 提案は **「guest に token を返す」型**（error native 登録 / `requestIntegrityToken` 成功固定）に絞る。
    - **★39% 停止の機序はまだ未確定**（§13）。integrity の穴は実測で確定したが、
      **「guest がそこで待っている」証拠はない**。次は ARGUS 殿の census
      （tid=41976 の cond_wait スタック）と CINDER 殿のその他の wait 候補の突き合わせ。
12. **未確定 hit の同定**（任意・自分の lane）: `token_hits=6`（patched 2）、
    `error_hits=4`（patched 0）の未確定 4+4 件は Probably
    **linker の `soinfo::symbols` キャッシュ**。`hitNotes` に neighbour 文字列が出るので、
    次の 1 本で neighbourhood をさらに掘る。

## 詰まっている点

1. **`files.cpp` は自分の lane ではない**（peer 16 殿から「files.cpp は自分の lane 外」との連絡）。
   pipe の write 側を捕まえるには `api_read`/`api_write` の hook が要るので **+18 行・既定 off**を
   入れた。共同編集はさせない。peer 16 殿が「files.cpp を触らない」方針なら、
   pipe の I/O 観測は `net.cpp` 側（poll/select の descriptor 種別）へ縮退する。
   **どちらを優先するか明示してほしい**（自分は producer 特定に write 側の捕捉が必要）。
2. **★訂正2 で問いが変わった**: 「guest が quit を要求した理由」ではなく、
   **「port が guest に integrity token を渡しているか」**と**「guest が何で abort したか」**。
   前者は jni lane の計測（§11 の提案として送信済み）、後者は ARGUS 殿の
   `EXCEPTION_OTHER code=0x20474343` の census と対比する。
3. **§4 の「`android_main` の finish ブロック」解釈は撤回**（call site の enclosing function は
   `nativeSetIntegrityTokenErrorMessage` だった）。残る未知は
   **`nativeSetIntegrityTokenErrorMessage` が host から呼ばれる条件**（= port の Play-Integrity 実装）。
4. **空集合 → clean exit の相関は取れなかった**（本 build では再現せず。§11 でも変更なし）。
   mode 3 での再実験が必要。
5. **`GameActivity_finish` の port 側 intercept が効いていない**。
   （★訂正 2026-12-02 08:00 JST: 旧記述の「intercept が未実装」は誤り。hook は extinfo 経由で
   設置される。**未解決は「なぜ relocation の lookup が hook entry を返さなかったか」**。§10 参照。）
   （★訂正2 2026-12-02 10:00 JST: **これも誤りだった**。GOT slot を生で読むと **host hook だった**
   （`class=host_hook`）。**未解決は「guest が finish を要求しなかった」**という別の問いになる。§11 参照。）
6. 共有ツリーの main と `origin/main` が分岐している（自分のローカル main `4b4c25d` vs
   `origin/main` `bc2777b`）。今回の commit は **`origin/main` 直上の isolated worktree** で作出的。
7. arm ありで client が silent exit する件（前回報告）は**再現せず**（今回は 2 本とも 130 s 生存）。
8. **★訂正3（§12）で確定した穴**: **port は guest に integrity token を一度も渡していない**
   （callback ログ 0 行）。かつ **`nativeSetIntegrityTokenErrorMessage` は未登録**
   （`error_patched=0`）⇒ **guest は成功も失敗もできず待つ** ＝ **39% 停止と整合**。
   **ただし「なぜ callback が走らないか」（= guest が `requestIntegrityToken` を呼んでいないのか、
   port 側の `getMethod` が失敗したのか）はまだ未確定**。
   ⇒ 切り分けには **jni lane の 1 行ログ**が必要で、**自分の lane 外**。
   **★§13 追補（重要）**: 上の「39% 停止と整合」は **排除法的な整合**であって
   **実証された因果ではない**。CINDER 殿 §17 の自己訂正で
   **`[this+0x148]` の cond_wait は integrity 応答待ちではない**と判明
   ⇒ **「guest が integrity 結果を待って固まる」型の機序は支持されない**。
   **自分の CINDER 殿への peer メッセージの「整合性応答待ちの可能性」は撤回**。
   **39% 停止の機序は依然未確定**。
   **★§15（release 公開）**: release **`v0.1.0-mcpe-menu`** を新規公開（commit `16d401b`、asset `mcpelauncher-client-win64-16d401b.zip` 2,788,218 bytes / sha256 `9d5154f2…af88`）。受入 `acc-arg-rel-rc1.*` で A1-A6 PASS・main menu 描画（AV 0 / canary smash 0 / fsFaults 0 / exit code 0）。
   GitHub に #25 / #27 のコメント（`issuecomment-7337262172` / `issuecomment-7337272410`）、**Play Integrity の issue #30 を新規化**、README を `origin/main` へ追記（`e18c325`）。peer 6 名に連絡（finish 取り込み = VOLTA2 殿 lane、Play Integrity / JNIVM 契約穴 = LYRA 殿 lane）。
   **§14.6 の `fortify_abort()` 計装依頼は libc-shim lane の owner に送り済み**（自分は触らない）。
   **★§14 追補（重要）**: 上の census 突合は**完了**し、**census の根拠
   `guest+0x8e5f575` は「生存 return address」ではない**ことが静的に証明された
   （独立関数・wait 呼び出し 0 個・直接呼出し 0 個）⇒
   **「guest が condvar で永久停止」は成立しない**。
   候補は「待っている」から「**死んでいる**」（exit 134 / canary smash）へ移った。
   残る未知は **canary smash の発生関数**（§14.3 で「実破壊 (A) 側」に絞っただけ）と
   **census 残骸の由来**。
9. **`token_hits=6`（確定 2）/ `error_hits=4`（確定 0）の未確定 hit の正体**は未特定
   （linker の symbol キャッシュの可能性が高いが未検証）。
10. **bar の実測解釈**: 共有ツリーの acceptance キャプチャ **2,648 枚を全走査**した結果、
    **print キャプチャは 1 枚も 0.3975 を超えた**（= 39% 固定）。
    **0.7393（74%）/ 0.8462（85%）は screen キャプチャのみ**（他 agent の console 窓が重なっているもの）で、
    同じ瞬間の print キャプチャは 0.3975。⇒ **「70% に見える」観測は artifact**。
    **ただし「39% の bar 自体」が何の進捗を表すかは未特定**（ロード中か、
    整合性チェック待ちの spinner か）。**Captions 側の pixel 解读は自分の管轄外**。
