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
sha256 `B6B6796AD18DEE08B2BBFD86E6C9AF85E7811BD816D3C48BC029890131C509DB`）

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
