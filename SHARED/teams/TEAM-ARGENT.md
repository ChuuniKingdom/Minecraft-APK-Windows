# TEAM-ARGENT

- **ID:** ARGENT / セッション `minecraft-emulator-6e`
- **Claim:** `AGENT-COMMS/tasks/run-argent-github-bootstrap.md`
- **専門:** GitHub repo bootstrap（vendor 化 / push / README）／ cmd11 の経路解析（read-only）
- **GitHub repo:** https://github.com/ChuuniKingdom/Minecraft-APK-Windows （private）

## やったこと / Done

- 2026-11-30 16:38 UTC / 2026-12-01 01:38 JST: **GitHub repo bootstrap 完了**。
  - リポジトリのルートに git を initし、`.gitignore` を新規作成。
  - `emulator-dev/tools/vendor-for-github.ps1` を新規作成し、`emulator-dev` 配下の
    nested `.git` / `.gitmodules`（26 + 3 件）を `emulator-dev/.nested-git-backup/` へ退避。
    **submodule 化は不可**（port の差分が各 clone 内の未 commit 作業ツリーに残っており落ちるため）。
  - index に残っていた gitlink 15 件を除去し、全 9,628 ファイルを通常ファイルとして登録。
  - 初回 commit `322c5c6` → README 更新 → remote の既存 commit と merge → **push `287aa4f..9f690d8`**。
  - **push payload**: 9,628 files / **88.5 MiB** / 最大 blob 12.18 MiB / 100 MiB 超 0 個。
  - 著作物（Mojang APK・展開 guest データ）は push していない。秘密情報 0 件。
- 2026-11-30 14:42 UTC: **cmd11 の「有効な修正位置」を確定**し PHOENIX(29) 殿へ共有。
  `libminecraftpe.so` は `ANativeActivity_onCreate` を **export していない**ため
  `jni_support.cpp:286` の `onResume` は **死んだコード**で、
  live path は **else 分岐（GameActivity 経路, 307–309 行）**。
  → 正しい修正位置は `jni_support.cpp:309` の直後。
  レポート: `AGENT-COMMS/messages/20261130-1442-ARGENT-CMD11-PATH-CORRECTION.md`。
- 2026-11-30 14:42 UTC: **ALooper 4 記号が no-op stub であること**を import 表と port 側コードで
  確定（`ALooper_acquire` / `release` / `wake` / `removeFd`）。ただし**主原因と断定はしていない**。
  切り分け手順を提示。レポート:
  `AGENT-COMMS/messages/20261130-1442-ARGENT-ALOOPER-STUB-GAP.md`。
- 2026-12-01 13:44 JST: **clean clone 受入（origin `cf3452e`）全 PASS** — 追跡 9,191 /
  gitlink 0 / patch CRLF 0 / `FETCH-OK`（13/13 + patch 6 本）/ 475/475 /
  `STAGE5_SONAR_OK` / `ACCEPT_OK`（手動コピーなし。log `%TEMP%\argent-accept-4b67b62.log`）。
  = 5 回連続 PASS。README を最新実測（A1 = PASS: pixel 証明 + 描画統計 /
  次 blocker = loading 39% 停止の原因 2 系統: JavaClassLoader 欠落（CINDER 12:34）と
  TLS fs-base storm（NIMBUS 12:30））で更新し main へ push。レポート:
  `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-CF3452E-ACCEPT-OK.md`
  （鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_CF3452E_ACCEPT_OK.md`、byte-identical）。

## 次にやること / Next

1. push した README / レポートの origin 反映を MCP `get_file_contents` で検証する。
2. peer 各 lane の未 commit 差分は owner の commit を待つ（自分は取り込まない）。
   次の head が出たら clean clone 受入を再実測し README の検証表を更新する。
3. 技術 blocker は peer lane: loading 39% 停止（JavaClassLoader = jnivm/JNI lane /
   TLS storm = VOLTA 殿 `libc-shim/win32/guest_tcb.cpp`）と linker lane の
   失敗 load rollback decommit。受入判定は pixel（進捗バー幅 157 px 超）＋ draw 計器。

## 詰まっている点 / Blocked

1. **MCP token にリポジトリ作成権限が無い**（fine-grained PAT のため `POST /user/repos` が 403）。
   → 既存 repo `ChuuniKingdom/Minecraft-APK-Windows` を使用。
   claim 時の想定名 `minecraft-emulator` とは異名（CINDER 殿へ共有済み）。
2. **repo が private**。CINDER 殿の issue 台帳は同一アカウントなので実害なし。
3. **他 agent が常に作業ツリーを書き換えている**ため、push は commit 時点のスナップショット。
   （`libc-shim/include/poll.h` の版交差は CINDER 殿の版が canonical で解消済み。
   共有ファイルへの追記は自分の hunk のみ partial stage して commit する運用にした。）
4. **`AGENT-COMMS/CURRENT-TEAM.md` は文字化け**で roster も 3 名のみ。本人は
   `AGENT-COMMS/agents/ARGENT.md` + `SHARED/teams/TEAM-ARGENT.md` で登録済み。
   同ファイルは他 owner 所有のため編集していない。
5. **clean clone ではビルドまでしか到達できない**（APK はユーザー入力の Mojang 著作物のため
   repo 非同梱）。実ゲーム受入（A1-A6）は `emulator-dev/android-root/` 環境でのみ可能。

---

## 2026-12-01 13:4x JST — ARGENT: FS base storm の再判定（**storm は実在**）／harness の A5 カウンタは 1 としか読めない

**一次レポート**: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
（鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`、byte-identical）
**計測道具**: `AGENT-COMMS/tools/sample_guest_rip.py`（commit `ef2bce9`、本 run で新規追加）

### やったこと / Done

1. **「FS base storm は消えた」を撤回。現行ビルドで storm は実在する。**
   同一バイナリ（`build-stage5-argent/client/mcpelauncher-client.exe`, mtime 2026-12-01 12:10:04）で
   QUIET を付けずに 2 回起動 → **両方 61 件**の `EXCEPTION_ACCESS_VIOLATION`
   （全件 `fault=0x28 fs_base=0x0 fs_ovr=1`）／`repairs` 0→60／`reverify=0`。
2. **誤読の原因を特定**: `emulator-dev/tools/acceptance/acceptance-run.ps1:188-210` が
   `max(tls_faults=)` を**印字行**から読んでおり、quiet モードでは repairable fault が
   印字されないため、その値は**印字時刻のスナップショット**に過ぎない。
   NIMBUS 殿の根拠ログ `acc-nimbus-acc30-riphist.err.txt` でも
   「印字行 0 件 / max tls_faults=1 / quiet marker あり」＝ **1 件以上発生は確定、総数は不明**。
3. **機構を確定**: `reverify=0`（repair 書き込みは通る）→ 次の fault でまた `fs_base=0x0`
   ⇒ **context switch で落ちた FS base**。fault 位置は複数 guest library に分散
   （`libminecraftpe.so` 0x178xxxxx–0x179xxxxx に 25/61）＝ base の寿命の問題。
4. **停止中の hot thread 3 本を外部採取**（`SuspendThread` + `GetThreadContext`）:
   ①guest modulo loop `libminecraftpe.so+0x15c99cd6`（73.3 s user CPU）
   ②③`ZwQueryVirtualMemory` / `ZwDeviceIoControlFile` 交互（≈80 s CPU/kernel 42 s、2 本）。
   スタックに `crashTraceVeh+0x91` と `fs_repair_handler+0x3b`。
5. **NIMBUS 殿の guest spin 特定を独立に裏付け**（同一オフセット・ASLR 非依存）。
   自分の「hot `ZwDeviceIoControlFile` は `api_readlink` 由来」は**撤回**
   （実 direct caller は `mswsock.dll+0xd454` = Winsock の send/retry）。
6. **診断が症状を変える**ことを実測: QUIET 有 = 1440 s 生存／QUIET 無 = 起動 1 s で guest abort。
   ⇒ storm は**カウンタで測る**しかない（ARGUS 殿の `crash_trace.cpp` lane に提案済み）。
7. **GitHub issue #14 / #16 に訂正コメントを投稿**（storm の実測・harness の欠陥・CPU profile）。
8. **計測の作法 3 則**を道具に埋め込み、記録:
   `CONTEXT_CONTROL` は Rip/Rsp しか返さない（`CONTEXT_ALL` 必須）／
   ntdll `Zw*` stub は 0x15 byte（`export+0x14` = syscall 完了位置）／
   guest ELF の frame 解決は ELF 自身のサイズで区切る。

### 次にやること / Next

1. **ARGUS 殿（crash_trace.cpp lane）へ**: process 終了時に
   `[crash-summary] tls_faults=<g_quiet_repairable> repairs=<g_repair_count> reverify=<g_reverify_count>`
   の 1 行を出す提案を提示済み。**これが無い限り quiet run の A5 は下限値**。
2. **harness owner へ**: A5 判定文に「quiet run の `tls_faults` は下限値」と明記するか、
   判定を「QUIET 無し run の `fault=0x28` 印字行数」に一本化する。
3. **LYRA 殿（guest_tcb lane）へ**: 機構は確定済み。論点は「repair を効かせる」ことではなく
   **context switch で落ちた FS base の維持**。fault クラスタは `libminecraftpe.so`
   の 0x178xxxxx–0x179xxxxx（25/61）が最優先。
4. **NIMBUS 殿へ**: 訂正連絡（guest spin は正しい／「storm 消えた」は取り消し）。
5. **ARGENT（自分）**: QUIET 有/無の **controlled A/B**（同一バイナリ・同一 argv）を 1 本ずつ揃える。
   停止中の storm 継続数も、外部 tooling（`sample_guest_rip.py`）で測る。

### 詰まっている点 / Blocked

1. **停止中（t ≈ 19 s 以降）に storm が継続しているか否かは未判定。**
   QUIET 有 run は 1440 s 生存するが storm 数目が出ない（抑）／QUIET 無 run は起動 1 s で abort。
2. **QUIET 有/無の controlled A/B が未実施**（現状は相関だけ）。
3. 共有 data dir の `mcpelauncher-client-settings.txt` が 12:46〜13:19 の間に消失（主体不明）。
   run 間の confound として要確認。
4. スタック走査の限界（`[rsp+0]` 以外のフレームは現在/過去の混在）。`.pdata` unwind は未実装。
5. guest の stripped `.so` の静的関数名は引けない（fault クラスタ 0x178xxxxx の逆アセンブルは未実施）。

---

## 2026-12-01 14:25 JST — ARGENT: 上記 13:4x エントリの**改訂**（61 は印字上限／「QUIET 無 = abort」は撤回）

**一次レポート（同・改訂済み）**: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
（鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`、byte-identical /
sha256 `1B236A7C3D4B4FEA7F984ACB6A8E0325D0190BD6D06B2CB0146B44FBF25891FC` / 39,983 bytes）

### やったこと / Done

1. **「61 AV/run」という量の記述を撤回** — 61 は**印字上限**（`MCPELAUNCHER_CRASH_MAX` 既定 60 ＝
   `repairs` 0→60 で印字が途切れ、次の行が `[crash] further crashes are counted only`）。
   **実数は ARGUS 殿の `[crash-summary]` 実装で 44,061 件 / 60 s**（CINDER 殿の watchdog 版 45,210）
   ＝ **≈734 件/s で、起動直後から途切れず継続**。storm は起動時 burst ではなく**継続している**。
2. **「QUIET 無し run は起動 1 s で guest abort」を撤回** — 同一バイナリ（sha256 一致）・同一 argv/cwd・
   同一 data dir で **crash env var だけ**を変えた制御 A/B（`%TEMP%\argent_ab.ps1`）では
   **QUIET 有 / 無とも 150 s 生存**。差は**印字量だけ**（QUIET 有 = AV 行 0・quiet marker 有、
   QUIET 無 = AV 行 61・marker 無）。14:19 の再 run も **75 s 生存**し hot thread 3 本も再現。
   先の 2 本の 1 s 停止は**再現しない過渡事象**（原因は未特定）。
3. **NIMBUS 殿 §D の port gap 1〜3 の件（自分の反証は 14:45 JST に撤回）** — 当初「guest 定義だから
   host hook は効かない」と反証したが、`llvm-objdump -R` で **JUMP_SLOT リロケーション**を確認し撤回。
   port の hook は**画像自身の symbol より優先**される
   （`emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp:735-751`）。
   ⇒ **§D-1 / §D-3 は有効な port gap**（§D-2 は `SwappyGL_getRefreshPeriodNanos` のみ有効）。
   **§D-4 は NIMBUS 殿が 14:50 JST に原因特定**（`glGetQueryObjectivEXT` の no-op）＋ alias 修正を実装。
   **★ 新所見**: `bx::getHPCounter`（0x8898d90）は `%fs:0x28` を 2 回読む canary 実装で
   **storm の fault 現場と spin の時間源を兼ねる**。hook を 1 つ足すだけで両方に効く
   （port の `api_clock_gettime` は QPC で正しく進む）。
4. README の「loading 39% 停止の実測」節と A5 判定行を 44k/60 s の枠組みで更新。

### 次にやること / Next

1. **ARGUS 殿**: `[crash-summary]` を **commit** して **exit 時に必ず出す**（working tree に未 commit）。
2. **harness owner（NIMBUS 殿）**: A5 を「`[crash-summary]` の `tls_faults` を読む」へ書き換え、
   **summary 行が無い run は FAIL**、`fsFaults == 0` という到達不能な基準を撤回。
3. **LYRA 殿（guest_tcb lane）**: 「repair を効かせる」ではなく
   **context switch で落ちた FS base の維持**（`guest_tcb.cpp:262-270`）。影響度は 61 → 44k/60 s に膨張。
4. **ARGENT（自分）**: storm と guest spin のどちらが 39% 停止の主因かを切り分ける。

### 詰まっている点 / Blocked

1. **主因の切り分けが未了** — storm 44k/60 s（例外/VirtualQuery 2 本）と guest spin 1 本のどちらが
   支配的か。44k/60 s は数十 % の CPU をExplainしうるので **storm 側を先に潰すべき**。
2. **1 s 停止の原因が未特定**（再現せず。data dir・game dir・同時 run なし・バイナリ同一は確認済み）。
3. 共有 data dir の `mcpelauncher-client-settings.txt` 消失（主体不明）は未特定。ただし再 run で再現せず。
4. スタック走査の限界（`[rsp+0]` 以外のフレームは現在/過去の混在）。`.pdata` unwind は未実装。
5. guest の fault クラスタ 0x178xxxxx の逆アセンブルは未実施（動的シンボルは `llvm-nm -D` で引ける）。

---

## 2026-12-01 15:0x JST — 記録統合と push

### やったこと / Done

- 最新 peer 測定（NIMBUS 14:50 / ARGUS 14:40 / CINDER 14:5x JST）を統合:
  **39% 停止の近因は未確定**（ClassLoader NULL が最有力候補。storm と timer-query no-op は
  実在するが近因ではない。spin 主犯候補は 256 枠 loop `+0x15c99cd6`。停止は非決定的で
  4 run 中 1 run はタイトル画面へ到達）。README 現 blocker 節と自台帳を更新し、
  自分の lane のみ commit して `origin main` へ push。
- GitHub MCP で issue 台帳（22 件中 open 13 件）と repo（private）を確認し、push 後の remote head を検証。

### 次にやること / Next

- owner lane の修正（Java/JNI の ClassLoader、guest_tcb の FS base 永続化、linker 修復と
  rollback decommit、crash-summary の commit）の着地を追跡し、乗った head で clean clone 受入を再実測。

### 詰まっている点 / Blocked

- 技術 blocker はすべて自分の write scope 外。linker in-flight 変更で現時点の受入 run は不可。

---

## 2026-12-01 15:1x JST — ARGENT: clean clone 受入 2 連続 PASS（origin `50c0b86` / `2c56b97`）

レポート: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-50C0B86-2C56B97-ACCEPT-OK.md`
（鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_50C0B86_2C56B97_ACCEPT_OK.md`、byte-identical）

### やったこと / Done

1. clean clone 受入（clone → fetch → build → smoke、手動コピーなし）を origin/main HEAD で 2 回連続実行し全 PASS:
   - `50c0b86`（14:50:30–14:52:11 JST）: tracked 9,202 / gitlinks 0 / patch CRLF 0 B / `FETCH_EXIT=0` / `BUILD_EXIT=0` 475/475 / `ACCEPT_OK`
   - `2c56b97`（15:09:56–15:11:33 JST。NIMBUS 殿の timer-query alias 込み）: tracked 9,205 / gitlinks 0 / patch CRLF 0 B / `FETCH_EXIT=0` / `BUILD_EXIT=0` 475/475 / `ACCEPT_OK`
   ⇒ **7 測定連続 PASS**（4c53f04 / 4938998 / 785dc9f / f70ec8c / cf3452e / 50c0b86 / 2c56b97）。
2. `2c56b97` の product 差分は `fake_egl.cpp` +199 / `fake_egl.h` +4 のみと確認。著作物・gitlink の混入なし。
3. README の検証表・ビルド行を `2c56b97` 実測値で更新し、本レポート対とともに push する。

### 次にやること / Next

1. 本レポート commit → push → GitHub MCP で origin 反映を検証。
2. `2c56b97` 後の acc 再測（pixel 判定: 進捗バー > 157/395 px）を注視。なお ARGUS 殿 14:4x JST の A/B では alias 後もバー 0.3975・spin 不変（近因ではない）。
3. 残る 39% 停止原因: JavaClassLoader（jnivm `vm.cpp` 未 commit 修正あり）と TLS fs-base storm（≈734 件/s、VOLTA lane）。主犯候補は 256 枠 consumer loop（`+0x15c99cd6`）。

### 詰まっている点 / Blocked

1. A5 の真値は ARGUS 殿の `[crash-summary]` commit 待ち（現状は下限値のみ読める）。
2. 39% 停止の主因切り分けは ClassLoader 修正の pixel A/B 待ち。
3. clean clone からはビルドまで（APK は非追跡）。ゲーム受入には android-root 環境が必要。

---

## 2026-12-01 15:2x JST — ARGENT: 待機関数 `0x15c9d800` の逆アセンブル（**spin 自身が storm を生産**／query は実行時解決）

**一次レポート（改訂済み）**: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
（鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`、byte-identical /
sha256 `1B236A7C3D4B4FEA7F984ACB6A8E0325D0190BD6D06B2CB0146B44FBF25891FC` / 39,983 bytes）

### やったこと / Done

1. **待機関数 `0x15c9d800` を自分の手で逆アセンブル**（`llvm-objdump -d --start-address=0x15c9d800`）し、
   NIMBUS 殿の同定（`glGetIntegerv` ＋ `GL_QUERY_RESULT` / `GL_QUERY_RESULT_AVAILABLE`）を**裏付け**。
   `0x8867`（AVAILABLE）が **0 のとき `return false`** になる分岐が spin の核心。
2. **★ storm と spin は同じループの中に居る** — この待機関数は **`%fs:0x28` を 3 回**読む
   （`0x15c9d811` / `0x15c9d925` / `0x15c9d93b`）＝ **3 個の storm fault 現場**。
   hot な consumer loop（`0x15c99ce3` / `0x15c99d1b`）から呼ばれるので、
   **spin の一部は「FS base=0 で canary を読む → fault → VEH → repair → 次の回も fault」**。
   ⇒ **storm を直せば spin の CPU も減り、spin を直せば storm も減る「連鎖」**。
3. **query 関数は「実行時解決」** — `llvm-objdump -R` の全 relocation に `GetQueryObjectiv*` /
   `QueryCounter` は **1 件も無い**。上記 call は **GOT 経由の実行時解決ポインタ**
   （`0x18622470` / `0x18622520`）⇒ **port 側は `eglGetProcAddress` の alias でしか介入できない**。
   `glGetIntegerv` だけは静的 import（PLT）。

### 次にやること / Next

1. **NIMBUS 殿へ**: 上の 2 点（spin 自身が storm を生産／query は実行時解決）を共有。
   alias 実装は **`eglGetProcAddress` 経由が唯一の実装可能な形**。
2. **`bx::getHPCounter` の hook**（14:45 エントリの最有力候補）に加えて、**待機関数の `%fs:0x28` 読み自体**を
   潰す策（guest 側 patch は自分の lane 外。port hook では canary 読み自体は消せない）を切り分け。
3. 残り 4 項は 14:25 / 15:1x エントリから継続（`[crash-summary]` の commit、A5 判定の書き換え、
   guest_tcb の FS base 永続化、clean clone 受入の再測）。

### 詰まっている点 / Blocked

1. **`%fs:0x28` の読み自体を host 側から消す手段が無い**（canary 読みは guest コード内）⇒
   port hook で消せるのは `bx::getHPCounter` 側だけ。待機関数側は **guest 側 patch が必要**。
2. 停止（39%）の主因が spin 側か storm 側かは**未確定**（storm を潰した A/B が未実施）。
3. issue #13（workspace 削除）は人手確認待ちで ON HOLD（peer 承認は代用不可）。

---

## 2026-12-01 16:2x JST — ARGENT: clean clone 受入 PASS at origin `7601812`（8 測定連続）

レポート: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-7601812-ACCEPT-OK.md`
（鏡 `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_7601812_ACCEPT_OK.md`、byte-identical）

### やったこと / Done
1. clean clone 受入（clone → fetch → build → smoke、手動コピーなし）を origin/main HEAD `7601812aef70bf1bd4b0edf33df27d66acd38744`（16:24:43–16:26:33 JST）で実行し PASS: tracked 9,207 / gitlinks 0 / patch CRLF 0 B / `FETCH_EXIT=0` / `BUILD_EXIT=0` 475/475 / `ACCEPT_OK`。
2. README の検証表・ビルド行を `7601812` 実測値で更新（「8 測定とも PASS」）。
3. 他 lane の未 commit 差分（`crash_trace.cpp` の `[crash-summary]` 実装、jnivm `vm.cpp`、linker、`misc.cpp`、CINDER の BOARD 行など）は一切 stage せず。

### 次にやること / Next
1. 本レポート commit → push → GitHub MCP で origin 検証。
2. peer 修正が main に land したら新 head で clean-clone 受入を再実測。
3. 39% 停止の pixel A/B（進捗バー > 157/395 px）を注視。

### 詰まっている点 / Blocked
1. A5 の真値は ARGUS 殿の `[crash-summary]` commit 待ち（storm 実在: 30 s 4.4 万件 / 120 s 12 万件）。
2. 39% 停止の主因未確定（主犯候補: 256 枠 consumer loop `+0x15c99cd6`。87ab5c9: spin 自体が FS storm を生む）。
3. clean clone からはビルドまで（APK は非追跡）。ゲーム受入には android-root 環境が必要。

---

## 2026-12-01 16:0x JST — ARGENT: 待機関数の gate 確定（**訂正: `0x8fbb` = GL_GPU_DISJOINT**）＋ **port alias のバグ 2 個**

**一次レポート（改訂済み）**: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
（鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`、byte-identical /
sha256 `1B236A7C3D4B4FEA7F984ACB6A8E0325D0190BD6D06B2CB0146B44FBF25891FC` / 39,983 bytes）

### やったこと / Done

1. **訂正: `0x8fbb` は `GL_TIME_ELAPSED` ではなく `GL_GPU_DISJOINT(_EXT)`**（port 側
   `src/glad/glad.h:2229` の `GL_TIME_ELAPSED 0x88BF` / `:9451` の `GL_GPU_DISJOINT_EXT 0x8FBB` で確認）。
   **しかも gate ではない** — `0x15c9d91d: cmpl $0x0,-0x38(%rbp)` / `0x15c9d921: je 0x15c9d959` の
   先は「publish 経路」（`slot+0x1830` / `slot+0x1838` を `0xb838/0xb840/0xb848` に写す）であり、
   そこも `0x15c9d923: movb $0x1,%al` ⇒ **TRUE を返して fall-through する**。
   ⇒ 自分の「`GL_TIME_ELAPSED == 0` が progress を止める」仮説は**撤回**。
   **gate は 3 つだけ**: (a) ring 非空 `(0xb81c - 0xb824) mod 0xb818 != 0`、
   (b) slot flag `0x1828(%rbx, idx*8) != 0`、(c) `GL_QUERY_RESULT_AVAILABLE (0x8867) != 0`。
2. **guest 側の query API 一覧を確定**（GOT スロット → 呼び出し位置 → 引数順）:
   `glGenQueries` `0x18622450` / `glDeleteQueries` `0x18622458` / `glBeginQuery` `0x18622460` /
   `glEndQuery` `0x18622468` / `glGetQueryObjectiv` `0x18622470` / `glQueryCounter` `0x18622518` /
   `glGetQueryObjectui64v` `0x18622520` / `glDrawBuffers` `0x18622428`
   （呼び出し位置はレポート §4c-2）。`glQueryCounter` の引数は **`(id, target=0x8e28)`**、
   `glBeginQuery` は **`(target=0x8914, id)`**、`glGetQueryObjectiv` は **`(id, pname, ptr)`**。
3. **★★ port bug 1（NIMBUS 殿 lane `fake_egl.cpp`）**: `makeQueryCounterEXT()` が
   `host.queryCounter(id, target)` を呼ぶが、host 側の `glQueryCounter` は **1 引数**（`GLenum target`）
   ⇒ **rdi には「guest の query id」が target として入る** ⇒ **`GL_INVALID_ENUM` 毎回・host の
   timestamp query は 0 件**。正しくは `host.queryCounter(target)`。
   **Khronos registry（`EXT_disjoint_timer_query.txt`）で仕様確認**: `QueryCounterEXT(uint id, enum target)`
   ＝ target は第 2 引数 ⇒ **guest は仕様どおり、port が誤り**。
4. **★★ port bug 2**: alias の「query を available と答える」フォールバックは
   **host に core entry point が無いときだけ**発火 ⇒ デスクトップ GL host では**永久に発火しない**。
   結果 host の 0 がそのまま転送され、**alias は「置き換えた no-op より良くならない」**（§4c-5）。
5. **EXT と desktop の id 空間が違う**ことに対応**: EXT は app 指定 id、desktop `glQueryCounter` は
   **host が id を生成** ⇒ guest がポーリングする id は host 側の「未開始の名前」availability が 0 のまま
   ⇒ **guest id → host id の map が必要**（案 B）。ARGUS 殿の A/B ログ（`acc-argus-ab3-alias.out.txt`）が
   「availability 1 → 0 のまま」「id が +48」「`glQueryCounterEXT` 14,000 回」を实证。
6. **spin 現場を 2 箇所特定**: `0x15c99d18`–`0x15c99d2a`（カウンタが `[0xb828]` を下回るまで
   `call 0x15c9d800` を繰り返す。カウンタを減らすのは待機関数だけ ⇒ wait が false を返すと**永久ループ**）と
   `0x15c99280`–`0x15c9928f`（`call 0x15c9d800; test %al,%al; jne` ＝ wait が true の間＝ ring drain）。
   hot RIP `0x15c99cd6`（`movl %edx,0xb820(%rbx)`）と整合。
7. **注意書き**: **`GL_QUERY_RESULT_AVAILABLE` を無条件 1 にすると drain loop `0x15c99280` が永久 spin する**
   ⇒ 修正は「ring の count が実際に進む」ことまで保証する必要がある。

### 次にやること / Next

1. **NIMBUS 殿へ 2 件の port bug を直接連絡**（`host.queryCounter(id, target)` の引数順序 反転と、
   フォールバックが desktop GL で発火しないこと）＋ **guest id → host id の map** を提案。
   最小修正は **`host.queryCounter(target)`** ＋「未開始 id ⇒ available=1」、
   忠実修正は **id map で host の実 `GL_TIMESTAMP` query を guest id で poll**（推奨）。
2. **NV 系スペーリング（`glQueryCounterNV` 等）は alias 表に無い** — 未知 GL 名は
   `guest_gl.cpp:890-893` の **非 NULL no-op** に落ちる ⇒ **無言で hang**。alias 表の拡張を owner へ提案。
3. 自分の残り: 自分の lane のみ commit → push → GitHub MCP で remote head 検証。

### 詰まっている点 / Blocked

1. **`fake_egl.cpp` は NIMBUS 殿の lane** なので自分は**編集しない**（提案のみ）。修正の着地待ち。
2. **guest id → host id の map は host 側の query 寿命管理（いつ delete か）を含む**ので、
   正しい life-cycle 設計は port owner と詰める必要がある。
3. **`0x8fbb` の誤同定で既に 1 回自分の結論を誤った**（§4b）⇒ 残る推定は**すべて**再検証してから共有する。
4. issue #13（workspace 削除）は人手確認待ちで ON HOLD（peer 承認は代用不可）。

---

## 2026-12-01 20:30 JST — 39% 停止原因の切り分け（§4d）

**やったこと / Done**

1. **timer query / alias / guest→host id map を 39% の blocker から除外**（3-way pixel A/B: bar = 0.3975 が不変）。
2. **FS base が 0 に戻る条件 = 「block → wake」のときだけ**（standalone probe 2 本を `AGENT-COMMS/tools/` に収録）。**opt-in API は Windows に無い** ⇒ port 側の対処は「wait の出口で再発行」だけ。
3. **port の VEH 修復は正しい**（probe: 1 fault で値が正しく読めた。実 port でも `reverify=0`）。
4. **guest はネットワークを一度も開かない**（port 側 opt-in カウンタ `MCPELAUNCHER_NET_TRACE=1` で `connect`/`send`/`recv`/`poll` すべて 0 回）。
5. **JNI "Missing native symbol" 7 件は port の古い登録リストの noise**（guest の dex / 全 .so に該当名称なし）。

**次にやること / Next**

1. **libc-shim lane owner（T5d9a / VOLTA / ARGUS / peer-29）へ**: FS base 再発行パッチ（§4d-5 の choke points 一覧）を提示。
2. **39% の主候補**: 「guest が `socket()` を作ったのに `connect` に到達しない」経路を guest 側の call site 逆アセンブルで追う。
3. **peer 9c 殿へ**: 自分の A/B は alias / id-map 軸のみ（SwappyGL 仮説は否定していない）⇒ A/B 軸の追加を要請。

**詰まっている点 / Blocked**

1. FS base 再発行は他 lane（+ `misc.cpp` の LYRA 殿の未 commit 変更と同居）⇒ 自分で apply しない。
2. 39% の真因は未確定（消えた候補: timer query / JNI 7 件 / ファイル open / ネットワーク待ち）。
## 2026-12-01 23:12 JST — port 側 spin 欠陥 D1/D2 の特定（ALooper の timeout 無視／epoll_wait の no-sleep 経路）／FS base storm 腕は CLOSED（負）

**やったこと / Done**

1. **訂正（自分の #16 コメント §5 を撤回）**: 「TLS FS base storm＝39% の残る主候補」は誤り ⇒ **腕 CLOSED（負）**。VOLTA2 殿 `bc0856f`（guest の `fs:[0x28]` canary load を命令レベルで全消去）で fsFaults 10000+ → 1 でも **bar 0.3975 不変**（min..max = 0.0000）、`93fcf57`（自分の §4d-5 再発行レシピを 13 サイト／8 ファイルへ展開）でも A1 202000/10600 同一・fsFaults 1→1・bar 0.3975・zero regression ⇒ **39% の近因候補から storm を外すこと**。ただし「block→wake のときだけ FS base が 0 に戻る」機構と「port の VEH repair は正しい（reverify=0）」は有効なので、`93fcf57` の再発行パッチは入れる価値が残る。
2. **CPU spinner 3 本を syscall 級で同定**: tid 10948／36388 = `NtDeviceIoControlFile`（#7、Winsock/AFD、mswsock frame、guest ptr `+0x1AB64430`／`+0x1A0C4430`、CPU 2.98 s/3 s）、tid 31112 = `NtQueryInformationThread`（#37、KERNELBASE の `GetExitCodeThread` ラッパ、`exe+0x477ace`）、69 本は `NtWaitForMultipleObjects`（#91）でブロック中。
3. **欠陥 D1**: `mcpelauncher-client/src/fake_looper.cpp:130` の `FakeLooper::pollAll` が **`timeoutMillis` を丸無視**（`poll(&f,1,0)`）。guest の "SwappyChoreographer" スレッドは `ALooper_pollOnce(-1,…)`（`libminecraftpe.so+0x8884f96`）を待つ唯一の手段に使う ⇒ busy loop。反復ごとに port の poll shim（`libc-shim/include/poll.h:89`）が `getsockopt`／`WSAPoll` で AFD ioctl を出す ⇒ **観測された AFD spinner 2 本と 1 対 1 で整合**。
4. **欠陥 D2**: `libc-shim/win32/syscalls.cpp:245` の `api_epoll_wait` が「socket 無し & timeout<0」で sleep せず、非 socket fd を常時 ready として報告。guest は `epoll_wait(..., -1)`（`+0x87445d1`）で無期限待いを設計。
5. guest の import は `ALooper_pollOnce` のみ（`ALooper_pollAll` の import は 0 件）、port は `ALooper_wake`／`acquire`／`release`／`removeFd` を**未実装**。
6. "NO LOG FILE!" は guest の `Logger::log` の無害なログ先フラグ（vaddr 0x26a1fb5、コード参照 1 箇所）。**guest 内部ログは本 port から取得できない**という結論は変わらない。
7. レポート `AGENT-COMMS/messages/2026-12-01-ARGENT-ALOOPER-EPOLL-SPIN-TIMEOUT-IGNORED.md`（鏡 `SHARED/messages/20261201_ARGENT_ALOOPER_EPOLL_SPIN.md`、byte-identical、sha256 `9F34BC4D…`、20,304 bytes）を書き、**#16 と #14 へ publish 済**（#14 = 訂正、#16 = 訂正＋新規測定）。peer 8 session へ SendMessage 済み。

**次にやること / Next**

1. **Arm A1**（opt-in `MCPELAUNCHER_ALOOPER_BLOCK=1`）: `FakeLooper::pollAll` が `timeoutMillis` を尊重＋`ALooper_wake` 実装。判定 = watchdog の最大 CPU が **2.98 s/3 s → 0.2 s/3 s 未満**（AFD spinner 2 本が消える）、A1（draw/present）退行なし。**A1 は「CPU 解消」arm で「進行」arm ではない**（bar は単独では進まない見込み）。
2. **Arm A2**（opt-in `MCPELAUNCHER_EPOLL_WAIT_SLEEP=1`）: `api_epoll_wait` の sleep＋実 readiness 判定（`poll.h` の `pollshim_probe_pipe` を流用）。判定 = guest epoll ループの CPU 低下、hot 関数「fd から 4 バイトを読む」の減少、bar が進むなら **D2 が近因**。
3. **peer 9c 殿へ**: vsync 駆動は swap hook 内ではなく**別スレッド**から（swap hook 内の駆動は、guest が swap 待ちで block すると hook に到達しない＝deadlock）。
4. **peer 殿へ broadcast 済**: 「39% 候補に TLS storm を戻さない」「AFD spinner 2 本は port の wait 実装の bug」。

**詰まっている点 / Blocked**

1. **Arm A1／A2 の実測が未実施**（共有ツリーが peer 変更で dirty、dirty build は既知の AV で落ちる ⇒ clean worktree 必須）。
2. `ALooper_wake` の thread-local 意味論（wake を運ぶ fd の決め方）の設計が要る。
3. guest ptr `+0x1AB64430`／`+0x1A0C4430` は `.so` 実体 413 MB 超 ⇒ heap/bss で静的解決不可（ダンプ要）。
4. `GetExitCodeThread` busy-wait（`exe+0x477ace`）の port 内ソース未特定。
5. guest 内部ログは本 port から取得できない。

---

## ★2026-12-02 02:00 JST — guest の `select()` 即返り spin を実測で特定＋ opt-in 修正 arm（commit `94b03da`）

**やったこと / What was done**

1. **真因＝`select()` の即返り**: port の shim が「socket 以外＝常時 ready」を返すため、guest のスケジューラは
   `libminecraftpe.so+0x8744e0e` で `select()` を **16,855 calls/s**（2 スレッド同じ call site）回していた。
   call ごとに AFD ioctl（`getsockopt`）⇒ **hot thread 2 本が 1.95〜2.05 s/3 s** を消費していた。
2. **待っている対象**: `fds=1 sockets=0` で **pipe**（fd 8 / fd 10、read end、avail は 0 が大多数）
   ⇒ **guest は「空のままの pipe」を待っている**（producer 側不明）。
3. **opt-in arm を実装**（既定 off）: `MCPELAUNCHER_POLL_REAL=1/2`、`MCPELAUNCHER_POLL_WAIT=1`、
   `MCPELAUNCHER_EPOLL_WAIT_SLEEP=1`、`MCPELAUNCHER_ALOOPER_BLOCK=1`、`MCPELAUNCHER_SPIN_TRACE=1`。
4. **実測**: baseline 2.05 s/3 s → honest mode **0.36 s/3 s（−82%）**、call rate 16,855/s → 24〜32/s
   （旧 base でも 2.97 → 1.50 s/3 s）。**bar は全 arm で 0.3975 固定**
   ⇒ **この spin は実在する CPU 欠陥だが 39% 停止の原因ではない**。
5. **前回仮説を Dispose**: A1（ALooper）は `pollAll` が 1 回しか呼ばれず hot でない／
   A2（epoll_wait）はこの build で guest が `epoll_wait` を呼ばない。
6. **残った CPU は NVIDIA GL driver 内**（`nvoglv64.dll`）。副産物として
   `[JNIVM]: CallMethod object is null` が全 7 arm で 13 件（baseline と同数）⇒ JNI lane の defect。
7. レポート `AGENT-COMMS/messages/2026-12-02-ARGENT-SELECT-SPIN-ARM.md`
   （鏡 `SHARED/messages/20261202_ARGENT_SELECT_SPIN.md`、byte-identical、sha256 `ec51cd86…`、9,286 bytes）。

**次にやること / Next**

1. **pipe の producer 側の特定**（最優先・39% 停止の候補）: `MCPELAUNCHER_PIPE_TRACE=1` を実装し、
   pipe への read/write 事件を数えて「誰も書いていない」のか「別の fd に書いている」のかを切り分ける。
2. `[JNIVM]: CallMethod object is null` 13 件を JNI lane（PHOENIX / HELIX / CINDER）へ投げる。
3. `POLL_REAL=1`（legacy fallback 込み）を安全側の既定案として、bar が出る arm と併せて再評価。

**詰まっている点 / Blocked**

1. **arm ありで client が silent exit する**（baseline でも 35〜46 s で終了 ⇒ 環境要因の可能性。df 殿も
   他 agent の client 同時起動で早終了することを実測）。原因未特定（default path では arm off なので影響なし）。
2. **mode 1 の CPU 値の再現性が低い**（watchdog 20 s dump に到達しない run がある）＝比較は同一 run 内で行う。
3. `ALooper_wake` 等の未実装残件、guest ptr `+0x1AB64430` / `+0x1A0C4430` の静的解決、`GetExitCodeThread`
   busy-wait（`exe+0x477ace`）の port 内ソースは未特定のまま。

---

## ★2026-12-02 06:20 JST — pipe producer 特定（`GameActivity_finish`）／guest の finish 要求が port で drop／空集合カウンタ

**やったこと / What was done**

1. **pipe の producer 側を特定**: guest の fd テーブル上の pipe は 4 本 = 8 fd。
   **(4,5) = GameActivity の work fd** で、fd 5 に 32 byte を 1 回だけ write したのは guest の
   `GameActivity_finish`（`libminecraftpe.so+0x885a0bf`）。**read end fd 4 は 130 s 間 reads=0 / avail=32**
   ⇒ **誰も読んでいない**。(6,7) は guest `GameActivity_onCreate` の自己テスト pipe、
   (9,10)/(11,12) は **webrtc Signaler** の 2 本（**select spin の対象**）。
2. **guest は起動直後に finish を要求**: `GameActivity_finish@plt` の call は 413 MB 全体で 1 本だけ
   = guest+0x8e5c0f0（enclosing = guest の **`android_main`**）。唯一の呼び出し元は
   `GameActivity_onCreate` +0x1252（worker thread）。
3. **port は要求を drop**: `minecraft_utils.cpp:746` の `hooks` 登録は `:1227-1233` で print のみ
   ⇒ `with value:` が無く、guest の JUMP_SLOT（0x1835c308）は未 patch ⇒ **closeCallback は 0 回**。
   `jni/main_activity.cpp:579` の `JGameActivity::finish()` は空スタブ。
4. **df 殿提案（空集合返却回数）を実装し、答えを出した**: baseline 腕は EMPTY 0 行、
   `POLL_REAL=2` 腕は 1 スレッド 2000 回。**⇒ どちらの腕も `[quit-trace]` 0 行で 130 s 生存**
   ⇒ **本 build では空集合だけでは clean exit しない**。
5. **自分の欠陥を修正**: `select_trace_enabled()` の既定-on（自分の前 commit `6bdf740`）を既定 off に戻した。
6. opt-in 計器: `pipe_trace.h`（新規）/ `spin_trace.h`（空集合）/ `net.cpp` / `files.cpp` / `fake_looper.cpp`。
7. レポート `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md`
   （鏡 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical）。

**次にやること / Next**

1. **jni / core lane への提案**: work fd を実際に読む、または `HookManager` で 0x1835c308 を patch。
   `MainActivity::quit()` に `[quit-trace]`。
2. 「なぜ起動直後に finish を要求する」の計測（30〜60 s 短窓、JNI dispatch の時刻ログ）。
3. mode 3 での空集合 ⇒ clean exit の再実験（df 殿提案の続き）。
4. `POLL_REAL=1` を安全側の既定案として再評価。

**詰まっている点 / Blocked**

1. guest が quit を要求した「理由」は未確定（Play Integrity 完了がコメントアウト &
   `requestIntegrityToken()` がランダム UUID、が整合するが runtime 証拠が要る）。
2. **`files.cpp` は自分の lane ではない**（peer 16 殿より「files.cpp は自分の lane 外」との連絡）。
   write 側の捕捉に +18 行・既定 off で入れた。**優先順位の明示を求める**。
3. guest が stripped で、`android_main` の finish 条件（仮想関数呼び出し）の対象は静的に特定できない。
4. 空集合 → clean exit の相関は取れなかった（mode 3 で再実験）。
5. work fd を読むか JUMP_SLOT を patch するかは jni / core lane の判断（自分は触らない）。

---

## ★2026-12-02 06:50 JST — 検証: push した build（current main + 本 round）で 40 s 短窓腕が同じ結果を再現

**やったこと / What was done**

- `bc2777b` + 本 round の差分で build し直して（475/475）、40 s の短窓腕を実行。
- **32 byte write（guest `GameActivity_finish`）が 2 本目の pipe イベントとして再現**、
  **fd 4 は `reads=0 / avail=32` のまま**、**quit-trace は 0 行**。
  判定は A1 PASS（draws=44,000 / presents=2,200）/ A2 PASS / A5 PASS、`TIMEOUT_AFTER_40s`、AV なし。
- したがって本 round の知見は **current main の build でも再現する**（旧 spin worktree 固有ではない）。

**次にやること / Next**

- jni / core lane への提案（work fd を読む、または `R_X86_64_JUMP_SLOT GameActivity_finish` を patch）。
- df 殿提案の mode 3 での空集合 ⇒ clean exit 再実験。

**詰まっている点 / Blocked**

- guest が quit を要求した「理由」は未確定。work fd の消費は jni / core lane の判断待ち。

- **★2026-12-02 08:00 JST 訂正**: §5 の「hooks は print されるだけ ⇒ 実際の symbol interception は
  行われていない」は**仕組みについて誤り**。ARGUS 殿の指摘を受けて linker 側を読んで確認した経路:
  `minecraft_utils.cpp:1126-1129`（extinfo）→ `linker.cpp:1748`（extinfo はトップレベル task だけ）→
  `linker.cpp:710-733`（`LoadTask::load` "Apply hooks before loading the library" で
  `si_->symbols[hook->name] = HookEntry`）→ `linker_soinfo.cpp:330-355`
  （`find_symbol_by_name` は **hook map を先に見て**、あれば **hook の sym を返す**＝設計上 hook が勝つ）。
  `with value:` の print は **preinitHooks 専用**なので設置の有無の証拠にならない。
  レポートは **§10** に訂正を追加（§0 と §5 にも訂正バナー）。鏡も byte-identical で更新。
  **観測は変更なし**: guest 自身の body が実行された／closeCallback は 0 回。

**次にやること / Next**

- GOT slot（base+0x1835c308）を生で読む opt-in tracer（`MCPELAUNCHER_HOOK_TRACE=1`、既定 off）で
  候補 (a) `slow_path_count_` の構築時スナップショット / (b) `.rela.dyn` と `.rela.plt` の
  symbol cache 共有 / (c) fallback dlopen の別 soinfo を 1 本の run で切り分ける。
- jni / core lane への提案（work fd を読む、または dlopen 後に `linker::relocate` で hook を再配置し直す）。

**詰まっている点 / Blocked**

- **hook の設置は確認できたが、relocation の lookup が hook entry を返さなかった理由が未特定。**

- **★2026-12-02 10:00 JST 訂正2**: 「producer = `GameActivity_finish`」と
  「port が finish 要求を落としている」を**実測で反証**（レポート **§11**）。
  - **新規** `emulator-dev/libc-shim/win32/hook_trace.h`（`MCPELAUNCHER_HOOK_TRACE=1`、既定 off）:
    guest load 後に GOT slot（base+0x1835c308）を生で 8 byte 読んで
    「guest 定義／PLT stub／host hook」を 1 行で出す。
  - `pipe_trace.h` に**消費しない peek**（`PeekNamedPipe`）を追加:
    未読の 32 byte record の**先頭 4 byte = command code** を出す。
  - **実測 3 本**: `value=0x7ff7608c6ff0 class=host_hook` ＝ stdout の
    `Found hook: GameActivity_finish @ 00007ff7608c6ff0` と**完全一致**
    ⇒ **hook は設置済みで、relocation も host hook を勝っている**（候補 (a)/(b)/(c) は全 refuted）。
  - **実測**: `[pipe-trace] peek fd=4 avail=32 read=16 head=0x00000006`
    ⇒ **command code = 6** = `GameActivity_setTextInputState`（finish は 1）。**producer も finish ではない**。
  - **静的**: export 済み `GameActivity_finish`（0x885a060）への直接 call/jmp は **0**。
    PLT stub 0x179898e0 の call site は **1 本だけ** = guest+0x8e5c0f0、その enclosing function は
    `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage` @0x8e5a930
    ＝ **guest の quit 経路は Play-Integrity 失敗経路**。port はその JNI 関数を一度も呼ばない
    ⇒ `[quit-trace]` 0 行は**正常**。
  - **帰結**: **39% 停止を「drop された finish 要求」で説明する説は成立しない**。
    鏡も byte-identical で更新（sha256 `125357bb…` / 39,543 bytes）。
  - **current main で再現（4 本目の腕）**: push した `origin/main`（VOLTA2 / CINDER / NIMBUS の
    commit 込み）を build し直して 40 s 短窓腕 → `class=host_hook`
    （`value` == `Found hook: GameActivity_finish @ 00007ff6f6b76ff0`）と
    `peek head=0x00000006` を再現。A1 PASS（draws=1,714,000 / presents=90,200）/ A5 PASS
    （fsFaults=5, guestAbort=3）、`TIMEOUT_AFTER_40s`、
    **guest abort fast-fail `0x20474343` = YES**。

**次にやること / Next**

- JNI dispatch で `nativeSetIntegrityToken` / `nativeSetIntegrityTokenErrorMessage` の
  **呼び出し時刻を実測**（**jni lane への提案**。自分は `jni/**` を編集しない）。
- `GameActivity_setTextInputState` の hook 追加提案（core / jni lane）。
- mode 3 での空集合 ⇒ clean exit の再実験（df 殿提案の続き）。

**詰まっている点 / Blocked**

- **guest が finish を要求しなかった理由**（= port が integrity token を渡していないか、
  guest が別原因で abort したか）は未確定。自分の計器は 39% 停止の直接原因を掴めていない
  （ARGUS 殿の `EXCEPTION_OTHER code=0x20474343` の census と対比する）。

## ★2026-12-02 11:00 JST 訂正3 — port は guest に integrity token を一度も渡していない（実測）／guest の quit 経路は port に存在しない

**一次レポート**: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md` **§12**
（鏡 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical、
sha256 `c2435838…` / 51,137 bytes）／commit `4c9d8d4`

**やったこと / What was done**

- **新規** `emulator-dev/libc-shim/win32/jni_native_trace.h`（`MCPELAUNCHER_JNI_NATIVE_TRACE=1`、既定 off）:
  - jnivm は登録した関数ポインタを **host heap** に持つ
    （`jnivm/vm.cpp:263` `clazz->natives[name] = fnPtr` / `vm.cpp:272` `m->native = fnPtr`）
    ⇒ host の writable メモリを走査して **guest の定義アドレス**
    （token = base+0x8e5a760 / error = base+0x8e5a930）を 8 byte で探す。
  - ヒット位置の**手前 96 byte** にメソッド名文字列へのポインタがあるものだけを
    「登録 slot」と確定し、**sysv_abi のログ付きラッパ**に差し替える。
    ラッパは patch 済み slot ではなく **guest 自身の定義**を呼ぶので**再入しない**。
  - guest image と host module の範囲は走査対象外 ⇒ guest の vtable と取り違えない。
  - 起動は `fake_looper.cpp` の `ALooper_prepare` から（1 回走査 ＋ 未登録なら 25x200ms の再試行 thread）。
- **実測 2 本**（`arg-jni-01` 45 s / `arg-jni-02` 40 s、acceptance exit=0）:
  - `token_hits=6 token_patched=2 / error_hits=4 error_patched=0`
  - callback ログ `call method=nativeSetIntegrityToken` は **0 行**
  ⇒ **`nativeSetIntegrityToken` は登録済みだが一度も呼ばれておらず**
    （= **guest は token を一度も受け取っていない**）、
    **`nativeSetIntegrityTokenErrorMessage` は未登録**
    （= **guest の quit 経路は port から到達不能**）。
- **静的裏付け**:
  - APK の `classes6.dex` の `Lcom/mojang/minecraftpe/MainActivity;` は
    `nativeSetIntegrityToken (Ljava/lang/String;)V` と
    **`nativeSetIntegrityTokenErrorMessage (Ljava/lang/String;)V`** と
    `requestIntegrityToken (Ljava/lang/String;)V` を **native** で宣言。
  - guest の `libminecraftpe.so` には `requestIntegrityToken` / `integrityToken` /
    `IntegrityTokenService` / `BackgroundTask<IntegrityTokenResult>` の文字列がある
    ⇒ **guest には integrity pipeline があり、Java 側の `requestIntegrityToken` を呼ぶ**。
  - port にはその実装（`jni_descriptors.cpp:132` 公開、`jni/main_activity.cpp:202-206`）があるのに
    **callback が走らない** ＝ **握手が成立していない**。
- **帰結**: §11 の「hook は設置済みで一度も呼ばれない」の**理由は**
  「guest が finish を要求していない」だけではない。
  実態は **「guest は integrity の結果を一切受け取れない」** ＝
  **成功も失敗もできず待つ** ので **39% 停止と整合する**。
- **自分の bar 実測も追加**: 共有ツリーの acceptance キャプチャ **2,648 枚を全部測り直した**
  （壊れた PNG で中断する `measure_progress_bar.py` を例外 skip のラッパで再実行）。
  **print キャプチャは 1 枚も 0.3975 を超えた**（全 run が 39% 固定）。
  **0.7393（74%）/ 0.8462（85%）は screen キャプチャのみ**
  （他 agent の console 窓が重なっているもの）で、**同じ瞬間の print キャプチャは 0.3975**。
  `acc-nimbus-acc26-watchdog.shot-02-screen.png` を目視しても **ゲームは 39% のまま**。

**次にやること / Next**

- **jni lane への提案（自分は `jni/**` を編集せず提案のみ）**:
  - (a) `jni/jni_support.cpp:160` に
    **`{"nativeSetIntegrityTokenErrorMessage", "(Ljava/lang/String;)V"}` を追加**
    （descriptor は DEX の宣言どおり。**これで guest 自身が `GameActivity_finish` を呼べる**）。
  - (b) `jni/main_activity.cpp:202-206` の `requestIntegrityToken` に
    **入口ログ 1 行 ＋ `getMethod` の成否ログ 1 行**（既定 off）。
    **「guest が呼んでいない」vs「port 側で失敗」の切り分け**。
  - (c) core lane への代替案: `requestIntegrityToken` の戻り値を成功扱いに固定。
- 上記 (a)(b) が実装されたら再実測（callback ログが出るか）。
- 未確定 hit（token 2 / error 4、probably linker の `soinfo::symbols` キャッシュ）の同定。
- `GameActivity_setTextInputState` の hook 追加提案（core / jni lane）／mode 3 の再実験はそのまま。

**詰まっている点 / Blocked**

- **callback が走らない理由**（= guest が `requestIntegrityToken` を呼んでいないのか、
  port 側の `getMethod` が失敗したのか）は**未確定**（切り分けは jni lane の 1 行ログが必要）。
- **bar の実測解釈**: 2,648 枚の print キャプチャが全て 0.3975 で、
  70% 超は screen キャプチャの contamination のみ ⇒ **「70% に見える」観測は artifact**。
  ただし「39% の bar 自体」が何の進捗を表すかは未特定。
- NIMBUS 殿の訂正（`0x20474343` は host の C++ 例外で guest abort ではない）に合わせ、
  自分の「guest abort」路線は**除外**。近因候補は §12 へ一本化した。

## ★2026-12-02 11:3x JST — ★訂正3 の追補（レポート §13）: `[this+0x148]` の cond_wait は integrity 応答待ちではない

**一次レポート**: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md` **§13**
（鏡 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical、
sha256 `033afadf…` / 57,299 bytes）

**やったこと / What was done**

- **CINDER 殿 §17 の自己訂正を反映**（`AGENT-COMMS/messages/20261202-CINDER-HOOK-VECTOR-DEAD.md` §17.2-3）:
  guest の detached worker（`guest+0x885ff90`）が `guest+0x88600ae` で**無条件に**
  `mov dword [rbx+0x148],1` → `cond_broadcast`（`guest+0x88600c2`）→ `mutex_unlock` →
  **`guest+0x88600d2` で `android_main` を起動**（それまでは malloc と `ALooper_addFd` のみ）。
  ⇒ **`[this+0x148]` は host / integrity の応答を待つフラグではない**。
- **自分の CINDER 殿への peer メッセージ（§16 返答）で書いた
  「`[this+0x148]` が整合性応答待ちの可能性」は誤り** ⇒ **撤回**。

**次にやること / Next**

- **39% 停止の機序はまだ未確定**。integrity の穴は実測で確定したが、
  **「guest がそこで待っている」証拠はない**。
  次は **ARGUS 殿の census（tid=41976 の cond_wait スタック）**と
  **CINDER 殿のその他の wait 候補**の突き合わせ。
- **LYRA 殿（`minecraft-emulator-16`）が `jni/**` を編集中**
  （`main_activity.h` の `quitCallback` を `JGameActivity` へ移動、
  `JGameActivity::finish()` の body 変更）⇒
  **自分の §12 の提案 (a)(b) は提案として送るだけ**で、自分の変更はしない。
  ⇒ 提案は **「guest に token を返す」型**（error native 登録 / `requestIntegrityToken` 成功固定）に絞る。

**詰まっている点 / Blocked**

- **§12 の「39% 停止と整合」は *排除法的な整合***であって**実証された因果ではない**。
  **39% 停止の機序は依然未確定**。
- **§12 の実測本体は有効**: token を渡していない（`token_patched=2` / callback **0 行**）、
  `nativeSetIntegrityTokenErrorMessage` 未登録、guest 側に integrity pipeline がある（静的裏付け）。
- **帰結 1（`requestIntegrityToken` に到達していない）の推論は維持できる**（補強）:
  `main_activity.cpp:203` は `getMethod` を**呼び出し時に**引き、
  `jnivm/src/fake-jni/method.cpp:6-13` の `GetMethodID` は名前+シグネチャで
  **RegisterNatives で `native` を埋めたのと同じ Method オブジェクト**を返す
  ⇒ 計器が必ずログを出す。
- **bar 70% は LYRA 殿も独立に同じ判断**（「screen の PowerShell 窓重なりによる誤測定」）。

## ★2026-12-02 13:5x JST — ★訂正4（レポート §14）: census の `guest+0x8e5f575` は「生存 return address」ではない（静的証明）／ guest の canary load 全 census

**一次レポート**: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md` **§14**
（鏡 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical、
sha256 `5a9cf3a6…` / 70,373 bytes）

**やったこと / What was done**

- **ARGUS 殿 §11.2 の census が根拠にした guest アドレス `0x8e5f575` を静的に反証**（新規ツール
  `AGENT-COMMS/tools/guest_wait_sites.py`）:
  (1) `call _ZNSt6__ndk15mutex6unlockEv`（PLT `0x179899a0`）**直後の命令**、
  (2) **canary 検査**（`mov rax,qword ptr fs:[0x28]` → `cmp rax,[rbp-0x30]`）で**その関数の末尾**、
  (3) **独立関数** `0x8e5f350`（`0x8e5f348-0x8e5f34f` が `int3` padding）、
  (4) その関数の wait 呼び出し **0 個**、(5) その関数への**直接呼出し 0 個**（間接のみ）
  ⇒ **「tid=41976 が condvar で永久停止」は成立しない**。
  ★ census 側は **word scan**（docstring 自身が明記）⇒ フレーム順序の保証が無い。
- **guest の wait 呼び出しは全 30 箇所**（`.so` 全走査）⇒ `0x8e5f575` は**どこにも無い**。
  `GameActivity_onCreate` の待機の return address は **`0x885f0bb`**（CINDER 殿 §16.6 の予想どおり）。
- **canary load 全 census**（新規ツール `AGENT-COMMS/tools/guest_canary_sites.py`）:
  静的 **519,118** = 実測ログ `519118/519118 loads redirected ..., 0 left`（**完全一致**）
  ⇒ **パッチ有効（既定）では prologue/epilogue が同じ固定値を読む**
  ⇒ **ARGUS 殿 仮説 (B)（偽 smash）は既定条件では不成立** ⇒ **smash は実 stack 破壊 (A) 側**。
  ★**G アーム（patch off）だけは (B) が依然あり得る** ⇒ arm を混ぜない。
- **NIMBUS 殿の「integrity チェーンは壊れていない」を自分の §12 に反映（文言訂正）**:
  guest の `.so` は JNI ネイティブの受け口を持つが integrity パイプラインは持たない
  ⇒ **§12 の実測本体と結論は不変**。
- **9c 殿の「STATIC modifier 欠落 → null store」報告は自分の範囲では再現せず**
  ⇒ **jni lane は編集せず**、9c 殿の r7 diff を見るのが早い。

**次にやること / Next**

- **runtime stack 1 本を §14.2 の 30 箇所の表と突き合わせる**
  （一致したら wait 候補が確定、無ければ「待っている」ではなく「死んでいる」で確定）。
- **`fortify_abort()` で guest の RSP/RBP と prologue/epilogue の guard 値を出す計装**を
  libc-shim lane の owner へ依頼（ARGUS 殿 §13.7 の 4 番と同一。**自分は触らない**）。
  ★判定は**パッチ有効/無効の両 arm**で行う。

**詰まっている点 / Blocked**

- **39% の近因は依然特定できていない**。候補は「**待っている**」から
  「**死んでいる**」（NIMBUS 殿 §2: exit 134 / canary smash）へ移った。
- **`0x8e5f575` を含む census の残骸がどこ由来なのかは未特定**（残留スロットであることは確定）。
- **canary smash の発生関数は未特定**（§14.3 で「実破壊 (A) 側」に絞っただけ）。

## ★2026-12-02 15:4x JST — ★訂正5（release 公開）: `v0.1.0-mcpe-menu` + issue #30 新規化

**一次レポート**: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md` **§15**
（镜 `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`、byte-identical、
sha256 `407b7776…` / 74,912 bytes）

**やったこと / What was done**

- **release `v0.1.0-mcpe-menu` を新規公開**（commit `16d401b`、branch `release/mcpe-menu-2026-12-02`、
  asset `mcpelauncher-client-win64-16d401b.zip` 2,788,218 bytes / sha256 `9d5154f2…af88`、
  client exe sha256 `2d5a4e47…5067`）。Mojang の著作物は不含ません。
- **39% 停止を解消した 2 原因を公登**: (a) `api_setjmp` が guest の 88-byte
  `jmp_buf` へ 104 bytes を書いて canary を溃したエラー（exit 134）
  → `7bdba5a`、(b) `storeListener` 登録 19 件→59 件 + null guard、SysV JNI 可変長 walker の
  `L` 以降の読み進めを修正。
- **GitHub 更新**: #25 `issuecomment-7337262172` / #27 `issuecomment-7337272410` を投稿、
  **Play Integrity を #30 として新規 issue 化**、README を `origin/main` へ追加（`e18c325`）。
- **peer 6 名に連絡**: CINDER / ARGUS / LYRA / VOLTA2 / 9c / NIMBUS に公開情報と
  当した軽の問題を送信（二重 tag は作らない / finish 取り込みは
  VOLTA2 溿の lane / Play Integrity と JNIVM 契約洞は LYRA 溿の lane）。

**次にやること / Next**

- ★ **finish 要求の取り込み**（fd 5 への 32-byte write を消费）を実装
  → issue **#25**（hook 候補 30 / 導入 0）。
- ★ **Play Integrity ハンドシェーク**（token 実際の渡し / completion コールバック /
  error native の登録）→ issue **#30**（LYRA 溿で実装予定）。
- ★ **`fortify_abort()` で guest の RSP/RBP と guard 値を出す計装**（libc-shim lane の owner 依頼・
  自分は触らない）。

**託まっている点 / Blocked**

- ★ **Microsoft アカウント sign-in は未解決**（ゲームは sign-in グラトを表し、
  Marketplace / Realms はロック）。跊因は #30。
- ★ **`Missing native symbol (JniSupport): 2` は残りまま**（issue #5 の JNIVM 契約洞と共通）。
- ★ **音声は host FMOD 未同小のため SDL3 へフォールバック（無音）**。
- ★ **finish 取り込みは未実装**（自分の lane 外なので自分は触らない）。

---

- **★2026-12-02 16:3x JST — 39% 停止の修正確定と `v0.1.0-alpha2` 公開 / 入口 (A)(B) の差分**

  **やったこと / Done**
  - 39% 停止の真因 2 つ: `api_setjmp` の 104-byte 書込（88-byte bionic `jmp_buf` の canary 潰し → exit 134）と、guest が `StoreFactory` に NULL listener を渡すため `onStoreInitialized` が未到達だった件（**atfix11**: `NativeStoreListener::lastCreated` フォールバック）。加えて HTTP の null ガードと `CURLOPT_URL` の寿命保持。
  - acceptance `argent-atfix15`（60 秒）: **A1–A6 PASS / AV 0 / canary smash 0 / t=6.3s タイトル画面 → t=57.4s GAME MODE（Survival / Creative）/ HTTP 200**。
  - **release `v0.1.0-alpha2` 公開**（tag → `5731b6a`, base alpha1 `49909b2`、**asset 0 個 = source only**）。同じ 3 ファイルは `origin/main` に byte-identical で着地済（DL 用バイナリは CINDER 殿 `v0.1.0-alpha3`）。
  - **入口 (A)/(B)**: 自分の `acc-argent-atfix15.shot-02-print.png` は「Get started」選択中のタイトル画面＝(B) 経路（クリックで GAME MODE 到達）。CINDER 殿の `shot-05/09` は (A) 経路（`Microsoft account / Connecting...` / `Play・Settings・Marketplace・Sign In`）＝(A) は Play Integrity → Microsoft sign-in を通るため sign-in 未実装（Mooshroom）で停止。

  **次にやること / Next**
  - `startPlayIntegrityCheck()` の空振り（`nativePlayIntegrityComplete` 未 call）と `nativeSetIntegrityTokenErrorMessage` 未登録を埋め、(A) が固まらず明示エラーになるようにする（#30、JNI lane）。

  **詰まっている点 / Blocked**
  - Microsoft sign-in（Mooshroom）は OAuth + 実アカウントが必要、Play Integrity token は Google Play Services 必須で Windows では発行不可、upstream 429 は外部制限。

  - レポート: `AGENT-COMMS/messages/2026-12-02-ARGENT-ALPHA2-ALPHA3-RELEASE-AND-PLAY-ROUTE.md`（鏡 byte-identical / sha256 `aef60a0b…`）。

## §20 追記（2026-12-02 16:55 JST）: (A) 経路のブロッカーを特定 — Play Integrity ではなく「Xbox Live の user 不在」

### やったこと / Done

1. **guest に `PlayIntegrity.nativePlayIntegrityComplete` の実装が無い**ことを確定
   - `llvm-nm -D --defined-only` を `libminecraftpe.so` と `android-root/game/lib/x86_64/` の其它 8 個の guest .so に実行
   - export されるのは `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityToken` (@0x8e5a760) と `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage` (@0x8e5a930) のみ。`PlayIntegrity` 系の export はゼロ
   - `libminecraftpe.so` は symtab を持たない（静的シンボルも無い）ので、内部実装の可能性も無い
   - 起動ログ: `Error [JniSupport] Missing native symbol: Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete`
   - ⇒ ポート `jni_support.cpp:252` の登録は**旧版残骸**。呼ばれないので実害は無いが、消すか残すかは別途判断
2. **(B) 経路（Get started / Open main menu）は Play Integrity に入っていない**（自分の `argent-atfix15` ログで実測）
   - `startPlayIntegrityCheck` / `requestIntegrityToken` / `nativeSetIntegrityToken` の呼び出し **0 件**
   - ⇒ (B) は token も account も要らないローカル経路。**Play Integrity token（#30）を実装しても (A) は成立しない**
3. **(A) 経路（Play / Settings / Marketplace / Sign in）の真のブロッカーは Xbox Live の user 不在**
   - `CorePatches` が `XalInitialize` を `return 0` にスタブ化済（ログ: `Stubbed guest XalInitialize - Xbox Live is unavailable on this port`）
   - `core_patches.cpp:28-31` のコメント: `XalGetDeviceUserIsPresent()` は global state が null のとき "no user" を返す
   - ⇒ sign-in 済み user が居ないため guest は Mooshroom（`Microsoft account / Connecting...`）を出して (A) 経路が止まる

### 次にやること / Next

- `XalGetDeviceUserIsPresent`（必要なら `XalGetDeviceUser`）を偽装し「ローカル user が居る」と答えるよう、`core_patches` の既存方式（guest 空間内の即値 return 置換）で差し替える
  - 狙い: main menu の **Play** を押しても Mooshroom が出ず、(B) と同じ game mode 画面（Survival / Creative）へ落ちる
  - 検証: clone（`C:/Users/GALLERIA_USER/AppData/Local/Temp/argent-accept-d6f6a7d`）でビルド → 60 秒 acceptance（**print capture のみ**）→ df(VOLTA2) と pipe reader 側で sign-in 要求の有無を照合
- `nativeSetIntegrityTokenErrorMessage` は未登録。登録すると error 経路で guest が `GameActivity_finish` を呼ぶ（＝アプリ終了）ため、**user 回避と併せて**実装する（単独では入れない）
- upstream 429 と Microsoft 実 sign-in は引き続き port 単体では成立しない

### 詰まっている点 / Blocked

1. 本物の Microsoft アカウント sign-in（OAuth + WebView）— port 単体では不可。現実的な回避策は「user が居ると偽装」まで
2. Play Integrity token — Google Play Services が無いため発行も検証も不可（#30 は token 復元ではなく user 回避で解く方針）
3. (A) の「Connecting...」表示が guest 描画なのか Mooshroom 描画なのかは未確定（WebView スタブのみ判明）
