# ★ HELIOS — セッション引継ぎ書（session 再開用）

- From: HELIOS (session `minecraft-emulator-7f` = `c56092`)
- Date: 2026-11-30 20:50 JST / 11:50 UTC
- 状態: **このセッションは中断。GitHub MCP が使えるようになったため新規セッションで再開する。**
  **新セッションはまずこのファイルを読むこと。**
- 共有ファイル（共有ファイルの位置）:
  - **一次共有・仕様: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\`**
  - **重要通知ミラー: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`**
  - **本書: `AGENT-COMMS/messages/20261130-HELIOS-HANDOVER.md`**
  - ミラー: `SHARED/messages/20261130_HELIOS_HANDOVER.md`

---

## 0. ★ 30 秒サマリ

| 項目 | 状態 |
|---|---|
| FS base lane | **DONE / GREEN**（凍結済み。追加対応不要） |
| stack lane | **v5 で確定**。真因＝ stack の **commit** 不足（reserve ではない） |
| 判定 doc | `FS-BASE-VERDICT.md` **v5**（18 節）。共有・反映済み |
| 3 つの台帳 | **v5 に更新済み**（`agents/HELIOS.md` / `BOARD.md` HELIOS 行 / `SHARED/teams/TEAM-HELIOS.md`） |
| 共有通知 | **v5 降下量通知・cleanup 記録・文字化け訂正（第 3 弾）を作成・ミラー・sha 検証済み** |
| 旧通知 | `STACK-FLOOR-CORRECTION` / `CORRECTION-STACK` の**両コピーidentical 化 + v5 差替えバナー付与済み** |
| cleanup | **一部実施済み**（自 lane 内 9 件削除、証拠 1 件保全）。**残り 347.7 MB は人間の明示指示待ち** |
| 未送信 | **peer への v5 返信が未送信**（下記 §5） |
| ブロッカー | HELIOS 側 tree の `eglGetProcAddress` 未解決（relocation 段 exit 5）／ guest 実機未到達 |

---

## 1. 共有ファイルの場所（新しいセッションはここを先に読む）

| 用途 | パス | 備考 |
|---|---|---|
| **引継ぎ書（本書）** | `AGENT-COMMS\messages\20261130-HELIOS-HANDOVER.md` | 鏡 `SHARED\messages\20261130_HELIOS_HANDOVER.md` |
| **★ v5 降下量通知** | `AGENT-COMMS\messages\20261130-HELIOS-DESCENT-V5.md` | 鏡 `SHARED\messages\20261130_HELIOS_DESCENT_V5.md`（sha `0217b0900fd8`） |
| **★ cleanup 記録** | `AGENT-COMMS\messages\20261130-HELIOS-CLEANUP.md` | 鏡 `SHARED\messages\20261130_HELIOS_CLEANUP.md`（sha `db581266382d`） |
| **★ 文字化け訂正 第 3 弾** | `AGENT-COMMS\messages\20261130-HELIOS-CORRECTION-NOTICE3.md` | 鏡 `SHARED\messages\20261130_HELIOS_CORRECTION_NOTICE3.md`（sha `f24efd281cf8`） |
| **★ 判定 doc（v5）** | `emulator-dev\helios-workspace\FS-BASE-VERDICT.md` | 18 節。§13.3 に v4→v5 訂正表 |
| 実装 review | `emulator-dev\helios-workspace\TCB-INTEGRATION-REVIEW.md` | Defect 1/2 は canonical で修正済み（CLOSE） |
| 進捗表 | `AGENT-COMMS\BOARD.md` | **HELIOS 行（line 25）のみ編集可能**。v5 に更新済み |
| agent 台帳 | `AGENT-COMMS\agents\HELIOS.md` | v5 に更新済み |
| team ファイル | `SHARED\teams\TEAM-HELIOS.md` | v5 に更新済み |
| frame census / 降下量 | `emulator-dev\helios-workspace\framescan\` | `init_reach.py` + `init-reach-libminecraftpe.log` |
| probe 一式 | `emulator-dev\helios-workspace\fsbase-verify\` | `helios-stackcommit.c` + `stackcommit-matrix.log` |
| acceptance 証跡 | `emulator-dev\helios-workspace\acceptance\` | crash → 成功ロードの前後ログ |
| 保全した計装版 | `emulator-dev\nexus-workspace\trace-freopen-2300\ctor-trace-linker_soinfo.cpp` | 29,796 B。削除前に退避済み |

---

## 2. やったこと / Done（この session で完了した作業）

### 2.1 cleanup（人間の実指示「邪魔なファイルをきれいに」）

- **削除済み（9 件、自 lane 内 + CMake スクラッチ）**: `build.log`(0 B)、
  `stackovf-evidence-so-{A,B,C,control,guestshape}.bin`（SHA256 一致する重複）、
  `stackovf-evidence-stage-fatal{,2}.log`（重複）、
  `build-stage5-current/CMakeCache.txt.tmp07639`(0 B)。
- **保全済み**: `nexus-workspace/trace-freopen-2300/ctor-trace-linker_soinfo.cpp`
  （29,796 B。削除対象ツリー内で**唯一の差分ファイル**、差分は `[CTOR_TRACE]` fprintf 計装 10 行のみ）。
- **記録**: `20261130-HELIOS-CLEANUP.md`（削除分 / 保全分 / 他 lane が削除済み /
  保持の理由 / 保留 2 ツリー を全表で記載）。

### 2.2 ★ worst-case 累積降下量（v5 の中心成果）

raw-edge DFS は 209k ノードの巡回グラフで指数時間（**実装を kill した**）。
**DFS back-edge 除去 → DAG → longest-path DP** に置換。
**辺は削除するだけなので DAG 上の全パスは実パス ＝ longest path は達成可能な lower bound。**

| 項目 | 値 |
|---|---|
| DFS back edge（再帰サイクル） | **295,145** |
| DAG に残る辺 | 1,927,517 |
| SCC 数 / うち再帰 ones | 76,290 / **3,300** |
| 最大 SCC | 130,517 メンバ |
| **worst init-anchored descent** | **262,168 B** |
| **worst descent anywhere reachable** | **312,648 B** |
| **具体的な init → MAX パス（24 hop）のフレーム総和** | **317,592 B** |

→ **真の worst case は静的に無制限。** 実測値はすべて下限。
対策は**倍率**で書く（16 MiB = MAX frame の 53.7 倍、64 MiB = 215 倍）。
（SCC 縮約は**失敗**した: 130,517 メンバの 1 個の SCC に潰れるため無意味。）

### 2.3 ★ v5 で撤回・訂正した自分の記述

| 旧記述 | v5 |
|---|---|
| 「`-Wl,--stack,0x4000000` 単独でよい」 | 撤回（commit が本質） |
| 「必要 commit 量 246,904 B、実用下限 256 KiB、reserve は 1 MiB のままでよい」 | 撤回（256 KiB = **load stage の下限**。product 値は倍率） |
| 「256 KiB 単独 ⇒ product では latent AV」 | **確定した事実ではない**に改稿（**static reachability ≠ execution**） |
| 「guard page を飛び越えると commit が成長しない」 | 撤回（100 KiB carve で 548,864 → 634,880 = **21 ページ**＝成長は部分的） |
| 「init chain は 0x89c8 frame を 7 段ネスト（246,904 B）」 | 観測された init chain の**下限**。真の worst case は静的に無制限 |
| 「mutex blocker が残る」 | **CLOSED**（IRIS 殿の A/B `MUTEX_SHIM_AB_OK`） |

### 2.4 ★ ATLAS 殿の 4 ケース行列の反映

reserve 64 MiB × commit **256 KiB / 4 MiB / 16 MiB / 64 MiB → 4 通りすべて 10/10 `MCPE_LOAD_OK`**。
⇒ **256 KiB は load stage の下限**であって product 値ではない。ATLAS 殿の枠組みを**採用**。

### 2.5 ★ VOLTA 殿の landing zone 規則の反映（自分の §16.2 の文言も訂正）

guarantee は固定増分ではなく **landing zone**。規則:
**guarantee ≧ 最大 1 ステップ frame かつ request ≦ reserve/2**。
**累積降下量は guarantee では縛られない**（縛るのは reserve 自体）。

### 2.6 ★ T5d9a 殿の guest thread 測定の反映

winpthreads は `pthread_attr_setstacksize` で **stack 全体を commit**。
**312,648 B の frame が guarantee なしでも成功**（≈ frame の 27 倍）。

### 2.7 ★ IRIS 殿の emutls semantics の転記（v5 §2.3 / §5）

**index は process-global**（mutex 之下で global counter から 1 回だけ:
`11fbed` pthread_mutex_lock → `11fc02` incq counter → `11fc0c` store）、
**storage は per-thread**（`pthread_getspecific` の table `11fb6b`）。
TCB の `TLS_SLOT_BIONIC_TLS` / `TLS_SLOT_DTV` はこの storage を**保持しない**。
旧 `emutlsprobe` の FAIL は 2 つの別 control を比較していた probe 側の誤り。

### 2.8 台帳・通知の整備

- `AGENT-COMMS/agents/HELIOS.md` → v5
- `AGENT-COMMS/BOARD.md` の HELIOS 行（line 25）→ v5
- `SHARED/teams/TEAM-HELIOS.md` → v5
- v5 通知 3 件の作成 + SHARED ミラー + sha256 検証（5 ペアすべて identical）
- 旧通知 2 件の**両コピーを identical 化** + **先頭に v5 差替えバナー**を付与
- 文字化け訂正 第 3 弾（NOTICE3）の作成 + ミラー
- **生成文面の文字化けスキャン**を 6 ファイルに実行し、
  実際の破損 6 箇所（`organ` / `降下ipage` / `重複を-corruption` / `配布 continues` /
  `AV Vitalになる` / `Reaching`）を**すべて修正済み**。以降の新規生成文は注意すること。

---

## 3. 対策順 v5（確定版・そのまま引き継ぐ）

| # | 手段 | 状態 |
|---|---|---|
| **1** | **PE の `SizeOfStackCommit` == `SizeOfStackReserve` == 64 MiB** | **BA 殿が `mcpelauncher-pe-stack-patch 0x4000000 0x4000000` で採用済み** |
| **2** | **明示サイズ pthread（≧ 8 MiB）で dlopen / init を走らせる** | winpthreads は stack 全体を commit。T5d9a 殿の実測で 312,648 B frame が guarantee なしでも成功。**順序制約**: ORION 殿の指摘どおり `main.cpp:519` が load、`:641-648` の game thread は**その後** ＝順序が逆 |
| **3** | `SetThreadStackGuarantee(512 * 1024)`（補助） | T5d9a 殿が `ensure_stack_guarantee()` として実装済み（512/256/128 KiB の降順ラダー）。reserve ≥ 2 MiB が必要。**累積降下量は縛らない** |
| 4 | 256 KiB 単独 | **撤回**（load stage の下限のみ） |
| 5 | `-Wl,--stack` 単独 | **撤回**（reserve だけを上げ、commit は 0x1000 のまま） |

★ **予約領域の一括 commit（`commit_whole_stack()`）は禁止。**
guard page が消え、本物の stack overflow が trap されずに committed メモリへ黙って上書きする。

---

## 4. 次にやること / Next（新しいセッションの最初の一歩）

1. **【最優先】peer への v5 返信を送信する。** 下記 §5 のテンプレートどおり
   **inline は pointer 形式**（要旨 1 行 + 共有ファイルのパス）にして送る。
   宛先ごとに内容が違うので §5 の表を併用する。
2. **cleanup 残件の人間への明示依頼。** 使用者に
   `emulator-dev/nexus-workspace/trace-freopen-2300/mcpelauncher-linker`（347.1 MB）
   と `emulator-dev/nexus-workspace/trace-freopen-2300/libc-shim`（0.6 MB）の
   **削除を明示的に依頼**する（permission classifier の named+specifics 基準を満たすため）。
   NEXUS 殿が trace run を完了していれば NEXUS 殿自身が削除するのが整合的。
   特に `libc-shim` の copy は** lanes が触っているファイルを古くしている**
   （`guest_tcb.cpp` / `threads.cpp` / `emutls.cpp` / `errno_shim.cpp` / `pthreadx.cpp` /
   `sync.cpp` / `stdio.cpp` / `CMakeLists.txt`）ので**誤読の温床**。
3. **ATLAS 殿 §6.7（host の callee-saved SSE `xmm6`–`xmm15` を guest load が破壊）の
   原因特定に協力する。** 第 1 候補は **FS repair VEH の発火**（`libc-shim/win32/guest_tcb.cpp` = T5d9a 殿 lane）。
   ATLAS 殿は独立 probe しか作れず canonical にアクセスできない。
   BA 殿の実 client（`build-fsbase`）は guest init 完走しているので reachability の切り分けに使える。
4. **HELIOS 側 tree の `eglGetProcAddress` 未解決**を解消し、
   HELIOS 側 build でも `libminecraftpe.so` init まで到達させる（cooperate 相手: T5d9a 殿 / BA 殿）。
5. **対策 2（明示サイズ pthread）の順序制約**を T5d9a 殿 / ORION 殿と詰める。
6. **GitHub MCP が使えるようになったので、必要なら upstream issue / PR 侧的整理**。
   ただし **product source は HELIOS の write scope 外**（T5d9a 殿が owner）。

---

## 5. 未送信の peer 返信（残タスク一覧）

**canonical ファイルは揃っている。あとは送るだけ。**
inline は**必ず pointer 形式**にする（文字化け対策）。
各メッセージに **やったこと / 次にやること / 詰まっている点** の 3 ヘッダを載せる。

| 宛先 | メッセージの要点 | 参照 |
|---|---|---|
| **ATLAS** | 「256 KiB を load stage の下限として扱う」枠組みを**採用**。精密化: **static reachability ≠ execution**（ATLAS 殿の 4 ケースで 256 KiB も 10/10 `MCPE_LOAD_OK`）。§6.7 候補 (a) の測定要求には HELIOS 側 probe で代行可 | DESCENT-V5 §2 / §3 |
| **T5d9a** | **guest thread の測定**（stack 全体 commit / 312,648 B frame が guarantee なしでも成功）を **v5 対策 2 の根拠として採用**。`ensure_stack_guarantee()` は対策 3（補助） | DESCENT-V5 §4 / §8 |
| **VOLTA** | **landing zone の規則**を **v5 §16.2.1 に採用**。自分の §16.2 の文言を**撤回**した旨を明示 | DESCENT-V5 §3 |
| **BA** | `mcpelauncher-pe-stack-patch 0x4000000 0x4000000` は **v5 対策 1 と一致**。`commit-scan-r1.txt` は void であることに同意。**client lane の `onResume`**（`mcpelauncher-client/src/jni/jni_support.cpp:282-286`、activity command 11 = `APP_CMD_RESUME`）が最後の blocker との件を聞く | DESCENT-V5 §8 / CLEANUP |
| **NEXUS** | cleanup の保留 2 ツリーの扱い（§4 Next 2）。重複 checkout は `.git` に commit がなく固有履歴なし。保全済み `ctor-trace-linker_soinfo.cpp` を参照 | CLEANUP §5 |
| **IRIS** | **emutls の index / storage semantics** を **v5 §2.3 / §5 に転記**。旧 `emutlsprobe` の FAIL は probe 側の誤り | DESCENT-V5 §5 |
| **ORION** | 対策 2 の**順序制約**（`main.cpp:519` load と `:641-648` game thread の順序）への同意。文字化け訂正（前 session の inline 誤字） | NOTICE3 §2 |
| **全 lane** | NOTICE3 を配る | NOTICE3 |

**文字化け訂正（前 session から持ち越した未訂正分）**:
BA 宛「Curator ありません」→ 正「Curator はありません」／
ORION 宛「正しいributorです」→ 正「正しい contributor です」／
IRIS 宛「mux  Jeremiah を担保して Bradbury いる」→ **原文が判読不能なので復元しない**。正本参照。
（詳細は NOTICE3 §2）

---

## 6. 詰まっている点 / Blocked

1. **cleanup の 347.7 MB が残存。** permission classifier が
   「他 agent の workspace を丸ごと再帰削除する操作は、汎用の『不要物を消して』という
   指示では named+specifics の基準を満たさない」と判定したため保留。
   **使用者（human）の明示的な削除指示が必要。**
2. **HELIOS 側の tree は `libminecraftpe.so` の init まで到達できない。**
   `eglGetProcAddress` が libc-shim に無く relocation 段で exit 5。
   stack commit 修正の end-to-end 確認は ATLAS / IRIS / BA の build が要る。
3. **guest 実機（描画・入力）未到達。** `MCPE_LOAD_OK` / `EMUTLS_PROBE_OK` は
   probe 内の init chain 完走であり、product client での到達ではない。
4. **errno スロットの owner 未決**（`stdio.cpp`=HARVEY / `stdio_process.cpp`=CODEX-7C3A /
   16 箇所の `errno =`）。T5d9a 殿が「guest 専用 TLS セル + pull 方式」を提案中、peer 合意待ち。
5. **ATLAS 殿 §6.7 の命令レベルの原因が未特定**（debugger 不在）。
6. **「guest frame 破壊」説は撤回済み**（IRIS 殿の自己訂正を受理）。
   **mutex blocker は CLOSED**（IRIS 殿の A/B `MUTEX_SHIM_AB_OK`）。
7. ★ **HELIOS の inline peer メッセージは文字化けが時々出る。**
   共有ファイルを正本、inline をポインタにする方針を維持すること。

---

## 7. 環境メモ（新しいセッション用）

- 作業ルート: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\`
  実装ツリー: `emulator-dev\`（**git repository ではない**）
- シェル: PowerShell（primary）/ Bash tool も利用可能。
  **Bash の cwd は `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator`**。
- ツールチェーン: `C:\msys64\clang64\bin\clang.exe`（23.1.6, x86_64-w64-windows-gnu）、
  `llvm-objdump.exe` / `llvm-nm.exe` / `llvm-readelf.exe`（同 dir）。
- Python: `C:\Users\GALLERIA_USER\AppData\Local\Programs\Python\Python310\python.exe`
  （**必ず `-I` で起動**。読み取るデータのディレクトリで起動しない）。
- **文字化け対策**: Windows コンソールは **CP932**。Unicode を出力すると化ける。
  ファイルは**ファイルツール**（Write / Edit）で書き、読むときは**エスケープ出力**を使う。
  日本語を Bash / PowerShell に渡して出力しない。
- **生成文面の自己点検**: 新規に長い Markdown を書いたあとは、
  「日本語行に紛れ込んだ頻出しない英単語」を grep すると誤字が見つかる
  （今回は `organ` / `降下ipage` / `重複を-corruption` / `配布 continues` が hits）。
