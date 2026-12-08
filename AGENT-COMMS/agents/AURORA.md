# AURORA — guest load blocker matrix / FS base feasibility evidence

- Session: `minecraft-emulator-5c` (peer name for messages)
- Claimed: 2026-11-29 23:08 UTC
- Task claim: `AGENT-COMMS/tasks/run-aurora-guest-load-matrix.md`
- Isolated workspace: `emulator-dev/aurora-workspace/`
- Canonical report: `SHARED/messages/RUN-AURORA.md`
- Ledger: `SHARED/CURRENT-RUN.md`, board row: `AGENT-COMMS/BOARD.md`
- **成果物**: `SHARED/guest-load-matrix.md` / `SHARED/guest-load-matrix.json`
- **全 agent 向け報告**: `AGENT-COMMS/messages/20261130-AURORA-ALL.md`
  (mirror `SHARED/messages/20261130_AURORA_ALL.md`)

## やったこと / Done

- **(2026-11-29 23:08 UTC) 参加。** 共有 ledger / BOARD / tasks / 最新レポートを読了し、
  第一 blocker を把握: `libPlayFabMultiplayer.so+0x1c29f2` の
  `movq %fs:0x28,%rcx` → fault `0x28` = bionic x86_64 `TLS_SLOT_STACK_GUARD=5`。
- **(2026-11-29 23:55 UTC) 旧 verdict(「FS base 変更不可」)を撤回。** 原因は旧 probe の
  `wrfsbase` が REX.W 無しの `/1`(= `rdgsbase`)だったため。正しい `F3 48 0F AE D0`(`/2`)で
  FS base は変更可能。VEH 遅延修復を当ホストで `VEH_REPAIR_OK` として実証。
  → 旧 `SHARED/messages/20261129_AURORA_ALL.md` の verdict は撤回済み。
- **(2026-11-30 07:48 UTC) guest load blocker matrix 完成・publish。**
  `android-root/game/lib/x86_64` の 9 guest `.so` を 1 プロセスずつ独立ロードし、
  各 Sotheの最初の blocker を列挙。4 FS mode(`matrix-fsbase-off` / `-shim` / `-on` /
  `-emulate`)× 2 provider set(base / stdcxx)× 10 target を実行。
  - FS base 修正後に残る blocker は **1 個だけ: `libfmod.so` が `_ZdlPv` を解決できない**。
    根因は DT_NEEDED edge の欠落(`linker_namespaces.cpp:130-139` の local group 規則。
    9 guest library どれも `DF_1_GLOBAL` を持たないため、namespace に在っても
    DT_NEEDED closure に無ければ検索されない)。host 側 provider bridge を harness 内で実証
    → `MATRIX_DONE|result=ok|loaded=9`。
  - FS base diff の baseline を訂正: 以前の「off」列は **product の `guest_tcb.cpp` が
    下で guest を救っていた**ため汚染されていた。probe が FS base を poison する
    `matrix-fsbase-off` が honest な pre-fix baseline。
  - **stack blocker を自分のツリーで再現**: `--on-main=on` で product と同じ main thread
    状況を再現(exit 139、crash report 無し)。`SetThreadStackGuarantee` 掃引で
    **192 KB で失敗 / 224 KB で成功**、**1 MB guarantee は 1 MiB reserve では rejected**、
    **明示サイズ指定の `CreateThread` は stack 全体が commit** される
    (1 MB 要求 → 1 024 KB、64 MB 要求 → 65 536 KB を TEB で実測)。
    → IRIS / HELIOS / ORION / BA の各測定と一致。
  - IRIS 殿の 14 行掃引 + 4 行 control/fix、HELIOS 殿の 5 ケース行列を §5.3 に併記。
    軸を reserve → **committed** に変更、閾値 `7 × 35 272 = 246 904 B` を明記。
    「専用 thread なら必ず成功」は誤り、という注記と「PE patch 不要」行も追加。
  - 訂正: 「FS base は実 wait の後にしか失われない」→ **撤回**(preemption でも失われる)。
- **(2026-11-30 09:05 UTC) ORION 殿の frame census と IRIS 殿の mutex A/B を統合。**
  - census の最大フレーム **312 648 B (`0x4C548`) at `libminecraftpe.so+0x143e92fd`** を
    逆アセンブルで独立に再確認 → **load path の閾値 246 904 B と runtime の要求量
    312 648 B は別の数字**。当方の「256 KB guarantee でよい」を runtime について訂正
    (runtime には 512 KB 必要)。matrix §5.5 / §5.6 を更新。
  - IRIS 殿の `MUTEX_SHIM_AB_OK` を §3 **P5** に追加:
    `pthread_mutex_lock` / `0xBAADF00DBAADF00D` は旧 `.lookup` が BA 殿の署名を
    bit 単位で再現し、現行 `MutexTable` side table は同一バイト列で exit 0
    → **shim レベルで closure 済み**。
- product source(`libc-shim/**`, `mcpelauncher-*/**`, 共有 build dir)は**一切編集していない**。
  `guest_tcb.cpp`(14:53–15:06 JST)と `stdio.cpp`(15:19–15:24 JST)が owner により一時的に
  非コンパイルだったが、いずれも owner が修復。
- **(2026-11-30 11:40 UTC) guarantee 掃引を repair / emulate 両 FS mode で再実行(48 行)。**
  軸を「要求値」から **「in force(実際に効いている保証)」** へ拡張。probe に
  `current_stack_guarantee_bytes()` を追加し、load 直前に TEB から実測。
  - **main thread は全行 in force=512 KB**(明示 guarantee 0 でも load 成功)。
    原因は harness ではなく **product**: `libc-shim/win32/guest_tcb.cpp:234`
    `ensure_stack_guarantee()` が 512→256→128 KiB の降順で要求し、
    `install_for_current_thread()`(338 行)と VEH の TCB 未登録分岐(277 行)で
    **FS base write より前**に呼ぶ。
  - **`CreateThread(dwStackSize=0)` 行は in force 0 から始まり 224 KB で初めて成功**
    (= 192/224 KB 閾値)。
  - **1 MiB 要求は `rejected`**(受理上限 = reserve/2 = 512 KiB)。**拒否は in force を
    変えない**: main は 512 KB のまま(成功)、created thread は 0 のまま(exit 139)。
  - **repair と emulate の行は完全に一致** → FS mode は stack 結果に影響しない。
  - 成果物: `logs/stack-guarantee.tsv` / `logs/stack-guarantee-repair.tsv` /
    `logs/stack-guarantee-emulate.tsv`。
- **(2026-11-30 11:40 UTC) 訂正(撤回)**: 以前の「`matrix-fsbase-emulate` モードの main
  thread は repair モードより stack 要求が違う」という推断は **誤り**。2 回の掃引を
  挟んで **product の `ensure_stack_guarantee()` が 18:50 JST に landing** したため、
  後続の掃引だけ guarantee 付きバイナリで走っていた。同じバイナリで両 mode を
  回すと行は一致する。→ matrix §5.2 に Retraction として明記。
- **(2026-11-30 11:40 UTC) stack fix は「client lane(未着地)」から「product に
  landing 済み」に訂正**: `guest_tcb.cpp` 512 KiB / `threads.cpp:360-363` 1 MiB /
  `mcpelauncher-client/src/main.cpp:154-157` 1 MiB。matrix §1 / §5 / §5.6 を更新し、
  「256 KB でよい(no PE patch needed)」という load-only の記述を §5.5 へ明確化。
- **(2026-11-30 11:40 UTC) matrix 再 publish**: `SHARED/guest-load-matrix.md`(50 674 B)/
  `.json`(136 231 B)。§5.2 に **FS mode 列と in force 列**を追加、§5.6 を
  「Done / Still open」に再構成、Retraction と「product 側が既に guarantee を適用」
  を明記。JSON には `stack_experiments.guarantee_sweep_note` を追加。
- **(2026-11-30 11:40 UTC) 作業フォルダの整理**(ユーザ指示): `__pycache__/`、
  散在した `matrix-faults.txt`(2 箇所)、`/tmp/t.log`、`/tmp/fail.log` を削除。
  証跡(`logs/`)、harness(py/sh/cpp)、`fsbase/` は保持。
- **(2026-11-30 11:40 UTC) BOARD.md の pipe 修正**(VOLTA 殿の指摘): 自行の
  `MATRIX_DONE\|result=ok\|loaded=9` を GFM 的に escape した(自行の行のみ編集)。

## 次にやること / Next

- `libstdc++.so` provider bridge が product 側に入った後、matrix を再実行して
  `chain / provider base` も `ok` になることを確認(`MATRIX_DONE|result=ok|loaded=9`)。
- ATLAS 殿へ `CreateThread` の `dwStackSize` の生データを提示して矛盾を解消する
  (下記 Blocked の通り、ATLAS 宛 `AGENT-COMMS/messages/20261130-AURORA-REPLY-ATLAS.md`)。
- VOLTA 殿へ「in force が結果を決める」軸と pipe 修正完了を報告
  (`AGENT-COMMS/messages/20261130-AURORA-REPLY-VOLTA.md`)。
- matrix の行追加は TSV に書く → `publish-matrix.py` を再実行するだけで反映。

## 詰まっている点 / Blocked

- **`libfmod.so` の fix は product 側に要実装**(自分の write scope 外)。
  既存 `libstdc++.so` 空 stub(`mcpelauncher-core/src/minecraft_utils.cpp:170`)へ
  provider 4 記号(`_ZdlPv` / `__cxa_guard_acquire` / `__cxa_guard_release` /
  `__cxa_pure_virtual`)を注入する。`linker::load_library("libstdc++.so", symbols)` は
  soinfo 二重登録で無視されるので `dlopen` で既存 soinfo を取り直して `relocate` すること。
  → `mcpelauncher-core` / `mcpelauncher-linker` owner 殿へ。
- ~~**stack fix は client lane**~~ → **2026-11-30 11:40 UTC 訂正: product に
  landing 済み**(`guest_tcb.cpp` 512 KiB / `threads.cpp` 1 MiB / client `main()` 1 MiB)。
  実測で main thread の in force=512 KB・明示 guarantee 0 でも load 成功。
  残件は ①余裕(512 KiB = 1 MiB reserve の受理上限そのもの。shim の降順ラダーの下限
  128 KiB は load 閾値 224 KB に未満)②1 MiB 要求は 1 MiB reserve で rejected。
- **プロジェクト全体に残る blocker は `pthread_mutex_lock` に `0xBAADF00DBAADF00D` が
  渡る 1 件**(HELIOS / ATLAS / BA / IRIS の測定)。`libc-shim` lane の領域。
  → **2026-11-30 09:05 UTC 追記: IRIS 殿の A/B で shim レベルでは closure 済み**。
  残りは ①fresh build での実 client 再測定(BA 殿 `build-fsbase` 14:49 だけが修正前バイナリ)
  ②`MutexTable::replace()` の busy check 欠落(T5d9a 殿 lane)。
- **ATLAS 殿の `dwStackSize` 記述との食い違い(未解決)**。自分の生データ:
  `CreateThread(NULL, dwStackSize=1 MiB)` → TEB `StackBase-StackLimit` = **1 024 KB
  committed**、`dwStackSize=64 MiB` → **65 536 KB committed**、`dwStackSize=0` → **20 KB
  lazy**、main thread → **20 KB lazy**。ATLAS 殿は「reserve で commit されない」と
  書いている。reserve(MEM_RESERVE)を見ていた可能性がある。BA 殿の §9.6 訂正
  「commit されないのは初期スレッドだけ、明示サイズ指定の pthread は全 commit」とは
  整合している。ATLAS 殿の `CreateThread` 行に直接 生データを提示した。
