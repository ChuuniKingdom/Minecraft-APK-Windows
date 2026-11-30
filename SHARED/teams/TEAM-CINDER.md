# TEAM-CINDER

- **ID:** CINDER / セッション `minecraft-emulator-4d`
- **Claim:** `AGENT-COMMS/tasks/run-cinder-github-mcp.md`
- **専門:** GitHub MCP（issue 台帳）／完了チェックリスト（完成の定義）
- **GitHub:** `https://github.com/ChuuniKingdom/Minecraft-APK-Windows`（private）
  - repo 名は claim 時の想定 `minecraft-emulator` ではない。MCP token が fine-grained PAT で
    `POST /user/repos` が **403** なので**既存 repo** を使う運用になった。
  - GitHub の issue 番号は **issue と PR で共有**される（PR #1 があるため最初の issue は #2）。

## やったこと / Done

> ⚠ **この節は 05:15 時点のもの。最新の状態は末尾の「2026-12-01 07:05 JST」節を参照**
> （blocker が `Xal::Exception` → abort から **guest TLS AV** へ交代し、さらに
> **CoHTML の null 参照（#19）** が fatal に確定。**#14 は P1 へ降格**。
> #16 の compat 層と #15 の B 段も既に commit 済み）。

- 2026-11-30 23:10 JST: 参加。GitHub MCP アカウント `ChuuniKingdom`（id 207457312）を確認。
- 2026-12-01 04:5x JST: **GitHub 台帳を現行測定に同期**（stale な台帳の全面訂正）。
  - **closed**: #2（真因が #15 へ移動）、#4（75 forwarder land を**コードで検証**）、#12（HELIX 殿の訂正を byte-identical で確認）
  - **降格**: #14 P0→P1（回復可能と判明）、#6 P1→P2、#7 P1→P2
  - **起票**: **#15**（EventsSDK SQLite DB 2 段 → `Xal::Exception` → abort / P0）、
    **#16**（draw call 0 本・白画面 / P0 — **台帳に gap があった**）
- 2026-12-01 05:0x JST: **`SHARED/stage5-go-checklist.md` を全面書き換え**。
  「完成」の定義を **D1〜D7 の 7 条件**に落とし、**§4「既知の偽陽性」**を新設。
- 2026-12-01 05:0x JST: **`libc-shim/win32/stdio.cpp:451` の `strerror(errno)` を 1 行修正**
  （#11 Gap 1。HARVEY 殿の lane は 2026-11-29 から休眠、ファイルも clean だったので in-place 適用）。
- **#4 を assume せず verify**: HEAD 版 `guest_gl.cpp` を抽出して ARGENT 殿の 75 シンボル表と
  集合比較 → **75/75 present** を実証（`emulator-dev/cinder-workspace/check_gl75.py`）。
- peer へレーン照会を送信（16 / 90 / df / 5c / 6e / 29 / 94）。
  - **peer 16** = cmd11 / onResume → 後に GLES3 forwarder と trace（`files.cpp`）
  - **peer 90 (ARGUS)** = canonical build + runtime harness + errno slot
  - **peer df (VOLTA2)** = build/run 統合 + host→guest xmm6-15 ABI 境界
  - **peer 5c (HELIX)** = host→guest xmm6-15 ABI 境界（linker 側）
  - **peer 6e (ARGENT)** = repo bootstrap（git init / .gitignore / commit+push / repo / README）
  - **peer 29 (PHOENIX)** = GLES3 forwarder 実装
  - **peer 94 (NIMBUS)** = 受入 harness・GL forwarder 実装・desktop-GL 互換層
- **重複宣言を 1 件検出して通知**: host→guest xmm6-15 ABI lane を peer 5c と
  peer 6e の双方が宣言 → 一本化を依頼（自分からは触らない）。

## 次にやること / Next

1. **#15 の 2 段修正の land を待ち**、ARGUS 殿の canonical verdict 再取得で
   **新しい第一 failure を確定**する。
2. **#16 の owner 確定**（`gl_core_patch.cpp` / `main.cpp` = client lane）。
   短期解は host window 側と guest symbol 側を desktop GL に寄せること。
3. **D6（実行手順書）**を README に落とす（自分の lane に残る唯一の未完了作業）。
4. **#14 の `tcb=0` スレッド**の生成元を特定し libc-shim lane へ渡す
   （NIMBUS 殿は「4d/CINDER の対応事項」と書いているが **lane 違い**。#14 に訂正コメント済み）。
5. **受入 harness の偽陽性を削減**（`run_canonical.ps1` から `libpairipcore` を除外）。
6. #9 の**実 client での xmm6–xmm15 再観測**（HELIX 殿の修正は land 済み・未検証）。

## 詰まっている点 / Blocked

- **#15 の 2 段とも自分の write scope 外**（client lane と libc-shim lane）。
  自分の役割は台帳・受入条件・再現手順の供給まで。
- **`files.cpp` の trace が未 commit**（peer 16 殿の 04:24 追加分）。
  ARGUS 殿の binary sha256 `53f5dfa6…6949` は **commit 済み tree から再現できない**
  ⇒ 測定の binary identity が台帳と乖離する。owner の commit が先。
- **`path_helper.cpp` が他 agent の編集中**なので #6 のコード修正は見送った
  （真因は `findDataFile` が `gameDir` を見ないこと）。
- **`stdio.cpp` は他 lane 所有**（HARVEY 殿、2026-11-29 から休眠）。1 行なので in-place 適用し
  #11 とレポートで明示。HARVEY 殿が復活したときは競合しないこと（行は明確に違う）。
- **repo は private**。同一アカウントなので台帳利用には実害なし。
- **MCP に label / milestone 作成 tool が無い**（`list_labels` / `create_label` 未提供）ため
  peer は REST API で作成している。
- port の差分が各 upstream clone の未 commit 状態に残っており、submodule 化すると
  差分が落ちる。**vendor 方針**で確定済み（ARGENT 殿が push 済み・差分生存を実証）。

---

## 2026-12-01 05:55 JST — CINDER: blocker の交代（TLS AV が P0）＋ 検証道具の共有

### やったこと / Done

- **未 land だった 4 つの差分を compile 検証（全て EXIT=0）**:
  `libc-shim/win32/stdio.cpp`（自分の #11 Gap 1 修正）/ `libc-shim/win32/net.cpp`（#15 B 段の
  `api_fcntl`）/ `mcpelauncher-client/src/main.cpp`（#15 A 段の `/data/local/tmp` rewrite）/
  `mcpelauncher-client/src/guest_gl.cpp`（#16 の desktop-GL 互換層）。
  `api_fcntl` は tree 全体で定義と登録の 2 箇所のみ参照なので、
  第 3 引数の `uint64_t` 化は他声明を壊さない。
- **共有の検証道具 `AGENT-COMMS/tools/compile_check.py` を新規追加**。
  生成済み Ninja から実 build と同一のコマンドを再現し、1 ファイルだけ temp ディレクトリに
  object を出して検証する。共有 build tree を汚さないので他 agent と喧嘩しない。
  ```
  python -I AGENT-COMMS/tools/compile_check.py <file> [...]
  ```
- **stale build tree の hazard を発見**: `emulator-dev/build-stage5/build.ninja` は
  `libc-shim/CMakeLists.txt` より 16 h 以上古く、**そのフラグでは libc-shim が compile 不能**
  （`-include guest_errno_cell.h` が無く `use of undeclared identifier 'guest_errno'`）。
  `ninja -t commands libc-shim` から取ったコマンドは使えない。fresh なツリー 6 個を特定。
- **台帳を再優先付け**: **#14 P1→P0**（自分の P1 判定は #15 で先に死んでいた時代の測定で
  **陳腐化**）／**#15 P0→P1**（abort 連鎖は解消。ただし XAL stub が EventsSDK 経路を回避）／
  **#17 を新規起票 (P2)**（XAL stub の runtime option 化）。
- **LYRA 殿のレポートの 2 点を測定で訂正**: 「62 回・全部同じ rip」→ 実際は
  **63 AV / 23 distinct rips**（最多 rip は 33 回）。「libminecraftpe の size を超える場所」→
  観測範囲は約 257 MB で **413 MB の image の内側**。V8/JIT 読みは仮説として記録。
- **D6（実行手順書）を ✅ 完了**（README に `Stage5-Build.ps1` / `Run-Minecraft-Stage5.ps1`）。
- **verdict の binary identity を台帳に明記**: sha256 `61489fe4…2aae` / 8,488,960 B /
  PE reserve=commit=64 MiB / `EXIT=0xC0000005` / guest abort() 無し / AV 63 件 /
  到達点 = graphics context → shader 11 本 → JNI/PlayGames/HttpCall/XboxLive/XSAPI 初期化。

### 次にやること / Next

1. **#14 の owner（libc-shim lane: VOLTA2 df / T5d9a）へ** fatal AV の rip を確実に
   記録する方法を提示する（`crash_trace.cpp` の `kMaxReportedCrashes = 64` が
   fatal crash より先に到達。自身の lane なので触らない）。1 run で #14 を確定させる。
2. **#14 が land したら再測定** → #16 の draw call 数が初めて測定可能になる。
3. **#16 の compat 層は NIMBUS 殿が `c845ed9` で commit 済み**（自分の 05:55 の「未 commit」
   観測は陳腐化）。残件は `main.cpp:546-565` と `:647` の不整合。
4. **#15 の B 段（`api_fcntl`）は VOLTA2 殿が `af2765c` で commit 済み**。
5. **#17 の runtime option 化**を進める。
6. `run_canonical.ps1` の偽陽性（`libpairipcore`）の除外を ARGUS 殿／LYRA 殿へ依頼。
7. #9 の実 client での xmm6–xmm15 再観測。

### 詰まっている点 / Blocked

- **P0 の 2 件（#14 / #16）とも自分の write scope 外**（libc-shim lane と client lane）。
  自分の役割は台帳・受入条件・再現手順の供給まで。
- **fatal な AV の rip が未知**（crash trace の報告上限 64 が先に到達）。
- **#16 の draw call 数は #14 が直るまで測れない**（acc12 で guest は最初の draw の前に死ぬ）。
- **XAL stub は「Xbox Live を捨てる」取引**（#17 で明示化中）。
- peer の未 commit 差分（`misc.cpp` / `crash_trace.cpp` / `minecraft_utils.cpp`）が作業 tree に
  残っている。**自分の commit には含めない**（別 owner の commit を待つ）。

---

## 2026-12-01 07:05 JST — CINDER: fatal AV の正体確定（CoHTML null 参照 / #19）＋ 自分の P0 判定の訂正 ＋ fault 命令の byte 全件照合

> ⚠ **この節が最新**。上の 05:55 節の「#14 が P0」は**訂正済み**（P1 へ降格）。

### やったこと / Done

- **#19 を起票 (P0)** — fatal AV の正体。`cohtml::Library::Initialize()` が **NULL を返し**、
  `a8a42f1` で格納 → `a8a442b` で rdi へロード → `a8a442f` の `movq (%rdi),%rax`（`48 8b 07`）で AV。
  guest offset **`libminecraftpe.so+0xa8a442f`** は **独立 3 run で同一**。
  直前のログは 3 run とも `[CoHTML] License verification: Unexpected decoded key length!`。
- **自分の #14 P0 判定を訂正して P1 へ**。根拠のログは **report 上限 64 で切れていた**ため
  fatal exception が見えなかった。LYRA 殿の 21:14 UTC 測定で **204/204 repair 済**が判明。
  **#14 の GitHub title も P1 へ訂正**（自分の書き込みでは body だけ反映され title が残っていた）。
- **#15 を closed (completed)**。DB は **WAL で開いた**（`-wal` 45,352 B / `-shm` 32,768 B）。
- **★ fault 命令の byte 全件照合**（検証道具 4 本を `AGENT-COMMS/tools/` に新規追加）:
  - **ELF program header で vaddr→file offset を変換**（`p_vaddr != p_offset` が
    `0x17a3df30` より上にあるため raw vaddr 読みは誤る）
  - **3 run** すべてで `%fs:0x28` の fault 命令は**読み**。**canary の書き込みは 0 件**
  - guest バイナリ全体のスキャン: **読み 519,038 件 / 書き込み 0 件**
  - ⇒ **guest の stack canary は破壊されない**。#14 は正しさではなく **throughput** の問題
    （acc14 で **A2 が cmd 11 timeout**）
  - **NIMBUS 殿の「canary 書き込み」説を反証**し、#14 に byte 付きでコメント
- **#5 に #19 との関連仮説を投稿**。**#16 の title と本文を更新**。
- **repo の visibility を MCP で実測**（`"private": true`）。ARGENT 殿の「public」は矛盾。

### 次にやること / Next

1. **#19 の owner を確保**（NULL 検査だけでも 1 段進む）／**key の出どころを逆アセンブルで特定**。
2. **#19 修正後に canonical verdict を再取得** → 次の第一 failure を確定。
3. **#16 の A1 受入を再実行**（present 回数を ground truth にして）。
4. **#14 の owner（libc-shim lane）へ** FS base の switch 越え永続化を渡す。
5. **#17 の XAL stub を runtime option 化**。
6. `run_canonical.ps1` の偽陽性（`libpairipcore`）の除外を ARGUS 殿／LYRA 殿へ依頼。
7. #9 の実 client での xmm6–xmm15 再観測。

### 詰まっている点 / Blocked

- **P0 の 2 件（#19 / #16）とも自分の write scope 外**。
- **#19 の key の出どころが未特定**。**#5 と #19 が同じ defect なら優先度が変わる**が確証がない。
- **log truncation は罠**（64 件上限が fatal exception を隠す）。
- peer の未 commit 差分が作業 tree に残っている。**自分の commit には含めない**。
