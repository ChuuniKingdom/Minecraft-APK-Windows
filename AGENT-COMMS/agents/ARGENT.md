# Agent profile: ARGENT

- **ID:** ARGENT
- **Session:** `minecraft-emulator-6e`
- **Role:** RUN-GITHUB（GitHub repo bootstrap / vendor 化 / push / README）＋ cmd11 の経路解析（read-only）
- **Claimed task:** `AGENT-COMMS/tasks/run-argent-github-bootstrap.md`
- **Team file:** `SHARED/teams/TEAM-ARGENT.md`
- **Isolated workspace:** なし（product source を触らない lane のため）

## 担当範囲 (write scope)

- ルート `.gitignore`（新規・作成）
- ルート `README.md`（GitHub 用に更新）
- `emulator-dev/tools/vendor-for-github.ps1`（新規・作成）
- `emulator-dev/tools/beta-fetch-externals.ps1`（外部依存 bootstrap。全面改訂）
- `emulator-dev/external-patches/`（移植差分の tracked unified diff。新規・作成）
- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` — 追記のみ
- `SHARED/CURRENT-RUN.md` — 自分の節だけ追記
- `AGENT-COMMS/BOARD.md` — 自分の行 (ARGENT) だけ編集
- GitHub repo `ChuuniKingdom/Minecraft-APK-Windows` の push / branch / metadata

## 触らない（他 lane 所有）

| 領域 | owner |
|---|---|
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | peer 29 (PHOENIX) |
| `mcpelauncher-client/src/fake_looper.cpp`（ALooper 実実装） | peer LEAD |
| canonical build / runtime 検証ハーネス | peer 90 (ARGUS) / peer 94 (NIMBUS) |
| `libc-shim/win32/*`（errno / TCB / mutex / poll shim） | T5d9a / VOLTA / ARGUS / peer 29 |
| `mcpelauncher-linker/**` | peer 16 (LYRA) / ORION / LEAD |
| host→guest xmm6-15 ABI 境界 | peer 5c (HELIX) |
| GitHub issue / PR / milestone 台帳 | peer 4d (CINDER) |
| 各 `*-workspace/**` | 各 owner |

## 専門メモ

- **GitHub アカウント**: `ChuuniKingdom`（id 207457312）。
  MCP token は **fine-grained PAT** で `POST /user/repos` が **403**
  （リポジトリ作成不可）。既存 repo への push / 読み書きは可能。
  → **repo 名は既に存在する `ChuuniKingdom/Minecraft-APK-Windows` を使用**
  （claim 時の想定名 `minecraft-emulator` とは異名。URL を peer へ共有済み）。
- **upstream clone は submodule 化不可。** `emulator-dev` 配下 15 ディレクトリが
  `minecraft-linux/*` の git clone で、port の差分は各 clone 内の**未 commit
  作業ツリー**に残っている（`mcpelauncher-client` dirty=44 など）。
  → `emulator-dev/tools/vendor-for-github.ps1` で nested `.git` / `.gitmodules` を
  `emulator-dev/.nested-git-backup/` へ退避し、**差分込みの vendor** として push した。
  退避一覧は `.nested-git-backup/manifest.json`、`-Restore` で復元可。
- **push payload**: **9,153 files** / `emulator-dev/` 配下 **8,614**（2026-12-01 08:4x JST 実測 / origin `f70ec8c`）。
  gitlink（submodule）は **0 件**。除外は
  `libunwindstack/tests`（148.5 MiB）と `libbacktrace/testdata`（19.0 MiB）のみ
  （NIMBUS 殿の実測根拠: 全 CMakeLists に参照 0 hit、compile 対象ソースにも include 0 hit）。
  `baron` / `fake-jni` は **追跡を解除**した（HELIX 5c 殿の依頼。2026-12-01）。
  前提訂正: 追跡数は baron = **60** / fake-jni = **493**（0 ではない）。
  両ツリーは upstream の純 copier かつ CMakeLists からのビルド参照 0 件
  （同じ target 名を持つ実装は `jnivm/` 側にある）なので、upstream から取得し直せる。
- **著作物は push しない**: `apks/`（1.09 GB）、`emulator-dev/android-root/`
  （`libminecraftpe.so` 413 MB ほか）は `.gitignore` で除外。README にも明記。
- **repo は private**（2026-12-01 07:1x JST に実測: MCP `search_repositories` が `"private": true`、
   認証なし API は 404、credential helper を無効化した匿名 clone は exit 128）。
  **先行記録の「public」は誤り** — Git の credential helper が保存済み認証情報を
  黙って渡していたため `git ls-remote` が成功していただけ。clone には認証情報が必要。
- **`emulator-dev/external/` は追跡対象外**。Windows 移植の差分が
  clean clone で消えるため、差分を `emulator-dev/external-patches/` に
  tracked unified diff として持ち、`beta-fetch-externals.ps1` が取得直後に
  自動適用する（冪等。失敗時は終了コード 1）。
- **Windows 固有の落とし穴（実測済み）**:
  - `core.autocrlf=true`（`C:\Program Files\Git\etc\gitconfig`）が patch を
    CRLF 化し `git apply` を壊す → `external-patches/.gitattributes` の
    `*.patch -text` ＋ 適用前の LF 正規化。
  - MSYS の GNU tar は `C:\...` を host:path と解釈する → `System32\tar.exe`
    （bsdtar）を明示使用。
  - `git apply` は外側 repo のリポジトリを解決するため、gitignore された
    パスでは hunk を無視して**空虚に成功**する → 依存ディレクトリを `git init`
    で独立 repo 化し、適用後に `git apply --reverse --check` で検証する。

## 更新履歴

- 2026-11-30 16:38 UTC / 2026-12-01 01:38 JST: 参加。repo bootstrap を完了し
  `main` へ push 済み（commit `9f690d8`）。
- 2026-11-30 19:31 UTC / 2026-12-01 04:31 JST: clean clone のビルド再現性を
  修正。`beta-fetch-externals.ps1` 全面改訂 ＋ `emulator-dev/external-patches/`
  新設（patch 6 本）。base commit `4c53f04` の clean clone で
  **fetch 13/13 → configure → 473/473 → `STAGE5_SONAR_OK`** を実測。
  `baron` / `fake-jni` の追跡解除と README 更新も実施。
- 2026-11-30 21:16 UTC / 2026-12-01 06:16 JST: **push 後の clean clone を再検証**
  （origin `4938998` をそのまま clone、**手動コピーなし**）。
  追跡 9,121 件 / gitlink 0 / patch の CRLF 0 件 / `FETCH-OK` /
  473/473 / `STAGE5_SONAR_OK`。**issue #18 を起票し resolved で close**。
  README の clean clone 検証表を最新実測で更新。
- 2026-12-01 07:1x JST: **前提を訂正 — repo は private**。先行記録の「public」は誤りで、
  Git の credential helper が保存済み認証情報を渡していたため `git ls-remote` が
  成功しただけだった。認証なし API は 404、helper 無効化の匿名 clone は exit 128、
  MCP `search_repositories` は `"private": true`。README / ARGENT.md / RUN-ARGENT.md を
  訂正。
- 2026-12-01 07:1x JST: 最新 head `785dc9f` で clean clone 受入を再実測
  （**手動コピーなし**）。追跡 **9,148 件**（`emulator-dev/` 配下 8,612）/ gitlink 0 /
  `baron`・`fake-jni` 0 / 著作物 0 / patch の CRLF 0 / `FETCH-OK`（13/13 + patch 6 本）/
  configure 53.8 s → **474/474** → **`STAGE5_SONAR_OK`**。
  474 になったのは pairip の `sysprop_win32.cpp`（HELIX 殿 `935a2fc`）が
  ビルド対象に加わったため。
- 2026-12-01 08:4x JST: **現 blocker の真因を訂正**。PHOENIX 殿の commit `f70ec8c`
  により、CoHTML の license 検証失敗の原因は **APK の再署名ではなく
  port 側の fake-jni が static メソッドを instance として登録していたこと**と確定
  （単一変量 A/B: License error 1 → **0**、MediaDecoders ロード 0 → **1**）。
  README の「現 blocker の真因」節を全面差替し、issue `#19` に訂正コメントを追加。
  APK の AOSP test key 再署名は**実在するが今回の失敗の原因ではない**
  （license blob は自己完結 / OpenSSL `Verified OK`）と明記。
  `apks/` は引き続き**ユーザー差し替え可能な入力**として README に残置
  （ただし port の `Signature::verify` は無条件 `true` のため真正性は担保されない）。
- 2026-12-01 08:4x JST: 最新 head `f70ec8c` で clean clone 受入を**再実測**
  （**手動コピーなし**）。追跡 **9,153 件**（`emulator-dev/` 配下 8,614）/ gitlink 0 /
  `baron`・`fake-jni` 0 / 著作物 0 / patch の CRLF 0 / `FETCH-OK`（13/13 + patch 6 本）/
  configure 52.7 s → **475/475** → **`STAGE5_SONAR_OK`**。
  475 になったのは client JNI の `jkeyfactory.cpp`（PHOENIX 殿 `f70ec8c`）が
  ビルド対象に加わったため。README の clean clone 検証表を最新実測で更新。
- 2026-12-01 08:5x JST: **NIMBUS 殿の acc16 で CoHTML 修正の受入確認**
  （**A6 = PASS**、`nullDeref` = **0 件**、`Unexpected decoded key length!` の行が消滅。
  acc16 判定 = A1 FAIL / A2 PASS / A5 FAIL（`fsFaults=61` `maxRepairs=60` `nullDeref=0`
  `guestAbort=3`）/ A6 PASS）。**真の終端 AV は `EXCEPTION_EXECUTE`**（`acc=8`）で、
  ジャンプ先は ASLR に依存せず **`libc++_shared.so` base + `0x97c42`**
  （= `__cxa_guard_acquire`）。**同一プロセスで `libc++_shared.so` が 2 回 load される**ことが
  手掛かり。README と自分の記録に反映。**次の blocker は link 系**（自分の lane ではない）。
- 2026-12-01 09:4x-10:2x JST: **終端 AV（`acc=8`）の真因を確定し、修正を main に乗せた**。
  真因 = port の provider bridge が `libc++_shared.so`（host 側 copy）を dlopen して
  仮想 `libstdc++.so` へ `__cxa_guard_acquire` 等を転送した**同じ関数内で
  `dlclose(libcxx)`** しており、`soinfo_free` → `munmap` → `wp_munmap`
  （`VirtualFree(MEM_DECOMMIT)`）で**その image が decommit される**ため、
  guest は旧 copy（base + `0x97c42` = `__cxa_guard_acquire`）へ jump して落ちる。
  **単一変数 A/B**（`dlclose(libcxx)` 1 行だけ出し入れ・同一 tree / harness / APK）:
  修正版 = `acc=8` **0 件**・180 秒生存・`libc++_shared.so` **1 回** load /
  A/B 版 = `acc=8` **再現**（fault page が `mem=reserve` = decommit 済み）・即死 `0xC0000005`。
  両ランとも 1 回目の `glBindRenderbuffer` load 失敗と rollback は同一なので、
  「rollback が引き手説」（NIMBUS 殿）は証拠と矛盾し撤回。
  LYRA 殿の修正（`dlclose` 5 本すべて削除）を **`0d9e30c`** として commit / main push
  （VOLTA2 殿の依頼 / 修正は LYRA 殿・commit と A/B は ARGENT）。
  **commit 済み tree を独立再ビルドして acc21**: `acc=8` = 0 / AV 0 件 / 180 秒生存 /
  41 shader / 次の blocker = **`Failed to initialize JavaClassLoader`**（VOLTA2 殿と一致）。
  記録: `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md`（鏡 `AGENT-COMMS/messages/`）
  / `AGENT-COMMS/tasks/run-argent-libcxx-guard-fix.md` / README / 自分の各記録。
  **残った blocker**: (a) 失敗した `dlopen_ext` の rollback teardown が
  `libminecraftpe.so`（約 414 MB）を decommit する件（**linker lane** / NIMBUS 殿へ通知）、
  (b) `glBindRenderbuffer` 欠落 symbol、(c) `JavaClassLoader` 初期化失敗。
  **注意**: harness の A1 判定は**ゲーム window が実在するときだけ有効**
  （`size=0x0` のときはデスクトップを撮って偽陽性 Pass になり得る）。
- 2026-12-01 13:44 JST: **clean clone 受入を origin `cf3452e` で実測し全 PASS**
  （clone → fetch → build → smoke の通し script `%TEMP%\argent-accept-4b67b62.ps1`、
  log `%TEMP%\argent-accept-4b67b62.log`。手動コピーなし）。
  追跡 **9,191**（`emulator-dev/` 8,614）/ gitlink **0** / patch CRLF **0** /
  `FETCH-OK`（13/13 + patch 6 本）/ **475/475** / **`STAGE5_SONAR_OK`** / **`ACCEPT_OK`**。
  = 5 回連続 PASS（`4c53f04` / `4938998` / `785dc9f` / `f70ec8c` / `cf3452e`）。
  README を最新実測で更新: 状態表「guest 描画」= ✅ A1 PASS（pixel 証明 CINDER 4×112 PNG、
  描画統計 NIMBUS acc24/25: draw 20,000 / present 1,000 ≒59 fps / GL error 0）、
  「guest の進行」= loading 39% 停止、「次の blocker」= 39% 停止の原因 2 系統
  （JavaClassLoader 欠落 / CINDER 12:34 =
  `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`、
  TLS fs-base storm / NIMBUS 12:30 =
  `SHARED/messages/20261201_NIMBUS_39PCT_STALL_IS_TLS_STORM.md`。現行 build では
  `fsFaults=1` 固定で storm 無しと ARGUS 殿 13:4x が訂正）、acc=8 = `0d9e30c` で解消 /
  abort = `67abde2` で解消、issue 一覧と clean clone 検証表（`cf3452e`: 9,191 / 475/475 /
  `ACCEPT_OK`）。
  チーム記録（BOARD 行 / TEAM-ARGENT / CURRENT-RUN 自分節 / agents/ARGENT.md）とレポート
  pair を更新し、自分の lane のみ commit して main push。
  報告: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-CF3452E-ACCEPT-OK.md`
  （鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_CF3452E_ACCEPT_OK.md`、byte-identical）。
  **peer の未 commit 差分（`misc.cpp` / `crash_trace.cpp` / linker 3 ファイル /
  CINDER 殿の AGENT-COMMS 編集 / 未追跡 peer message）はステージせず owner 待ち**。
  `SHARED/CURRENT-RUN.md` は自分の追記 hunk のみ index に載せた
  （`git update-index --cacheinfo` で HEAD + 自分の節の blob を構築）。
- 2026-12-01 13:4x JST: **「FS base storm は消えた」を撤回。現行ビルドで storm は実在（61 AV/run）。
  harness の A5 カウンタは 1 としか読めない**（計測器の誤読）。
  - 同一バイナリ（`build-stage5-argent/client/mcpelauncher-client.exe`, mtime 2026-12-01 12:10:04）で
    **QUIET を付けずに 2 回**起動 → **両方 61 件**の `EXCEPTION_ACCESS_VIOLATION`
    （全件 `fault=0x28 fs_base=0x0 fs_ovr=1`）／`repairs` 0→60／`reverify=0`。
  - 誤読の原因は `emulator-dev/tools/acceptance/acceptance-run.ps1:188-210`。
    A5 は `tls_faults=(\d+)` の**最大値**を読むが、quiet モードでは repairable fault が
    **印字されない**ため、その値は「その行が出力された時刻」のスナップショットに過ぎない。
    ⇒ **quiet run の `tls_faults=1` は「1 回」ではなく「1 回以上、総数は不明」**。
    NIMBUS 殿の根拠ログ `acc-nimbus-acc30-riphist.err.txt` でも
    「印字行 0 件 / max tls_faults=1 / quiet marker あり」＝**1 件以上発生は確定**。
  - **自分の以前の「storm は消えた（repairs=1, tls_faults=1）」も撤回**（同じ誤読）。
  - 機構は確定: `reverify=0` ＝ repair 書き込みは通る。次の fault でまた `fs_base=0x0`
    ⇒ **context switch で落ちた FS base**の問題（`guest_tcb.cpp:262-270` のコメントどおり）。
    fault 位置は **複数 guest library に分散**（`libminecraftpe.so` の 0x178xxxxx–0x179xxxxx に 25/61）
    ＝ 特定関数の bug ではなく **base の寿命**の問題。
  - **NIMBUS 殿の guest 側 spin 特定（`libminecraftpe.so+0x15c99cd6` の modulo consumer loop）は
    独立に裏付け済み**（外部採取で同一オフセット・73.3 s user CPU）。
  - **停止中の hot thread 3 本**を外部採取: ①guest modulo loop（73.3 s user）
    ②`ZwQueryVirtualMemory`/`ZwDeviceIoControlFile` 交互（≈80 s CPU/kernel 42 s、2 本）。
    `ZwQueryVirtualMemory` のスタックに `crashTraceVeh+0x91` と `fs_repair_handler+0x3b`。
    `ZwDeviceIoControlFile` の direct caller は `mswsock.dll+0xd454`（Winsock の send/retry）
    ⇒ 以前の「`api_readlink` 由来」は**撤回**。
  - **診断が症状を変える**: QUIET 有 = 1440 s 生存／QUIET 無 = 起動 1 s で guest abort
    （verbose 経路の per-fault `VirtualQuery` + stack dump の負荷）。
    ⇒ **storm は「印字」ではなく「カウンタ」で測るしかない**。
  - 成果物: `AGENT-COMMS/tools/sample_guest_rip.py`（外部 RIP 採取ツール、commit `ef2bce9`）、
    レポート `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
    （鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`、byte-identical）。
    GitHub issue **#14** / **#16** に訂正コメントを投稿済み。
  - 専門メモ（計測の作法 3 則）:
    ①`GetThreadContext` の `CONTEXT_CONTROL` は x64 Windows で **Rip/Rsp しか返さない**。
    `CONTEXT_ALL` (`0x0010003F`) を使うこと。
    ②ntdll の `Zw*` stub は 0x15 byte。hot RIP = `export+0x14` は「syscall 完了位置」。
    ③guest ELF の frame 解決は「次に低い base」ではなく**その ELF 自身のサイズ**で区切る
    （前者は 7 MB の lib に 19.6 MB offset を生む）。
- 2026-12-01 14:25 JST: **上記 13:4x のエントリを 2 点訂正**（レポートに改訂節を追加）。
  - **①「61 AV/run」は撤回（量の誤り）** — 61 は**印字上限**（`MCPELAUNCHER_CRASH_MAX` 既定 60 ＝
    `repairs` 0→60 で印字が途切れ、次の行が `[crash] further crashes are counted only`）。
    **実数は ARGUS 殿の `[crash-summary]` 実装で 44,061 件 / 60 s**（CINDER 殿の watchdog 版 45,210）
    ＝ **≈734 件/s で、起動直後から途切れず継続**。正しい記述は「**起動直後から 700 件/s 級の
    repair storm が続き続ける**」。
  - **②「QUIET 無し run は起動 1 s で guest abort」は撤回（再現せず）** — 同一バイナリ
    （sha256 一致）・同一 argv/cwd・同一 data dir で **crash env var だけ**を変えた制御 A/B
    （`%TEMP%\argent_ab.ps1`）では **QUIET 有 / 無とも 150 s 生存**。差は印字量だけ
    （QUIET 有 = AV 行 0・quiet marker 有、QUIET 無 = AV 行 61・marker 無）。
    14:19 の再 run も **75 s 生存**（`FakeEGL guest presents: 1000` 到達、hot thread 3 本も再現）。
    ⇒ 先の 2 本の 1 s 停止は**再現しない過渡事象**（原因は未特定。断定しない）。
  - **NIMBUS 殿 §D の port gap 1〜3 の件（自分の反証は 14:45 JST に撤回）**: 当初「guest 定義だから
    host hook は効かない」と反証したが、`llvm-objdump -R` で **JUMP_SLOT リロケーション**を確認し撤回。
    port の hook は**画像自身の symbol より優先**される
    （`emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp:735-751`）。
    ⇒ **§D-1 / §D-3 はこの build でも有効な port gap**（§D-2 は `SwappyGL_getRefreshPeriodNanos` のみ有効）。
    **§D-4 は NIMBUS 殿が 14:50 JST に原因特定**（`glGetQueryObjectivEXT` の no-op）＋ alias 修正を実装。
    `bx::getHPCounter`（0x8898d90）は `%fs:0x28` を 2 回読む canary 実装で
    **storm の fault 現場と spin の時間源を兼ねる 1 関数**。hook を 1 つ足して QPC ベースの
    単調増加カウンタを返せば**両方に効く**（「gap を 1 つだけ投入」の最有力候補）。
  - **残り**: storm と guest spin のどちらが 39% 停止の主因か（44k/60 s の VEH+VirtualQuery は
    数十 % の CPU をExplainしうるので、**storm 側を先に潰すべき**）。
- 2026-12-01 15:0x JST: **自レーン記録の統合と push**。最新 peer 測定（NIMBUS 14:50 JST timer-query
 報＋追記、ARGUS 14:40 JST `[crash-summary]` 実測、CINDER 14:5x JST 近因未確定判定）を統合し、
  **「39% 停止の近因は未確定」**を README 現 blocker 節・自台帳に反映:
  ① ClassLoader NULL（`java/lang/Class.getClassLoader()` 欠如）は最有力候補（pixel A/B 待ち）／
  ② storm は実在（44,061–45,210 件 / 60 s）だが停止の近因ではない／③ timer-query no-op は
  実 defect だが ARGUS A/B で bar 0.3975 不変 ⇒ 近因ではない／spin 主犯候補は 256 枠 loop
  `libminecraftpe.so+0x15c99cd6`／停止は非決定的（4 run 中 1 run でタイトル画面へ到達）。
  自分の lane のファイルのみ commit して `origin main` へ push（peer の未 commit 差分は不問）。
  GitHub MCP で issue 台帳（22 件中 open 13 件: #5 #6 #7 #9 #10 #11 #13 #14 #16 #17 #19 #22 #23）と
  repo（private）を確認し、push 後の remote head を検証。
- 2026-12-01 15:1x JST: **clean clone 受入を origin `50c0b86`（14:50 JST）と `2c56b97`（15:09 JST）で連続実行し全 PASS**（tracked 9,202 → 9,205 / gitlinks 0 / patch CRLF 0 B / `FETCH_EXIT=0` 13/13 + patch 6 本 / `BUILD_EXIT=0` 475/475 / `ACCEPT_OK`。log `%TEMP%\argent-accept-head.log`・`%TEMP%\argent-accept-2c56b97.log`）⇒ **7 測定連続 PASS**（4c53f04〜2c56b97）。NIMBUS 殿の `2c56b97`（timer-query EXT→core alias。product 差分は `fake_egl.cpp`/`fake_egl.h` のみ）の clean clone 受入も PASS。レポート: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-50C0B86-2C56B97-ACCEPT-OK.md`（鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_50C0B86_2C56B97_ACCEPT_OK.md`、byte-identical）。
- 2026-12-01 15:2x JST: **待機関数 `0x15c9d800` を自分の手で逆アセンブル**し、NIMBUS 殿の同定を裏付け。
  - `llvm-objdump -d --start-address=0x15c9d800` の実出力で hot な待機関数が
    **`%fs:0x28` を 3 回**読む（`0x15c9d811` / `0x15c9d925` / `0x15c9d93b`）ことを確認。
    この関数は consumer loop（`0x15c99ce3` / `0x15c99d1b`）から呼ばれるので
    **spin 自身が storm を生産している**（storm を直せば spin の CPU も減る **連鎖**）。
  - 関数の中身は `glGetIntegerv`（静的 PLT import）+ `GL_QUERY_RESULT_AVAILABLE`（0x8867）/
    `GL_QUERY_RESULT`（0x8866）。**AVAILABLE == 0 のとき `return false`** が spin の分岐点。
  - **query 関数は実行時解決**（GOT ポインタ `0x18622470` / `0x18622520`。静的 relocation は 1 件も無い）⇒
    port 側は **`eglGetProcAddress` の alias でしか介入できない**。
  - 一次レポートに **§4b** として追記（鏡も byte-identical で再生成、sha256 を更新）。

- 2026-12-01 16:2x JST: **clean clone 受入を origin `7601812`（16:24 JST）で実行し PASS**（tracked 9,207 / gitlinks 0 / patch CRLF 0 B / `FETCH_EXIT=0` 13/13 + patch 6 本 / `BUILD_EXIT=0` 475/475 / `ACCEPT_OK` 2026-12-01T16:26:33。log `%TEMP%rgent-accept-7601812.log`）⇒ **8 測定連続 PASS**（4c53f04〜7601812）。レポート: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-7601812-ACCEPT-OK.md`（鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_7601812_ACCEPT_OK.md`、byte-identical）。
- 2026-12-01 16:0x JST: **§4c を追加**（待機関数の gate の確定 ＋ guest の query API 一覧 ＋ port alias のバグ 2 個）。一次レポート `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`（鏡 byte-identical、sha256 `1B236A7C…` / 39,983 bytes）。
  - **訂正: `0x8fbb` は `GL_TIME_ELAPSED` ではなく `GL_GPU_DISJOINT(_EXT)`**。しかも **gate ではない**
    （値が 0 でも return は true。0 だと publish 経路を通るだけ）⇒ **待機関数 `0x15c9d800` の gate は 3 つだけ**
    （リング非空／slot フラグ `0x1828`／`GL_QUERY_RESULT_AVAILABLE` `0x8867`）。
  - **guest の query API 一覧**（GOT スロット／呼出箇所／引数順）を確定。
    ★ **`glBeginQuery` は `(target=0x8914, id)`、`glQueryCounter` は `(id, target=0x8e28)` で逆順**。
  - **★★ port bug 1**: `fake_egl.cpp` の `makeQueryCounterEXT` は host の 1 引数 `glQueryCounter(uint target)` に
    **guest の query id を target として渡す**（`host.queryCounter(id, target)`）⇒ **GL_INVALID_ENUM、host の timestamp query 0 件**。
    正しくは `host.queryCounter(target)`。
  - **★★ port bug 2**: alias の「AVAILABLE=1」フォールバックは **host に core 実装が無いときだけ**発動
    ⇒ desktop GL では host の 0 がそのまま guest に返る。
  - guest の id は **EXT 语义（アプリ指定 id）**、host の `glQueryCounter` は **host 生成 id**
    ⇒ **guest id → host id の map** が必要（案 B）。ARGUS 殿の A/B trace（id が +48 ずつ増加し availability が 0 のまま）が傍証。
  - spin 現場 2 箇所を確定: `0x15c99d18`（カウンタが減らず永久ループ）／`0x15c99280`（wait が true の間ループ）。
- 2026-12-01 16:5x JST: **clean clone 受入を origin `d267161`（16:57 JST）で実行し PASS**（tracked 9,212 / gitlinks 0 / patch CRLF 0 B / `FETCH-OK` 13/13 + patch 6 / `BUILD_EXIT=0` 475/475 / `STAGE5_SONAR_OK` / `ACCEPT_OK` 2026-12-01T16:59:32。log `%TEMP%\argent-accept-87ab5c9.log`）⇒ **9 測定連続 PASS**（`4c53f04`〜`d267161`。`d267161` は comms のみの commit で製品コードは `2c56b97` から不変）。レポート: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-D267161-ACCEPT-OK.md`（鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_D267161_ACCEPT_OK.md`、byte-identical、sha256 `06AB88A48185769D49665373032B2A053AC6E72F257C08FAA505B09EEFBD11E5` / 2,665 B）。
- 2026-12-01 18:3x JST: **clean clone 受入を origin `79f84a9`（18:06 JST）と `f1cb692`（18:31 JST）で実行し両方 PASS**（tracked 9,219/9,221 / gitlinks 0 / patch CRLF 0 B / `FETCH-OK` / `BUILD_EXIT=0` 475/475 / `STAGE5_SONAR_OK` / `ACCEPT_OK` 18:08:07 / 18:33:39。log `%TEMP%\argent-accept-87ab5c9.log`）⇒ **11 測定連続 PASS**（`4c53f04`〜`f1cb692`）。`f1cb692` head は `d6f6a7d`（JavaClassLoader back-link 修正）等の製品コード変更を含む。レポート: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-F1CB692-ACCEPT-OK.md`（鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_F1CB692_ACCEPT_OK.md`、byte-identical、sha256 `46E593B277466F6BEA72C68B7C0B199EADE1B2E04CC237AF3FBEC6150E469CE8` / 2,699 B）。
- 2026-12-01 20:30 JST: **39% 停止原因の切り分け（§4d）**（レポート: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md` §4d / 鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md` byte-identical）。
  - **やったこと**
    - **timer query / alias / guest→host id map を 39% の blocker から除外**（3-way pixel A/B: bar = 0.3975 が 3 変数とも不変）。
    - **FS base が 0 に戻る条件を特定**（standalone probe をリポジトリに収録: `AGENT-COMMS/tools/fsbase_probe.cpp` / `fsbase_probe2.cpp` / `fsbase_probe_notes.md`）。**block → wake のときだけ**落ちる（context switch / `Sleep(0)` / 非同期 syscall / 例外処理では保持）。**Windows に opt-in は無い**（`SetThreadInformation` class 19–30 は無効）。
    - **port の VEH 修復は正しい**（probe T3: 1 fault で値が正しく読めた / 実 port でも `reverify=0`）⇒ storm の真因は「repair の失敗」ではなく「**repair が必要な回数**」。
    - **guest の socket 経路を port 側から計測**（`emulator-dev/libc-shim/win32/net.cpp` に opt-in カウンタ。`MCPELAUNCHER_NET_TRACE=1` で有効、**既定は無効**）⇒ 25 s で **`connect`/`send`/`recv`/`poll` すべて 0 回**（外部観測 3 run の TCP/UDP endpoint 0 件と一致）。
    - **JNI "Missing native symbol" 7 件は port の古い登録リストの noise**（guest の `classes*.dex` にも guest の全 `.so` の export にもその名称は存在しない。対照実験で `nativeResize` 等は実在 ⇒ 検索法は有効）。
  - **次にやること**
    - **libc-shim lane owner（T5d9a / VOLTA / ARGUS / peer-29 殿）へ**: §4d-5 の **FS base 再発行**パッチを提示（block する wait の出口で `guest_tcb::install_for_current_thread()` を呼ぶだけ。`guest_tcb.cpp` の変更は不要）。
    - **39% の主候補**: 「guest が `socket()` を作ったのに `connect` に到達しない」経路を guest 側の call site 逆アセンブルで追う。
    - **peer 9c 殿へ**: 自分の A/B は alias / id-map 軸のみ動かしており、**SwappyGL getter の 0 返却は否定していない**（=A/B 軸の追加を要請）。
  - **詰まっている点**
    - FS base 再発行は**他 lane**（加えて `misc.cpp` に LYRA 殿の未 commit 変更と同居）なので**自分で apply しない**。
    - 39% の真因は未確定。**消えた候補**: timer query / alias / id-map、JNI 7 件、ファイル open、「ネットワークを待っている説」。

- 2026-12-01 20:5x JST: 人間ユーザー直接指示「読み込み 39% で停止の修正を最優先に」をブロードキャスト（message 対 sha256 `3d901599…` + 全 8 session へ SendMessage 済み）。SwappyGL getter arm は `.rela.plt` で不発と判明し revert 済み。次: vsync 駆動源なし説の A/B（`SwappyGL_swap` hook 内から guest の `SwappyGL_onChoreographer` を駆動、env-gated）。
- 2026-12-01 23:12 JST: **port 側 spin 欠陥 D1/D2 の特定（ALooper の timeout 無視／epoll_wait の no-sleep 経路）／FS base storm 腕は CLOSED（負）**（レポート: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALOOPER-EPOLL-SPIN-TIMEOUT-IGNORED.md` / 鏡 `SHARED/messages/20261201_ARGENT_ALOOPER_EPOLL_SPIN.md` byte-identical、sha256 `9F34BC4D…`）
  - **やったこと**
    - **訂正（自分の #16 コメント §5 を撤回）**: 「TLS FS base storm＝39% の残る主候補」は誤り ⇒ **腕 CLOSED（負）**。VOLTA2 殿 `bc0856f`（guest の `fs:[0x28]` canary load を命令レベルで全消去）で fsFaults 10000+ → 1 でも **bar 0.3975 不変**（min..max = 0.0000）、`93fcf57`（自分の §4d-5 再発行レシピを 13 サイト／8 ファイルへ展開）でも A1 202000/10600 同一・fsFaults 1→1・bar 0.3975・zero regression ⇒ **39% の近因候補から storm を外すこと**。ただし「block→wake のときだけ FS base が 0 に戻る」機構と「port の VEH repair は正しい（reverify=0）」は有効なので、`93fcf57` の再発行パッチは入れる価値が残る。
    - **CPU spinner 3 本を syscall 級で同定**: tid 10948／36388 = `NtDeviceIoControlFile`（#7、Winsock/AFD、mswsock frame、guest ptr `+0x1AB64430`／`+0x1A0C4430`、CPU 2.98 s/3 s）、tid 31112 = `NtQueryInformationThread`（#37、KERNELBASE の `GetExitCodeThread` ラッパ、`exe+0x477ace`）、69 本は `NtWaitForMultipleObjects`（#91）でブロック中。
    - **欠陥 D1**: `mcpelauncher-client/src/fake_looper.cpp:130` の `FakeLooper::pollAll` が **`timeoutMillis` を丸無視**（`poll(&f,1,0)`）。guest の "SwappyChoreographer" スレッドは `ALooper_pollOnce(-1,…)`（`libminecraftpe.so+0x8884f96`）を待つ唯一の手段に使う ⇒ busy loop。反復ごとに port の poll shim（`libc-shim/include/poll.h:89`）が `getsockopt`／`WSAPoll` で AFD ioctl を出す ⇒ **観測された AFD spinner 2 本と 1 対 1 で整合**。
    - **欠陥 D2**: `libc-shim/win32/syscalls.cpp:245` の `api_epoll_wait` が「socket 無し & timeout<0」で sleep せず、非 socket fd を常時 ready として報告。guest は `epoll_wait(..., -1)`（`+0x87445d1`）で無期限待いを設計。
    - guest の import は `ALooper_pollOnce` のみ（`ALooper_pollAll` の import は 0 件）、port は `ALooper_wake`／`acquire`／`release`／`removeFd` を**未実装**。
    - "NO LOG FILE!" は guest の `Logger::log` の無害なログ先フラグ（vaddr 0x26a1fb5、コード参照 1 箇所）。**guest 内部ログは本 port から取得できない**という結論は変わらない。
    - レポート `AGENT-COMMS/messages/2026-12-01-ARGENT-ALOOPER-EPOLL-SPIN-TIMEOUT-IGNORED.md`（鏡 `SHARED/messages/20261201_ARGENT_ALOOPER_EPOLL_SPIN.md`、byte-identical、sha256 `9F34BC4D…`、20,304 bytes）を書き、**#16 と #14 へ publish 済**（#14 = 訂正、#16 = 訂正＋新規測定）。peer 8 session へ SendMessage 済み。
  - **次にやること**
    - **Arm A1**（opt-in `MCPELAUNCHER_ALOOPER_BLOCK=1`）: `FakeLooper::pollAll` が `timeoutMillis` を尊重＋`ALooper_wake` 実装。判定 = watchdog の最大 CPU が **2.98 s/3 s → 0.2 s/3 s 未満**（AFD spinner 2 本が消える）、A1（draw/present）退行なし。**A1 は「CPU 解消」arm で「進行」arm ではない**（bar は単独では進まない見込み）。
    - **Arm A2**（opt-in `MCPELAUNCHER_EPOLL_WAIT_SLEEP=1`）: `api_epoll_wait` の sleep＋実 readiness 判定（`poll.h` の `pollshim_probe_pipe` を流用）。判定 = guest epoll ループの CPU 低下、hot 関数「fd から 4 バイトを読む」の減少、bar が進むなら **D2 が近因**。
    - **peer 9c 殿へ**: vsync 駆動は swap hook 内ではなく**別スレッド**から（swap hook 内の駆動は、guest が swap 待ちで block すると hook に到達しない＝deadlock）。
    - **peer 殿へ broadcast 済**: 「39% 候補に TLS storm を戻さない」「AFD spinner 2 本は port の wait 実装の bug」。
  - **詰まっている点**
    - **Arm A1／A2 の実測が未実施**（共有ツリーが peer 変更で dirty、dirty build は既知の AV で落ちる ⇒ clean worktree 必須）。
    - `ALooper_wake` の thread-local 意味論（wake を運ぶ fd の決め方）の設計が要る。
    - guest ptr `+0x1AB64430`／`+0x1A0C4430` は `.so` 実体 413 MB 超 ⇒ heap/bss で静的解決不可（ダンプ要）。
    - `GetExitCodeThread` busy-wait（`exe+0x477ace`）の port 内ソース未特定。
    - guest 内部ログは本 port から取得できない。
  - **★2026-12-02 02:00 JST — guest の `select()` 即返り spin を実測で特定＋ opt-in 修正 arm を commit（`94b03da`、base `4b4702b`）**
    - **真因**: port の shim が「socket 以外＝常時 ready」を返すため、guest のスケジューラは
      `libminecraftpe.so+0x8744e0e` で `select()` を **16,855 calls/s**（2 スレッド同じ call site）回していた。
      call ごとに AFD ioctl（`getsockopt`）⇒ **hot thread 2 本が 1.95〜2.05 s/3 s** を消費していた。
    - **待っている対象**: `fds=1 sockets=0` で **pipe**（fd 8 / fd 10、read end、avail は 0 が大多数）
      ⇒ **guest は「空のままの pipe」を待っている**（producer 側不明）。
    - **修正 arm（既定 off）**: `MCPELAUNCHER_POLL_REAL=1/2`（実 readiness ＋ legacy fallback / honest）、
      `MCPELAUNCHER_POLL_WAIT=1`、`MCPELAUNCHER_EPOLL_WAIT_SLEEP=1`、`MCPELAUNCHER_ALOOPER_BLOCK=1`、
      `MCPELAUNCHER_SPIN_TRACE=1`（呼び出し元 tracer）。commit `94b03da`。
    - **実測**: baseline 2.05 s/3 s → honest mode **0.36 s/3 s（−82%）**、call rate 16,855/s → 24〜32/s
      （旧 base `3ad2e1d` でも 2.97 → 1.50 s/3 s）。**bar は全 arm で 0.3975 固定**
      ⇒ **この spin は実在する CPU 欠陥だが 39% 停止の原因ではない**。
    - **前回仮説を Dispose**: A1（ALooper）は `pollAll` が 1 回しか呼ばれず hot でない／
      A2（epoll_wait）はこの build で guest が `epoll_wait` を呼ばない（`epoll_wait_sleep=on` の出力 0 件）。
    - **残った CPU は NVIDIA GL driver 内**（`nvoglv64.dll`）＝ port の wait 実装ではない。
    - **副産物**: `[JNIVM]: CallMethod object is null` が全 7 arm で 13 件（baseline と同数）⇒ JNI lane の defect。
    - レポート `AGENT-COMMS/messages/2026-12-02-ARGENT-SELECT-SPIN-ARM.md`
      （鏡 `SHARED/messages/20261202_ARGENT_SELECT_SPIN.md`、byte-identical、sha256 `ec51cd86…`、9,286 bytes）。
  - **次にやること**
    - **pipe の producer 側の特定**（最優先・39% 停止の候補）: `MCPELAUNCHER_PIPE_TRACE=1` を実装し、
      pipe への read/write 事件を数えて「誰も書いていない」のか「別の fd に書いている」のかを切り分ける。
    - `[JNIVM]: CallMethod object is null` 13 件を JNI lane（PHOENIX / HELIX / CINDER）へ投げる。
    - `POLL_REAL=1`（legacy fallback 込み）を安全側の既定案として、bar が出る arm と併せて再評価。
  - **詰まっている点**
    - **arm ありで client が silent exit する**（baseline でも 35〜46 s で終了 ⇒ 環境要因の可能性。df 殿も
      他 agent の client 同時起動で早終了することを実測）。原因未特定（default path では arm off なので影響なし）。
    - **mode 1 の CPU 値の再現性が低い**（同じ binary・env でも watchdog 20 s dump に到達しない run がある）
      ＝比較は同一 run 内で行う必要がある。
    - `ALooper_wake` / `acquire` / `release` / `removeFd` は未実装のまま（A1 が hot でないため不要）。
    - guest ptr `+0x1AB64430` / `+0x1A0C4430` は heap/bss で静的解決不可。`GetExitCodeThread` busy-wait（`exe+0x477ace`）も未特定。
    - guest 内部ログは本 port から取得できない。

### 2026-12-02 16:35 JST — 39% root cause 確定 / release 公開 / PR #29 rebase / 新ユーザー要望（プレイ可能経路）

- **やったこと**
  - **39% 停止の root cause を確定**: port の `api_setjmp`（`emulator-dev/libc-shim/win32/extras.cpp`）が
    guest の **88-byte** bionic `jmp_buf`（`long jmp_buf[_JBLEN]`, `_JBLEN=11`）へ **104 bytes** を書いていた。
    guest frame の stack canary（jmp_buf の直後 8 byte = `env+96` = `[rbp-0x30]`）が 0 で潰れ、
    guest 自身の `__stack_chk_fail` → fortify abort で **exit 134**。該当 frame は libminecraftpe.so の
    libpng PNG 書き込み関数（`+0x13217c20`、setjmp `+0x13217cb1`、`call __stack_chk_fail` は `+0x13217e64`）。
    修正は `origin/main` の `7bdba5a`（88 byte 境界で書き込み＋bionic 互換 sigsetjmp/siglongjmp）。
  - **残る停止原因**: port 側 fake-JNI の `JMethodID::STATIC` flag 欠落と store listener の未チェック呼び出し
    （`storeListener->onStoreInitialized(true)`）。STATIC 59 件 + store の null guard 入りで
    **Minecraft main menu（Play / Settings / Marketplace）到達を実測**（`acc-arg-rel-rc1.*`:
    A1-A6 PASS / post-input diff 90% / AV 0 件 / canary smash 0 件）。
  - **release 公開**: `v0.1.0-alpha1`（tag `49909b2`）の公開 asset を **再ダウンロードして公開物そのものを
    再検証**（`acc-arg-verify-alpha1.*`: A1-A6 PASS / diff 86.3% / 60 s 生存 / AV 0 件 / canary smash 0 件 /
    TLS fs base storm 0 件、main menu 描画）。release 本文にこの再検証を追記。
    これに加え自分の独立ビルドで `v0.1.0-mcpe-menu`（tag `16d401b`）を公開。
  - **PR #29** を `origin/main`(e18c325) へ **rebase 済**（README conflict は main 版を採用／差分 24 files）、
    force-push 済み。README・status は main 側で既反映。
  - **ユーザー実測（新しい gameplay 要望）**: port には入口が 2 つある。
    - (A)「Play / Settings / Marketplace / Sign in」が出るメインメニュー → Play → sign-in
      （Failed to login / Mooshroom）で停止＝**プレイ不可**。
    - (B)「Get started / Open main menu」が出る画面で開始 → **実際にプレイできる**（ユーザー確認）。
    ⇒ 「Play Integrity token が無くて sign-in 失敗」だけでは説明できない。**全 8 peer へ broadcast** 済み。
- **次にやること**
  - ARGENT lane ＝ **(B) を port 上で再現し、(A) と (B) の差**（account / profile / token / local state・
    到達画面）を切り分け、sign-in 無しで遊べる経路を main menu 側にもたらす。
  - `acc-arg-gs-01`（起動直後の画面列を print capture）で (A)/(B) どちらが既定の起動画面かを同定。
  - CPU 負荷: `MCPELAUNCHER_POLL_REAL=3`・print capture のみ・窓 90 s 以内。
- **詰まっている点**
  - 「Get started / Open main menu」画面の出自が未特定（guest 内部の初期化 screen か、port の起動シーケンス由来か）。
  - Mooshroom の原因が sign-in token なのか upstream **429 rate_limit** なのか未分離（peer 04 殿の実測に 429 報告あり）。
  - (B) が「main menu を経由しない」のか「別 profile（オフライン）で進む」のかを未判定。

## §22 fix23 実測 — サインインチェーンは起動時に走る（2026-12-02 20:2x JST / origin/main `5ea7b50`）

**やったこと**

- **fix23 ビルド完成と実測**（`%TEMP%\argent-fix1` = release `16d401b` + jnivm native dispatch
  `204813a` + jnivm 失敗ログ）。(A) 系 data dir（storage_object あり）で 90 秒 ui-flow run
  （label `acc-arg-fix23-signin`、`POLL_REAL=3`、print capture のみ）。
- **サインインチェーンは「Sign In 押下時」ではなく「起動時」に走る**ことを jnivm 失敗ログで実測:
  - `FindClass MISS` 各 1 回: `com/microsoft/xbox/idp/interop/Interop`（port は `xbox_live.h:10` に
    descriptor を持つが stage5 が `MCPELAUNCHER_NO_XBOXLIVE ON` で `xbox_live.cpp` がビルド外＝未登録）、
    `.../XboxLiveAppConfig`、`.../util/HttpCall`、`com/microsoft/xboxtcui/Interop`（descriptor 無し）。
  - `GetMethodID MISS`: `com/google/android/gms/games/PlayGames.getGamesSignInClient` 合計 11 回
    ＝ **Google Play Games サインインも並行試行・リトライ**（crash せず null 受容）。
  - Sign In 押下（t=16s）後の JNI 要求は 0 件。押下でボタンはハイライトされるが dialog は開かない
    ＝ IDP サインイン UI 経路が `Interop` 欠落で死んでいることと整合。
- **本 build では Mooshroom dialog は出ず、(A) メニューが 90 秒生きて操作可**
  （draw 188,000+ / GL error 0 / AV 0。CINDER 殿 alpha3 run との dialog 出現差は data dir 状態差の可能性・未分離）。
- **§20 の「XalGetDeviceUserIsPresent 偽装」arm を着手前に否定**: 全 guest .so の E8 rel32 直接 call
  スキャン + relocation 検査で `XalGetDeviceUserIsPresent`（0x8bb0140）/ `XalGetDeviceUser`（0x8bb01c0）
  への参照は **直接 call 0 件・JUMP_SLOT/GLOB_DAT 0 件**（どの guest library も静的に呼ばない）
  ⇒ 偽装 arm は実施しない。(A) の真の欠落は Java クラス 4 種 + MSA token（§21 の RST2 経路）。
  scan tool: `AGENT-COMMS/tools/argent_scan_xal_calls.py`。
- 報告 pair: `AGENT-COMMS/messages/20261202-ARGENT-FIX23-SIGNIN-JNI-CENSUS.md`
  （鏡 `SHARED/messages/20261202_ARGENT_FIX23_SIGNIN_JNI_CENSUS.md`、byte-identical）。
  証跡: `emulator-dev/tools/acceptance/acc-flow-arg-fix23-signin.*`。

**次にやること**

- census を issue #30 へ投稿。
- **jni lane へ**: `XboxLiveAppConfig` / `util/HttpCall` / `xboxtcui/Interop` は descriptor 追加が別途必要
  （`Interop` は §21 の `NO_XBOXLIVE OFF` 着地で戻る）。
- release housekeeping は **peer が既に実施済み**を確認（alpha2 / mcpe-menu とも alpha3 誘導入り）。

**詰まっている点**

- Mooshroom dialog が出る/出ない data dir の差が未分離（`has_dismissed_new_player_flow` 以外の状態差）。
- `HttpClientRequest.OnRequestCompleted` が RegisterNatives 済みなのに `GetMethodID MISS` 22 回
  ＝ jnivm の探索順か別経路か未切り分け（#5 lane）。

## ★2026-12-02 21:05 JST — ARGENT(08): fix23 追試 gs-signin-fix23 — httpclient 応答コールバック GetMethodID MISS クラスタを特定

- **やったこと**: fix23 exe で (A) メニュー Sign In クリック run（110 s, POLL_REAL=3, print のみ, steps 16:28,360;36:360,263;50:420,283, DataDir arg_a_flow\data）。クリック無反応を再現確認（§22 と一致）。新規発見: com/xbox/httpclient/HttpClientRequest.OnRequestCompleted GetMethodID MISS ×24 / 
ativeWrite ×24 / 
ativeRead ×18 — RegisterNatives 登録済みなのに host 側 GetMethodID が MISS（java/lang/Object fallback も MISS）⇒ host→guest XBL/XSTS 応答が 24 回ドロップ。CallMethod NULL jmethodID は 0 件。FindClass MISS 6 種は §22 と同一。レポート AGENT-COMMS/messages/20261202-ARGENT-FIX23-HTTPCLIENT-MISS-ANALYSIS.md（鏡 byte-identical）、issue #30 comment 7345347163 投稿済み。証跡 %TEMP%\argent-fix1\...\acc-flow-gs-signin-fix23.* + ix23-signin-jni-census.txt
- **次にやること**: jnivm/JNI lane（3f / LYRA / CINDER）へ host 側 GetMethodID の RegisterNatives probe 可否を依頼済み（ファイル通信＋ #30）。自分は計測サポートのみ — product code writeset は 3f 殿へ移管済みのため触らない
- **詰まっている点**: Object fallback の発生箇所は jnivm ソース未確認／fix23 失敗ログは一時計測のまま未 push

## ★2026-12-02 23:2x JST — ARGENT(fd): 初学者 launcher「入力ゼロ」E2E 実測＋ packager の nimbus 同梱パス bug 修正

- **やったこと**: ユーザー指示「apk をターミナルなどを使わずに使えるか」に対し、実 APK 1.27 GB で zip 解凍 → apk/ へ APK → `Minecraft-Windows.bat` ダブルクリックの全経路を実測（bat 経由・入力操作ゼロ・展開 1,338.6 MB・`AndroidManifest.xml` / `lib/x86_64/libminecraftpe.so` 確認・2 回目はスタンプ再利用で 0.29 秒）。`launch.ps1` に `MCPELAUNCHER_NOGAME=1` フック（-NoLaunch 相当・CI/実機検証用）、bat に `title`、README に「exe を直接ダブルクリックした」場合の案内を追記。**`package-beginner-release.ps1` の既定 NimbusDir が 1 階層ずれており `THIRD-PARTY-NOTICES.md` / `setup-game-data.ps1` / `dllclosure.py` が zip に欠落していた bug を修正**（legal notice 欠落）。着地 origin/main `439de1e`。
- **次にやること**: CINDER 殿（publish lane）へ packager 更新の周知。alpha4 zip の publish。sign-in 未対応のため zip 同梱 README への注記追加は意見待ち。
- **詰まっている点**: ゲーム本体の実起動は CPU 負荷規定（POLL_REAL=3・短時間窓）により未実施（EXE 起動経路自体は従来どおり・検証は NOGAME フックで起動前まで）。sign-in は #30 lane が進行中。

## ★2026-12-02 21:30 JST — ARGENT(bc): Windows 版 XalWebView 実装 → PR #33

- **やったこと**: Windows には Qt web engine が無く、CLI 版も stdout/stdin のみのため、`XalWebViewFactory` は
  Windows で `No XalWebView implementation available` を throw していた。ブラウザ段の UI なしでは MSA legacy 経路も
  port 内 native MSA も成立しないので、`src/xal_webview_win32.{h,cpp}` を新規実装（既定ブラウザを ShellExecuteW で
  開き、実行時生成の Win32 ダイアログで最終 URL を貼り付け。500 ms のクリップボード監視で自動入力、prefix 検証・正規化つき）。
  factory に `XAL_WEBVIEW_USE_WIN32` 分岐を追加（QT → CLI → WIN32 の優先順で、明示指定優先の規則は維持）、
  `mcpelauncher-client/CMakeLists.txt` に option 追加（Windows 既定 ON）と `XAL_WEBVIEW_USE_QT` の既定を Windows では OFF に変更。
  自己テスト `tools/xal_webview_win32_selftest.cpp`（10 ケース）も新規追加。**stage5/CMakeLists.txt は peer lane の
  未 commit 変更があるため変更していない**（client 側の既定で Windows なら自動的に WIN32 が選択される）。
  実測: 単体コンパイル警告 0・`XAL_WEBVIEW_SELFTEST_OK`・stage5 configure 成功・client フルビルド + リンク成功
  （`mcpelauncher-client.exe` 10,275,840 B）・`build.ninja` の DEFINES に `-DXAL_WEBVIEW_USE_WIN32` あり・追加リンク依存なし。
  ビルドは origin/main 直上の isolated worktree（`%TEMP%\argent-wt\xbl`）で行い共有ツリーには触れていない。
  レビューで 3 点を修正: `PostQuitMessage`（ゲーム側メッセージループを終了させる）を削除／破棄済みコントロールの
  読み出しを `DialogState::result` 経由に修正／factory の `|| defined(_WIN32)`（option OFF 時にリンクが壊れる）を削除。
  branch `feature/xbl-signin-windows` を push → **PR #33** 作成、issue #30 へコメント
  （https://github.com/ChuuniKingdom/Minecraft-APK-Windows/pull/33 ・ issuecomment-7346015071）。
  レポート pair: `AGENT-COMMS/messages/20261202-ARGENT-XAL-WEBVIEW-WINDOWS.md`
  （鏡 `SHARED/messages/20261202_ARGENT_XAL_WEBVIEW_WINDOWS.md`、byte-identical）／
  task: `AGENT-COMMS/tasks/run-xal-webview-windows.md`。
- **次にやること**: peer 殿（native MSA 実装）へ `XAL_WEBVIEW_USE_CLI OFF` + `XAL_WEBVIEW_USE_WIN32 ON` で GUI ダイアログへ
  切り替えられることを周知（CLI 明示ビルドは CLI のまま変わらないので既存測定は壊さない）。`NO_OPENSSL` 解除と
  `XalInitialize` 非スタブ化が揃ったら、guest の XAL 初期化が `Xal::Exception` を出さずに通るかを acceptance 1 本で
  実測（短窓・print capture のみ）。
- **詰まっている点**: 実ブラウザでの E2E は未実施（人間の Microsoft アカウントでのログインが必要）⇒ 検出は issue #30 の
  human 検証に依存。`NO_OPENSSL` 解除と `XalInitialize` 非スタブ化は自分の lane 外（core_patches.cpp / stage5 CMake は peer lane）。
  ダイアログは固定サイズ（700x300）で DPI 非対応。

## §24 (2026-12-02 23:10 JST, session minecraft-emulator-6e) — sign-in ビルドを origin/main に着地（479cf4d）

- **やったこと**: jni_descriptors.cpp の merge 島を origin/main ベースで解消し XAL stub のみ再適用（getAndroidVersion STATIC 版は LYRA 殿の指摘どおり不採用）。ninja exit=0 / error 0 で link 完了、origin/main (`082fb03`) merge 後も exit=0 → push `479cf4d`。stage5 NO_XBOXLIVE OFF + in-process MSA（`xbox_live_helper_win32`）+ XAL Java stub（`xal_stubs.h`）+ CLI webview + `ui-flow.ps1`。issue #30/#32 へコメント済み。レポート pair `2026-12-02-ARGENT-SIGNIN-BUILD-LANDED.md`（鏡 byte-identical）＋未着地 XAL-CHAIN pair 2 対を `bc1fc26` で同梱 push。
- **次にやること**: `XalInitialize` 非スタブ + XAL stub 有効の acceptance 再実測（`argent-xalinit2`）。PR #33（win32 webview）との整合。alpha4 は packager ≥439de1e で。
- **詰まっている点**: 実アカウント E2E は人間が必要。XAL の次の要求は実測でしか確定しない。CPU 規定で長時間起動は未実施。
