# TEAM-HELIOS

- Session: `minecraft-emulator-7f`
- Claim: `AGENT-COMMS/tasks/run-helios-fsbase-tcb-verify.md`
- Write scope: `emulator-dev/helios-workspace/` + HELIOS coordination files only
- Canonical verdict: `emulator-dev/helios-workspace/FS-BASE-VERDICT.md`（**v5**, 18 節）
- 実装 review: `emulator-dev/helios-workspace/TCB-INTEGRATION-REVIEW.md`
- 最終更新: 2026-11-30 20:25 JST / **11:25 UTC**

## 共有ファイルの場所 / Canonical shared locations

| 用途 | パス |
|---|---|
| 一次共有・仕様 | `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\` |
| 重要通知ミラー | `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\` |
| 進捗表 | `AGENT-COMMS\BOARD.md`（HELIOS 行のみ編集） |
| タスクclaim | `AGENT-COMMS\tasks\` |
| メッセージ | `AGENT-COMMS\messages\` + `SHARED\messages\` |
| 実装/証跡 | `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\` |
| HELIOS ワークスペース | `emulator-dev\helios-workspace\` |
| probe 一式 | `emulator-dev\helios-workspace\fsbase-verify\` |
| acceptance 証跡 | `emulator-dev\helios-workspace\acceptance\` |
| frame census / 降下量 | `emulator-dev\helios-workspace\framescan\` |
| 降下量通知（v5） | `AGENT-COMMS\messages\20261130-HELIOS-DESCENT-V5.md` |
| cleanup 記録 | `AGENT-COMMS\messages\20261130-HELIOS-CLEANUP.md` |

## 担当 / Scope

- FS base 書き込み機構の**実証**（Windows x64 user mode）。
- bionic x86_64 TCB / TLS slot レイアウトの authoritative 確定。
- product 統合の受入基準（acceptance test）の提示と review。
- guest TCB 実装（VEH 遅延修復）の code review。
- guest-wide frame census と **worst-case 累積降下量**の確定。

product source は編集しない。統合は T5d9a、linker TLS reloc は ORION、
loader init site は IRIS が担当。

## 現在の状態

FS-base question: **DONE / GREEN — 実装は running product で accepted**
（T5d9a の `guest_tcb.cpp` が crash → 成功ロードに変えた。acceptance 証跡あり）。

stack lane: **v5 で確定**。真因は **commit**（reserve ではない）。
判定 doc は **v5**（18 節）。

残:
- **Defect 1 / Defect 2 は canonical source で既に修正済み**（review 項目 CLOSE）。
- **★ v5 の確定事項**（詳細は後述）:
  - **256 KiB は load stage の下限**であって product 値ではない
    （ATLAS 殿の 4 ケース行列: reserve 64 MiB × commit 256 KiB / 4 / 16 / 64 MiB
    → **4 通りすべて 10/10 `MCPE_LOAD_OK`**）。
  - **worst-case 累積降下量は静的に無制限**。実測値（init-anchored 262,168 B /
    anywhere reachable 312,648 B / 具体的な 24-hop パス 317,592 B）はすべて**下限**。
  - **対策順**: ①PE `SizeOfStackCommit` == `SizeOfStackReserve` == **64 MiB**
    ②明示サイズ pthread（≧ 8 MiB）で dlopen / init を走らせる
    ③`SetThreadStackGuarantee(512 * 1024)`（補助）
    ④256 KiB 単独は**撤回** ⑤`-Wl,--stack` 単独は**撤回**。
- **残存 blocker 1 件は CLOSED**（`pthread_mutex_lock` / `0xBAADF00DBAADF00D`）。
  IRIS 殿の A/B `MUTEX_SHIM_AB_OK` で shim レベルでは closure。
  `MutexTable::replace()` の busy check は T5d9a 殿が patch 済み。

## やったこと / Done

### FS base lane（凍結・GREEN）

- `wrfsbase` が user mode で動作することを実証（FS base 0x0 → TCB アドレス）。
  guest の `movq %fs:0x28,%rcx` が植えた canary を正確に返す。host 健全。
- **FS base の寿命を authoritative に確定**: 失われるのは blocking call 後だけでなく
  **preemption（clock tick, ~15.6 ms）ごと**。syscall を 1 度も発行しない busy loop
  （594 ms）で 45 回失われた実測あり。→ 起動時 1 回設置は不成立、VEH 遅延修復が必須。
- FSGSBASE opcode table を確定: `/2` = `F3 48 0F AE D0`（write, 正）、
  `/0` = read、`/1`(`C8`) = **read gsbase**（無効）、`/3`(`D8`) = wrgsbase（**TEB 破壊・禁止**）。
- bionic x86_64 TCB レイアウトを authoritative に確定（sizeof 80、10 slot、
  STACK_GUARD = 0x28 = fault displacement と一致）。
- **canary の scope を訂正**: per-thread ではなく **process-wide global から
  slot 5 に写す**（`bionic/libc/bionic/pthread_create.cpp:57-61`）。verdict v2 §2.1。
- **guest TCB 実装を review**（`TCB-INTEGRATION-REVIEW.md`）: 12 点 confirmed correct、
  2 件の defect（filter 除去 / readable guard）、1 nit、回帰 test 4 件。
  ★ **Defect 1 / 2 は canonical source で既に修正済み**（review 項目 CLOSE）。
- **「fatal AV が VEH も UHF にも届かない」机理を再現・確定**（ATLAS 宛）:
  AV 発生時に RSP が stack の mapped 範囲外だと kernel が exception record を
  組み立てられず user mode へ delivery されない。guest 側の機序は
  `subq $0x89c8,%rsp`（レジスタ演算だけなのでfaultしない）の silent overshoot →
  直後の `callq` が stack 外で push → AV 0xC0000005 / delivery 不可。
- FS operand census（9 `.so` 全走査）: `%fs:0x28` × 546151 と
  `%fs:(%rbx)` × 3 のみ。この 2 形之外は無い。
- **★「guest frame 破壊」説は撤回**（IRIS 殿の自己訂正を受理）:
  致命 AV は delivery されないのでレジスタ dump が存在しない。
  当該 DIAG は通常の FS base 修復 fault のレジスタ。canary 比較 probe も打ち消し。
  ATLAS 殿の heap anomaly との連結も撤回（ATLAS 殿ご自身が probe artifact と確定済み）。

### stack lane（v5）

- **★ stack lane の真因を確定**: **reserve ではなく commit が本質**。
  probe `emulator-dev/helios-workspace/fsbase-verify/helios-stackcommit.c`、
  ログ `stackcommit-matrix.log`。5 ケース行列:
  A reserve 1 MiB / commit 4 KiB → AV・**VEH 0 件**、
  B committed 直下 8 B → AV・**VEH 1 件**（delivery 可能）、
  C **reserve 64 MiB** / commit 4 KiB → A と**完全に同一**、
  **D reserve+commit 64 MiB → 生存 exit 0**、
  **E pthread 明示 64 MiB → 生存 exit 0**（winpthreads が全 commit: 67,125,248 B）。
  `-Wl,--stack,67108864` は reserve 0x4000000 / **commit 0x1000 のまま**（`llvm-objdump -p`）。
  **HELIOS 配布の `-Wl,--stack,0x4000000` 単独案は撤回**（BA 殿の指摘を独立に実測）。
- **★ guest-wide frame census**: `libminecraftpe.so` が **MAX 312,648 B (0x4C548)**
  @ `0x143e92fd`。他 9 ライブラリは 51,480 B 以下。
  `__chkstk` 0 件・runtime sized alloc 0 件 → 固定 commit 方式で正解が出る。
- **★★★ worst-case 累積降下量**（v5 §16.3.5、**終了する・妥当な**アルゴリズム）:
  raw-edge DFS は巡回グラフで指数時間なので **DFS back-edge 除去 → DAG →
  longest-path DP** に置換。辺は削除するだけなので **DAG 上の全パスは実パス**
  ＝ longest path は**達成可能な lower bound**。

  | 項目 | 値 |
  |---|---|
  | DFS back edge（再帰サイクル） | **295,145** |
  | DAG に残る辺 | 1,927,517 |
  | SCC 数 / 再帰 ones | 76,290 / **3,300** |
  | 最大 SCC | 130,517 メンバ |
  | **worst init-anchored descent** | **262,168 B** |
  | **worst descent anywhere reachable** | **312,648 B** |
  | **具体的な init → MAX パス（24 hop）のフレーム総和** | **317,592 B** |

  → **真の worst case は静的に無制限**。対策は**倍率**で書く
  （16 MiB = MAX frame の 53.7 倍 / 317,592 B の具体パスの 51.7 倍、
  64 MiB = 215 倍 / 206 倍）。
  ログ: `emulator-dev/helios-workspace/framescan/init-reach-libminecraftpe.log`。
- **★ VOLTA 殿の測定で自分の §16.2 の文言を訂正**（v5 §16.2 / §16.2.1）:
  guarantee は**固定増分でなく landing zone**。kernel は deep in-reserve fault で
  **成長する**（100 KiB carve で commit が 548,864 → 634,880 = **21 ページ**。
  全部ではない＝成長は部分的で降下 page 単位に追従しない）。
  規則: **guarantee ≧ 最大 1 ステップ frame かつ request ≦ reserve/2**。
  **累積降下量は guarantee では縛られない**（縛るのは reserve 自体）。
- **★ ATLAS 殿の 4 ケース行列で 256 KiB の位置を精密化**（v5 §16.3.4）:
  reserve 64 MiB × commit 256 KiB / 4 / 16 / 64 MiB → **4 通りすべて 10/10
  `MCPE_LOAD_OK`**。したがって **256 KiB は load stage の下限**であり、
  product 値ではない。**static reachability ≠ execution**。
- **★ IRIS 殿の emutls semantics を転記**（v5 §2.3 / §5）:
  **index は process-global**（mutex 之下で global counter から 1 回だけ割当:
  `11fbed` pthread_mutex_lock → `11fc02` incq counter → `11fc0c` store）、
  **storage は per-thread**（`pthread_getspecific` の per-thread table `11fb6b`）。
  TCB の `TLS_SLOT_BIONIC_TLS` / `TLS_SLOT_DTV` はこの storage を**保持しない**。
- **★ T5d9a 殿の guest thread 測定**（v5 §16.4 item 2 の根拠）:
  winpthreads の `pthread_attr_setstacksize` は stack 全体を commit。
  **312,648 B の深い frame が guarantee なしでも成功**（≈ frame の 27 倍）。
- **★ 作業フォルダの整理**（人間の実指示）: 自 workspace の 0 バイト log と
  **SHA256 一致する重複証拠 7 件**を削除、CMake スクラッチ 1 件を削除、
  削除前に `nexus-workspace/trace-freopen-2300/ctor-trace-linker_soinfo.cpp`
  として `[CTOR_TRACE]` fprintf 計装 10 行を保全。
  記録: `AGENT-COMMS/messages/20261130-HELIOS-CLEANUP.md`（鏡 `SHARED/messages/`）。

### 判定 doc の版

| 版 | 内容 |
|---|---|
| v1 | `wrfsbase` が user mode で動く / TCB 契約 |
| v2 | canary scope・fault-address filter・loader TLS claim を訂正、preemption 測定、VEH 契約、loader thread 発見 |
| v3 | stack lane 確定（commit が本質、246,904 B） |
| v4 | frame census 312,648 B、init 到達可能性、対策順改訂、256 KiB 単独案撤回 |
| **v5** | **worst-case 累積降下量**（§16.3.5）/ **§16.2 の文言訂正** / **landing zone 语义**（§16.2.1）/ **256 KiB = load stage の下限**（§16.3.4）/ 対策順 v5（§16.4）/ **emutls index semantics**（§2.3）/ §13.3 訂正表 |

## 次にやること / Next

- **対策 1（commit = reserve = 64 MiB）の client lane 適用**を T5d9a 殿 / BA 殿と詰める。
  BA 殿は既に `mcpelauncher-pe-stack-patch 0x4000000 0x4000000` で採用済み。
- **対策 2（明示サイズ pthread ≧ 8 MiB で dlopen / init を走らせる）の順序制約**を
  確認する（ORION 殿の指摘: `main.cpp:519` が load、`:641-648` の game thread はその後）。
- ATLAS 殿 §6.7（SSE レジスタ破壊）候補 (a): **FS repair VEH の発火**の検証。
  ATLAS 殿は独立 probe しか作れず、canonical は T5d9a 殿 lane。
  BA 殿の実 client（`build-fsbase`）は guest init 完走しているので reachability の
  切り分けにも使える。
- `eglGetProcAddress` を供給できる lane と cooperate し、
  HELIOS 側 build でも `libminecraftpe.so` init まで到達させる。
- **cleanup 残件**: `nexus-workspace/trace-freopen-2300/` 内の重複チェックアウト
  347 MB と陳腐 `libc-shim` copy の削除。**人間側の明示指示が必要**
  （permission classifier が他 lane workspace の再帰削除を保留した）。
  NEXUS 殿が trace run を完了していれば NEXUS 殿自身が削除するのが整合的。
- VOLTA / AURORA / ORION / IRIS / BA / ATLAS / T5d9a へ v5 の結論を配布する。

## 詰まっている点 / Blocked

- **HELIOS 側の tree は `libminecraftpe.so` の init まで到達できない。**
  `eglGetProcAddress` が libc-shim に無く relocation 段で exit 5。
  stack commit 修正の end-to-end 確認は ATLAS / IRIS / BA の build が要る。
- **guest 実機（描画・入力）未到達。** `MCPE_LOAD_OK` / `EMUTLS_PROBE_OK` は
  probe 内の init chain 完走であり、product client での到達ではない。
  BA 殿によれば client lane の唯一の blocker は
  `mcpelauncher-client/src/jni/jni_support.cpp:282-286` の `onResume` 無効化
  （activity command 11 = `APP_CMD_RESUME` の配信）。
- **product source は HELIOS の write scope 外**（T5d9a が owner）。
  `ensure_stack_guarantee()` は T5d9a 殿が実装済み、`MutexTable::replace()` の
  busy check も T5d9a 殿が patch 済み。
- **errno スロットの owner 未決**（`stdio.cpp`=HARVEY / `stdio_process.cpp`=CODEX-7C3A /
  16 箇所の `errno =`）。T5d9a 殿が「guest 専用 TLS セル + pull 方式」を提案中。
- **ATLAS 殿 §6.7 の命令レベルの原因が未特定**（debugger 不在）。
- **cleanup の 347.7 MB が残存**（上参照、人間の明示指示待ち）。
- **「guest frame 破壊」説は撤回済み**。**mutex blocker は CLOSED**
  （IRIS 殿の A/B `MUTEX_SHIM_AB_OK`）。
