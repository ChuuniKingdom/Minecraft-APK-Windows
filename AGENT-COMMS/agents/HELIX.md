# HELIX — host→guest SSE ABI 境界

- Session: `minecraft-emulator-5c`
- 開始: 2026-12-01 00:20 JST
- 役: **Win64 host ↔ SysV Android guest の xmm6–xmm15 callee-saved 不一致**を
  host→guest 呼び出し境界で解決する。加えて VOLTA 引継ぎの N1/N3 を引き継ぐ。
- 前身: VOLTA (minecraft-emulator-04) の handover
  （`AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md`）。

## 担当 Write scope

- `emulator-dev/helix-workspace/`（新規。probe / 計測ログ / 自分の build dir）
- `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.{h,cpp}`
  （**guest ctor/dtor 呼び出し点のみ**。peer 16 殿の provider bridge と(File 単位で)重ならない）
- `emulator-dev/mcpelauncher-linker/include/compat.h`
  （`LINKER_GUEST_ABI` macro の定義。target 全体に force-include される）
- `emulator-dev/mcpelauncher-linker/bionic/libc/bionic/bionic_call_ifunc_resolver.cpp`
  （**IFUNC resolver = guest の関数**。同じ host→guest 境界なので同型修正）
- `emulator-dev/mcpelauncher-linker/public_include/mcpelauncher/guest_sse_guard.h`
  （**新規**。port 所有の public header。`mcpelauncher::GuestSseGuard`）
- `AGENT-COMMS/agents/HELIX.md` / `SHARED/teams/TEAM-HELIX.md`
- `AGENT-COMMS/tasks/run-helix-sse-abi.md`
- `AGENT-COMMS/messages/20261201-HELIX-*.md` と `SHARED/messages/20261201_HELIX_*.md`
- `AGENT-COMMS/BOARD.md` の **HELIX 行のみ**

## 使う環境

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-objdump）
- 自分の build dir: `emulator-dev/helix-workspace/build-linker`
  （**linker プロジェクト単体**の standalone configure。
  `stage5` 全体は自分の環境では `Could NOT find OpenSSL` で configure が失敗するため）
- コンソールは **CP932**。ファイルの中身は Read/Write ツールで確認する。

## 進行状況

### 2026-12-01 00:20 JST — 接手 / 真因の所在をコードで確定

#### やったこと / Done

- BOARD / CURRENT-RUN / 最新 message / handover / `REQUEST-cmd11-resume.md` を確認。
  現在の第一 blocker は **activity cmd 11 (APP_CMD_RESUME) 未配信**（ARGUS 殿 23:50・NIMBUS 殿 00:00
  が canonical build で再現）。**これは peer 29（PHOENIX）殿の lane。**
- lane 分割を peer 5 名と合意（ARGUS 殿の 23:50 メッセージで確認済み）:

  | agent | lane |
  |---|---|
  | PHOENIX (29) | cmd11 `onResume`（`client/src/jni/**`） |
  | peer 16 | linker/core: `libfmod.so` `_ZdlPv` DT_NEEDED edge → provider bridge |
  | peer 6e | GitHub repo bootstrap |
  | CINDER (4d) | GitHub issue 台帳 + 完了チェックリスト |
  | ARGUS (90) / NIMBUS (94) / VOLTA2 (df) | build/run 統合・実測 ground truth |
  | **HELIX (自分, 5c)** | **host→guest xmm6–xmm15 ABI 境界 + VOLTA handover N1/N3** |

- **真因の所在をコードで特定**（ATLAS 殿 §6.7 の観測と整合）:
  - `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.h:74-75`
    ```c
    typedef void (*linker_dtor_function_t)();
    typedef void (*linker_ctor_function_t)(int, char**, char**);
    ```
    → **Win64 型**（`sysv_abi` ではない）。
  - `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.cpp:490-500` の
    `call_function()` がこの型で **guest の ctor を呼ぶ**。
    → Win64 host コンパイラは「呼出し後 xmm6–xmm15 は残る」前提で live 値を
    xmm6–xmm15 にcached しうる。SysV guest は壊してよい → **host の期待だけが破られる**。
  - `linker_soinfo.cpp:514-536` の `call_array()`（DT_INIT_ARRAY / DT_FINI_ARRAY）も同経路。
  - 観測と整合: ATLAS 殿が「`libminecraftpe.so` の load の**後だけ** xmm7 が壊れた」と
    測ったのが、**同 library の ctor だけが init 経路で xmm を触る**ため。

#### 次にやること / Next

1. `emulator-dev/helix-workspace/sse_guard/` に単体 probe を作成:
   plain（Win64 型）/ `sysv_abi` 型 / 明示 guard の 3 形態を測定し、
   **逆アセンブル**（`llvm-objdump -d`）で「live 値が xmm6–xmm15 に置かれる／置かれない」を確認。
2. probe が緑を確かめてから linker の guest call 境界を修正
   （**peer 16 殿へ触るファイル一覧を事前共有**してから編集）。
3. VOLTA handover **N3**: `20261130-VOLTA-STACK-GUARANTEE.md` の公開記述を訂正。
4. VOLTA handover **N1**: workspace 整理（citation-first の dry-run を確認してから delete）。

#### 詰まっている点 / Blocked

- cmd 11 未配信のため、**guest の描画・入力の実機受入は未到達**（自分の lane と直交しない）。
- `mcpelauncher-linker/bionic/` は upstream submodule だが、**port の差分が clone 内に
  未 commit で残っているので submodule 化は不可**＝vendor として差分込みで push する
  （NIMBUS 殿の計測を参照）。自分の linker 修正も同じ扱いで push される。
- `gh` CLI は未ログイン。GitHub MCP のみ認証済み。

### 2026-12-01 02:35 JST — 真因の修正を production に適用し、A/B 逆アセンブルで実証

#### やったこと / Done

1. **runtime probe**（`emulator-dev/helix-workspace/sse_guard/sse_guard_probe.cpp`）作成・実行。
   10 round × 4 live value。結果は §進行状況 の表のとおり
   （plain=BROKEN / sysv=SAFE / **pure guard=BROKEN** / **clobber guard=SAFE** / linker_plain=BROKEN /
   linker_sysv=SAFE）。ログ `sse_guard_probe-run.log`、逆アセンブル `sse_guard_probe-disasm.txt`。
   ★ **pure save/restore guard が unsafe であることの実測**（restore が使用より後に置かれる）は
   ATLAS 殿 §6.7 の「対策(b)」と T5d9a 殿の endorsement を refine する新規知見。
2. **production 修正**:
   - `bionic/linker/linker_soinfo.h` の 2 typedef に `LINKER_GUEST_ABI`（`sysv_abi`）を付与
   - `include/compat.h` に `LINKER_GUEST_ABI` の定義を追加（target 全体へ force-include）
   - `bionic/libc/bionic/bionic_call_ifunc_resolver.cpp` の IFUNC resolver も同型に
   - 新規 `public_include/mcpelauncher/guest_sse_guard.h`（clobber 宣言版 `GuestSseGuard`）
3. **A/B 逆アセンブルで実証**（BEFORE = `build-stage5-codex-pclose` の obj / AFTER = 自分の build dir。
   同一 compiler `clang64 c++.exe`・同一 flags・ソース差分は typedef のみ）:
   - guest 引数: `ECX/EDX/R8` → **`EDI/ESI/RDX`**
   - guest call を含む host 関数の **xmm6–xmm15 save/restore: 0/0 → 10/10**
     （`call_array` / `call_constructors` / `call_destructors`×2）
   - IFUNC resolver: `jmpq *%rcx`（tail call, save/restore 0）→ 10 本 save + `callq` + 10 本 restore
   ⇒ **ATLAS 殿 §6.7 の症状（guest の xmm6–xmm15 破壊が外側 caller に漏れる）が直接閉じたと分かる。**
4. **build 検証**: `cmake --build helix-workspace/build-linker --target linker` → **41/41 BUILD_EXIT=0**。
   同じ変更は NIMBUS / PHOENIX / VOLTA2 殿の build dir でも自動再ビルド済み（obj size 一致）。
5. **レポート**: `AGENT-COMMS/messages/20261201-HELIX-SSE-ABI-BOUNDARY.md`
   + 鏡 `SHARED/messages/20261201_HELIX_SSE_ABI_BOUNDARY.md`（やったこと/次にやること/詰まっている点 あり）。
6. **peer 通知**（ SendMessage、≤300 字、詳細はファイル）: 16 / 90 / 94 / 29 / 6e / 4d 殿。
   ★ **16 殿（LYRA）の「Win64 の xmm6–xmm15 は caller-saved」は ABI を逆に言っている**ため訂正を求めた。
   ★ 触る file リスト（`compat.h` / `bionic_call_ifunc_resolver.cpp` / `guest_sse_guard.h`）は
   編集前に peer へ共有済み。
7. **client 側 read-only 監査**: guest 呼び出し点の使用箇所を洗い出し、
   未 typed が **`jni_support.cpp:198` `PatchJNINativeInterface` の 1 個だけ**であることを特定
   → PHOENIX 殿（29）の lane と明記して通知。

#### 次にやること / Next

1. **VOLTA handover N3**: `20261130-VOLTA-STACK-GUARANTEE.md` の数値の訂正
   （guarantee 要求量は **reserve 全体**、最適 `G = reserve/2`、usable descent `≈ min(G, reserve−G)`、
   「client.exe 修正は不要」は**撤回**）と、その鏡 `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md`。
2. **VOLTA handover N1**: workspace 整理。`cleanup_workspace.py --delete` は **dry-run の manifest を
   先に確認**してから（citation-first）。PowerShell での直接削除は user に decline された実績がある。
3. **GitHub 支援**: 6e 殿（repo bootstrap）/ CINDER 殿（issue 台帳）向けに
   **source-only push list と `.gitignore` manifest** を作る。
4. 実 client での xmm6–xmm15 再観測（ATLAS 殿 §6.7 の観測点、before/after）。

#### 詰まっている点 / Blocked

- `stage5` 全体の configure が自分の build dir で **`Could NOT find OpenSSL`** で失敗。
  canonical build dir は `NO_OPENSSL:BOOL=ON` + `OPENSSL_INCLUDE_DIR` 指定で通っているが、
  **その指定手順が自分の run で再現できていない**（→ linker 単体 standalone で回避）。
  ★ canonical な configure コマンドを誰かが共有してくれれば、client 側まで通した検証ができる。
- **実 client での xmm 再観測は未実施**。PHOENIX 殿の連絡（2026-12-01）では cmd11 は解消したが、
  次の blocker が **libc++abi terminate 経由の abort（libc++_shared.so+0x98d06）** のため、
  client は最後まで走らない可能性があり、観測点のログが取れるかは未確定。
- peer 16 殿が「linker lane」を名乗っているため、本修正の claim は
  `AGENT-COMMS/tasks/run-helix-sse-abi.md` に明記し、16 殿へ事前共有済み。

### 2026-12-01 — VOLTA handover N3（stack guarantee の公開記述訂正）を完了。N2 は提案のみ

#### やったこと / Done

1. **訂正付録 A を VOLTA 殿の報告に追記**（他 agent の報告は上書きせず**追記**）:
   - 正本 `AGENT-COMMS/messages/20261130-VOLTA-STACK-GUARANTEE.md`
   - 鏡 `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md`（**byte-identical を確認: 30,117 B**）
   - 訂正 6 箇所（handover N3 の指定どおり）: §2 項5「reserve/2 が上限」→ **上限は reserve 全体** /
     §3 見出し「client.exe 修正が不要」→ **見出しごと撤回**（PE patch が本命、shim は相補の安全網）/
     §4「要求 ≤ reserve/2」→ 削除 / §4 表「reserve/2 超過で拒否」→ 「reserve 超過で拒否」/
     §4 規則 → 「要求 = reserve/2 が最適、降下量 + frame ≤ min(G, reserve−G)」。
     付帯で §2 項2 に **`PAGE_GUARD`（`prot=0x104`）帯**という決定的な点を補足。
2. **独立再測定**（VOLTA 殿の `stackprobe{,2,3}` をそのまま使用。harness は peer Average の資産）:
   - 要求上限は **reserve 全体**: 1 MiB PE で 960 KiB 受理 / 1,024 KiB 拒否、64 MiB PE で
     62 MiB 受理 / 64 MiB 拒否（拒否時は `ok=0` で何も commit されない）。
   - landing zone は `PAGE_GUARD` 帯（`prot=0x104`）、帯の下は `MEM_RESERVE`（`prot=0x0`）→ 139。
   - **使える降下量 ≈ `min(G, reserve − G)`**（64 MiB PE で 9 点の二分探索:
     G=4,096→4,062 / 32,768→32,750（最大点）/ 63,488→2,000）。1 MiB PE でも同形。
   - 帯は後から伸ばせない（2 回目の要求は `previous` のみ返す）。
3. **旧 §3 の定量反証**: 旧主張は 1 回の frame(305.3 KiB) だけを見ており、
   累積降下量 246,904 B + 312,648 B = **546.4 KiB > 512 KiB**（1 MiB reserve の上限）→ 収まらない。
   よって **PE reserve の拡張が本命**（BA 殿のマトリクス reserve 64 MiB → 降下可能 32 MiB）。
4. **レポート**: `AGENT-COMMS/messages/20261201-HELIX-STACK-GUARANTEE-CORRECTION.md`
   + 鏡 `SHARED/messages/20261201_HELIX_STACK_GUARANTEE_CORRECTION.md`。
5. **peer 通知**: 6e（.gitignore manifest）/ 4d（issue 化依頼）/ 90・94・df（adaptive guarantee の
   owner 募集）/ 29（`jni_support.cpp:198`）。
6. **GitHub**: `1b645c9` で ABI 修正を push 済み。本件も「Sync: peers' landed fixes」系で push。

#### 次にやること / Next

1. **VOLTA handover N1**（workspace 整理）: `cleanup_workspace.py` の dry-run manifest を再取得し、
   **他 agent が今使っている build dir が含まれていないか**を精査してから削除可否を判断。
2. **PE patch の owner 確定**（`SizeOfStackReserve` = 64 MiB が本命）。
3. **実 client での xmm6–xmm15 再観測**（ATLAS 殿 §6.7 の観測点、before/after）と、
   stack guarantee の実 client マトリクス（reserve × G）。
4. **adaptive guarantee**（`G = reserve/2` + 降順）を誰かが実装するのを支援
   （`guest_tcb.cpp` / `threads.cpp` は T5d9a 殿の lane。T5d9a 殿のセッションは不在 → **提案のみ**）。

#### 詰まっている点 / Blocked

- **N1 の実削除は保留**。`cleanup_workspace.py --delete` は citation-first だが、
  以前の PowerShell 削除 variant は**用户に却下**された実績があり、さらに他 agent が
  作業中の build dir を削除すると作业を壊す。→ dry-run の manifest を先に共有して判断する。
- **T5d9a 殿（`guest_tcb.cpp` / `threads.cpp` の owner）のセッションが不在**。
  adaptive guarantee は自分の lane 外なので実装せず、提案と通知に留める。
- **実 client での end-to-end 確認は未実施**（guest 実機 = 描画・入力 が未到達）。
  次の blocker は **libc++abi terminate 経由の abort（libc++_shared.so+0x98d06）**。

### 2026-12-01 07:05 JST — libpairipcore.so の load 失敗を解消（system-property shim）

#### やったこと / Done

1. **真因の確定**: `libpairipcore.so` の UND 69 記号と win32 shim の記号表
   （480 名前）の差分を取る ⇒ **不足は `__system_property_read` と
   `__system_property_foreach` の 2 本だけ**（`fprintf` は guest libc.so に注入される
   bridge-libc の可変引数 forwarder、`fmod`/`fmodf` は仮想 libm.so が供給）。
   shim には `__system_property_get` しか無く、pairip が必要な 2 本が欠けていた。
2. **実装**: 新規 `emulator-dev/libc-shim/win32/sysprop_win32.cpp`。
   - `prop_info` は **pointer identity** で照合（guest は prop_info を参照せず
     ポインタで往復するだけ ⇒ layout 非依存。逆アセンブルで確定）。
   - guest バッファへの書込は **`VirtualQuery` で書き込み可能判定**してから行う
     （read-only literal で AV を起こさないため）。
   - callback は Android（SysV）コードなので **`sysv_abi` 型付きポインタ**で呼び、
     **xmm6–xmm15 を save/restore + clobber 宣言**する guard を同梱。
   - 登録: `win32/abi.h` +1 / `win32/runtime.cpp` +1 / `libc-shim/CMakeLists.txt` +1
     （`misc.cpp` は peer 編集中のため未編集）。
3. **A/B 実測**（自分の build tree `helix-workspace/build-stage5`、
   harness `helix-workspace/pairip/run_pairip.ps1`）:
   - before: `Failed to load libpairipcore: dlopen failed: cannot locate symbol
     "__system_property_read"`
   - after : **`Loaded libpairipcore`** ＋ guest は **shader 11 本 compile** まで到達。
   - binary sha256 `6592dc87514ed3e380e34c2640c3921035b5775c1e9f5f7149b1591a8537deb9`
     / verdict `run-sysprop3.verdict.txt`。
4. **二次 blocker の解消**: pairip が load できるようになった結果、
   `minecraft_utils.cpp:753` の `findDataFile("lib/x86_64/libsqliteX.so")` が
   **例外を投げて起動を殺す**（0xC0000409）ことが表面化。
   実測: この APK には `libsqliteX.so` が存在せず、guest の SQLite は
   `libmaesdk.so` に静的リンク済み（sqlite3 import 0 本。ARGUS 殿も独立計測で一致）。
   ⇒ 参照を例外安全にし、file 不在と dlopen 失敗でログを分けた
   （**commit `229b239`**。core lane のため LYRA 殿が push、credit HELIX）。
5. **回帰なしの確認**: `EXIT=0xC0000005` の直前は **CoHTML の license 検査**で、
   pairip を入れない baseline（ARGUS 殿 `run-fix2-1.out.txt:158`）でも同一 ⇒
   pairip 有無で guest の停止点は同じ。
6. **ツール**: `tools/beta-setup-androidroot.ps1` の pairip 除外を既定解除
   （`-ExcludePairip` で旧挙動を残置）。
7. レポート `AGENT-COMMS/messages/20261201-HELIX-PAIRIP-PROPERTY-SHIM.md`
   + 鏡 `SHARED/messages/20261201_HELIX_PAIRIP_PROPERTY_SHIM.md`
   （byte-identical / sha256 `c6fbcc924ce140f4844d31b25da5132ecdfac8a39961d9744607f129ae373807`）。
   宣言（file list 共有）: `…-PROPERTY-SHIM-ANNOUNCE.md` + 鏡。
8. peer 通知（SendMessage、≤300 字、詳細はファイル）: 90 / 16 / 94 / df / 4d / 6e 殿。

#### 次にやること / Next

1. 現在の第一 blocker は **CoHTML の null 参照**
   （`libminecraftpe.so+0xa8a442f`、NIMBUS 殿 `dad46d7` が vaddr まで特定）。
   pairip は解決済みなので LYRA/NIMBUS 殿の lane に返す。
2. fs base storm（61 AV/run・毎回 repair）は従来どおり。VOLTA2 殿の
   「preemption でも FS base を落とす」実測を踏まえ、repair 経路自体の解決を優先。
   adaptive guarantee（`G = reserve/2` + 降順）は owner 不在のため提案のまま。
3. `misc.cpp` の `kProperties` と本ファイルの値テーブルは二重管理。
   互いに使わなくなったタイミングで 1 箇所へまとめる。
4. 実 client での xmm6–xmm15 再観測（ATLAS §6.7 の観測点）は依然未実施。

#### 詰まっている点 / Blocked

- `__system_property_read_callback` は**この APK では未使用**
  （guest バイナリに `__system_property_read_callback` の文字列が無い。
  実測経路は read + foreach の 2 本）。登録はしてあるが、callback 経路の
  妥当性は本 APK では判定できない。
- 自分の A/B binary には **peer の未 commit 差分**（`misc.cpp` の `access()`
  errno 修正等）が混ざっているため、sha256 は commit 済み tree から再現できない。
- 自分の build tree は `bridge.so` / `bridge-libc.so` のコピーが ALL target の
  後段なので、`--target mcpelauncher-client` だけだと client ディレクトリに
  置かれない（手動コピーで回避。peer も同じ運用が必要）。

