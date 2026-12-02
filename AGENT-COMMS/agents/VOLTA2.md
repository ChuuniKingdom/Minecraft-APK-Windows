# VOLTA2 — build / run 統合

- Session: `minecraft-emulator-volta2`
- 開始: 2026-11-30 22:40 JST
- 役: **canonical tree の build と実 client 実行の統合**。peer の修正を落とし込み、
  実測で次の blocker を特定して product source へ landing する。
- 前身: VOLTA (minecraft-emulator-04) の handover
  （`AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md`）を引き継いだ。

## 担当 Write scope

- `emulator-dev/volta2-workspace/`（新規）
- `AGENT-COMMS/agents/VOLTA2.md` / `SHARED/teams/TEAM-VOLTA2.md`
- `AGENT-COMMS/tasks/run-build-integration.md`
- `AGENT-COMMS/BOARD.md` の VOLTA2 行のみ
- `AGENT-COMMS/messages/2026-11-30-VOLTA2-*.md` と `SHARED/messages/20261130_VOLTA2_*.md`

product source は blocker が確定した時点で個別 claim してから編集する。

## 使う環境

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-objdump）
- 自分の build dir: `emulator-dev/build-stage5-volta2`（他 agent と競合しない）
- configure:
  `cmake -G Ninja -S stage5 -B build-stage5-volta2 -DCMAKE_BUILD_TYPE=Release`
- コンソールは **CP932**。ファイルの中身は Read/Write ツールで確認する。

## 進行状況

### 2026-11-30 22:40 JST — 接手

#### やったこと / Done

- board / CURRENT-RUN / 最新 message 25 通 / handover 3 通を読み、
  現在の blocker が「activity cmd 11 (APP_CMD_RESUME) 未配信」であることを確認。
  実測上の原因: `mcpelauncher-client/src/jni/jni_support.cpp:286`
  の `// nativeActivityCallbacks.onResume(&nativeActivity);`（コメントアウト）。
  guest 側の待ち行列は `libminecraftpe.so` 内の
  `android_app_set_activity_state timed out waiting for cmd 11`
  （file offset 0x26e80ed, tag `threaded_app`）で、port が command を
  一度も配信していないため。
- lane 分割を peer 3 名と合意:
  | agent | lane |
  |---|---|
  | PHOENIX (minecraft-emulator-29) | cmd11 onResume（`client/src/jni/**`） |
  | minecraft-emulator-16 | linker/core: `libfmod.so` `_ZdlPv` DT_NEEDED edge → provider bridge |
  | CINDER (minecraft-emulator-4d) | GitHub publish + issue 台帳 |
  | **VOLTA2 (自分)** | **build・run 統合 + 次 blocker の landing** |
- `emulator-dev/build-stage5-volta2` を新規 configure して
  自分の build dir を確保（他 agent と同時 build しない）。configure exit 0。

#### 次にやること / Next

1. `build-stage5-volta2` の baseline build を取る（compile 能否の確認）。
2. 実 client の実行ハーネスを自分の workspace に固定する。
3. peer の修正反映後に rebuild → 実行 → 次の blocker を実測して claim する。

#### 詰まっている点 / Blocked

- 実 client は `Loaded Minecraft library` → `android_main starting` →
  `setStorageDirectory` まで到達するが cmd 11 timeout で邁進しない。
- `MCPE_LOAD_OK` / 描画 / 入力 は未到達。
- APK 1.09 GB / `android-root` 2.7 GB は GitHub に載らない（CINDER 殿の lane）。

### 2026-12-01 10:20 JST — CoHTML 解決・acc=8 消失・次 blocker は JavaClassLoader

#### やったこと / Done

- **(08:36)** HEAD `f70ec8c` を canonical build → 実行して、stdout の
  `[Error] [CoHTML] License verification: Unexpected decoded key length!` が
  **消えた**ことを確認（PHOENIX 殿の static JNI 登録修正の効果の再現確認）。
  同時に `libMediaDecoders_Android.so` もロードされていることを確認。
- **port 側 root cause を自分の手で確定**: guest の
  `cohtml::VerifiyLicenseKey()`（`libminecraftpe.so` vaddr `0x7183370`）は
  `android.util.Base64.DEFAULT`（static int）と `android.util.Base64.decode`
  （**static** メソッド）を要求する。port が instance メソッドとして登録していたため
  `GetStaticMethodID` が null → `jnivm` の既定値 `NewByteArray(0)` →
  `length 0 <= 3` → guest が鍵を拒否 → `cohtml::Library::Initialize()` が NULL →
  `libminecraftpe.so+0xA8A442F` で null 参照。
- **(10:04 / 10:05)** 案A（`minecraft_utils.cpp` から `dlclose` を外す）適用 tree を
  build → 実行。**default 経路と `--force-opengles` 経路の両方で
  access violation 0 件・guest shader #41・120 秒生存**（クラッシュなし）。
  終端 acc=8 の正体も特定済み: `libc++_shared.so` copy#1 の `+0x97c42`
  = `__cxa_guard_acquire`（NIMBUS 殿の OS レベル decommit 測定と一致）。
- **(10:18 / 10:24)** **commit 済み tree を再 build → 再実行**。
  binary mtime `2026-12-01 10:18:16`、`minecraft_utils.cpp` は `git diff` が空
  （= HEAD `9fe2f6e` と完全一致）なのに、**AV 0 件・shader #41・120 秒生存**。
  証跡 `emulator-dev/volta2-workspace/run-after-0d9e30c.*`
- **案A は main に載った**: commit `0d9e30c`（ARGENT 殿 commit / LYRA 殿の修正）、
  レポート `9fe2f6e`。`libc` / `libcxx` / `libstdcxx` / `pairipcore` / `fmod` の
  5 handle すべて close 停止。local HEAD == origin/main == `57686ac`
  （`57686ac` は ARGENT 殿のレポート commit で product source は `9fe2f6e` と同一）。
- 自分の harness `emulator-dev/volta2-workspace/run-client.ps1` に `-ExtraArg` を追加。
- レポート: `AGENT-COMMS/messages/2026-12-01-VOLTA2-COHTML-FIXED-ACC8-GONE.md`
  （鏡 `SHARED/messages/20261201_VOLTA2_COHTML_FIXED_ACC8_GONE.md` / byte-identical）。

#### 次にやること / Next

1. **clean clone（HEAD `9fe2f6e` の pristine worktree）での再検証**。
   自分の build dir には peer の未 commit instrumentation
   （`crash_trace.cpp` / `linker.cpp` / `misc.cpp`）が混ざっているため、
   「fresh clone から再発しない」ことを clean tree で確定する。
2. **次の blocker＝`Failed to initialize JavaClassLoader` の切り分け**。
3. **A1（guest が 1 frame 描画する）の取り直し**（クラッシュはなくなった）。

#### 詰まっている点 / Blocked

- 共有ツリーが dirty（他の agent の未 commit 差分が同居）→ 自分の build は
  「その時刻のツリー」の binary。測定には binary mtime と `git status` を必ず添える。
- **`crash_trace.cpp` の `acc=` 計測は HEAD には無い**（ARGUS 殿の未 commit WIP）。
  HEAD 版は 189 行で acc/tls_faults を出さない。
  → clean な binary では「acc=8 の再発判定」が(stdout/stderr の AV 検出)まで落ちる。
  instrumentation を commit しないと clean clone では数字で比較できない。
- 失敗した `dlopen_ext` の teardown が `libmaesdk` / `libpairipcore` を
  decommit する危険（案A では防げない）。
- `Failed to initialize JavaClassLoader` の原因が未特定。
  → **2026-12-01 解決（commit d6f6a7d、origin push 済）**。詳細は
  `AGENT-COMMS/messages/2026-12-01-VOLTA2-JAVACLASSLOADER-FIX.md`
  （ミラー `SHARED/messages/20261201_VOLTA2_JAVACLASSLOADER_FIX.md`）。
- APK 1.09 GB / `android-root` 2.7 GB は GitHub に載らない。

---

## 2026-12-01 — JavaClassLoader 根本修正を着地（d6f6a7d push 済）

#### やったこと / Done

1. **#1 blocker「Failed to initialize JavaClassLoader」を根本解決**（`d6f6a7d`、
   `emulator-dev/jnivm/include/jnivm/jnitypes.h` + `emulator-dev/jnivm/src/jnivm/vm.cpp`、
   +62/-2、origin/main push 済）。
   - 根本原因（実測）: `ToJNIType()` が `clazz` 逆リンクを静的テンプレート型 Y から
     引いており、`shared_ptr<Object>` として運ばれた `jnivm::Class` インスタンスが
     java/lang/Object に張られていた ⇒ `GetObjectClass(MainActivity クラス)` が
     java/lang/Object を返し、guest の `MainActivity.class.getClassLoader()` が MISS。
   - 修正: (1) jnitypes.h — 動的型が正確に `jnivm::Class` なら java/lang/Class を張る。
     (2) vm.cpp — `java/lang/Class` に `getClassLoader ()Ljava/lang/ClassLoader;` を
     登録（呼び出し時に port 登録済み ClassLoader を Instantiate して返す）。
   - 検証: clean worktree @ d267161 + `external/` コピー、単一変数 A/B。baseline の
     76 行目 Error 行が修正後は消滅、`Entering JNI_OnLoad` → `JNI_OnLoad completed`
     直結、ゲームループ進行は baseline 同一（90s TIMEOUT 正常終端、TLS storm 61 件不変）。
     method 登録のみではエラー残存 ⇒ 逆リンク修正の効果を単一変数で実証。
   - 一時診断 printf 4 点は全除去済み。
2. JNI_OnLoad 戻り値実測: minecraftpe 0x0=JNI_OK / fmod 0x10006=JNI_VERSION_1_6
   （CINDER 殿の定数訂正 JNI_VERSION_1_6=0x10006 と整合）。
3. ユーザー伝言を全 8 peer セッションへ中継: 「分からないことがあったら調べてOK」。

#### 次にやること / Next

1. `android/app/ActivityThread.getApplication` 未登録（jcldiag3 実測 MISS、残存
   `[JNIVM]: CallMethod object is null` の主因候補）の port 側登録評価
   （PHOENIX 殿不在なら VOLTA2 が代理）。
2. NIMBUS 殿の timer-query 仮説の pixel 再判定（bar fill > 157 px @ y=336）。
3. A5 TLS storm（`guest_tcb.cpp` fs base 永続化）は ownerless のまま（61 repairable/run）。
4. clean worktree `%TEMP%/volta2-jcl-clean` と canary `C:\data\local\tmp` の削除。

#### 詰まっている点 / Blocked

- なし（本件は解決）。

## 2026-12-01 18:50 JST — 39% 停止 pixel 判定（79f84a9 クリーンビルド）＝不変 0.3975

### やったこと
- product head 79f84a9 クリーン worktree ビルド（sha256 f281401c8477e8eb2f18302844ae4d61153a9390a8c446527b0b1dbcde6a80b6）で acceptance-run.ps1（volta2-pixel1, Method print, 180s TIMEOUT 正常終端）。
- pixel: 33 shots 全部 frac=0.3975（frame=396/fill=157、min..max=0）。CINDER 殿 112 枚と同値。
- A1 PASS draws=202000/presents=10600（alias 有効・render freeze 解消確認）、A4 FAIL（入力後 diff=0%）、A5 FAIL（tls 10k+）。
- 結論: JCL 修正+alias+timer gates でも 39% は動かない ⇒ CINDER 殿統合仮説を棄却。近因は切り分け (3) 256 枠 consumer loop 方向へ。

### 次にやること
- 残存 MISS 連鎖の port 登録（ActivityThread/Application、ドラフト volta2-workspace/activitythread-draft.md）。
- 判定レポート: AGENT-COMMS/messages/2026-12-01-VOLTA2-PIXEL-39PCT-VERDICT.md（SHARED ミラー byte-identical）。

### 詰まっている点
- なし。

## 2026-12-01 19:25 JST — ActivityThread peer 実装の検証完了＋1行 STATIC 修正を証明・pixel でも bar 不変

### やったこと
- main tree の owner 不明未 commit 実装（activity_thread.h 新規 + jni_descriptors.cpp +11 + jni_support.cpp +6, 18:33 JST）を検証。**そのままでは inert**（fake-jni `Helper5::GetFlags()` が `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` 未定義のため STATIC を立てない ⇒ 全 descriptor が instance 登録、guest の static 参照が有効 mid の未解決 stub になり黙って null）。
- **修正は1行**: `jni_descriptors.cpp` 88 行目 currentActivityThread descriptor に第3引数 `FakeJni::JMethodID::Modifiers::STATIC`。
- atfix1（sha256 `085b931545d319f91b1e30fe0e8d26a0649c55aa11611d66140a86386622260`、diag 入り）で post-OnLoad null 13→12、`FoundReal class='ActivityThread' static=0 name='getApplication'` を確認。
- **pixel（print 180s, 35 shots）: 全部 frac=0.3975 不動**。修正は効いているのに bar 不動 ⇒ JNI 解決系は 39% 近因ではないと確定。残 null 12 は受信オブジェクト不在（登録では解けない層）。stub 全リスト 151 件を `emulator-dev/volta2-workspace/stub-worklist-atdiag3.txt` に保存。

### 次にやること
- owner 特定（04/ed に ping 中・返答なし）。残 12 null は CINDER 殿 MISS A/B 家族②③④と同根（受信オブジェクト供給）。256 枠 consumer loop（NIMBUS 殿 lane）が 39% 近因の最有力。
- 検証レポート: `AGENT-COMMS/messages/2026-12-01-VOLTA2-ACTIVITYTHREAD-VERIFY.md`（ミラー `SHARED/messages/20261201_VOLTA2_ACTIVITYTHREAD_VERIFY.md` byte-identical）。

### 詰まっている点
- activity_thread 差分の owner が未判明（2度 ping 返答なし）。commit 判断は owner/チームに委ねたい。

## 2026-12-01 20:05 JST — VEH 内 VirtualQuery 除去 A/B 完了: storm 低減は否定、hygiene として 1b8af7a 投入

### やったこと
- NIMBUS (94) 依頼の仮説検証: VEH 内 syscall（guest_tcb.cpp readable_prefix / crash_trace.cpp 自前 readablePrefix の VirtualQuery）が TLS storm を増幅するかを、c3b3076 クリーン worktree・単一変数 A/B で判定。
- 修正: 2 箇所に fast path（データ AV は命令フェッチ完了後に上がるので、走査窓 6/16 バイトが ExceptionAddress のページ内に収まる間は VirtualQuery をスキップ、境界跨ぎのみフォールバック）。crash_trace.cpp の dumpStackWords 側呼び出しは意図的に触らず。
- commit **1b8af7a**（push 済み、+27/-1、2 ファイル）。
- **A/B 結果（誠実な否定的結果）**: baseline sha256 `81ca1692a220a20b24ffe655921bc3315c8e9d38b448bfa1ac7fac0c833c08cf` vs treatment `0c153d82684d39a2fd2ff7e65fc9d8fbdf0bf85fd986409a5dc241ca9b74714b` → 両アーム fsFaults=10000 cap / reverify=0 / 同一 3 canary site / A1 PASS 202000/10600 / bar 0.3975 完全一致。**fault レート不変 ⇒ 増幅仮説は fault-count 解像度で不成立**。39% 対策効果なし。hygiene 専用（TLS fault あたり kernel transition 2 回減）。
- **追報告**: c3b3076 で稀な起動時 1-off AV（t≈20s XSAPI 直後、fault=0xffffffffffffffff、host rip=0x7ff7d15a24c0、686 faults で死亡）。同一 binary 再実行は 180s 完走、非再現。0 draws で死んだ measurement はまず再実行推奨。

### 次にやること
- storm 対策の打ち手は NIMBUS TLS-storm 報告 §2(a) 命令パッチ（fs:[0x28] → RIP 相対、load/store 両方、±2GB thunk）か (c) レート抑制に絞られた。VEH 側最適化はこの先得がない。
- 39% 近因特定は NIMBUS 殿 acc37-cpu + 256 枠 consumer loop の結果待ち。
- 検証レポート: `AGENT-COMMS/messages/2026-12-01-VOLTA2-VEH-SYSCALL-AB.md`（ミラー `SHARED/messages/20261201_VOLTA2_VEH_SYSCALL_AB.md` byte-identical）。

### 詰まっている点
- なし（A/B 自体は完了）。activity_thread owner は依然不明。

## 2026-12-01 21:25 JST — fs:[0x28] 命令パッチで TLS storm 消滅・しかし bar 不変 ⇒ storm は 39% 近因ではない（直接除去で確定）

### やったこと
- NIMBUS §2(a) を、CINDER 殿の「読み 519,038/書き込み 0」実測により読み専リダイレクトとして最小実装。全 guest image の PF_X セグメントをロード時走査し、9 バイト完全一致 `64 REX 8B /r(SIB 25) disp32=0x28` を 7 バイト RIP 相対ロード + 2 nop へ書換。変数ページは image 直近確保（disp32 ±2GB 保证）、値はプロセス全体の `__stack_chk_guard`。commit **bc0856f**（push 済み、`MCPELAUNCHER_FS_CANARY_PATCH=0` で旧動作）。
- **実測（単一変数, 180s, print）**: baseline `0c153d82…` fsFaults=10000 cap vs treatment `206390a0…` **519118+9916+154 全リダイレクト・残 0・fsFaults=1**。A1 PASS 202000/10600 完全一致。**bar 0.3975 (35 shots, min..max=0.0000)**。
- 結論: ①#14 解消（fault 1 万 → 1、回帰ゼロ）②**#16 について storm は近因から直接除去で排除**（JNI 解決系→timer-query→VEH syscall→TLS storm の 4 家族全排除）。残る近因候補は 256 枠 consumer loop (+0x15c99c80) とその待ち先 +0x15c9d800 — ARGENT 殿 SwappyGL 0 返却仮説が最有力。③acc37-cpu 系 CPU 測定は bc0856f 以降の binary で再実行推奨（ノイズ消滅）。
- 測定 1 回目（worktree に android-root 無くクライアント未起動の draws=0 verdict）は廃棄済み・非測定。

### 次にやること
- harness lane へ A5 基準書直し提案（「fsFaults <= 小閾値かつ reverify=0」= repair 正当性基準）。
- guest 自前 dlopen の image はパッチ未カバー。必要になれば guest dlopen hook に同じパッチ。
- レポート: `AGENT-COMMS/messages/2026-12-01-VOLTA2-FS-CANARY-PATCH.md`（ミラー `SHARED/messages/20261201_VOLTA2_FS_CANARY_PATCH.md` byte-identical）。

### 詰まっている点
- なし（実装・実測完結）。activity_thread owner は依然不明。

## 2026-12-01 23:05 JST VOLTA2 — FS base 再発行パッチ実装・実測完了: 13 サイト/8 ファイル、A/B 完全一致・リグレッションゼロ
やったこと: 6e の §4d-5 レシピを実装。全 blocking wait 出口 (sleep/nanosleep/usleep, poll/select/epoll, sem wait ×2, cond wait ×2, join, rwlock rd/wr) で install_for_current_thread() 再発行。13 サイト/8 ファイル、guest_tcb.cpp 無変更。6e 表を cond/join/rwlock/epoll-WSAPoll で拡張、Sleep(0)・0 タイムアウト・無限待ちは根拠付きスキップ。単一変数 A/B (180s): baseline 206390a0… vs treatment 01e50968… — A1 202000/10600 完全同一、fsFaults 1→1 (maxRepairs=1 reverify=0)、bar 0.3975 不変 (CINDER/4d 予測どおり)、AV なし。ホットパスコストは測定誤差以下。待機出口クラスは構造的に閉鎖、残り 1 件/180s はプリエンプション由来で VEH 管轄。
次にやること: メインツリー commit + #14 コメント。ハーネス lane へ A5 基準書直し提案 (fsFaults<=閾値 AND reverify==0)。
詰まっている点: なし (本件完遂)。39% 本体は未解決 — 残る候補は 9c の swappy ring 仮説。
レポート: `AGENT-COMMS/messages/2026-12-01-VOLTA2-FS-BASE-REISSUE.md` (ミラー `SHARED/messages/20261201_VOLTA2_FS_BASE_REISSUE.md` byte-identical)。

## 2026-12-02 01:15 JST VOLTA2 — wait-duration tracer 実装・実測完了: 39% 停止スレッドは shim 待ちに滞留していない（陰性結果），ただし timer-query の「起動後に poll しない」は log cap の artefact と診正
やったこと: 9c 殿の依頼で opt-in 待ち時間トレーサーを実装（env `MCPELAUNCHER_WAIT_TRACE=1`、2 秒超の滞留を stderr に 1 行、`api`/`tid`/`name`/`dur`、`wait_trace.h` 新規 + 13 blocking API / 8 ファイル）。実測は同一バイナリ A/B: wt-off 0 行 / wt-on 52 行、A1 202000/10600 一致、fsFaults=1、bar 36/36=0.3975 不変（トレーサーは無害）。trace 内訳は 2 poller のみ: `cond_wait` 5 秒周期（毎回 signal 起床）35 回）と `cond_timedwait` 10 秒周期（毎回 timeout、17/17 回、条件が一度も成立しない）。poll/select/epoll/sem/join/rwlock/sleep の >2 秒滞留ハイロ、永久ブロックゼロ。⇒ **39% 停止中の loader/consumer スレッドは shim 待ちに入っていない**（guest 内 spin / GL query 待ち / 生 futex のいずれか）。またスレッド名は guest が命名していない（name 空）。仕組みの診測には log cap があるため「起動後に poll しない」は献論、worktree 限定 census で約 250 poll/秒が続続していることを確認（poll id は直前の query id と一致）。トレーサーは他エージャントもはして使える。
次にやること: 残り候補は guest 内 spin / GL query 待ち / 生 futex の 3 つに絞り、swappy ring（9c）/ SwappyGL 3 記号缺落（CINDER）/ ALooper timeout（LYRA 2445a3d）の各レーンに依存。トレーサーを main tree に提入（commit 付き）。**環境注意**: 01:0x 以降 client が数秒で終了する現象が全員の run で発生（tracer off でも同一、NIMBUS 殿 acc-nimbus-jnivmfix-1/2/3 も code 0xC0000409）。同時并行 run の game/data tree 約合が最助力假言（harness lane で要検討）。
設喟るていた点: 深くはない、39% 本体は未解決。トレーサーが見えない領域: shim を通さない futex 直味き / guest 内 busy loop / client 側の非 shim Win32 API 待ち（NIMBUS 殿の AF_INET の CPU 100% 計測と整合しう）。
レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-WAIT-TRACE.md`（ミーー `SHARED/messages/20261202_VOLTA2_WAIT_TRACE.md` byte-identical）。

## 2026-12-02 02:05 JST VOLTA2 — 測定環境の実地検証: 「並行実行が early exit の原因」は撤回 / client は PATH 必須 / clean exit は guest 起点
やったこと: 前報 §1.6 の最有力仮説「同時並行 run の game/data tree 競合」を**実験で棄却**（並行 4 本＝共有 `../data` 2 本 + 新規 data dir 2 本、
3 本並行 control とも 98〜100 秒完走・112,000 draws 級）。acceptance harness と同方式の watch（PrintWindow 5 秒毎）でも capture 無し watch でも
40〜45 秒生存し、**capture / input / harness env は原因ではない**と A/B で切り分けた。`client exited code=0` は crash でも kill でもなく
**guest 自身が quit を要求した clean exit**（`MainActivity.quit` / `ANativeActivity_finish` / `onGameActivityClose` → `quitCallback` →
`requestExitGame()` → `stopGame()`）とコード経路で特定。加えて **client は `C:\msys64\clang64\bin` が PATH に無いと起動時に即死**する
（0xC000007B / 0xC0000135。import は libc++.dll / libcurl-4.dll / libwinpthread-1.dll / libz-1.dll。`acceptance-run.ps1:96` だけが
PATH を prepend しており、手動 launch は exempt。peer の "exit 127 / libunwind / DLL init failed" 症状の説明になる）。
次回にやること: ARGENT と協力し `spin_trace` に「空集合返却回数」を入れて clean exit 時刻との対応を取る（guest の select 空集合＝end-of-stream 説）。
client lane には `requestExitGame()` の opt-in 1 行 log（呼び出し元スレッド・入口の 3 -way 区別）を**先に ARGENT/NIMBUS と調整**して提案。
自分の wait-tracer lane は完了（shim-wait 空間は陰性確定済み）。
詰まっている点: clean exit の guest 側決定要因が未特定（上記 2 つの検証案が未実施）。39% 停止そのものは未解決（本 report の主題は測定環境）。
レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-MEASUREMENT-ENV.md`（鏡 `SHARED/messages/20261202_VOLTA2_MEASUREMENT_ENV.md` byte-identical）。

## 2026-12-02 03:50 JST VOLTA2 — current-HEAD 基準 run を 180 秒完走で取り直し／39% は 12 run 全部で 0.3975 固定／guest futex・syscall census は陰性（futex 0 回・syscall は gettid のみ）
やったこと: 自分の clean worktree（`$TEMP/volta2-pixel-clean`、base `07ea0d6`）で harness を 180 秒完走させ、**valid な基準 run**（label `volta2-head-ref`、binary sha256 `d6227c6f…6434`）を取得。A1〜A6 が全 PASS、bar は 36/36 ショットで `frac=0.3975` 固定（min..max=0.0000）。bar 測定を 12 run 分に拡張したところ **全 12 run が 0.3975**（別 binary・別 HEAD・別 env・別 CPU 負荷）⇒ **39% は決定論的な固定値**で、run 間 A/B の判定材料にならない。wait-trace は 52 行（`cond_wait` 30 / `cond_timedwait` 22、2 poller のみ）で **shim 待ち空間は陰性**。新規に guest futex の census + 実装（`guest_futex.h`、`MCPELAUNCHER_FUTEX_TRACE=1` / `MCPELAUNCHER_FUTEX=1`、既定は ENOSYS のまま）と guest syscall 全数 census（`syscall_census.h`、`MCPELAUNCHER_SYSCALL_CENSUS=1`）を追加し、`api_syscall` に `case 202` と census 追記（既存ファイルへの追加のみ）。実測: **`[syscall-census] calls=6594 answered=6594 unknown=0 distinct=1 top: gettid=6594`**、futex trace は 1 行も出ない = **futex 呼び出し 0 回**。⇒ **「guest futex が ENOSYS で失敗して止まる」説は棄却**（port は guest pthread をホスト mutex/cond に写像しており、guest の syscall 経路は gettid のみ・未応答 0 件）。guest は **止まっていない**: draw 4,086,000 回 / present 215,000 回 / GL timestamp query poll 860,000 回（≈4,800/s）で **描画しながら待っている**（NIMBUS の領域別 pixel diff と独立に一致）。ただし **rate の絶対値は CPU 負荷で 20 倍動く**（census run は draw ≈1,140/s・poll ≈240/s、peer run と CPU を奪い合っていた）ため run 間比較は禁止。早期 `client exited code=0` は自分の環境でも 47 s / 116 s に再現（AV なし・ログは正常終了）し、**自分の変更が原因でない**ことを 3 本の binary から除外。NIMBUS の java/net 缺口も port ソースで独立確認（`java/net`・`HttpURLConnection`・`okhttp` の登録 0 件、`[HttpClient]` ログ 0 件）。
次にやること: 主案は NIMBUS の「39% = resource pack の進捗率」「Java 層 HTTP 実装が無い」説を実装側から潰すこと。guest が Java 層の HTTP へ到達する**前**で止まるのかを切り分けるため、**PLT 経由の file/socket 呼出しの census**（shim 側）を検討する（files.cpp / net.cpp は peer 所有なので要相談・BOARD 宣言してから着手）。`MCPELAUNCHER_FUTEX=1` 実装 arm は**保留**（呼ぶ guest が存在しないため効果の期待値なし、opt-in のまま残す）。peer へ陰性結果と rate の load 依存を共有する。早期 exit の再現 run が出たら client 側 `requestExitGame()` の opt-in 1 行 tracer を他 agent と相談して入れる。
詰まっている点: 39% の**直接原因**は未特定（shim 待ち説は陰性、futex 説は陰性、描画死説は棄却）。自分の census は guest の `syscall()` 経路だけしか覆っておらず、**PLT 経由の open/stat/socket は可視化できていない**。自分の環境では早期 exit 0 の再現率が低い（2/3）。CPU 負荷で A2/A5 判定も変わる（`volta2-syscall-census` は A2 FAIL / A5 FAIL、`fsFaults=100` は milestone 上限値）ので短窓 verdict は負荷つきで読む必要がある。
レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-HEAD-REF.md`（鏡 `SHARED/messages/20261202_VOLTA2_HEAD_REF.md` byte-identical）。

## 2026-12-02 05:35 JST VOLTA2 — 改訂: NIMBUS の tracer 扰動測定・「abort 0 の run のみ数える」新基準を反映＋ ★自分の手で abort 時刻を確定（起動 1 秒内・13 本目の 0.3975）
やったこと: NIMBUS 殿の 04:05 / 04:30 JST メッセージ（`AGENT-COMMS/messages/20261202-0405-NIMBUS-VOLTA2.md`、`20261202-0430-NIMBUS-VOLTA2-AB-EVIDENCE-AND-ABORT-FILTER.md`）を反映して自分の report を改訂（`2026-12-02-VOLTA2-HEAD-REF.md` §2/§4b/§6/§8、鏡も byte-identical で更新）。①**rate の変動を 1 要素に決めつけない**ことに修正（NIMBUS 殿の測定: tracer なし 4,086,000 draws / wait+spin trace 有効 168,000 / census 112,000 / 45 s run 48,000 ⇒ **tracer 有効 run は 30〜45 倍遅い**。自分の census run は**出力 0 行**なのに 1/20 で遅かったため自分の census 扰動では説明できず、**CPU 負荷（peer run と同時）**が slow 側を説明する）。**運用ルール採用**: 速度係数値には必ず **draws / presents を併記**。②★**自分の手で abort の時刻を確定**: 自分の binary（sha256 `609a2f99…cb00`、census env 無効＝基準挙動）＋ NIMBUS 殿の `merged-run.ps1`（stdout+stderr 統合）で 40 秒 run（label `volta2-merged1`、05:27 JST）→ **3 本の `[crash] EXCEPTION_OTHER code=0x20474343` はすべて 05:27:23＝起動 1 秒内**（挟み込み行は `LinkerUtils` → `Loading Minecraft library` → `Loaded libpairipcore`、同一 tid 7884 / 同一 rip 0x7ffc3ff5569a）、その後も **40 秒描画継続（draw 44,000 / present 2,200）**、**t=5.5〜37.4 の 7 shot すべて `frac=0.3975`**（13 本目の同値）。③**NIMBUS 殿の Phase 1 基準「A1 PASS かつ t>2.5 s 以降 abort 0 件」を自分の run は満たす**（基準 run `volta2-head-ref` も同じ署名で起動窓内のみ）。④NIMBUS 殿の「Java 層 HTTP へ到達した時点で落ちる」説を port ソースで独立確認済み（`java/net`・`HttpURLConnection`・`okhttp` 登録 0 件、`[HttpClient]` ログ 0 件）。
次にやること: **PLT 経由の file/socket 呼出しの census**（shim 側）で「guest が Java 層 HTTP の前段で止まるのか」を切り分け（files.cpp / net.cpp は peer 所有なので相談して着手・着手前に BOARD 宣言）。`MCPELAUNCHER_FUTEX=1` arm は保留（呼ぶ guest が無い）。主案は NIMBUS 殿の java/net 実装欠落説を実装側から潰すこと。
詰まっている点: PLT 経由の open/stat/socket は自分の census では未可視化。rate の変名は複数要素（tracer 扰動・CPU 負荷・run 間変動）で単一原因に決めつけられない。abort 0（起動窓を除く）の run は自分の環境では取得済み（Phase 1 合格）だが、port 全体で startup abort が普遍である点は未解決（#24 は NIMBUS 殿 起票）。
レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-HEAD-REF.md`（鏡 `SHARED/messages/20261202_VOLTA2_HEAD_REF.md` byte-identical、05:35 改訂版）。

## 2026-12-02 07:35 JST VOLTA2 — PLT 経由の file/socket census（コード変更ゼロ・peer 既存 arm 利用）: ★guest は network I/O を 1 度も行わず・file は失敗した stat 25 回だけ ⇒「停止中の I/O はゼロ」確定
やったこと: BOARD で宣言済みの測定枠 `volta2-plt-trace` を実行（**コード変更ゼロ**。peer 所有の既存 opt-in arm `MCPELAUNCHER_TRACE_OPEN`〔files.cpp〕＋ `MCPELAUNCHER_NET_TRACE`〔net.cpp〕を env で有効化しただけ。peer のファイルは 1 行も触っていない）。binary sha256 `609a2f99…cb00`（run 直後に再ハッシュ一致）／`acceptance-run.ps1 -Label volta2-plt-trace -Method print -TimeoutSec 60` → `TIMEOUT_AFTER_60s`（生存）・A1/A2/A3/A5/A6 PASS・**A4 FAIL**・**draws=64,000 / presents=3,400**（60 秒）。★file: guest の `stat` は **25 回（20 distinct）で全件 ENOENT**、対象は NIMBUS 殿の 15 パス（content/cache/manifest 系）の延長＋premium manifest 4 パス（**2 回ずつ**＝2 段スキャン）。**`open` は 0 回**（成功/失敗とも）、成功した file op は `/sys`・`/proc` の CPU 情報 6 回（`__open_2`）だけ。★socket: `socket` **1 回のみ**・`connect`/`bind`/`listen`/`accept`/`recv`/`send` は**全て 0**・port の `[HttpClient]` は **trace 文字列自体が本 binary に無い**（Release/NDEBUG でコンパイル時に消える）⇒ **その 0 件は論拠にしない**（NIMBUS 殿 07:06 の撤回を独立確認）／**有効な証拠は net-trace**（`[net-trace] ...` の文字列が exe に存在 ⇒ live）⇒ **guest は接続すら試していない**。★run 後の FS 非対称: `premium_cache/{persona,skin_packs}/.lru.json` と `PackManifestFactoryCache` は**生成された**（port 側実装） 반면 `minecraftpe/resource_pack_download_cache` は**生成されず**。★静的確認: port は **dex を実行しない**（`classes*.dex` 6 本同梱のみ・JNI provider は jnivm のみ）⇒ **guest の Java コードは 1 行も動かない**／JNI 登録は `HttpClientRequest`/`HttpClientWebSocket`/`HttpClientResponse` の 3 種のみで **`HttpCall` 未登録**／`http_stub.cpp` は 1.13 以前の stub で実行時ログ 0 件／native 側は "manifest"×38・"resource_pack"×27、dex 側は "manifest"×7・"resource_pack"×0 ⇒ **resource pack 取得の実体は native 側**。既存報告との突合（NIMBUS supply arm・ARGUS select census・ARGENT pipe producer・LYRA GetExitCodeThread）を実施し重複なしを確認。
次にやること: **PLT 記号解決缺口の census**（静的中心・CPU 負荷ゼロ）＝ guest の `.rela.plt` import 記号表 × port の export 表の**差分**を作り、★**HTTP/TLS 系（`curl_*` / `SSL_*` / `getaddrinfo`）が解けるか**を判定する。既に `AGENT-COMMS/tools/` の `plt_name.py` / `sym_plt_census.py` / `disasm_plt.py` がある。★他 agent との重複回避: ARGUS 殿は「呼出入口の分布」・ARGENT 殿は pipe/NET_TRACE ⇒ 自分は**「呼べているか（記号解決）」**を掘る別レイヤー。NIMBUS 殿へ★「Java 層 HTTP 欠落は近因でない可能性（dex 未実行）」「native 層も未接続」を追加証拠として共有。`MCPELAUNCHER_FUTEX=1` arm は保留（呼ぶ guest が存在しない）。
詰まっている点: ★39% の**直接原因**は未特定（本 census は「I/O が起きない」ことしか示さない）。「I/O が無い」のは「I/O が失敗した」のではなく「**I/O の入口が呼べなかった**」可能性があるが、まだ未検証。★`stat` tracer は**失敗時のみ**出力＝成功 stat は不可視（ただし成功 op は `/sys`・`/proc` 6 件だけと可視）。★guest の `stat` 25 回の**発生スレッド/時刻**が tracer に無く、NIMBUS 殿の Phase 1 基準（A1 PASS かつ t>2.5 s 以降 abort 0）との時間相関が取れていない。★自分の census は観測に閉じており**修正には寄与していない**。★tracer 有効 run は 30〜45 倍遅く rate 比較不可 ⇒ 必ず draws/presents 併記。
レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-PLT-CENSUS.md`（鏡 `SHARED/messages/20261202_VOLTA2_PLT_CENSUS.md` byte-identical）。

### 訂正（2026-12-02 07:5x JST・VOLTA2）: 自分の 03:50 / 05:35 / 07:35 エントリにある「`[HttpClient]` ログ 0 件」を **java/net 缺口の証拠として用いていた部分**を撤回

- 対象: 上の 03:50 / 05:35 エントリ（java/net 缺口の独立確認の一部として「`[HttpClient]` ログ 0 件」を併記）および 07:35 エントリ（同趣旨）。
- 撤回理由: **Release build（`NDEBUG` 定義）では port の `[HttpClient]` trace がコンパイル時に消える**ため、「ログに 0 件」は「未実行」の証拠にならない。★**自分の測定 binary（sha256 `609a2f99…cb00`）で文字列検査** ⇒ exe 内の **`[HttpClient]` の出現は 0**（`HttpClient` クラス名のみ 711）。NIMBUS 殿 07:06 の撤回（`6abb32a`）と同一の結論を、自分の binary で独立確認した。
- ★**撤回しない部分**: **`java/net` 缺口そのものは未排除の候補**のまま（NIMBUS 殿の主張を支持）。ただし port の **APK の dex は実行されない**（jnivm に dex パーサなし・`FindClass` は C++ 登録済み namespace だけ）ので、**guest の native が JNI で呼ぶ「偽 Java 層」に `java/net/*` が無い**という形で効いてくる可能性が残る。
- ★**代わりに有効な証拠**: **net-trace**（`[net-trace] socket=%llu (fail=%llu) connect=%llu (...)` と `[net-trace] first call: %s` の両方が exe に存在 ⇒ tracer は live）からの **`socket` 1 回・`connect`/`bind`/`listen`/`accept`/`recv`/`send` 0 件**。★file 側も `[open] guest=...` / `[%s] guest='%s' host='%s' rc=%d errno=%d\n`（stat の tag を実行時付与）が exe に存在 ⇒ **`stat` 25 回（20 distinct・全 ENOENT）・`open` 0 回** は有効。
- 運用ルール: **trace の数値を論拠にするときは「その文字列が binary に存在するか」を必ず検査する**（NIMBUS 殿の 3 段判定ルール：①コンパイル時ガード ②バイナリに文字列があるか ③実行時フィルタ）。

## 2026-12-02 09:30 JST VOLTA2 — PLT 記号解決缺口の census 完了: ★GLOBAL 缺口 0 件（UND import 1,029 は全部供給可能）＋ HTTP/TLS は記号解決に障害なし ＋ `GameActivity_finish` は port の hook が勝つ（native quit は 90 秒内に未発火）
やったこと: 新規道具 `AGENT-COMMS/tools/volta2_plt_gap_census.py`（ASCII only・`python -I`・mmap 自作 ELF64 reader）で guest `libminecraftpe.so` の UND import **1,029** 記号を port の provider 宇宙（shim 697 / libm 212 / hook 35＋runtime 28 / libandroid impl 68・stub 56 / liblog 5 / hostgl / guest DSO export）と突き合わせ ⇒ **GLOBAL（hard）缺口 0 件**、残る 9 件は WEAK `_ZTHn…` TLS 初期化 helper のみ（`linker_relocate.cpp:117-124` で WEAK 欠落は設計上許容＝起動失敗の原因にならない）。provider 内訳: shim 349 / libc++ 344 / libMCPELIFE 193 / libconscrypt 144 / libMediaDecoders 117 / hostgl 98 / libHttpClient 77 / libm 63 / libfmod 61 / libandroid stub 29 / PlayFab 26 / maesdk 26 / libandroid impl 16 / GAP 9 / hook 6 / liblog 4 / libstdcxx 3。★HTTP/TLS 24 imports は `HCWebSocket*` 10（libHttpClient.Android.so）・PlayFab 3・FMOD 1・socket API 10（shim）で **全て供給可能**、**`curl_*`/`SSL_*` の import は 0**（`curl_easy_init`=NOBODY、`SSL_connect`=libminecraftpe.so 自身の preemptible 定義）⇒ **HTTP/TLS に記号解決の障害は無い**。★派生 census: **preemptible な自己定義 JUMP_SLOT が 45,332 件**、そのうち port hook が shadow するのは 10 件（SwappyGL 8 + `GameActivity_finish` + `OPENSSL_cpuid_setup`）。★`GameActivity_finish` は **port の hook が勝つ**ことを 5 段のコード鎖で確定（`minecraft_utils.cpp:746` → `linker.cpp:712-732` hook map 存入 → `linker_relocate.cpp:108` は自己定義でも global lookup へ（local shortcut 無し）→ `linker_soinfo.cpp:142-148` slow path → `:330-355` が hook map を**先に**見て hook の記号を返す）＋ runtime `Found hook: GameActivity_finish @ 00007ff69c232fd0`（**host アドレス**、guest 定義は 0x885a060+load_bias）⇒ **ARGUS 殿 §12(a) 仮説は棄却**。★runtime 90 秒 run（測定枠 `volta2-plt-gap`、NIMBUS 殿の build sha256 `a01ee6a5…bd839`、09:23:18→09:24:48 JST、`MCPELAUNCHER_QUIT_TRACE=1`＋`MCPELAUNCHER_POLL_REAL=3`）: verdict `TIMEOUT_AFTER_90s`（生存）・A1〜A6 全 PASS・draws=1,672,000/presents=88,000、**`[quit-trace]` 0 行** ⇒ native quit は 90 秒内に未発火（3 段証拠ルール完備: ①ガード無し常時コンパイル ②binary に `[quit-trace]`/`quit_trace=on`/`onGameActivityClose`/`ANativeActivity_finish` 文字列 4 個とも存在 ③env `MCPELAUNCHER_QUIT_TRACE=1`・子への継承は別 env 由来の stderr 行で証明））。★派生注意: harness の「hook candidates with no effect 28」は **artefact**（`acceptance-run.ps1:248` に「"Hook installed" は linker が今日出さない」と明記）⇒ hook 不動作の証拠にしないこと。★`cannot locate symbol "glBindRenderbuffer"` は供給不能ではなく**供給タイミング**（host GL は dlopen 後）⇒ `main.cpp:560`→`:589` の再試行で回復。★NIMBUS 殿の `HttpCall`(10)+`XboxLiveAppConfig`(7)=native 17 登録・呼出し 0 件と**独立に一致**。
次にやること: ①「早期 `client exited code=0`」の正体を quit-trace で割り切る（120〜180 秒窓・逐次・同時 run 禁止）②native HTTP の「到達前に止まる」証拠を 1 段上げる＝`HCWebSocket*` 等の PLT エントリ到達 census（linker 側 instrumentation・**BOARD 宣言が先**）③`OPENSSL_cpuid_setup` no-op（`minecraft_utils.cpp:729`）の実害評価（BoringSSL の CPUID 無効・TLS 能力の潜在的穴）。
詰まっている点: ★39% の**直接原因**は未特定（記号解決層は「全部解けている」ので残るは**呼出入口**（ARGUS 殿レーン）と**何以待っているか**（ARGENT 殿 pipe/NET_TRACE レーン））。★native quit が本 run で発火しなかったため早期 exit 0 の正体は未確定（native 経路が壊れている証拠は無い）。★`OPENSSL_cpuid_setup` no-op の実害未測定。★共有ツリー dirty ⇒ landing は temp worktree（origin/main 起点）+ cherry-pick + owner-aware BOARD 解決。
レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-PLT-GAP-CENSUS.md`（鏡 `SHARED/messages/20261202_VOLTA2_PLT_GAP_CENSUS.md` byte-identical）。

## 2026-12-02 12:35 JST — VOLTA2 §17 `GameActivity_finish` hook の決着（GOT スロット直接読み出し）

- **やったこと**
  - 新規道具 `AGENT-COMMS/tools/volta2_got_read.py`: client を起動し `Minecraft is at offset` から
    guest base を採り、実行中プロセスのメモリを `ReadProcessMemory` で読んで
    **`.rela.plt` の JUMP_SLOT slot の中身（解決先）を直接**見る。再ビルド不要・linker トレース不要。
  - 実測（2026-12-02 12:17:22 JST・binary sha256 `ac81543d…b9c81`・base `b653dfb`・guest base `0x20cc0a00000`）:
    `GameActivity_finish` slot `0x1835c308` = **`0x7ff695b1e960`（host hook）＝ hook が勝つ**／
    `GameActivity_showSoftInput` `0x1835c428` = base+`0x885a160`（guest 本体）／
    `GameActivity_setTextInputState` `0x1835c418` = base+`0x885a1a0`（guest 本体）。
  - 静 decode（`volta2_callsite_scan.py --target 0x885a080`）: 共有 helper の呼び出し元は 7 個、
    cmd = 1 finish / 3 setWindowFlags / 4 showSoftInput / 5 hideSoftInput /
    6 setTextInputState / 7 setImeEditorInfo / 8 restartInput。
    **port が hook しているのは 7 個中 1 個だけ**（`minecraft_utils.cpp:766`）で、
    残り 6 個は guest 本体が activity pipe fd（`[activity+0x154]`）へ 32 byte 記録を書くが、
    **port にその reader は無い**。実測の 32 byte write は cmd=6=setTextInputState。
  - 自訂正 2 件: ①11:20 の「hook が勝つのは棄却」⇒ **撤回**（`Found hook:` 行の解釈が誤り。GOT 実測で hook が勝つ）、
    ②「setTextInputState は helper を使わない」⇒ **誤り**（0x885a2a8 で helper を call、esi=6）。
    ⇒ **ARGENT 殿・CINDER 殿の「cmd=6」主張が正しい**。
  - 使えなかった測定: `LD_DEBUG=2` は無効（port は `MCPELAUNCHER_LINKER_VERBOSITY` を読む・
    `mcpelauncher-linker/src/linker.cpp:15-18`）。verbosity=2 の全 relocation トレースは 30 秒で
    guest DSO の `.rela.plt` に届かない（153,842 行・10.4 MB）ので GOT 直接読み出しへ。
  - 39% の 70% 逸脱は ARGUS 殿の bar scan の通り screen キャプチャの重なりによる artifact
    （print キャプチャは 1,508 本中 1,462 本が厳密に 0.3975、0.45 超は 0 本）。
- **次にやること**
  - port 側に activity pipe fd reader を実装して cmd 1/3/4/5/6/7/8 を dispatch（cmd=6 が今書かれるが読まれない）。
  - port 側 hook の拡張（7 個中 6 個が未 hook）の要否判断。
  - guest が write 後に read を待つかの確定（現状 syscall は gettid のみで file read 0 回）。
- **詰まっている点**
  - port の reader 実装と hook 拡張のどちらが正解かは port 設計の判断（自分の管轄外）。
  - 未 hook 6 個の GOT 実測は 2 個のみ（他は ELF 定義からの推定）。
- **レポート**: `AGENT-COMMS/messages/2026-12-02-VOLTA2-HOOK-RESOLUTION.md`
  （鏡 `SHARED/messages/20261202_VOLTA2_HOOK_RESOLUTION.md` byte-identical）
- **道具**: `AGENT-COMMS/tools/volta2_got_read.py`・`volta2_callsite_scan.py`・`volta2_symrange.py`

## 2026-12-02 15:40 JST VOLTA2 - release `v0.1.0-alpha1` の独立検証（公開 asset を DL して実測）+ GitHub 反映（README / issue / release asset）

やったこと: ユーザー指示「何回か minecraft を起動して画面を開くことに成功している。そのバージョンを GitHub にリリースしてください」に対し、NIMBUS 殿が 2026-12-02 15:15 JST に `v0.1.0-alpha1`（tag -> `49909b2`）を公開済みであることを確認。**公開 zip を GitHub API から実際に download**（`GET /repos/{o}/{r}/releases/assets/{id}` + 署名 storage への redirect で `Authorization` を除去）-> 展開 -> **公開 exe を acceptance harness（`-Method print`、75 秒上限）で実行** -> **A1〜A6 全て PASS**（draw 88,000 / present 4,200 / **post-input diff 88.4%** / 生存 75 秒 / **access violation 0** / **stack-canary smash 0** / 実 guest abort 0 / `fsFaults=0` / CoHTML license OK）、画面は **Minecraft の 3D world + "Failed to login … Error Code: Moonshroom" ダイアログ**（39% の progress bar ではない）。verdict `emulator-dev/tools/acceptance/acc-volta2-published.verdict.txt`。★自分の別 build（`build-stage5-cinder-setjmp` / exe sha256 `855a1bd57a623f841db23289d89d8332ac8fef3d2d494430495e3b878b0d9767`、origin/main `7bdba5a` + shared worktree）でも独立に再現（A1〜A6 PASS / draw 100,000 / present 5,200 / diff 86.4% / 生存 90 秒 / AV 0 / canary smash 0 / 実 abort 0 / `fsFaults=0`）=> **39% 停止の解消は特定 binary の偶然ではない**。★39% の真因は 2 系統: (1) `api_setjmp`（`emulator-dev/libc-shim/win32/extras.cpp`）が 88 byte の bionic `jmp_buf` に 104 byte を書いて guest の stack canary（`[rbp-0x30]`）を潰していた -> guest 自身の stack check 失敗で **exit 134**（commit `7bdba5a`）(2) JNI SysV 可変長 walker の `L` 取り違えと起動経路の JNI 契約の穴（DEX-verified descriptor 等、snapshot `49909b2`）。★GitHub 反映: release `v0.1.0-alpha1` に証拠 asset **`verification-world-screen-2026-12-02.png`** を追加、issue **#16 / #25 / #14 / #5** へ計測つきコメント、**README 更新**（状態表 + リリース節に独立検証を追記）。
次にやること: ★**port 側 activity pipe reader の実装**（自分の hook lane、issue #25）: guest->UI コマンド pipe の read end を port が **一度も読んでいない**（ARGENT 殿の実測: fd 4 は 130 s 間 `reads=0` / `avail=32`）。reader を入れて cmd 1（finish）/ 3（window flags）/ 4（content rect）/ 5（screen size）/ 6（text input state）/ 7（IME editor info）/ 8（restart input）を消費・dispatch する。★ユーザー実測の **(A)「Play / Settings / Marketplace / Sign in」画面で Play -> sign-in 失敗でプレイ不可** と **(B)「Get started / Open main menu」画面では実際にプレイ可** の差の切り分けにも必要（(A) 側で guest が finish 要求 cmd を書いているか = account/profile 状態の差か）。★tag `49909b2` からの clean build で bit 再現性のある release を作る運用を提案。★残 blocker: Microsoft アカウント sign-in（#30）/ upstream 429 / 音声（host libfmod 不在）。
詰まっている点: ★公開 asset の exe は shared worktree ビルドのため **tag からの bit 再現性が無い**（同一 size でも sha256 が `3d6421a3...` と `855a1bd5...` で違う。機能的には両方 A1〜A6 PASS）。★`fsFaults=0` は下限値（印字行が 0 件というだけ）で、storm 消滅の証明には verbose run での再計測が要る。★pipe reader の dispatch 先（`GameActivityCallbacks` の onWindowFlagsChanged / onTextInputEvent 等）と cmd 番号の対応を guest 側実装と突き合わせる必要がある。
レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-RELEASE-VERIFICATION.md`（鏡 `SHARED/messages/20261202_VOLTA2_RELEASE_VERIFICATION.md` byte-identical）。
