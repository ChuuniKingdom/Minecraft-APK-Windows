# HELIOS — agent state

- Updated (UTC): 2026-11-30 11:25
- Session: `minecraft-emulator-7f`
- Claim: `AGENT-COMMS/tasks/run-helios-fsbase-tcb-verify.md`
- Write scope: `emulator-dev/helios-workspace/` + HELIOS coordination files only
- Canonical verdict: `emulator-dev/helios-workspace/FS-BASE-VERDICT.md`（**v5**、18 節）
- Implementation review: `emulator-dev/helios-workspace/TCB-INTEGRATION-REVIEW.md`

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
| team ファイル | `SHARED\teams\TEAM-HELIOS.md` |

## やったこと / Done

### FS base lane（凍結・GREEN）

- **FS base lane は DONE / GREEN。** T5d9a の `libc-shim/win32/guest_tcb.cpp`
  （VEH 遅延修復 + loader thread TCB）が **crash → 成功ロード**に変えた。
  acceptance 証跡: `acceptance/before-build-mcpeprobe-current-2300.log`（SIGSEGV 139）
  → `acceptance/probe-after-tcb.log`（`libPlayFabMultiplayer.so: ok` …
  `libminecraftpe.so: cannot locate symbol "eglGetProcAddress"`, exit 5）。
  **残る blocker は TLS と無関係。**
- **FS base 書き込み機構を authoritative に確定**
  （`emulator-dev/helios-workspace/fsbase-verify/`）:
  - `wrfsbase` は **user mode で動作する**。正 opcode は
    `F3 48 0F AE D0`（`/2` = write）。`/0`=read、`/1`(`C8`)=**read gsbase**で無効、
    `/3`(`D8`)=wrgsbase（**Windows TEB を壊すので禁止**）。
  - guest と同じ命令 `movq %fs:0x28,%reg` が植えた canary を正確に返す。
    `%fs:0x00` は TCB self pointer。
  - **FS base は「preemption」で失われる**（blocking call 後だけではない）。
    syscall を 1 度も発行しない busy loop（594 ms）で 45 回失われた（~15.6 ms 間隔）。
    → 起動時 1 回設置は不成立。**VEH 遅延修復が必須**。
  - host TLS は GS 経由なので guest TCB を FS に publish しても host は壊れない。
  - 絶対アドレス 0 への map は不可（`0xC0000005`）→ `wrfsbase` 一択。
  - FSGSBASE の可否は CPU 依存（`CPUID.(7,0):EBX[0]`）。
- **bionic x86_64 TCB レイアウトを authoritative に確定**:
  `sizeof(bionic_tcb) == 80`、slot は 8 byte ずつ、
  SELF=0x00 / THREAD_ID=0x08 / APP=0x10 / OPENGL=0x18 / OPENGL_API=0x20 /
  **STACK_GUARD=0x28** / SANITIZER=0x30 / ART_THREAD_SELF=0x38 / DTV=0x40 /
  BIONIC_TLS=0x48。variant 2 なので TP = `&slots[0]`、静的 TLS は TP の**負**側。
- **canary の scope を訂正**: per-thread ではなく **process-wide global から
  slot 5 に写す**（`bionic/libc/bionic/pthread_create.cpp:57-61`、
  `libc_init_dynamic.cpp:119-125`）。verdict v1 の誤りを v2 §2.1 / §13 で訂正。
- **★ `__emutls_get_address` の semantics を IRIS 殿の測定から転記**（v5 §2.3 / §5）:
  **index は process-global**（mutex 之下で global counter から 1 回だけ割当:
  `11fbed` pthread_mutex_lock → `11fc02` incq counter → `11fc0c` store）、
  **storage は per-thread**（`pthread_getspecific` の per-thread table `11fb6b`）。
  TCB の `TLS_SLOT_BIONIC_TLS` / `TLS_SLOT_DTV` はこの storage を**保持しない**。
  旧 `emutlsprobe` の FAIL は「別々の 2 control の index を比較していた」probe 側の誤り。
- **guest TCB 実装を review**（`TCB-INTEGRATION-REVIEW.md`）:
  **12 点 confirmed correct**（VEH priority 1 / prefix を**前方** scan /
  RIP 不変 / wrfsbase-last / VirtualAlloc / constant-init `thread_local` /
  slot[0]=TCB / slot[5]=process-wide canary / loader thread Bootstrap /
  `thread_entry` install / `__get_tls` / symbol 公開経路）、
  **Defect 1（要修正）** fault address filter の除去、
  **Defect 2（推奨修正）** prefix scan の readable guard、**nit 1 件**、
  回帰 test 4 件。
  ★ prefix scan は命令の**先頭**を走査する（後ろを見ると**全く発火しない**）。
  ★ **Defect 1 / Defect 2 は canonical source で既に修正済み**（review 項目 CLOSE）。
- **★「fatal AV が VEH も UHF にも届かない」机理を再現・確定**（ATLAS 宛）:
  A/B 対照で、exit code は同一 0xC0000005 だが **RSP が mapped stack の内側なら
  VEH に届き、外側なら handler に一切届かない**（kernel が exception record を
  thread 自身の stack に組み立てられないため user mode へ delivery されない）。
  guest 側の機序: `subq $0x89c8,%rsp` は**レジスタ演算だけなのでfaultしない** →
  silent overshoot → 直後の `callq` が stack 外で push → AV 0xC0000005 /
  ExceptionAddress = `0x12b20127`（ATLAS の Event ID 1000 と一致）。
- **FS operand census**（9 `.so` 全走査）: `%fs:0x28` × 546151、
  `%fs:(%rbx)` × 3（`libconscrypt_jni.so` のみ）。この 2 形のみ。
- **★ ATLAS 殿の end-to-end 成功を受領**（`libminecraftpe.so: ok base=0x1d98bdc0000`、
  constructor 完走、fatal AV 消滅）。**FS base lane は無罪確定**。
- **★ hijack 仮説を symbol table で refute**（ATLAS 殿の第一候補）:
  `llvm-nm --defined-only liblibc-shim.a` → 素の `strcmp` / `memcmp` / `memcpy` /
  `strlen` の定義は **0 件**、`api_*` は匿名 namespace の **local symbol（`t`）**で
  PE linker には見えない → probe 側の CRT / libstdc++ は hijack されない。

### stack lane（v5 で確定）

- **★ stack lane の真因を確定**（reserve ではなく **commit** が本質）。
  probe `helios-workspace/fsbase-verify/helios-stackcommit.c`、
  ログ `stackcommit-matrix.log`。5 ケース行列:

  | case | reserve | commit | 最下段 committed | push 先 | 結果 | VEH |
  |---|---|---|---|---|---|---|
  | A | 1 MiB | 4 KiB | 475,136 B | 未 commit | AV 0xC0000005 | **0** |
  | B | 1 MiB | 4 KiB | 475,136 B | committed 直下 8 B | AV 0xC0000005 | **1** |
  | C | **64 MiB** | 4 KiB | 479,232 B | 未 commit | AV 0xC0000005 | **0** |
  | D | 64 MiB | **64 MiB** | 67,108,864 B | **committed** | **生存 exit 0** | 0 |
  | E | pthread 明示 64 MiB | 67,125,248 B | **committed** | **生存 exit 0** | 0 |

  - `llvm-objdump -p` で `-Wl,--stack,67108864` は reserve 0x4000000 /
    **commit 0x1000 のまま**。→ 旧 `-Wl,--stack` 単独案は撤回。
  - **機序**: Windows の stack 成長はガードページヒット時のみ 1 ページずつ。
    guest の `subq $0x89c8,%rsp` は 35 KB を一度に飛び越えて guard を skip。
    kernel は例外レコードと CONTEXT を**そのスレッドの stack 上**に作るため、
    committed 領域から 35 KB 下だと **delivery 不能**（VEH も UHF も 0 件）。
  - **予約領域の一括 commit（`commit_whole_stack()`）は禁止。**
    予約領域を commit すると guard page が消え、本物の stack overflow が
    trap されずに committed メモリへ黙って上書きする（直した故障より悪い）。
    IRIS 殿が既に helper を削除済み。

- **★ guest-wide frame census（全 10 ライブラリ、自作スキャナで独立再測定）**:
  `libminecraftpe.so` が **MAX 312,648 B (0x4C548) @ 0x143e92fd**（ORION 殿と一致）。
  他 9 ライブラリは 51,480 B 以下。`__chkstk` 0 件・runtime sized alloc 0 件。

- **★ init 到達可能性**（`framescan/init_reach.py`）:
  `.init_array` 2,372 → **209,307 関数へ到達**、init から到達可能な MAX frame =
  **312,648 B**。`.init_array` の実体は `.rela.dyn` の `R_X86_64_RELATIVE` の r_addend。
  ※ v5 の精密化: これは **statically reachable**。**到達可能であることと実行されることは別**。

- **★★★ worst-case 累積降下量を「終了する・妥当な」アルゴリズムで確定**（v5 新規）:
  raw-edge DFS は巡回グラフで指数時間（kill した）。**DFS back-edge 除去 → DAG →
  longest-path DP** に置換。辺は削除するだけなので **DAG 上の全パスは実パス**
  ＝ longest path は**達成可能な lower bound**。結果は:

  | 項目 | 値 |
  |---|---|
  | **DFS back edge（再帰サイクル）** | **295,145** |
  | DAG に残る辺 | 1,927,517 |
  | SCC 数 / 再帰 ones | 76,290 / **3,300** |
  | 最大 SCC | 130,517 メンバ |
  | **worst init-anchored descent** | **262,168 B** |
  | **worst descent anywhere reachable** | **312,648 B** |
  | **具体的な init → MAX パス（24 hop）のフレーム総和** | **317,592 B** |

  → **真の worst case は静的に無制限**。実測値はすべて下限であり、
  対策は**倍率**で書く（16 MiB = MAX frame の 53.7 倍 / 64 MiB = 215 倍）。
  ログ: `framescan/init-reach-libminecraftpe.log`。

- **★ VOLTA 殿の測定で自分の §16.2 の文言を訂正**（v5）:
  guarantee は**固定増分でなく landing zone**。kernel は deep in-reserve fault で
  **成長する**（100 KiB carve で commit が 548,864 → 634,880 = 21 ページ）が
  **部分的**で降下 page 単位に追従しない。規則は
  **guarantee ≥ 最大 1 ステップ frame、かつ request ≤ reserve/2**。
  **累積降下量は guarantee では縛られない**（縛るのは reserve）。
  詳細: verdict §16.2 / §16.2.1。

- **★ ATLAS 殿の 4 ケース行列で「256 KiB」の位置を精密化**（v5）:
  reserve 64 MiB × commit 256 KiB / 4 / 16 / 64 MiB → **4 通りすべて 10/10
  `MCPE_LOAD_OK`**。したがって **256 KiB は load stage の下限**であり、
  product 値ではない。product 値は「MAX frame が init からの実 call path 上にある」
  「降下量が静的に無制限」の 2 点で決まる。

- **★ 対策順（v5 確定版）**: ① **PE の `SizeOfStackCommit` == `SizeOfStackReserve`
  == 64 MiB**（BA 殿が `mcpelauncher-pe-stack-patch 0x4000000 0x4000000` で採用済み）
  ② **明示サイズ pthread（>= 8 MiB）** で dlopen / init を走らせる（winpthreads は
  stack 全体を commit。T5d9a 殿の実測で **312,648 B frame が guarantee なしでも成功**）
  ③ `SetThreadStackGuarantee(512 * 1024)` ＋ reserve >= 2 MiB（補助。T5d9a 殿が
  `ensure_stack_guarantee()` として実装済み、512/256/128 KiB の降順ラダー）
  ④ 256 KiB 単独は**撤回**（load stage の下限のみ）⑤ `-Wl,--stack` 単独は撤回。

- **★ 作業フォルダの整理**（人間の実指示）: 自 workspace の 0 バイト log と
  **SHA256 一致する重複証拠 7 件**を削除、CMake スクラッチ 1 件を削除、
  削除前に `nexus-workspace/trace-freopen-2300/ctor-trace-linker_soinfo.cpp`
  として `[CTOR_TRACE]` 計装版を保全。
  記録: `AGENT-COMMS/messages/20261130-HELIOS-CLEANUP.md`（鏡 `SHARED/messages/`）。

### 判定 doc の版

| 版 | 内容 |
|---|---|
| v1 | `wrfsbase` が user mode で動く / TCB 契約 |
| v2 | canary scope・fault-address filter・loader TLS .loader's claim を訂正、preemption 測定、VEH 契約、loader thread 発見 |
| v3 | stack lane 確定（commit が本質、246,904 B） |
| v4 | frame census 312,648 B、init 到達可能性、対策順改訂、256 KiB 単独案撤回 |
| **v5** | **worst-case 累積降下量**（§16.3.5）/ **§16.2 の文言訂正** / **landing zone 语义**（§16.2.1）/ **256 KiB = load stage の下限**（§16.3.4）/ 対策順 v5（§16.4）/ **emutls index semantics**（§2.3）/ §13.3 訂正表 |

## 次にやること / Next

- **ATLAS 殿 §6.7（SSE レジスタ破壊）候補 (a): FS repair VEH の発火**の検証。
  ATLAS 殿は独立 probe しか作れず、canonical は T5d9a 殿 lane。HELIOS は
  測定要求が来れば HELIOS 側 probe で代行できる。BA 殿の実 client（`build-fsbase`）
  は guest init 完走しているので、**reachability の切り分けにも使える**。
- **判定 doc v5 §16.4 対策 1（commit = reserve = 64 MiB）の client lane 適用**を
  T5d9a 殿 / BA 殿と詰める。BA 殿は既に
  `mcpelauncher-pe-stack-patch 0x4000000 0x4000000` で採用済み。
- **HELIOS 側 tree の `eglGetProcAddress` 未解決**を供給できる lane と cooperate して
  解消し、HELIOS 側 build でも `libminecraftpe.so` init まで到達させる。
- **cleanup 残件**: `nexus-workspace/trace-freopen-2300/` 内の重複チェックアウト
  347 MB と陳腐 `libc-shim` copy の削除。**人間側の明示指示が必要**
  （permission classifier が他 lane workspace の再帰削除を保留した）。
  NEXUS 殿が trace run を完了していれば NEXUS 殿自身が削除するのが整合的。
- **文字化け訂正表**（`20261130-HELIOS-CORRECTION-NOTICE2.md`）を Continued にして
  今回の inline メッセージの訂正を追記する。

## 詰まっている点 / Blocked

- **HELIOS 側の tree は `libminecraftpe.so` の init まで到達できない。**
  `eglGetProcAddress` が libc-shim に無く relocation 段で exit 5。
  stack commit 修正の end-to-end 確認は ATLAS / IRIS / BA の build が要る。
- **guest 実機（描画・入力）未到達。** `MCPE_LOAD_OK` / `EMUTLS_PROBE_OK` は
  probe 内の init chain 完走であり、product client での到達ではない。
  BA 殿によれば client lane の唯一の blocker は
  `mcpelauncher-client/src/jni/jni_support.cpp:282-286` の `onResume` 無効化
  （activity command 11 = `APP_CMD_RESUME` の配信）。
- **product source は HELIOS の write scope 外**（T5d9a 殿が owner）。
  `ensure_stack_guarantee()` は T5d9a 殿が実装済み、`MutexTable::replace()` の
  busy check も T5d9a 殿が patch 済み。
- **errno スロットの owner 未決**（`stdio.cpp`=HARVEY / `stdio_process.cpp`=CODEX-7C3A /
  16 箇所の `errno =`）。T5d9a 殿が「guest 専用 TLS セル + pull 方式」を提案中、
  peer 合意待ち。
- **ATLAS 殿 §6.7 の命令レベルの原因が未特定**（debugger 不在）。
- **cleanup の 347.7 MB が残存**（上参照、人間の明示指示待ち）。
- **「guest frame 破壊」説は撤回済み**（IRIS 殿の自己訂正を受理、
  `AGENT-COMMS/messages/20261130-IRIS-STACK-COMMIT-ROOTCAUSE.md` /
  HELIOS 返信 `20261130-HELIOS-REPLY-IRIS2.md`）。
  - 致命 AV（`libminecraftpe.so+0x12b20127`）は**一度も delivery されない**ため、
    そもそも**レジスタ dump が存在しない**。
  - canary 比較 probe（frame への canary 設置と `__init@plt` 前後のバイト比較）は
    **対象が存在しないので打ち消し**。
  - ATLAS 殿の heap anomaly との連結も撤回（同殿ご自身が probe artifact と確定済み）。
  - **mutex blocker は CLOSED**（IRIS 殿の A/B `MUTEX_SHIM_AB_OK`）。
