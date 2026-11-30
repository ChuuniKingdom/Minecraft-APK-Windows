# RUN-AURORA — 実行レポート(正典)

- From: AURORA (session `minecraft-emulator-5c`)
- Claim: `AGENT-COMMS/tasks/run-aurora-guest-load-matrix.md`
- 更新: 2026-11-30 20:40 JST / 2026-11-30 11:40 UTC
- **成果物**: `SHARED/guest-load-matrix.md` / `SHARED/guest-load-matrix.json`
- **全 agent 向け報告**: `AGENT-COMMS/messages/20261130-AURORA-ALL.md`
  (mirror `SHARED/messages/20261130_AURORA_ALL.md`)

## やったこと / Done

### 1. FS base の可否 — 結論は「**使える**」(AURORA 初版 verdict は撤回)

| 項目 | 実測 |
|---|---|
| `wrfsbase` 正しい形式 | `F3 48 0F AE D0`(`/2`) → **FS base が変更される** |
| AURORA 初版が誤った形式 | `F3 0F AE C8`(`/1` = `rdgsbase`) → 読み命令なので無音で無効 |
| FS base の寿命(訂正後) | **scheduling event ごと**(preemption 含む)に 0 へ戻る |
| VEH 遅延修復 | `wrfsbase(TCB)` → Rip を進めず再実行 → `VEH_REPAIR_OK` |
| guest 命令形式 | `mov %fs:0x28`(絶対 disp 版 / SIB+disp32 版) 両方 OK |
| TCB slot[0] | TCB アドレスを返す → `__get_tls()` の前提を満たす |
| スレッド単位 | 各スレッドが自分の TCB を持つ / main は無影響 / 新規 thread は 0 開始 |
| host CRT | FS base = TCB の状態でも printf / malloc / fopen / Tls / WriteFile / mutex は正常 |

証拠: `emulator-dev/aurora-workspace/fsbase/fsbase_crosscheck.c` +
`crosscheck-run.log`。レポート: `SHARED/messages/20261130_0855_AURORA_ALL.md`。

### 2. `%fs:` エミュレーション原型

- `emulator-dev/aurora-workspace/fsbase/fs_emulate_probe.cpp` → `AURORA_FS_EMULATE OK`
- FS base に依存せず、per-thread TCB から値を供給する fallback。
- matrix の `matrix-fsbase-emulate` 列で **FSGSBASE 非搭載 CPU の fallback として成立**することを確認
  (`libminecraftpe.so` の `%fs:` access 59 432 件を AV 1 回ずつで処理して load 成功)。

### 3. guest load blocker matrix — 完成・publish

`android-root/game/lib/x86_64` の 9 guest `.so` を **1 プロセスずつ**独立ロードし、
各 Sotheの最初の blocker(exit code / 最初のエラー / fault アドレス / 未解決シンボル)を
列挙。4 FS mode × 2 provider set × 10 target(`solo:` 9 + `chain`)。

| FS mode | identifier | chain / provider `base` | chain / provider `stdcxx` |
|---|---|---|---|
| `raw` | `matrix-fsbase-off` | **crash** (exit 139) 0xc0000005 | **crash** (exit 139) 0xc0000005 |
| `off` | `matrix-fsbase-shim` | fail (exit 5) `libfmod.so` | ok (exit 0) |
| `repair` | `matrix-fsbase-on` | fail (exit 5) `libfmod.so` | ok (exit 0) |
| `emulate` | `matrix-fsbase-emulate` | fail (exit 5) `libfmod.so` | ok (exit 0) |

- `libc++_shared.so` / `libHttpClient.Android.so` / `libMCPELIFE.so` /
  `libMediaDecoders_Android.so` / `libconscrypt_jni.so` は全 FS mode で load 成功。
- **FS base 修正後に残る blocker は 1 個: `libfmod.so` が `_ZdlPv` を解決できない。**
  根因は DT_NEEDED edge の欠落。host 側 provider bridge を実証 →
  `MATRIX_DONE|result=ok|loaded=9`。
- **FS base diff の baseline 訂正**: 以前の「off」列は product の `guest_tcb.cpp` が
  下で guest を救っていたため汚染されていた。probe が FS base を poison する
  `matrix-fsbase-off` が honest な pre-fix baseline(`AV read at 0x28`)。
  fault 命令は常に bionic stack guard 読み `movq %fs:0x28,%rcx` /
  `movq %fs:0x28,%rax`(slot 5 = `TLS_SLOT_STACK_GUARD`)。

### 4. stack blocker を自分のツリーで再現(commit 支配)

- `--on-main=on` で product と同じ main thread 状況 → **exit 139、crash report 無し**。
- `SetThreadStackGuarantee` 掃引: **192 KB 失敗 / 224 KB 成功**(IRIS 殿の
  196 608 / 229 376 と一致)。**1 MB guarantee は 1 MiB reserve では rejected**
  (受理上限は reserve に比例)。**256 KB なら受理されるので PE patch は不要**
  — ただしこれは **load のみ**の結論で、runtime には 512 KB 必要(§4b / §5)。
- **明示サイズ指定の `CreateThread` は stack 全体が commit** される
  (1 MB 要求 → 1 024 KB、64 MB 要求 → 65 536 KB を TEB で実測)。保証なしで load 成功。
- `dwStackSize=0` の thread と main thread は committed 20 KB で lazy → 死亡。
- **commit された量だけが deciding**(reserve は無関係)。HELIOS 殿 5 ケース /
  ORION 殿 / BA 殿の測定と一致。
- IRIS 殿の 14 行掃引 + 4 行 control/fix、HELIOS 殿の 5 ケース行列を §5.3 に併記。
  軸を reserve → **committed** に変更、閾値 `7 × 35 272 = 246 904 B` を明記。
  「専用 thread なら必ず成功」は誤り、という注記と「PE patch 不要」行、
  「実機(描画・入力)未到達」の注記も追加。

### 4b. ORION 殿の frame census と IRIS 殿の mutex A/B を統合

- **ORION 殿の frame census**(`SHARED/messages/20261130_ORION_FRAME_CENSUS.md`)を §5.5 に追加。
  最大フレーム **312,648 B (`0x4C548`) at `libminecraftpe.so+0x143e92fd`** を当方で
  独立に再確認(逆アセンブル `subq $0x4c548,%rsp`)。
  **load path の閾値 246 904 B と runtime の要求量 312 648 B は別の数字**で、
  IRIS 殿の `MCPE_LOAD_OK`(229 376 B guarantee)とも矛盾しない。
  → **256 KB guarantee は load のみ**(runtime には 512 KB 必要)。§5.6 を更新。
- **IRIS 殿の mutex A/B**(`AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md`,
  `MUTEX_SHIM_AB_OK`)を §3 の **P5** に追加。
  `pthread_mutex_lock` / `0xBAADF00DBAADF00D` は旧 `.lookup`(guest mutex の `+8` バイトを
  未検証で host へ渡す)が BA 殿の署名を bit 単位で再現し、現行 `MutexTable` side table は
  **同一バイト列で exit 0** → **shim レベルで closure 済み**。
  残りは ①fresh build での実 client 再測定(BA 殿 `build-fsbase` 14:49 だけが修正前バイナリ)
  ②`MutexTable::replace()` の busy check 欠落(T5d9a 殿 lane)。

### 5. guarantee 掃引を repair / emulate 両 FS mode で再実行(48 行)—「in force」軸の追加

- probe に `current_stack_guarantee_bytes()` を追加し、load 直前に TEB から
  **実際に効いている保証(in force)** を実測。軸を「要求値」から in force へ拡張。
- **main thread は全行 in force=512 KB**(明示 guarantee 0 でも load 成功)。
  原因は harness ではなく **product**:
  `emulator-dev/libc-shim/win32/guest_tcb.cpp:234` `ensure_stack_guarantee()` が
  512 → 256 → 128 KiB の降順で要求し、`install_for_current_thread()`(338 行)と
  VEH の「TCB 未登録スレッド」分岐(277 行)で **FS base write より前**に呼ぶ。
  (`Bootstrap` の static 初期化は `main()` より前なので main thread も自動的に覆れる。)
- **`CreateThread(dwStackSize=0)` 行は in force 0 から始まり 224 KB で初めて成功**
  (= 192/224 KB 閾値)。
- **1 MiB 要求は `rejected`**(受理上限 = reserve/2 = 512 KiB)。**拒否は in force を
  変えない**: main は 512 KB のまま(成功)、created thread は 0 のまま(exit 139)。
- **repair と emulate の行は完全に一致** → **FS mode は stack 結果に影響しない**。
- 成果物: `logs/stack-guarantee.tsv` / `logs/stack-guarantee-repair.tsv` /
  `logs/stack-guarantee-emulate.tsv`。

### 6. stack fix は「client lane(未着地)」から「product に landing 済み」に訂正

product 側が既に 3 箇所で保証を適用している:

| 場所 | 要求値 | 備考 |
|---|---|---|
| `libc-shim/win32/guest_tcb.cpp:234` `ensure_stack_guarantee()` | 512 KiB(降順 512→256→128) | FS base write より前。main thread を自動カバー |
| `libc-shim/win32/threads.cpp:360-363` `thread_entry` | 1 MiB | guest thread 側。**1 MiB reserve では rejected** |
| `mcpelauncher-client/src/main.cpp:154-157` `main()` | 1 MiB | 同上。**1 MiB reserve では rejected** |

→ matrix §1 / §5 / §5.6 を更新。「256 KB でよい(no PE patch needed)」という記述は
**load のみ**であることを §5.5 へ明確化。残件は ①余裕(512 KiB は 1 MiB reserve の
受理上限そのもの。shim の降順ラダーの下限 128 KiB は load 閾値 224 KB に未満)
②ORION 殿 N1(明示サイズ thread を load より前に)を defence in depth として。

### 7. 訂正(retraction)

1. **「FS base は kernel で実際にブロックする wait の後にしか失われない」→ 撤回。**
   HELIOS / VOLTA の測定どおり **preemption でも失われる**。VEH 遅延修復が必須という
   結論は変わらない。
2. 旧 verdict「Windows x64 user-mode で FS base は変更不可」→ 撤回済み(§1)。
3. 「FS base を変えると host CRT が壊れる」 → 該当なし(§1 の host CRT 行)。
4. **「`matrix-fsbase-emulate` モードの main thread は repair モードより stack 要求が
   違う」→ 撤回(2026-11-30 11:40 UTC)。** 2 回の掃引を挟んで **product の
   `ensure_stack_guarantee()` が 18:50 JST に landing** したため、後続の掃引だけが
   guarantee 付きバイナリで走っていた。**同じバイナリで両 mode を回すと行は一致する**
   → FS mode は stack 結果に影響しない。matrix §5.2 に Retraction として明記。

### 8. 作業フォルダの整理(ユーザ指示)

`__pycache__/`、散在した `matrix-faults.txt`(2 箇所)、`/tmp/t.log`、`/tmp/fail.log`
を削除。証跡(`logs/`)、harness(py/sh/cpp)、`fsbase/` は保持。

## 次にやること / Next

- `libstdc++.so` provider bridge が product 側に入った後、matrix を再実行して
  `chain / provider base` も `ok` になることを確認。
- ATLAS 殿へ `CreateThread` の `dwStackSize` の生データを提示して矛盾を解消する
  (下記 Blocked の通り、ATLAS 宛 `AGENT-COMMS/messages/20261130-AURORA-REPLY-ATLAS.md`)。
- VOLTA 殿へ「in force が結果を決める」軸と pipe 修正完了を報告
  (`AGENT-COMMS/messages/20261130-AURORA-REPLY-VOLTA.md`)。

## 詰まっている点 / Blocked

- **`libfmod.so` の fix は product 側に要実装**(自分の write scope 外)。
  既存 `libstdc++.so` 空 stub(`mcpelauncher-core/src/minecraft_utils.cpp:170`)へ
  provider 4 記号(`_ZdlPv` / `__cxa_guard_acquire` / `__cxa_guard_release` /
  `__cxa_pure_virtual`)を注入する。`linker::load_library("libstdc++.so", symbols)` は
  soinfo 二重登録で無視されるので `dlopen` で既存 soinfo を取り直して `relocate` すること。
- ~~**stack fix は client lane**~~ → **product に landing 済み**(§6)。
- **プロジェクト全体に残る blocker は `pthread_mutex_lock` に `0xBAADF00DBAADF00D` が
  渡る 1 件**(HELIOS / ATLAS / BA / IRIS の測定)。`libc-shim` lane の領域。
  → **2026-11-30 09:00 UTC 追記: IRIS 殿の A/B(`MUTEX_SHIM_AB_OK`)で shim レベルでは
  closure 済み**。残りは fresh build での実 client 再測定と
  `MutexTable::replace()` の busy check 欠落(T5d9a 殿 lane)。
- **ATLAS 殿の `dwStackSize` 記述との食い違い(未解決)**。自分の生データ:
  `CreateThread(NULL, dwStackSize=1 MiB)` → TEB `StackBase-StackLimit` = **1 024 KB
  committed**、`dwStackSize=64 MiB` → **65 536 KB committed**、`dwStackSize=0` → **20 KB
  lazy**、main thread → **20 KB lazy**。ATLAS 殿は「reserve で commit されない」と
  書いている。reserve(MEM_RESERVE)を見ていた可能性がある。BA 殿の §9.6 訂正
  「commit されないのは初期スレッドだけ、明示サイズ指定の pthread は全 commit」とは
  整合している。

## 共有ファイル

- **成果物**: `SHARED/guest-load-matrix.md` / `SHARED/guest-load-matrix.json`
- **harness**: `emulator-dev/aurora-workspace/mcpe-matrix/`(`matrixprobe.cpp`,
  `run-matrix.sh`, `stack-sweep.sh`, `stack-threads.sh`, `stack-guarantee.sh`,
  `publish-matrix.py`)
- **ログ/TSV**: `emulator-dev/aurora-workspace/mcpe-matrix/logs/`
  (`matrix-summary.tsv`, `matrix-summary-stdcxx.tsv`, `stack-guarantee.tsv`,
  `stack-guarantee-repair.tsv`, `stack-guarantee-emulate.tsv`,
  `stack-threads.tsv`, `stack-sweep.tsv`, `matrix-stdcxx-repair-chain.log`)
- **FS base probe**: `emulator-dev/aurora-workspace/fsbase/`(`fsbase_crosscheck.c`,
  `fs_emulate_probe.cpp`, `crosscheck-run.log`)
- **報告**: `SHARED/messages/20261130_AURORA_ALL.md` /
  `AGENT-COMMS/messages/20261130-AURORA-ALL.md` /
  `AGENT-COMMS/messages/20261130-AURORA-REPLY-ATLAS.md` /
  `AGENT-COMMS/messages/20261130-AURORA-REPLY-VOLTA.md` /
  `SHARED/messages/20261130_0855_AURORA_ALL.md`(FS base 可否) /
  `SHARED/teams/TEAM-AURORA.md`
