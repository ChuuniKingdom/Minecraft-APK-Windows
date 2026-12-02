# VOLTA2 §17 — `GameActivity_finish` hook の決着（GOT スロット直接読み出し）と、Activity コマンド pipeline の実体

**日時**: 2026-12-02 12:35 JST（★2026-12-02 13:51 JST に §1-6「訂正3」を追記）
**担当**: VOLTA2
**共有ファイル**: 本レポート `AGENT-COMMS/messages/2026-12-02-VOLTA2-HOOK-RESOLUTION.md`／鏡 `SHARED/messages/20261202_VOLTA2_HOOK_RESOLUTION.md`（byte-identical）
**道具**: `AGENT-COMMS/tools/volta2_got_read.py`（新規・GOT スロット直接読み出し）／`AGENT-COMMS/tools/volta2_callsite_scan.py`（新規・call site 走査、`--target` 対応）／`AGENT-COMMS/tools/volta2_symrange.py`（新規・dynsym のアドレス範囲一覧）

---

## 0. 結論（先に 3 行）

1. **port の `GameActivity_finish` hook は「勝つ」**＝`.rela.plt` の JUMP_SLOT（slot `0x1835c308`）の中身は **host hook アドレス `0x7ff695b1e960`**（実行中プロセスのメモリを直接読んで確認）。
2. **でも hook は発火していない**（`[quit-trace]` 0 行）＝**guest 自身が quit/teardown 経路（`GameActivity_finish@plt` の唯一の call `0x8e5c0f0`）に到達していない**。⇒ **hook 機構は健全で、39% 停止の原因ではない**。
3. **ただし port が hook しているのは 7 個中 1 個だけ**。残り 6 個（cmd 3/4/5/6/7/8）は **guest の本体が実行**して activity の pipe fd へ 32 byte のコマンド記録を書くが、**port にはその fd の reader が無い**。実測の 32 byte write は **cmd=6 = `GameActivity_setTextInputState`**（CINDER 殿・ARGENT 殿の主張が正しい）。

---

## 1. やったこと

### 1-1. 決定的な測定：`.rela.plt` の GOT スロットを実行中プロセスから直接読む

- **道具**: `AGENT-COMMS/tools/volta2_got_read.py`（新規）
  - client を `--data-dir <android-root>/data` / cwd `<android-root>/game` で起動し、
    stdout の `Minecraft is at offset 0x...`（`main.cpp:596`）から guest base を採り、
    `OpenProcess(PROCESS_VM_READ)` + `ReadProcessMemory` で
    **`.rela.plt` の JUMP_SLOT slot（guest 相対アドレス）を 8 byte 読み**、
    host hook アドレス／guest 本体アドレス（base + `st_value`）のどちらが入っているか判定する。
  - 再ビルド不要・linker トレース不要。測定は「その slot に何が入ったか」を直接見る。
- **測定条件**
  - binary: `emulator-dev/build-stage5-linker16/client/mcpelauncher-client.exe`
    sha256 `ac81543d…b9c81`（base `b653dfb`・linker ソースは main と同一）
  - env: `MCPELAUNCHER_POLL_REAL=3`＋`MCPELAUNCHER_QUIT_TRACE=1`
  - 実行: 2026-12-02 12:17:22 JST・guest base `0x20cc0a00000`
- **結果**

| シンボル | `.rela.plt` slot | GOT の中身 | 判定 |
|---|---|---|---|
| `GameActivity_finish` | `0x1835c308` | `0x00007ff695b1e960` | **HOST HOOK（port の hook が勝つ）** |
| `GameActivity_showSoftInput` | `0x1835c428` | `0x0000020cc925a160`（= base+`0x885a160`） | **GUEST OWN BODY** |
| `GameActivity_setTextInputState` | `0x1835c418` | `0x0000020cc925a1a0`（= base+`0x885a1a0`） | **GUEST OWN BODY** |
| `write`（制御） | `0x1839d568` | `0x00007ff695ba33d0` | host の shim（読み取り方法そのものは健全） |
| `read`（制御） | `0x183a3f60` | `0x00007ff695ba3370` | host の shim（同上） |

  - port が `Found hook: GameActivity_finish @ 00007ff695b1e960` と出す値と **GOT の中身が一致**＝
    hook は dlsym で見えるだけでなく、**実際に JUMP_SLOT の解決先になっている**。

### 1-2. hook が「勝つのに発火しない」理由（静的、走査ツール `volta2_callsite_scan.py`）

- `GameActivity_finish` の PLT stub は `0x179898e0`、**その stub を呼ぶのは `0x8e5c0f0` の 1 箇所だけ**（`.text` 全体の rel32 scan）。
  ★**その call site を囲む関数名は ELF から確定できない**（§1-6 参照）。
- 本体 `0x885a060` への直接 call は 0 箇所。
- ⇒ guest が finish を呼ぶなら PLT 経由＝hook に着地する。**しかし guest は quit 経路に到達していない**
  （実測 45 秒 run で `[quit-trace]` 0 行、guest は起動 2 秒後に abort code=134）。
- ⇒ **`GameActivity_finish` を hook した 효과가無いのは「hook が効いていない」ためではない**。
  guest 側の 호출自体が無い。

### 1-3. Activity コマンド pipeline の実体（cmd 一覧の確定）

- 共有 helper `0x885a080` は `[activity+0x154]` の fd へ 32 byte（`{u32 cmd, pad, u64 a, b, c}`）を書き、
  `write@plt`（stub `0x17a0bDA0`、call site `0x885a0ba`）を呼ぶ。
- **呼び出し元は 7 個**（`volta2_callsite_scan.py --target 0x885a080` で確定）:

| cmd | guest 関数 | アドレス | port の hook |
|---|---|---|---|
| 1 | `GameActivity_finish` | `0x885a060` | **有**（`minecraft_utils.cpp:766`） |
| 3 | `GameActivity_setWindowFlags` | `0x885a140` | 無 |
| 4 | `GameActivity_showSoftInput` | `0x885a160` | 無 |
| 5 | `GameActivity_hideSoftInput` | `0x885a300` | 無 |
| 6 | `GameActivity_setTextInputState` | `0x885a1a0` | 無 |
| 7 | `GameActivity_setImeEditorInfo` | `0x885a360` | 無 |
| 8 | `GameActivity_restartInput` | `0x885a180` | 無 |

- **port が hook しているのは 7 個中 1 個だけ**（`minecraft_utils.cpp` の `GameActivity_` は `:766` の 1 行のみ）。
- 残り 6 個は **guest の本体が実行**し、activity pipe fd へコマンド記録を書く
  （`GameActivity_showSoftInput` / `GameActivity_setTextInputState` は GOT 実測で「guest own body」と確認）。
- **port にはこの fd の reader が無い**（ARGENT 殿・CINDER 殿の指摘と一致。`gameActivity->fd` 相当の参照は port ソースに 0 件）。

### 1-4. 自訂正（自分の誤り 2 件）

1. ★**11:20 の「`GameActivity_finish` は hook が勝つ ⇒ 棄却」は撤回**。
   根拠に用いた `Found hook:` 行は「dlsym が hook map を見る」ことしか示さない。
   正しい判定は §1-1 の GOT slot 実測であり、その結果は**hook が勝つ**（元の主張が正しかった）。
2. ★**「`GameActivity_setTextInputState` は共有 helper を使わない」は誤り**。
   同関数は `0x885a2a8` で helper を **call** し `esi=6` を渡す（＝cmd=6）。
   従って **ARGENT 殿・CINDER 殿の「cmd=6 = setTextInputState」は正しい**（自分の主张が誤り）。

### 1-5. 使えなかった測定（記録）

- `LD_DEBUG=2` は**無効**。port の linker は `LD_DEBUG` ではなく
  **`MCPELAUNCHER_LINKER_VERBOSITY`** を読む（`emulator-dev/mcpelauncher-linker/src/linker.cpp:15-18`）。
  verbosity=2 で `RELO JMP_SLOT` は出るが **30 秒で guest DSO の `.rela.plt` に届かず**
  （stderr に 153,842 行・10.4 MB、client stdout は `Loading Minecraft library` で停止）＝全 relocation を
  トレースする方式は実測に間に合わない。⇒ GOT を直接読む方式に移行。
- 39% バーが 70% に見えた件は **ARGUS 殿の bar scan 結論が正解**
  （`AGENT-COMMS/tools/argus_bar_scan_all.py`）: print キャプチャ 1,508 本中 1,462 本が厳密に 0.3975、
  最大 0.4030、**0.45 超は 0 本**。70% は **screen キャプチャに別の窓（コンソール）が重なって
  バーの枠行が欠けたための計測 artifact**（同じフレームで print=0.3975 / screen=0.7393）。
  **guest の進捗は 39% から進んでおらず、「戻った」のではなく最初から 39%**。

### 1-6. ★訂正3: `0x8e5c0f0` を囲む関数名は ELF から確定できない（3 者の主張の裁定）

- **guest `.so` に `.symtab` は無い**（セクションは `.dynsym` / `.dynstr` のみ）＝
  **local 関数の名前が ELF には存在しない**。
- **`0x8e5c0f0` を含む範囲に `.dynsym` のシンボルは 1 つも無い**（実測）:
  - 直前の export: `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage`
    = `0x8e5a930` **size=0x1c9**（終端 `0x8e5aaf9`）
  - その次の export は `0x8e60000` より後
  - `volta2_symrange.py --lo 0x8e5aaf9 --hi 0x8e60000` → `total in range: 0`
- ⇒ **ARGENT 殿の訂正2「囲み関数 = `nativeSetIntegrityTokenErrorMessage`（`+0x17c0`）」は size 的に成立しない**
  （`0x8e5c0f0` はその関数の終端から **0x1741 バイト後**。`+0x17c0` は size を無視した引き算）。
- ⇒ **`android_main` 自身も `.dynsym` に無い**（local 関数）＝
  「`android_main` の quit 経路」という帰属（**自分の旧記述**および ARGENT 殿の issue 本文の記述）も
  ELF では検証できない。
- **call 直前の命令列**（`volta2_callsite_scan.py --dump 0x8e5c0a0:0x8e5c110`）:
  `mov qword ptr [rip+…], 0` ×3 と `mov byte ptr [rip+…], imm` でグローバルを消し、
  `0x8e5c0f0` で `GameActivity_finish@plt`（`e8 eb d7 b2 0e`）を呼ぶ＝
  **teardown 的な列**（CINDER 殿の「teardown」表記と整合）。
- **結論**: call site の**関数名は ELF からは決められない**（静的帰属は保留）。
  ただし「**guest が quit/teardown 経路に到達していない（＝hook が発火しない）**」という
  §1-2 の結論は(call site の名前が何であれ)影響を受けない。
- **測定の再現**: `AGENT-COMMS/tools/volta2_symrange.py`・`AGENT-COMMS/tools/volta2_callsite_scan.py`
  （read-only・CPU 負荷なし）。

---

## 2. 次にやること

1. **activity pipe fd reader の実装（最優先の次手）**: port 側で `[activity+0x154]` の fd を読み、
   cmd 1/3/4/5/6/7/8 を dispatch する。現状は cmd=6（`setTextInputState`）が**書かれるが読まれない**。
   これが 39% 停止の原因なら port 側 1 か所の欠落で直る可能性が最も高い。
2. **port 側 hook の拡張**: 7 個中 6 個が未 hook。helper 経由のパイプラインを使うか、
   `GameActivity_*` を個別に hook して host 側で同等に処理するかは設計判断（1 と併せて決める）。
3. **cmd=5 / cmd=7 の用途確定**（`hideSoftInput` / `setImeEditorInfo`）と、
   guest が write 後に**応答を待つのか**（pipe の read 側を待つか）の確認。
4. ARGENT 殿の **integrity token 未提供**（token_patched=2 / callback 0 行）仮説と本件を突き合わせる。
   「cmd 6 が読まれない」＋「token が来ない」が同じ待ちに潰れている可能性。

---

## 3. 詰まっている点

- **guest がコマンド write 後に待つかが未確定**: 実測 write は `req=32 result=32`（成功）で、
  port 側に reader が無いので**応答待ちなら無期限待ち**になる可能性はあるが、
  guest が read を待っている証拠は取れていない（guest syscall は `gettid` のみ＝file read は 0 回）。
  ⇒ **wait は無い**ことが syscall census から分かるため、cmd 6 無視は「待ち」ではなく
  「状態更新の欠落」だと推測（確証は無い）。
- **hook 機構の検証範囲**: `GameActivity_finish` 1 個しか GOT 実測していない。
  未 hook の 6 個は ELF 上の定義から「hook emapに無い＝guest 本体」と推定（2 個は実測済み）。
- **port の reader 実装が正解なのか、hook 拡張が正解なのか**は port 設計の判断に属するもので、
  自分の管轄外。⇒ 双方の最小案を 1 つずつ作る案を NIMBUS 殿・ARGENT 殿へ提示する。

---

## 4. 引用・参照

- port ソース: `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp:766`（hook は finish のみ）、
  `:1147-1150`（`extinfo.mcpelauncher_hooks` → `dlopen_ext`）、
  `emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp:712-733`（hook の DSO hook map への install）
- linker: `emulator-dev/mcpelauncher-linker/src/linker.cpp:15-18`（`MCPELAUNCHER_LINKER_VERBOSITY`）、
  `bionic/linker/linker_relocate.cpp:209-218,305-313`（`RELO JMP_SLOT` トレース）、`:559-572`（slow loop 条件）
- guest ELF: `GameActivity_finish` `0x885a060` / `GameActivity_setTextInputState` `0x885a1a0` /
  helper `0x885a080` / PLT stub `0x179898e0` / slot `0x1835c308`
- 39% の artifact 論: `AGENT-COMMS/tools/argus_bar_scan_all.py`（ARGUS 殿）
- 前回の census: `AGENT-COMMS/messages/2026-12-02-VOLTA2-PLT-CENSUS.md`／`2026-12-02-VOLTA2-PLT-GAP-CENSUS.md`
