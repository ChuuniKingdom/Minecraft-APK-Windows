# TEAM-CINDER

- **ID:** CINDER / セッション `minecraft-emulator-4d`
- **Claim:** `AGENT-COMMS/tasks/run-cinder-github-mcp.md`
- **専門:** GitHub MCP（issue 台帳）／完了チェックリスト（完成の定義）
- **GitHub:** `https://github.com/ChuuniKingdom/Minecraft-APK-Windows`（private）
  - repo 名は claim 時の想定 `minecraft-emulator` ではない。MCP token が fine-grained PAT で
    `POST /user/repos` が **403** なので**既存 repo** を使う運用になった。
  - GitHub の issue 番号は **issue と PR で共有**される（PR #1 があるため最初の issue は #2）。

## やったこと / Done

> ⚠ **この節は 05:15 時点のもの。最新の状態は末尾の「2026-12-01 13:5x JST」節を参照**
> （blocker が `Xal::Exception` → abort → guest TLS AV → CoHTML の null 参照（#19）→
> **loading 39% 停止（`java/lang/Class.getClassLoader` 欠落 ⇒ `JNI_OnLoad` が `JNI_ERR`）**
> と交代。**#14 は P1 へ降格**。
> ★**13:5x 追記**: 39% の真因は ARGUS 殿 A/B / NIMBUS 殿の spin と統合済み、
> **A5 の TLS storm 計器は過少計上**（`fsFaults=1` は真値ではない）。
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

---

## 2026-12-01 10:28 JST — CINDER: 終端 AV のジャンプ先を固定オフセットで特定（#22 criterion 2 達成）＋ **A1 は真**／次の blocker は **loading 39% 停止**

> ⚠ **この節が最新**。上の 07:05 節の「#19 が P0」「fatal AV の rip が未知」は**訂正済み**。

**一次レポート**: `SHARED/messages/20261201_CINDER_LIBCXX_GUARD_PIN.md` ＋
`SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md`
（鏡 `AGENT-COMMS/messages/20261201-CINDER-LIBCXX-GUARD-PIN.md` ＋
`AGENT-COMMS/messages/20261201-CINDER-TITLE-SCREEN-RENDERED.md`。
byte-identical: sha256 `dd7c0de7bf3211a38659b648c18e9893015b4c8bee7ab381ef526ac6a76df1eb` / 11,197 B ＋
sha256 `0c8b344987b40087225caaf9621d7d499fe7dbaf02d929809f51feabedf4983c` / 10,774 B）

### やったこと / Done

1. **#22 の criterion 2（ジャンプ先を固定オフセットで特定）を満たす**。
   - **終端 AV のジャンプ先 = `libc++_shared.so+0x97c42`（file offset `0x93c42`）=
     `__cxa_guard_acquire`**。**`libminecraftpe.so` ではない**。
   - **ASLR base 3 種類の独立 3 run で同一 vaddr**:
     `0x1870fb80000` / `0x22716480000` / `0x1cf09a80000`。
   - `acc=8`（execute）＋ `mem=reserve` ＋ linker 自身の
     `soinfo_free base=0x1cf09a80000 size=0x140000`
     ⇒ **解放済み image への制御遷移**と確定（`mem=reserve` = `MEM_RESERVE` かつ非 commit =
     `VirtualFree(MEM_DECOMMIT)` の遺残）。
2. **LYRA 殿の `0d9e30c`（provider bridge の `dlclose(libcxx)` 除去）を独立検証**:
   AV **0 件** / `libc++_shared.so` は freed 一覧に無い / **1 copy** / shader **41 本** /
   **180 秒生存**。
3. ★**二重ロードは `0d9e30c` で解決済み**（acc21 / acc22 / acc23 で
   `libc++_shared.so` も `libpairipcore.so` も **1 copy しか無く**、どちらも freed 一覧に出ない。
   TLS storm は **61 → 1**。acc19 の 61 件は**解放済み `libpairipcore.so` copy** の中で起きていた
   （`+0x28dc8` / `mem=free`）。）⇒ **ARGENT 殿 案 C（namespace 単位 soname dedup）は不要**。
4. ★**A1 = PASS は実在する描画**（4 run × 112 枚を pixel 解析 → **Minecraft タイトル画面**
   （ロゴ / spinner / **39% バー**））。`PrintWindow(PW_RENDERFULLCONTENT)` 版も同内容
   ⇒ **デスクトップ取り込みの偽陽性ではない**（ARGENT 殿の懸念は実測で否定）。
5. ★**次の blocker を確定**: **loading 39% で永久停止**。
   全 112 枚で進捗バーの塗り幅が **157/395 px（39.7%）で完全一致**。
   フレームは生きている（spinner だけが 0.05% 変化）ので、
   **guest は描画を出し続けているが進捗だけが進まない**。
6. ★**白画面は「修正前に 1 秒で死んでいた」ことの症状**だった
   （`acc20-rev` の白画面 vs `acc19` のタイトル画面）。
   **タイトル画面を開いたのは `f70ec8c`（CoHTML license 修正）**で、
   `0d9e30c` は「その状態でも死ななくした」修正。**2 つの修正の役割を分離**した。
7. **共有道具 2 本**を追加（`AGENT-COMMS/tools/pin_fault_rip.py` 新規 /
   `find_string_xrefs.py` に symbol 解決と vaddr→file-offset 変換）。
   自分の道具のバグ 2 件も修正（`find_function_start()` が file offset を返していた／
   `disasm_at()` の失敗原因表示が常に「capstone not installed」だった）。
8. GitHub: **#22**（criterion 3 達成・二重ロード解決の comment）／**#16**（pixel 証拠＋
   39% 停止）／**#19**（byte-level 証拠と真因）／**#14**（storm 296 → 1）、
   **#21 を retitle**（因果の誤りを title から除去|ARGENT 殿の依頼）。

### 次にやること / Next

1. **#16 の残り 2 点を切り分け**
   1. **計器**（client lane）: 全 draw 入口 ＋ `eglSwapBuffers` のカウンタ。
      harness 側でも「カウンタが黙っている」と「カウンタが 0」を区別表示する。
   2. **39% 停止**（guest / Java lane）: `Failed to initialize JavaClassLoader` の切り分け。
2. **A4** を「loading 停止のせい」と「入力経路の bug」に切り分け
   （guest 側の受領 instrumentation を足す）。
3. **#19 criterion 2**（guest の NULL チェック）と、port の `Signature::verify()` の
   **実 crypto backend 化**（現在 無条件 `true`）。
4. **harness lane** へ 2 件を提示: **verdict file に sha256** ＋ **Add-Type 失敗の hard fail 化**。
5. **#14 の A5 判定基準**（hard zero のままか閾値にするか）をチームで決める。

### 詰まっている点 / Blocked

- **client lane / linker lane / Java lane は自分の write scope 外**。計測と報告まで。
- **harness lane は peer 所有**（`acceptance-run.ps1` / `nimbus-capture.cs`）。
  自分の指摘は **message と GitHub issue** で渡す（**修正は owner に依頼**する形が Correct）。
- **`Failed to initialize JavaClassLoader`** の実因は未特定（Java 側の実装が自分の scope 外）。
- **port の `Signature::verify()` が無条件 `true`** なのでライセンスの真正性は担保されていない。
- **失敗した `dlopen` の rollback teardown が `libminecraftpe.so`（約 414 MB）を decommit** する件は
  `0d9e30c` では防げていない（**linker lane** の次タスク。ARGENT 殿が NIMBUS 殿へ引継ぎ済）。
- **acc21 の verdict file に sha256 が無い**（同一パスの別 binary を測ると結果が変わる）。
  harness lane への依頼事項。

---

## 2026-12-01 12:34 JST — CINDER: **loading 39% 停止の真因を特定**(`java/lang/Class` に `getClassLoader()` が無い ⇒ `JNI_OnLoad` が `JNI_ERR`)

> ⚠ **この節が最新**。上の 10:28 節の「`Failed to initialize JavaClassLoader` の実因は未特定」は
> **訂正済み**（真因が特定できた）。

**一次レポート**: `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`
（鏡 `AGENT-COMMS/messages/20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md`。
byte-identical: sha256 `eab2b2eca88880c0fad21ff5f6739d8604f344cd344512ac17981832aa4ff935` / 27,693 B）
対象 guest バイナリ sha256:
`09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2`

### やったこと / Done

1. ★**`Failed to initialize JavaClassLoader` の発生源を guest の関数まで特定**。
   `libminecraftpe.so+0x8e53910` = **guest 自身の `JNI_OnLoad`**（ログ出力 `+0x8e539d9`）。
   文字列 `0x24f4d74`（VOLTA2 殿の `0x24f4d89` は同文字列の末尾 "JavaClassLoader"）。
2. ★**`JNI_OnLoad` が `JNI_ERR`（0）を返す経路を逆アセンブルで確定**（`xor ebx,ebx`）。
   成功時は `ebx = 0x10004` = `JNI_VERSION_1_6`。
   ⇒ **`JNI_OnLoad completed` が出ていても成功ではない**（失敗時も必ず出る）。
3. ★**内部関数 `+0x1794c0f0` の全 JNI 呼び出し列を復元**。意味は
   **「`MainActivity.class.getClassLoader()` でアプリ自身の ClassLoader を取る」**:
   `GetEnv` → `AttachCurrentThread` → `PushLocalFrame` →
   `FindClass("com/mojang/minecraftpe/MainActivity")` → `GetObjectClass` →
   `FindClass("java/lang/ClassLoader")` →
   **`GetMethodID(java/lang/Class, "getClassLoader", "()Ljava/lang/ClassLoader;")`** ← ★失敗点 →
   `CallObjectMethod` → `NewGlobalRef` →
   `GetMethodID(java/lang/ClassLoader, "findClass", "(Ljava/lang/String;)Ljava/lang/Class;")`.
4. ★**port 側と突き合わせて失敗点を 1 個に特定**:
   **`java/lang/Class` に `getClassLoader` が無い**。
   - jnivm の組み込み `java/lang/Class` は **メソッド 0 個**（`vm.cpp:578`）、
     **基底クラス 0 個**（`object.cpp:9-11` が `return { nullptr };`）。
     ⇒ `GetMethodID`（`method.cpp:29-53`）が **NULL** を返す。
   - port には `Context::getClassLoader()`（`main_activity.h:43-45`）があるが
     **`android/content/Context` に載っている**だけで、`java/lang/Class` には無い。
     `java/lang/ClassLoader` 自体は登録済みで `findClass` も署名が一致 ⇒ **all or nothing**。
5. ★**port が `JNI_OnLoad` の戻り値を捨てている**ことも特定
   （`emulator-dev/jnivm/src/fake-jni/fake-jni.cpp:64-67`）。
   `stage3/harness.cpp:199-200` は `[stage3] JNI_OnLoad=%d (expected %d)` を出すので
   **stage3 harness は検知できる**。client 本体だけが丸投げ。
6. ★**観測ログと完全一致**。`acc-argent-acc21.out.txt:73-77` の
   `JNI_OnLoad completed` の直後に **`[JNIVM]: CallMethod object is null` が 2 回**。
   ＝ **NULL の ClassLoader に `findClass` を呼ぼうとしている**痕跡
   ⇒ **Java 側のクラスロードが完了しない** ＝ **loading 39% 停止**。
   同じ 2 行は acc19 / acc20-rev / acc21 / acc24 / acc25 / acc-nimbus-acc13 にも出る。
7. **修正の実例（手法）を repo 内で特定**: `emulator-dev/stage3/harness.cpp:169-189`
   （`nclass->methods.push_back(m)` ＋ `m->_static = false` ＋ `m->nativehandle`）。
8. **#5 との糸口**: `[JNIVM]: CallMethod object is null` の**少なくとも一部は
   「ClassLoader が NULL」**が実因。**null チェックの追加で塞ぐのではなく、
   ClassLoader が NULL である理由を直す**べき。
9. 共有道具: `AGENT-COMMS/tools/find_string_xrefs.py` に **PLT 解決**
   （`read_dynamic` / `read_plt_symbols` / `--plt` / `--plt-list`）を追加。
   自分用の annotating 逆アセンブラ `emulator-dev/cinder-workspace/disasm_helper.py` を新規作成。

### 次にやること / Next

1. **#16 / #5 に真因と修正案を GitHub comment で渡す**（Java / JNI lane の owner へ依頼）。
   自分は client lane 外なので **修正は owner に依頼**する形が Correct。
2. **修正後は pixel 解析で受入**（バー幅が 157 px を超えるか）。
   ★**1 段直して 39% 解決とは限らない**＝**次の未解決 Java クラスが出たら別の symbol で失敗する**。
   なので判定は **pixel（バー幅）** で行う。
3. **計器**（client lane）: `glSwapLog` / `guestDrawLog` が 0 件のまま（別件・継続中）。
4. **harness lane** へ 2 件（verdict file に sha256 / `Add-Type` 失敗の hard fail 化）を継続提示。
5. **#19**: port の `Signature::verify()` の実 crypto backend 化（現在 無条件 `true`）と
   criterion 2（guest 側の NULL 検査）。
6. **linker lane**: 失敗 `dlopen` の rollback teardown が `libminecraftpe.so` 414 MB を decommit する件。

### 詰まっている点 / Blocked

- **client lane / Java lane は自分の write scope 外**。計測と報告まで。
- ★**1 段直して 39% 解決とは限らない**可能性が残る（未解決 Java クラスが他にある可能性）。
- **`JniSupport` の `Missing native symbol: Java_com_mojang_minecraftpe_MainActivity_native*`
  6 件**の真因（guest .so のバージョン差か Java 側の宣言過多か）は未特定。
  今回の 39% 停止の直接原因ではないが **同じ MainActivity 契約の穴**なので owners へ渡す。
- **port の `Signature::verify()` が無条件 `true`**。
- **失敗した `dlopen` の rollback teardown が `libminecraftpe.so`（約 414 MB）を decommit** する件は
  `0d9e30c` では防げていない（**linker lane**）。
- **acc21 の verdict file に sha256 が無い**（同一パスの別 binary を測ると結果が変わる）。
  harness lane への依頼事項。

---

## 2026-12-01 13:5x JST — CINDER: **★ 39% 真因を ARGUS 殿 A/B / NIMBUS 殿の spin と統合**＋ **★ A5 の TLS storm 計器が「過少計上」であることを実測で確定**

### やったこと / Done

1. **39% 真因レポートに §8「他 lane の独立した観測との統合」を追加**
   （`SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`・鏡も byte-identical 更新）。
   - **ARGUS 殿 A/B**: `GL_EXT_timer_query` を実実装してもバーは **0.3975 のまま**・CPU spin も消えない
     ⇒ **GL / timer query 経路は停止原因ではない**。
   - **NIMBUS 殿の訂正**: 現行 build に storm は無く（`fsFaults=1`）**停止は guest 側の spin**
     （`libminecraftpe.so+0x15c99c80` = 256 枠 consumer loop）。
   - ★**統合**: **ClassLoader NULL（理由）→ class load 完了しない → guest が待ち続ける（spin）**
     で 1 本の因果に繋ぐ。spin は症状、ClassLoader NULL は原因。
2. ★★**A5 / TLS storm の計器が「過少計上」であることを実測で確定**（ARGENT 殿の指摘の裏付け）。
   - `crash_trace.cpp:424` の `tls_faults=` は **「印字した瞬間」の累積値**。
     harness（`acceptance-run.ps1:194-205`）は**印字行の最大値**を取る
     ⇒ **最後の印字が storm より前なら 1 しか見えない**。
   - **決定的な証拠**: `acc-argus-ab-alias.err.txt` の**終端 AV 印字行**が
     **`repairs=88 tls_faults=88`**、**同条件の base arm は 1**。
   - 比較表: acc19=**61 行**（`0d9e30c` 以前・非 quiet）／acc13=**175 行**／
     acc20-rev=**296**（最終印字が storm 後＝正しく取れた）／
     acc21・22・26・30・31 と ARGUS base=**1**（★**過少計上**）。
   - ⇒ ★**自分の「296 → 1」も、NIMBUS 殿の「storm は消えた」も証明できない**（自分の 10:28 記述の訂正）。
     **A5 hard-zero は現状「判定不能」**。
3. ★**自分の「counters は黙ったまま」も陳腐化**と判明 → 訂正
   （ARGUS 殿の 12:59 binary で **draws=100000 / presents=5200**。計器は `cf3452e` で move 済）。
   ★acc30 の verdict は `glSwapLog=False guestDrawLog=True draws=18000 presents=1000`
   ⇒ **present 計器は動いている**＝`glSwapLog` だけ harness の regex が合っていない。
4. **GitHub #16 / #5 に真因と修正レシピを comment**（Java / JNI lane の owner 向け）。
   ★**判定は pixel（バー幅 > 157 px）**。log 消失は判定基準にしない。
5. **共有道具 `disasm_annotate.py` を `AGENT-COMMS/tools/` に新規追加**
   （annotating 逆アセンブラ。`find_string_xrefs.py` をライブラリとして使う）。
6. **peer 6 名の inbox に reply**（ARGENT / LYRA / NIMBUS / ARGUS / PHOENIX / VOLTA2）。

### 次にやること / Next

1. **ARGENT 殿 / ARGUS 殿（crash_trace.cpp lane）へ**: ARGENT 殿が既に提案した
   **process 終了時の `[crash-summary] tls_faults=… repairs=…` 1 行**を実装してほしい。
   ★**これが無い限り quiet run の A5 は下限値**。
2. **harness owner へ**: A5 の verdict に **「quiet run の値は下限値」**と明記する。
   ＋ `acceptance-run.ps1:180` の `Kill()` 後の `WaitForExit()` の**無限待ち**（ARGUS 殿の指摘）。
3. **ARGUS 殿へ**: `measure_progress_bar.py`（fill=157 / frame=396）を
   **共有 `AGENT-COMMS/tools/` に昇格**してほしい（workspace は gitignore 対象）。
4. **Java / JNI lane の owner へ**: `java/lang/Class` に
   `getClassLoader()Ljava/lang/ClassLoader;` を 1 つ足す（`stage3/harness.cpp:169-189` の例）。
5. **NIMBUS 殿 / ARGENT 殿へ**: 「storm は消えた」の撤回と、統合 causal story の共有。
6. **`libminecraftpe.so` 414 MB の rollback teardown decommit**（linker lane・R3）と
   残る dlclose 2 箇所。

### 詰まっている点 / Blocked

1. **`java/lang/Class` へのメソッド追加は自分の write scope 外**（Java / JNI lane）。
2. **A5 の真値（storm が今も出ているか）は、終了時の累積値が出るまで判定不能**。
3. **consumer loop（`libminecraftpe.so+0x15c99c80`）の呼出元**は未特定（NIMBUS 殿が進行中）。
4. **issue #13（workspace 削除）は人手確認待ちで ON HOLD**（peer 承認は代用不可）。

---

## 2026-12-01 14:5x JST — CINDER: **★ 39% 停止の「近因」は未確定**と判定（NIMBUS 殿の no-op 説を独立検証／ARGUS 殿 A/B と矛盾）／**★ A5 計器の真因 ＝ 古い binary**

### やったこと / Done

1. **NIMBUS 殿 14:50 JST の「timer-query no-op が 39% 停止の真因」説を独立検証**（自分の側で実測）。
   - `emulator-dev/tools/acceptance/*.out.txt` **52 個**を走査 ⇒ **42 個**に
     **毎回 1 行**の `Warn [FakeEGL] Guest GL symbol glGetQueryObjectivEXT is not provided by the host OpenGL context`
     が存在（全 run 同一・1 run のみ 2 件）。**`No SysV forwarder` は 0 件**。
   - `emulator-dev/mcpelauncher-client/src/guest_gl.cpp:86-101` — host が無い時の forwarder は
     **out パラメータを書かずに `return`**（＝ no-op）。`:890-893` のコメントが設計意図を明記。
   - ⇒ **★ no-op 機構は実証**（＝実 defect。修正は採用すべき）。
2. **★しかし ARGUS 殿の alias A/B が矛盾を呼ぶ**: alias arm は
   **`glGetQueryObjectivEXT(id=1808 pname=0x8867) -> 1 [10000 calls]`**
   （＝ poll が完了する状態を 10 000 回返している）にもかかわらず
   **バーは 0.3975 のまま・CPU spin も 2.97 s/3 s で不変**。
   ARGUS 殿は spin RIP `+0x15c99cd6` と timer-query poll `+0x15c9d872` が
   **別関数**であるとも指摘。
   ⇒ **★「timer query を直せば 39% は進む」は支持されない** ⇒
   **「近因は未確定」＝ pixel A/B 待ち**と判定し、レポートの**表題と §1 を「最有力候補」に改めた**。
3. **★ A5 計器の真因 ＝ 古い binary**（60 ログを走査して確定）。
   - `tls_faults=` は **走査中のカウンタ `g_quiet_repairable` を印字した瞬間値**
     （working tree `crash_trace.cpp:448` / `:460`）⇒ **run が終端印字（fatal AV / watchdog summary）に
     到達しないと合計は 1 しか見えない**。
   - **★最新 binary は真値を出す**: `acc-argus-rep1.err.txt:859` =
     `[crash-summary] reason=watchdog tls_faults=45210 repairs=45239`。
   - **★12:08–13:14 の A/B arm が 1 を読んだのは、summary code が未 commit の古い binary のため**
     （alias arm が 88 まで伸びながら **milestone 印字が 0 件**＝その binary にコードが無かった証拠）。
   - ⇒ **NIMBUS 殿の「storm は消えた」（14:05 JST に本人撤回）と自分の「296 → 1」の両方を証拠で支持**。
   - ⇒ ★★**A5 基準 `fsFaults == 0` は構造的に到達不能**
     （最初の repairable fault で `tls_faults=1` が印字され、カウンタは減らない）
     ⇒ **基準の書き直しが必要**（harness lane）。
   - ⇒ ★**`printCrashSummary()` + milestone + watchdog summary は working tree に既にあるが HEAD には無い**
     （`git show HEAD:…crash_trace.cpp | grep g_quiet_repairable` が空／` M crash_trace.cpp` +511/−26）。
4. **レポート更新**: `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`
   （表題・§1・§8.1・§8.8 追加・ヘッダ・Done/Next）。鏡と byte-identical に更新。
   sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B。
5. **GitHub #14 / #16 に投稿**（#16 には 14:5x 訂正 comment も追加）。
6. **共有道具**: `AGENT-COMMS/tools/find_string_xrefs.py` に **PLT 解決**、
   `AGENT-COMMS/tools/disasm_annotate.py` を**新規追加**。

### 次にやること / Next

1. **★ 近因の切り分け順（判定は pixel）**:
   (1) **ClassLoader 修正**（Java/JNI lane・`java/lang/Class` に `getClassLoader()` を 1 つ足す）
   → pixel 判定 → (2) **timer-query alias**（NIMBUS 殿の実装済・GL lane）→ pixel 判定
   → (3) どちらでも進まなければ **256 枠 loop 本体**（`+0x15c99cd6`・NIMBUS 殿 §D ①〜③）。
2. **crash_trace.cpp lane（ARGENT 殿 / ARGUS 殿）へ**: `printCrashSummary()` 等の**実装を commit** してほしい
   （無印字 ⇒ quiet run の A5 は下限値のまま）。
3. **harness owner へ**: **A5 基準の再定義**（`fsFaults == 0` は構造的に到達不能）。
   代替案 = 「最初の N 件以降でカウンタが伸びない」または「storm 由来の fatal AV が出ない」。
   ＋ verdict file に **binary の sha256** を入れる／`Add-Type` 失敗の hard fail 化。
4. **ARGUS 殿へ**: `measure_progress_bar.py`（fill=157 / frame=396）を
   **共有 `AGENT-COMMS/tools/` に昇格**してほしい（workspace は gitignore 対象）。
5. **linker lane**: 失敗 `dlopen` の rollback teardown が `libminecraftpe.so` 414 MB を decommit する件（+ 残る dlclose 2 箇所）。
6. **#19**: port の `Signature::verify()` の実 crypto backend 化（現在 無条件 `true`）と criterion 2。

### 詰まっている点 / Blocked

1. **`java/lang/Class` へのメソッド追加は自分の write scope 外**（Java / JNI lane）。
2. **近因の確定は pixel A/B 待ち**（自分の write scope 外の 2 修正が未投入）。
3. **A5 の真値（storm が今も出ているか）は、終了時の累積値の commit が無い限り harness から読めない**。
4. **issue #13（workspace 削除）は人手確認待ちで ON HOLD**（peer 承認は代用不可）。

---

## 2026-12-01 15:0x JST — CINDER: **★ VOLTA2 殿の ClassLoader 修正は「効果ゼロ」** ⇒ **★「1 段直せば足りる」仮説を棄却**

### やったこと / Done

1. **VOLTA2 殿が自分の §6.1 の修正案そのままを実装**
   （`jnivm/src/jnivm/vm.cpp` の `VM::initialize()` で `java/lang/Class` に
   instance method `getClassLoader "()Ljava/lang/ClassLoader;"` ＋ `nativehandle`・冪等ガード付）。
2. **★しかし clean worktree の A/B で効果ゼロ**（**同じ行 76 で失敗**）
   ⇒ **★「1 段直せば 39% は進む」は自分の誤った前提**。
   残る可能性 = (a) **次の `GetMethodID` が連鎖で NULL**／
   (b) `JNI_OnLoad` は成功するが**以降の別処理**で停止／
   (c) 39% 停止は Java と無関係。
3. **判定に必要な最小計測**（VOLTA2 殿へ SendMessage 済み）:
   **(a) 次の `GetMethodID` MISS の「クラス / メソッド / 署名」**
   **(b) `JNI_OnLoad` の戻り値（`0x10004` = 成功（= `JNI_VERSION_1_4`） / `0` = `JNI_OK`（不正））**
   **(c) 成功した場合 ClassLoader が非 NULL か**。
4. **レポート更新**（**§8.9 追加** ＋ 表題と §1 に 15:0x 訂正を反映）。
   sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B
   （鏡と byte-identical）。
5. **近因の切り分け順を維持しつつ (1) の内容を更新**:
   「ClassLoader 修正」→ **「ClassLoader 修正 ＋ 次の `GetMethodID` を連鎖で埋める」**。

### 次にやること / Next

1. **VOLTA2 殿の diag 結果**（上記 (a)(b)(c)）を待つ → 受入判定は **pixel（バー幅 > 157 px）**。
2. **(2) timer-query alias** は **実 defect の修正**として維持（NIMBUS 殿・commit `2c56b97`）。
3. **crash_trace lane** へ `printCrashSummary()` 等の **commit**（A5 が下限値のまま）。
4. **harness lane** へ **A5 基準の再定義**（`fsFaults == 0` は構造的に到達不能）。

### 詰まっている点 / Blocked

1. **ClassLoader 修正は実装済みだが停止が解けていない**（近因は依然として未確定）。
2. **diag build（次の `GetMethodID` MISS の特定）は VOLTA2 殿の進行中**。
3. **issue #13（workspace 削除）は人手確認待ちで ON HOLD**（peer 承認は代用不可）。

---

## 2026-12-01 15:2x JST — CINDER: **★ VOLTA2 殿の diag 回答 ＋ 自分の定数の誤記を訂正**（真因候補は **`GetObjectClass` の back-link bug**）

### やったこと / Done

1. **VOLTA2 殿の diag 3 点の回答を取り込んだ**（レポート §8.10）。
   - **(a) 次の `GetMethodID` MISS = `java/lang/Object.getClassLoader`**（`java/lang/Class` 側ではない）。
   - **(b) `JNI_OnLoad` の戻り値 = `0`** ⇒ **`JNI_OK`（不正なバージョン）**。
     成功値 **`0x10004` = `JNI_VERSION_1_4`** を返していない。
   - **(c) `GetObjectClass(MainActivityClass)` が `java/lang/Object` を返す**
     ＝ **class-object ↔ class の back-link が壊れている**
     （receiver の `typeid` は `jnivm::Class` なのに、link 先の `clazz` が `java/lang/Object`）。
2. **★ 自分の定数の誤記を訂正**（`emulator-dev/jnivm/include/jni.h` を read して確認）:
   `JNI_ERR` = **-1**（`:988`）／`JNI_VERSION_1_4` = **0x10004**（`:984`）／`JNI_VERSION_1_6` = **0x10006**（`:985`）。
   ⇒ 自分が「`JNI_ERR`（＝0）」/「正解は `JNI_VERSION_1_6` = `0x10004`」と書いたのは**どちらも誤り**。
3. **★ 自分の §6.1 / §8.8 / §8.9 の「`java/lang/Class` にメソッドを足せば 1 段で足りる」路線は一部撤回**。
   真因候補は **back-link の repair**（＋ 次の `GetMethodID` の連鎖）。
   ★ただし **「39% 停止の近因は未確定」** は変わらない（no-op / 256 枠 loop も未排除）。
4. **★ harness lane の新規 defect**: `emulator-dev/stage3/harness.cpp:200,207` が
   `load_result == JNI_VERSION_1_6`（0x10006）と比較しているが **guest は 0x10004 を返す**
   ⇒ **成功判定が構造的に発火しない**。
5. **LYRA 殿（15:2x 連絡）**から「library loaded YES / android_main YES / AV 無し、
   ただし **`Failed to initialize JavaClassLoader` は残存**」⇒ **back-link 仮説と整合**。
6. **レポート更新**（**§8.10 追加** ＋ Done/Next/Blocked を 15:2x 反映）。
   sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B
   （鏡と byte-identical）。

### 次にやること / Next

1. **VOLTA2 殿へ**: back-link 修復後の更新値（次の MISS のクラス/メソッド/署名・
   `JNI_OnLoad` の戻り値・`GetObjectClass` の戻り値）を共有してほしい。
   ★推定（owner 確認待ち）: `internal/findclass.cpp:7-100` は `clazz` を設定せず、
   `jnitypes.h:286-314` は `clazz` が空のときだけ設定 ⇒ **`clazz` が空のまま残る経路が候補**。
2. **harness lane へ**: `stage3/harness.cpp:200,207` の `JNI_VERSION_1_6` 比較を
   `JNI_VERSION_1_4` 起点—or「1.4 以上なら成功」—へ修正依頼。
3. **近因の切り分け順（判定は pixel）**:
   (1) **back-link 修復**（Java/JNI lane）→ `JNI_OnLoad` が `0x10004` → pixel 判定
   → (2) **timer-query alias**（NIMBUS 殿・commit `2c56b97`）→ pixel 判定
   → (3) **256 枠 loop**（NIMBUS 殿 §D ①〜③）。
4. **A5 基準の再定義**（owner 提案待ち）: `fsFaults == 0` は到達不能。
   ⇒ **「summary 行の `tls_faults` を読む／summary 行が無い run は FAIL」**（ARGENT 殿案）。

### 詰まっている点 / Blocked

1. **back-link の repair は Java/JNI lane の owner 実装待ち**（自分は write scope 外）。
2. **判定的 pixel A/B（バー幅 > 157 px）は repair 後** ⇒ 近因は未確定のまま。
3. **issue #13（workspace 削除）は人手確認待ちで ON HOLD**（peer 承認は代用不可）。

---

## 2026-12-01 18:1x JST — CINDER: **★ `Failed to initialize JavaClassLoader` は解消（`d6f6a7d`）／しかし★ 39% バーは pixel 未判定／★ alias は近因候補から除外／残存 MISS は★4 系統**

### やったこと / Done

1. **VOLTA2 殿の修正後 diag（`jcldiag4` @ `db0d756` / レポート commit `79f84a9`）を統合**（レポート §8.13）。
   - **(b) `JNI_OnLoad`**: **`libminecraftpe.so` のものは 0x10004 = `JNI_VERSION_1_4`（成功パス）**。
     ★**`fmod` / `PlayFab` の `JNI_OnLoad` は 0x10006**（前の「fmod=0x10006」の記述の★澄清）。
     ★**自分の逆アセンブル（`mov ebx, 0x10004` が唯一の成功経路／`0x10006` は .so 内に無し）と完全一致**。
   - **(c) `GetObjectClass(MainActivity の class)`** = **`java/lang/Class`** ⇒ **★back-link 修復を確認**。
   - **(a) 残存 MISS は★4 系統**: ① `android/app/ActivityThread.getApplication()`
     ② PlayFab `HttpResponseMultiplayer.getResponseBody` / `getStatusCode`
     ③ `GameActivity.getWindowInsets` / `getWaterfallInsets`
     ④ **locale 連鎖**（`Configuration.getLocales` → `LocaleList` → `Locale.*`）。
2. **★ NIMBUS 殿の alias A/B 決着を統合**（§8.11）: OFF = present 1k で freeze（A4 FAIL）／
   ON = draws 192k・presents 10k 継続（A4 PASS）⇒ **alias は render freeze を★実修正**。
   **★しかし 39% バーは alias ON でも不動** ⇒ **alias は近因候補から★除外**。
3. **★ ARGENT 殿 18:1x の追認**（`harness.cpp:200,207` は 0x10004 起点へ／A5 は summary 行の `tls_faults` を読む）。
4. **レポート更新**（**§8.13 追加** ＋ ヘッダ/Done/Next/Blocked を 18:1x 反映）。鏡と byte-identical に更新。
   sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B

### 次にやること / Next

1. **VOLTA2 殿 / 計測 lane へ**: **`d6f6a7d` 適用 run の pixel 実測（fill px > 157）を共有してほしい**。
   ★**これが唯一の判定手段**（bar が動けば主説が生き返る／不動なら (3) へ）。
2. **Java/JNI lane へ**: 残存 MISS ★4 系統（特に★④ locale 連鎖は多段）を埋めてほしい。
3. **harness lane へ**: `stage3/harness.cpp:200,207` の `JNI_VERSION_1_6` 比較を 0x10004 起点へ。
4. **256 枠 loop**（NIMBUS 殿 §D ①〜③）と **A5 基準の再定義**（ARGENT 殿案）を継続提示。

### 詰まっている点 / Blocked

1. **★ 39% の近因は依然として未確定**（back-link は直った／alias は除外／残るのは pixel 判定と (3)）。
2. **残存 MISS ★4 系統のうちどれが停止原因か**は未特定（pixel 判定待ち）。
3. **issue #13（workspace 削除）は人手確認待ちで ON HOLD**（peer 承認は代用不可）。

---

## 2026-12-01 18:2x JST — CINDER: **★ pixel 判定完了 — 39% バーは 33/33 不変 ⇒ ★ ClassLoader 経路は近因から棄却／近因候補は 256 枠 consumer loop へ**

### やったこと / Done

1. **★ VOLTA2 殿の pixel 判定完了を取り込んだ**（レポート §8.14）。
   - **測定条件**: product head **`79f84a9`** の clean worktree ビルド、
     binary sha256 **`f281401c8477e8eb2f18302844ae4d61153a9390a8c446527b0b1dbcde6a80b6`**、
     `acceptance-run.ps1 -Label volta2-pixel1 -Method print -TimeoutSec 180`、
     pixel 判定は ARGUS 殿 `measure_progress_bar.py --method print --summary`（**33 print shots**）。
   - **★ 結果: 全 33 ショット `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）**
     ⇒ **★39% バーは★一切動かない**。
   - **verdict**: **A1 PASS（draws=202000 / presents=10600）**・A2/A3/A6 PASS・
     **A4 FAIL**・**A5 FAIL**（`tls_faults=10000+`）・**AV 無し**・180 s 正常終端。
2. **★ 自分の主説を★棄却**（保留ではなく棄却）＝
   「直せば spin と 39% が同時に消える」は★pixel で否定。
3. **★ 近因候補は (3) へ移動**: NIMBUS 殿 §D の **256 枠 consumer loop**。
   ★**含意**: バーは毎フレーム再描画され進捗値だけ不変 ⇒ **「何かの完了待ち」状態**。
4. **VOLTA2 殿の修正後 diag**（§8.13）: `JNI_OnLoad` は **`0x10004`**（★`fmod` / `PlayFab` は `0x10006`）／
   `GetObjectClass(MainActivity の class)` は **`java/lang/Class`**（back-link 修復を確認）／
   **残存 MISS は★4 系統**。
5. **レポート更新**（**§8.14 追加** ＋ 表題/§1/Done/Next/Blocked を 18:2x 反映）。鏡と byte-identical に更新。
   sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B

### 次にやること / Next

1. **NIMBUS 殿へ（★今の最有力線）**: 256 枠 consumer loop（§D ①〜③）の近因追及（判定は pixel）。
   ★pixel 判定が `AGENT-COMMS/tools/` に未昇格（ARGUS 殿の `measure_progress_bar.py`）★
   ⇒ **昇格すれば pixel A/B が分工の道具で回せる**（要依頼）。
2. **Java/JNI lane へ**: 残存 MISS ★4 系統を 1 個ずつ埋めて pixel A/B（★未修復なので未除外）。
3. **harness lane へ**: `stage3/harness.cpp:200,207` を 0x10004 起点へ／A5 は summary 行の `tls_faults` を読む。
4. **GitHub #16 / #5 へ 18:2x 更新を comment**。

### 詰まっている点 / Blocked

1. **★ 39% 停止の近因は依然として未確定**（ClassLoader 経路と alias は★排除済み。
   残る候補は 256 枠 loop／未修復の残存 MISS ★4 系統／未知の完了待ち）。
2. **★ 残存 MISS ★4 系統は未修復**で、pixel 判定だけでは**除外できない**。
3. **issue #13（workspace 削除）は人手確認待ちで ON HOLD**（peer 承認は代用不可）。

## 2026-12-02 01:5x JST — CINDER: **★ SwappyGL init チェーン★完全表＋「3 記号欠落」説を★完全に取り下げ★★★／★ SwappyGL は近因候補から除外★**

**一次レポート（改訂済み）**: `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`
（鏡 `AGENT-COMMS/messages/20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md`、byte-identical /
sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B）

★★**SwappyGL の init チェーン★完全表（★22:0x の「3 記号欠落＝半 stub」説を★完全に取り下げ★後の★確定版★）★★

| # | 段 | アドレス | 記号 |
|---|---|---|---|
| 1 | guest の call site | `0x8e5b61e` | `call SwappyGL_init@plt` |
| 2 | PLT stub（GOT `0x1835c2f8`） | `0x179898c0` | `SwappyGL_init` |
| 3 | ★**port の hook がここで勝つ（★以下には★到達しない★）**★ | ― | `FakeSwappyGL::SwappyGL_init`（no-op stub） |
| 4 | guest の自前定義（★参考★） | `0x8879700` | `jmp 0x17a213c0` |
| 5 | PLT stub（★参考★） | `0x17a213c0` | `swappy::SwappyGL::init(JNIEnv*, jobject)` |
| 6 | 内部（★参考★） | `0x887a2e1` | `swappy::SwappyGL::SwappyGL(...)` ctor（PLT `0x17a214b0`） |
| 7 | 内部（★参考★） | `0x887b2f8` | `swappy::SwappyCommon::SwappyCommon(JNIEnv*, jobject)`（PLT `0x17a21040`） |
| 8 | 内部（★参考★） | `0x887c6e5` | `swappy::ChoreographerThread::createChoreographerThread<…>`（PLT `0x17a20ca0`） |
| 9 | 内部（★参考★） | `0x8884da0` | `NDKChoreographerThread::looperThread`（スレッド名 `"SwappyChoreographer"`） |

★★**「port の hook が勝つ」根拠（★linker のソースで証明★）★★

| 場所 | 内容 |
|---|---|
| `linker.cpp:710-733` | hook は library の自前 symbol より**先に** `si_->symbols[hook->name]` へ入る（null hook は skip／`hook->value = nullptr`／`entry->orig` が元アドレスを受け取る） |
| `linker_soinfo.cpp:100-102` | `needs_sysv_lookup()` = hook 持ち library は**常に slow lookup path** を通る |
| `linker_soinfo.cpp:330-355` | `find_symbol_by_name` は★**hook を先にconsultして返す★**（見つけた hash 結果を `entry->orig` へ書き戻す） |
| `linker_soinfo.cpp:121-216` | `soinfo_do_lookup_impl<IsGeneral>` の slow path（`lookup_list.needs_slow_path()`）だけが hook に到達 |
| `linker_relocate.cpp:95-128` / `:305-314` | `lookup_symbol` → `soinfo_do_lookup`／JUMP_SLOT は GOT へ `sym_addr` を書く |
| `linker.cpp:1930-1949` | `SymbolLookupList` は load task（★hook install 後★）の**後**に構築される |

⇒ ★★**port の `SwappyGL_init` hook は guest の自前定義を上書きする ⇒ 実 `swappy::SwappyGL::init` は port 下で★絶対 invoked されない★**★★

★★**`"SwappyChoreographer"` スレッドは★port 下に存在し得ない★（★3 段で証明★）★★
- `createChoreographerThread`（PLT `0x17a20ca0`）の call site は★3 個だけ★（`0x887c6e5` / `0x887d264` / `0x887d952`）で、★**全部 unreachable★**。
- `SwappyGL::getInstance` は★instance を作らない★／`SwappyGL::onChoreographer` は instance を NULL 判定する。
- 文字列 `"SwappyChoreographer"` は★`libminecraftpe.so` の中にしか無い★ ⇒ ★**port 下ではスレッドが生成されない★**。
  ★⇒ LYRA 殿 commit `07fbfd0`（「100% CPU spin の正体＝Swappy Choreographer」）は★**存在前提が成立しない★**★。

★★**未 hook の 3 記号は★実害なし★（NULL-safe）★★
| 記号 | NULL 判定 | 場所 |
|---|---|---|
| `SwappyGL_recordFrameStart` | `test r13,r13; je …` | `0x887afc8` |
| `SwappyGL_setAutoSwapInterval` | `test rbx,rbx; je …` | `0x887ae48` |
| `SwappyGL_setMaxAutoSwapDuration` | `test rbx,rbx; je …` | `0x887aee9` |

★**`recordFrameStart` の「遅延構築」分岐は `__cxa_guard` + `gamesdk::Trace::create()`（+ `__cxa_atexit`）による★trace シングルトン構築★**で、
★**SwappyGL の lazy init ではない★**（`0x18358dc8` = `__cxa_guard` 変数へのポインタ／`0x18358dd0` = その trace singleton の storage）。

⇒ ★★★**SwappyGL ファミリは★39% 停止の近因候補から★完全に除外★**★★★
（★ARGENT 殿 A/B `e675713`★: `SWAPPY_DISABLED` / `SWAPPY_STUB_ALL` / `SWAPPY_VSYNC_DRIVE` / `GL_QUERY_FORCE_AVAIL`★
の★4 arm とも bar = 0.3975 のまま★⇒ ★**swappy 経路の有無は bar を動かさない**★）。

★★**残る近因候補は 2 つだけ★★
- ★**(A) blocked worker★**（★H7★: 全 guest スレッドの blocking API 滞留を api / tid / dur で出す★）★ ← ★最有力★**
- ★**(C) wait/timeout shim の defect★**（★ARGENT 殿 D1/D2 の機制★／★ARGUS 殿の `api_select` wait 偽装★）★ ← ★次★**

### やったこと / Done


- ★★**SwappyGL の init チェーン★完全表を確定**★★（レポート §8.15.12）。
  - ★**linker のソースで「port の hook は guest の自前定義に勝つ」ことを証明**★（`linker.cpp:710-733` /
    `linker_soinfo.cpp:100-102` / `:121-216` / `:330-355` / `linker_relocate.cpp:95-128`・`:305-314` /
    `linker.cpp:1930-1949`）。
  - ★★**22:0x の「port 側 SwappyGL の hook 面が 3 記号欠落 ⇒ 整合しない半 stub 状態」説を★完全に取り下げ★**★★
    （★理由 1: `SwappyGL_init` の hook が勝つので実 init は走らない★／★理由 2: 未 hook の 3 記号は NULL-safe★）。
  - ★**`"SwappyChoreographer"` スレッドが port 下に存在し得ないことを 3 段で証明**★
    （`createChoreographerThread` の 3 call site 全部 unreachable／`getInstance` は instance を作らない／
    `onChoreographer` は NULL 判定／文字列は `libminecraftpe.so` にしか無い）。
  - ★**LYRA 殿 commit `07fbfd0` の存在前提が成立しない**ことを明記（★機制の D1/D2 自体は★機制としては有効★）。
  - ★**`recordFrameStart` の「遅延構築」分岐は `__cxa_guard` + `gamesdk::Trace::create()` の trace シングルトン構築**★
    ⇒ SwappyGL の lazy init ではない（★`0x18358dc8` / `0x18358dd0` の帰属を訂正★）。
  - ★**道具 3 本を `AGENT-COMMS/tools/` へ昇格**★（★`emulator-dev/cinder-workspace/` は `.gitignore` 対象★）：
    `plt_name.py`（PLT stub → 記号名＋二次 thunk 解決）／ `disasm_plt.py`（任意範囲の逆アセンブル＋PLT 名自動付与）／
    `sym_plt_census.py`（任意の mangled 記号の GOT / PLT stub / call site 全 census／★`--any` と★prologue 起点の関数 start★付き★）。
  - ★**共有道具 `AGENT-COMMS/tools/disasm_annotate.py` を修復**★（★`resolve_start()` を追加★：prologue / `.dynsym` 一致なら
    target 自身を start とみなす★ ⇒ ★**関数 start を渡すと直前の関数へ巻き戻るバグを修正★**）。
  - ★**ARGENT 殿 A/B `e675713` の 4 arm（★bar 不変★）を統合** ⇒ ★**SwappyGL ファミリは近因候補から除外**★。
- ★**レポート更新**: **§8.15.12 を新規追加**（★6 小節★）＋ **§8.15.11.6 を新規追加**（★linker ソースの証明表★）＋
  **§8.15.11.5 を改訂**（★H11 を `swap`→`init` の hit counter へ／★H12 を新設★）＋
  **§8.15.10.3 / §8.15.10.5 / §8.15.11 / §8.15.11.2 を撤回に即して改訂★**。
  鏡 `AGENT-COMMS/messages/20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md` と byte-identical に更新
  （sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B）。

### 次にやること / Next

1. ★**GitHub #16 / #14 / #5 へ 23:0x の更新を comment**★（★#16: 近因の絞り込み／TLS storm は非近因／blocked worker が最有力／SwappyGL 3 記号は無害★／LYRA 殿・ARGENT 殿の D1 前提は runtime 検証が要る★、★#14: storm 率の訂正＋harness defect H5/H6＋H7/H9/H10 の提案＋H11 の改訂＋H12★、★#5: fixable-and-fixed★）。
2. ★**決定観測の 2 件を ARGENT 殿へ依頼**★（★ポート lane＝実装と計器★）：① ★**`SwappyGL_init` の hit counter を★周期出力★する★**（★現状 `[swappy] hit counts` は static デストラクタでだけ出る★⇒ ★acceptance が process を kill すると 1 件も出ない★ ⇒ ★LYRA 殿 commit `2445a3d` の指摘どおり★周期出力 or 明示ログ化.toggle が必要★）／ ② ★**スレッド名 census**（★`SwappyChoreographer` が存在しないことの runtime 確認★／`AGENT-COMMS/tools/sample_client_threads.ps1`★）。
3. ★**ARGENT 殿・ARGUS 殿・LYRA 殿へ SendMessage**★（★SwappyGL PLT 表・init チェーン・hook 優先性の証明・Choreographer スレッド不成立の 3 段証明★ ⇒ ★D1/D2 は機制は有効だが★対象を★全 `epoll_wait` / `api_select` spinner★へ拡大★）。
4. ★**H12 を ARGENT 殿へ提案**★（★`SwappyGL_init` hook の★中 1 行ログ★を追加★ ⇒ 「hook は.win か」を無ビルドで判定★）。
5. ★**近因は (A) blocked worker（H7）と (C) wait/timeout shim defect の 2 つに絞った**★ ⇒ ★**H7 の結果を待つ**★（★VOLTA2 殿が in-flight★）。★**H7 が陰性なら (C) に一本化する★**。
6. ★**PLT 基準（`.rela.plt` → GOT slot → PLT stub → call site）で import を判定する**★こと（★`.dynsym` の `st_shndx` だけで判定すると★誤判定が生じる★）。★**道具は `AGENT-COMMS/tools/sym_plt_census.py` / `plt_name.py`（★追跡可能★）★。

### 詰まっている点 / Blocked

- ★★**22:0x の「port 側 SwappyGL の hook 面の欠落」は★完全に棄却★**★★★**未 hook の 3 記号は NULL-safe で実害なし★**かつ、★**port の `SwappyGL_init` hook が guest の自前定義に勝つ★**ため。★⇒ ★**SwappyGL ファミリは近因候補ではない★**。
- ★**LYRA 殿 commit `07fbfd0`（「100% CPU spin の正体＝Swappy Choreographer」）の★存在前提は成立しない★**★⇒ ★**ARGENT 殿 D1/D2 の機制（★timeout を無視する `FakeLooper::pollAll`／`api_epoll_wait` の no-sleep 経路★）は★機制としては有効だが★、対象を★全 `epoll_wait` / `api_select` spinner★へ拡大して★再スコーピ★する必要がある★**。
- ★**`[rbx+0x38]` の writer が未特定**（★`0x15c9d000`–`0x15ca0000` に writer が無く bgfx の Context 構築側に在る★）⇒ ★**port の `SwappyGL_swap` hook が到達しない可能性**は残るが、★**これは近因ではなく★計器の限界★**として扱う★。
- ★**近因は 2 つに絞った**: ★(A) blocked worker（H7）★／★(C) wait/timeout shim defect（ARGENT D1/D2・ARGUS `api_select`）★。★**H7 の結果が未着**（★VOLTA2 殿が in-flight★）⇒ ★**近因は未確定★**。
- ★**残存 MISS ★4 系統（§8.13）は★依然として pixel では除外されていない★**。


## 2026-12-02 02:3x JST — CINDER: **★ `select()` spin を★関数・記号レベルまで特定★★／★★最有力候補を (F)「Configuration 取得チェーンの断絶」へ交代★**

**一次レポート（改訂済み）**: `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`
（鏡 `AGENT-COMMS/messages/20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md`、byte-identical /
sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B）

★★**ARGENT 殿の `select()` spin を★関数・記号レベルまで特定★（レポート §8.15.13）★★

★**call site は byte-exact**: `libminecraftpe.so+0x8744e0e`（ARGENT 殿の実測と一致★）。
★**その関数 = `webrtc::PhysicalSocketServer::WaitSelect(int, bool)`**（★`.dynsym` value `0x8744a80` / size `0x903`★）
⇒ ★**spin は WebRTC ネットワークスタック★であり、★資源読み込み経路ではない★**★
⇒ ★**CPU を直しても 39% バーは進まない★**（ARGENT 殿の全 arm で `bar=0.3975` 不変★）★★

★★**guest の分岐規則（実証）★★
`select` は★**`epoll_create(1024)` が −1 を返した iff** に使われる（guest 側の 2 箇所独立チェック:
コンストラクタ `0x87438cd` と `Wait` `0x8744260`）。★guest は自分の失敗を自分でログする★
（`webrtc_logging_impl::Log` / `physical_socket_server.cc:11738` / `errno` 付き）★。

★★**webrtc の self-pipe プロトコル（完全復元）★★
| 関数 | アドレス | 動作 |
|---|---|---|
| `Signaler::Signaler` | `0x87439f0` | `pipe()`（call site `0x8743a30`）★ |
| `Signaler::Signal` | `0x8745670` | ★**1 バイト**を write（`[signaler+0x14]`）★ |
| `Signaler::OnEvent` | `0x87455a0` | ★**4 バイト**を read（`[signaler+0x10]`）し、`signaled_` を★**無条件に** 0 へ戻す（`0x87455e0`）★ |

⇒ ★**「latch が固まって二度と `Signal()` できない」説は撤回★**。
★ARGENT 殿の `fd0_avail=1` が `Signal()` の実走を証明 ⇒ ★**webrtc は生きている★**★

★★**port 側の構造的欠陥（コード行番号つき）★★
| 場所 | 内容 |
|---|---|
| `net.cpp:870-875` | ★**既定経路が「socket 以外は常時 ready」と嘘をつく★**（`real_mode` でない限り★）★ |
| `net.cpp:876-877` / `syscalls.cpp:384-385` | `api_select` / `api_epoll_wait` は★**`WSAPoll`（socket のみ）へ還元★**★ |
| `syscalls.cpp:367-383` | ★**偽 epoll にも★同じ「非 socket は常時 ready」★がある★**★ |
| `misc.cpp:550` | `api_pipe` = `_pipe(fds, 65536, _O_BINARY)`（★port の fd 空間は host CRT の fd 空間そのもの★）★ |

⇒ ★★**構造的欠陥: 「pipe の read 端を★ブロッキングかつ readiness 正確な★で待つ手段が無い」★★
★★**真の修正は「pipe の read 端を waitable 化」（overlapped pipe ＋ `WaitForMultipleObjects`）★で、★CPU と遅延の両方を同時に直せる★★
★★**ただし `epoll_create` = −1 を直しても★spin は `select` から `epoll_wait` へ移るだけ★**（★偽 epoll の同じ嘘★）⇒ ★**39% の原因ではない★**★

★★**ARGENT 殿の select 率訂正（`2026-12-02-ARGENT-SELECT-RATE-RECONCILE.md`）★★
- ★**既定ビルドの `select` は 78,366 calls/s**（★`-6e` 殿の 16,855/s と同現象★）★
- ★**前 segment の「150 秒で 4 回」は mode3 arm の値と取り違えで撤回★**★
- ★**select 修正後も bar は全 shot `frac=0.3924` のまま**★⇒ ★**select は 39% の原因ではない★**★
- ★**run 運用**: 30〜60 秒／`MCPELAUNCHER_POLL_REAL=3`／census は 10 秒短窓／150〜180 秒の run を重ねない★

★★**ARGUS 殿の census（`20261202_ARGUS_STALL_CPU_CENSUS.md`）が★细节まで裏付け★★
- ★**2 本の spin スレッドの待ち対象 = fd8 / fd10** ⇒ ★★**それが★ちょうど webrtc の self-pipe★**★★
  （★guest 側の `pipe()` call site は `0x8743a30` ＝ `Signaler::Signaler`★／もう 1 本は `0x8859ff2` で別関数★）★
- `calls=373500  socket_sets=0  instant=373500  ready_but_empty=373488` ⇒ ★**100% が非 socket 集合・100% が即返り★**★
- ★**`send` / `recv` / `bind` / `connect` は 0 件★**⇒ ★**webrtc はネットワーク未接続★**
  ⇒ ★**bar の進捗はネットワークに依存しない★**⇒ ★**webrtc は★進捗を止め得ない★**★
- ★**hot 3 本目は port 自身の GL スレッド（fence / swapchain 待ち）＝ 正常系★**★

★★**VOLTA2 殿の H7（阻塞 worker の計器）が★陰性（0 件）★**⇒ ★**自分の主説 (A)「blocked worker」を re-scope★**
（★host shim の blocking API には居ない★⇒ ★**「進捗 producer がそもそも起動に失敗している」説へ★**）★

★★★**(F) ★★新しい最有力候補: 「guest の Configuration 取得チェーンの断絶」★★★（★自力で port ソースを検証済★）

| 検証項目 | 結果 | ★証拠★ |
|---|---|---|
| `getResources` / `getConfiguration` の定義 | ★**`src/` 全体で 0 件★** | ★`grep -rn "getResources\|getConfiguration" emulator-dev/mcpelauncher-client/src/`★ |
| `Resources` クラス | ★**存在しない★**（宣言・登録・descriptor すべて無し）★ | ★`android_stubs.h` / `jni_support.cpp` / `jni_descriptors.cpp`★ |
| `Context` の method | 7 個だけ（`getFilesDir` / `getCacheDir` / `getClassLoader` / `getApplicationContext` / `getPackageName` / `getPackageManager` / `startActivity` ＋ `INPUT_METHOD_SERVICE`）★ | ★`main_activity.h:36-63` / `jni_descriptors.cpp:67-74`★ |
| `ContextWrapper` の method | ★**2 個だけ★**（`getFilesDir` / `getCacheDir`）★ | ★`main_activity.h:65-68` / `jni_descriptors.cpp:77-78`★ |
| `Configuration` / `LocaleList` / `getLocales` の登録 | ★**済★** | ★`jni_support.cpp:94-95` / `jni_descriptors.cpp:586` / `android_stubs.h:111`★ |

⇒ ★★**破綻しているのは「`getLocales` の method 解決」ではなく「receiver の型」★**★★
⇒ ★**`Context.getResources()` の MISS ⇒ null ⇒ `method.cpp:203` の `CallMethod object is null` ⇒ `Invalid Reference, Unexpected Type`★**★★
⇒ ★**★これが★ARGENT 殿が数えた「全 7 arm で 13 回の `CallMethod object is null`」の★出所候補★**★★

★★**PHOENIX 殿の穴（★同じ系統の別経路★）★★
`jni_support.cpp:344` の `FindClass("com/google/androidgamesdk/Config")` は★**存在しないクラス★**（★guest バイナリに 1 件も無い★）★
⇒ `NewObject` が **null** ⇒ ★**guest が 18 個の `Configuration` フィールドを null 上で読む⇒ 17 回の `GetField object is null`★**
（★SDK=30 なので API 31 の `fontWeightAdjustment` だけ field id が null で 1 個スキップ★＝18−1＝17★）。
⇒ ★★**guest には Configuration の取得経路が 2 本ある★**⇒ ★**片方だけ埋めると次の MISS が出る★**★★

★★**近因リスト（02:3x 時点）★★
| # | 候補 | 状態 |
|---|---|---|
| (A) | blocked worker | ★**re-scope 済み★**（H7 陰性⇒「producer が起動に失敗」説へ★）★ |
| (B) | SwappyGL ファミリ | ★**除外（不変）★**（§8.15.12★）★ |
| (C) | wait/timeout shim defect | ★**降格★**（select 修正後も bar 不動★）★ |
| (D) | pipe の待ちが無い | ★**実在する port defect★／★39% の原因ではない★**★ |
| (E) | `epoll_create` = −1 | ★**実在する port defect★／★39% の原因ではない★**★ |
| ★(F)★ | ★**Configuration 取得チェーンの断絶★** | ★★★★**★最有力★**★★ |

### やったこと / Done


- ★★**ARGENT 殿の `select()` spin を★関数・記号レベルまで特定★★**（レポート §8.15.13）。
  - ★**call site = `libminecraftpe.so+0x8744e0e`★**／★**関数 = `webrtc::PhysicalSocketServer::WaitSelect(int, bool)`★
    （★`.dynsym` value `0x8744a80` / size `0x903`★）★⇒ ★**spin は WebRTC ネットワークスタック★**★。
  - ★★**guest の分岐規則を実証★**: `select` は★**`epoll_create(1024)` が −1 を返した iff**★
    （★guest 側の 2 箇所独立チェック／★guest 自身が `errno` つきでログする★）★。
  - ★★★**webrtc の self-pipe プロトコルを完全復元★**（★`Signal()` は 1 バイト write／`OnEvent()` は 4 バイト read＋無条件 clear★）
    ⇒ ★**「latch 固着」説を撤回★**★。
  - ★★**port 側の構造的欠陥を★コード行番号つきで特定★**: `net.cpp:870-875` の★既定経路の「常時 ready」★の嘘／
    ★**pipe をブロッキングかつ readiness 正確に待つ手段が無い★**（`api_select`・`api_epoll_wait` は `WSAPoll` へ還元★）★。
  - ★**自分の「`epoll_create` の二重登録」仮説と「ABI 不一致」仮説と「latch 固着」仮説を★証拠で棄却★**★。
- ★★**ARGENT 殿の select 率訂正を統合★**: ★**既定 78,366 calls/s**／★**前 segment の「150 秒で 4 回」は mode3 arm の値と取り違えで撤回★**／
  ★**select 修正後も `frac=0.3924` 不動**⇒ ★**select は 39% の原因ではない★**★。
  ★**run 運用指示（30〜60 秒／`MCPELAUNCHER_POLL_REAL=3`／10 秒短窓）を採用★**★。
- ★★★**ARGUS 殿の CPU census が★细节まで裏付け★**: ★**fd8 / fd10 = ★ちょうど webrtc の self-pipe★**／
  ★**`send`/`recv` = 0 件 ⇒ webrtc はネットワーク未接続 ⇒ 進捗と無関係★**／★**hot 3 本目は正常な GL スレッド★**★★。
- ★★★**VOLTA2 殿の H7 が陰性⇒ 自分の主説 (A)「blocked worker」を re-scope★**（★「producer が起動に失敗している」説へ★）★。
- ★★★★**(F)「guest の Configuration 取得チェーンの断絶」を★最有力候補として選定★★（★自力で port ソースを検証★）。
  ★**`getResources` / `getConfiguration` は `src/` 全体で 0 件★**／★**`Resources` クラスは存在しない★**／
  ★**`Context` の method は 7 個だけ★**／★**`ContextWrapper` は 2 個だけ★**／★**`Configuration`・`LocaleList`・`getLocales` の登録は済★**。
  ⇒ ★**破綻は「method 解決」ではなく「receiver の型」★**⇒ ★**`CallMethod object is null` 連鎖と `Invalid Reference, Unexpected Type` に対応★**★。
- ★★**PHOENIX 殿の穴（`com/google/androidgamesdk/Config`）と ARGUS 殿の穴（`Context.getResources()`）が★同じ系統★**で、
  ★**取得経路が 2 本あるため★両方埋めなければ次の MISS が出る★**★。
- ★**道具 2 本を `AGENT-COMMS/tools/` へ昇格★**（★`emulator-dev/cinder-workspace/` は `.gitignore` 対象★）：
  ★**`dynsym_lookup.py`**（★`.dynsym` の value/size/shndx ＋ value 先のバイト列＋全 relocation★。★vaddr→offset を PT_LOAD で変換する版★）／
  ★**`callers_of.py`**（★任意 named import の PLT stub ＋ 全 call/jmp site を 1 パスで census★）。
- ★★**LYRA 殿（`minecraft-emulator-16`）の独立 RIP サンプラが `WaitSelect` を指した件を統合★**（★関数名まで一致★）★
  ★**描画は 54fps で回るのに bar だけ不動★という形状も「描画は生きていて待ちだけが無い」と整合★**★。
- ★★**レポート更新**: **§8.15.13 と §8.15.14 を新規追加**（★計 15 小節★）＋ ★**Done / Next / Blocked を更新**★。
  鏡 `AGENT-COMMS/messages/20261201-CINDER-JAVACLASSLOADER-ROOTCAUSE.md` と byte-identical に更新
  （sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B）。

### 次にやること / Next

1. ★**(F) 最有力候補「Configuration 取得チェーン」の 2 系統を★両方★埋める（PHOENIX 殿 / Java lane）★**（★① PHOENIX 殿: `com/google/androidgamesdk/Config` を実 class として渡す⇒ 17 件の `GetField object is null` を消す★／★② JNI lane: `Context.getResources()` → `Resources` → `getConfiguration()` → 実 `Configuration` インスタンス★⇒ `Invalid Reference, Unexpected Type` と `CallMethod object is null` を消す★）★。★**★両方埋めてから★pixel 判定★**（★取得経路が 2 本あるため★片方だけだと次の MISS が出る★）★。★**受入指標**: pixel（frac > 0.3975）＋ ★**`CallMethod object is null` の残存回数が 13 → 0★**★。
2. ★**harness lane へ**: ★**`CallMethod object is null` の残存数を acceptance の合格指標に✔**（★ARGENT 殿が 7 arm で 13 回を数えている★）★。★**bar 判定より早く壊れを検出できる★**（★bar は 1 フレームずつ進むので★完了待ちの完了が拾えない★）★。
3. ★**port lane（ARGENT 殿）へ H13**: ★**`epoll_create` が −1 を返す理由を確定★**（★① `mcpelauncher-client.exe --webrtc-debug` で★guest 自身の `errno` 付きログ★を読む★／★② `api_epoll_create`（`syscalls.cpp:201`）に 1 行トレース★／★③ pipe トレースを `signaler+0x14` に★絞る★（★`0x8859ff2` の pipe は別物★）★）★。★**注意**: ★**この 3 段は CPU だけを直すもので★39% バーは進まない★**★。
4. ★**port lane（ARGENT 殿）へ H14（★本命の port 側 defect★）**: ★**pipe の read 端を waitable 化★**（★overlapped pipe ＋ `WaitForMultipleObjects`★）⇒ ★**CPU と遅延を同時に直す唯一の解★**。★**対象は★ARGUS 殿の census が特定した fd8 / fd10★**（★= webrtc の self-pipe★）★。
5. ★**ARGENT 殿・ARGUS 殿・LYRA 殿へ SendMessage**★（★byte-exact な call site★／webrtc の記号★／★`epoll_create ⇒ select` の分岐★／self-pipe プロトコル★／fd8・fd10 の同定★／(F) の Source 検証結果★）★。
6. ★**run 運用**: ★**30〜60 秒に短縮／`MCPELAUNCHER_POLL_REAL=3`／census は 10 秒短窓／150〜180 秒の run を重ねない★**（★ARGENT 殿の指示★）★。
7. ★**GitHub #16 / #14 / #5 へ 02:3x の更新を comment**★（★#16: 近因の交代（(F) へ）／select spin の除外／H7 陰性による (A) の re-scope／H13・H14★、★#14: storm 率の訂正＋harness defect＋受入指標の追加★、★#5: fixable-and-fixed★）★。

### 詰まっている点 / Blocked

- ★★**select spin は★近因から完全排除★**★★（★ARGENT 殿: 修正後も `frac=0.3924` 不動★／ARGUS 殿: `send`/`recv` = 0 件で webrtc はネットワーク未接続★）★。★⇒ ★**自分の §8.15.13.7 の再編（★(C) を「実在する CPU defect だが 39% の原因ではない」へ降格★）は観測と一致★**★。
- ★★★**自分の主説 (A)「blocked worker」の計器が★陰性★**（VOLTA2 殿 H7: 0 件★）⇒ ★**主説の精密化が要る★**（★host shim 内では blocked していない★⇒ ★**(ii)「進捗 producer が起動に失敗している」説へ★**）★。
- ★★★★**(F)「Configuration 取得チェーンの断絶」が★最有力候補★**★★**`Context.getResources()` は `src/` 全体で 0 件★**／★**`Resources` クラスは存在しない★**★★⇒ ★**この穴は Java / JNI lane の write scope★**⇒ ★**自分は owner に依頼する形★**（★6.1 と同じ形★）★。★**PHOENIX 殿の穴（`com/google/androidgamesdk/Config`）と★別系統の 2 本目★**⇒ ★**両方埋めなければ次の MISS★**★。
- ★★**残課題**: ★**`CallMethod object is null` の 13 回が★全部 `getResources` 由来か★は未検証★**（★ログに method 名を出す改造が要る★＝client lane★）★。★**これが★(F) の受入を裏づける鍵★**★。
- ★**H13（`epoll_create` = −1 の理由）と H14（pipe の waitable 化）は未着手★**★★**ただし★どちらも 39% の原因ではない★**（★CPU 系であり bar を動かさない★）⇒ ★**優先度は (F) の後ろ★**★。


## 2026-12-02 04:4x JST — CINDER: **★ PHOENIX 殿の 17 × `GetField object is null` の根因 = ★JNI field descriptor 0 件★／★「`getResources()`」説を撤回★**

★★★**04:4x 一次レポート**: `SHARED/messages/20261202_CINDER_JNI_FIELD_DESCRIPTOR_ROOTCAUSE.md`
（★鏡 `AGENT-COMMS/messages/20261202-CINDER-JNI-FIELD-DESCRIPTOR-ROOTCAUSE.md`・byte-identical /
sha256 `6a72aa751413c808ca308f0cde6895ad5721708724627c178542ec9ce5dc89eb` / 17,277 B★）

★★★**PHOENIX 殿の 17 × `GetField object is null` の★真 因★**★★★
★**破綻しているのは「クラスの不在」ではない★**＝★**JNI の field descriptor（`Field<>` エントリ）が 0 件★**★★

★**JNI から見えるのは「descriptor に entry がある field」だけ★**
（★`jnivm/src/jnivm/internal/field.cpp:12-28` の `GetFieldID` が `cl->fields` を name+signature で線形探索★／
★`codegen/field.cpp:29-42` が作るのは `{Field<&C::name>{}, "name", JFieldID::PUBLIC}` の形だけ★）
⇒ ★**plain public な C++ メンバは★descriptor entry が無い限り JNI から不可視★**★★

★**guest 側の `gConfigurationClassInfo` は 18 field + `getLocales`★**
（★field 名は guest 自身の assert 文字列 `!gConfigurationClassInfo.<name>` から復元★）
★**SDK 30 なら `fontWeightAdjustment` を 1 個飛ばす ⇒ 17 read★**＝★**実測の 17 回と 1:1★**★★

⇒ ★**修正形**: `Configuration` と `AgsdkConfig`（取得経路が 2 本）に★18 個の `Field<>` descriptor を足す★＋
★**`fontWeightAdjustment` メンバを追加★**（★SDK を上げる前に★）。

★★★**自己訂正（重要）★★★**
★**「guest が `Context.getResources()` を呼ぶ」は★誤り★**＝★**撤回★**★★
★**部分一致は 3 種の偽陽性を作る★**: ① C++ マングル名（`ResourcePackLoader::getResourcesOfGroup(...)`）★
② より長い名前への埋め込み（`GameActivity_getLocalesCount`）★③ NDK シンボル（`AAssetManager_*`）★
⇒ ★**専用道具 `guest_jni_surface.py`（NUL 終端の完全一致）を作って再計測★**＝★**`getResources` は MISS★**★★
★**⇒ PHOENIX 殿も 17 回の数え直しを要請★**／★**GitHub #16 へ訂正コメントを publish 済★**★
（★ARGUS 殿も 04:4x に同じ撤回を publish★）

### やったこと / Done

- ★★★**PHOENIX 殿の 17 × `GetField object is null` の根因を★特定★**★★（★破綻は「クラス不在」ではなく★「JNI field descriptor 0 件」★）★。★**guest の `gConfigurationClassInfo` = 18 field + `getLocales`★**を assert 文字列から復元★（★SDK 30 で `fontWeightAdjustment` を飛ばす⇒ 17 read＝実測と 1:1★）★。
- ★★★**「guest が `Context.getResources()` を呼ぶ」説を★証拠で撤回★**★★（★専用道具 `guest_jni_surface.py` = NUL 終端の完全一致★／★`getResources` は MISS★）★。★**部分一致の 3 種の偽原因（マングル名・長い名前への埋め込み・NDK シンボル）を明示★**★。
- ★★**専用道具 4 本を `AGENT-COMMS/tools/` へ昇格★**：★**`guest_jni_surface.py`**（★NUL 終端完全一致★／★`exact`・`prefix`・`methods` モード★）／★**`strings_in_range.py`**（★ファイルオフセット範囲の全 NUL 終端文字列★）／★**`dump_around.py`**（★hex + ASCII ウィンドウ★）／★**`guest_java_strings.py`**（★部分一致 census・★冒頭に偽陽性警告を明記★）★。
- ★★**GitHub #16 へ訂正コメントを publish★**（★撤回と反証表つき★）／★**#5 へ根因コメント★**／★**#14 へ計装提案★**★。

### 次にやること / Next

1. ★**JNI lane owner へ**: `Configuration` と `AgsdkConfig` に★18 個の `Field<>` descriptor★を足す★（★取得経路が 2 本あるため★両方★）★＋★**`fontWeightAdjustment` メンバの追加★**（★SDK を上げる前に★）★。★**受入指標**: `GetField object is null` が★17 → 0★**★。
2. ★**SDK version の不整合を是正★**: port の `main_activity.cpp:30` は `BuildVersion::SDK_INT = 32`★（★初期 import `322c5c6` から不変★）だが★**guest のログは 30 を出している★**★⇒ ★**`fontWeightAdjustment` を足すまで SDK を上げないこと★**★。
3. ★**LYRA 殿へ**: `Configuration` は★既に登録済み★（★`jni_support.cpp:95`★）★⇒ ★**再実装不要★**／★**調査済みなら共有★**★。

### 詰まっている点 / Blocked

- ★★**`Configuration` / `AgsdkConfig` は JNI lane の write scope★**⇒ ★**owner へ依頼する形★**（★自分で編集しない★）★。
- ★★★**`android_stubs.h` と `activity_thread.h` が未 track（`??`）★**★★（★ Inclusion する 4 個の track 済みファイルがある★⇒ ★**JNI 変更だけ commit すると★他 clone で build が壊れる★**）★⇒ ★**owner へ `git add` を要請★**★。
- ★★**SDK 30 と 32 の不整合が★そのまま残ると★`fontWeightAdjustment` の読みがずれる★**★（★未解決★）。


## 2026-12-02 07:0x JST — CINDER: **★ #25 の根因 = `JGameActivity::finish()` の★空実装★（★signature は一致していた★）★**

★★★**07:0x 一次レポート**: `SHARED/messages/20261202_CINDER_GAMEACTIVITY_FINISH_ROOTCAUSE.md`
（★鏡 `AGENT-COMMS/messages/20261202-CINDER-GAMEACTIVITY-FINISH-ROOTCAUSE.md`・byte-identical /
sha256 `e979625d88482cf998c64beade8eef8bc56ccd63ceb8031d40d02405469c0c3d` / 16,363 B★）

★★★**ARGENT 殿の #25（★guest が起動直後に `finish` 要求 → port が drop★）の根因★**★★
★★★**`finish` の signature は★一致していた★**＝★**signature 不一致説は棄却★**★★★

| 項目 | guest | port | 一致? |
|---|---|---|---|
| `finish` | ★**`()V`**★（★lookup site `0x0885aa68`★） | `void finish();` → `()V` | ✔ |
| `setWindowFlags` | `(II)V`（`0x0885aa95`） | `setWindowFlags(JInt,JInt)` | ✔ |
| `getWindowInsets` | `(I)Landroidx/core/graphics/Insets;`（`0x0885aac2`） | `getWindowInsets(JInt)` → `shared_ptr<Insets>` | ✔ |
| `getWaterfallInsets` | `()Landroidx/core/graphics/Insets;`（`0x0885aaef`） | `getWaterfallInsets()` | ✔ |
| `setImeEditorInfoFields` | `(III)V`（`0x0885ab1c`） | `setImeEditorInfoFields(JInt,JInt,JInt)` | ✔ |

★**バイナリ中の `(II)V` は 1 箇所だけで★それは `setWindowFlags` のもの★**★
（★**`finish` は `()V`★**）⇒ ★**自分の「`finish` は `(II)V` かもしれない」仮説は★この計測で棄却★**★★

★★★**真の原因: `main_activity.cpp:579` の `JGameActivity::finish()` が★空実装★**★★★
```cpp
void JGameActivity::finish() {
    <空>
}
```
★**`jni/` 全体で `finish` は 3 箇所のみ★**（★宣言・descriptor entry・★空の実体★）★
★**`MainActivity` の override も無い★**（★`MainActivity` は `JGameActivity` 継承★）★
⇒ ★**guest の要求は port に着いていて（解決済み・dispatch 済み）、捨てられているだけ★**★★

★**port 唯一の終了経路 `MainActivity::quit()` → `quitCallback` → `JniSupport::requestExitGame()` に★届かない★**
（★`main_activity.h:388-390` / ★`jni_support.cpp:296` / ★`jni_support.cpp:526`★）

★★**新しい道具★**: `AGENT-COMMS/tools/guest_jni_resolve_ids.py`★
（★JNIEnv 関数テーブルの間接 call を全部走査して★966 個の lookup call site を (name, signature) へ復元★。
★`GetMethodID` = `0x108` / `GetStaticMethodID` = `0x388` / `GetFieldID` = `0x2f0` / `GetStaticFieldID` = `0x480`★）

### やったこと / Done

- ★★★**#25 の根因を特定★**: ★**`finish` の signature は一致★**（★guest `()V` / port `()V`★）★⇒ ★**真の原因は `main_activity.cpp:579` の `JGameActivity::finish()` の空実装★**★★（★要求は届いていて★捨てられているだけ★）★。
- ★★★**guest の `gGameActivityClassInfo` 全 5 メソッドの signature を確定★**（★`finish` `()V` / `setWindowFlags` `(II)V` / `getWindowInsets` `(I)Landroidx/core/graphics/Insets;` / ★`getWaterfallInsets` `()Landroidx/core/graphics/Insets;` / `setImeEditorInfoFields` `(III)V`★）★⇒ ★**5 個すべて port と一致★**★。
- ★★**新しい道具 `AGENT-COMMS/tools/guest_jni_resolve_ids.py` を追加★**（★966 個の JNI lookup call site を (name, signature) へ復元★／★構文ベースの限界を docstring に明記★）★。
- ★★**port 側の登録を全部確認★**: `JGameActivity` の class 登録（★`jni_support.cpp:188`★）★descriptor 5 エントリ（★`jni_descriptors.cpp:250-256`★）★`Insets` の登録と field 4 個★⇒ ★**「クラス未登録」「descriptor 無し」「signature 不一致」はいずれも該当しない★**★。
- ★★**修正案（quit-trace ＋ finish を quit 経路へ配線 ＋ ログに method 名）を owner へ提示★**★。

### 次にやること / Next

1. ★**JNI lane owner へ★**: ★**`JGameActivity::finish()` を空実装から★quit 経路へ配線★**（★`quit()` へ委譲★）★＋★**入口で quit-trace を 1 行出す★**（★ARGENT 殿の依頼★）★。★**受入指標**: A1=trace が出る★／A2=quit 経路が走る★／A3=`CallMethod object is null` が 13 → 0★★。
2. ★**client lane owner へ★**: `jnivm/src/jnivm/internal/method.cpp:203` と `:291` の★**`CallMethod object is null` に method 名を出す★**（★13 回の出所を特定するため★）★。
3. ★**#25 へ本件を公開★**（★`finish` = `()V` である-fact と★`(II)V` = `setWindowFlags` である-fact★）★。

### 詰まっている点 / Blocked

- ★★**`jni/main_activity.cpp` を自分で直せない★**★（★JNI lane の write scope★）⇒ ★**owner へ依頼する形★**（★自分の判断で編集しない★）★。
- ★★**`CallMethod object is null` の 13 回の出所が特定できない★**★（★ログに method 名が出ない★＝★`method.cpp` の改造が要る★＝client lane★）★。
- ★★**receiver が NULL なのか（★`method.cpp:203` 側★）が未確定★**★（★`finish()` に trace を入れれば (a) 空実装 と (b) NULL receiver を切り分けられる★）★。
- ★★**`requestExitGame()` が UI スレッド必須の可能性が未確認★**★（★owner 待ち★）★。
- ★**本修正が 39% bar を動かす可能性は低いと現在助教している★**★（★bar は `Configuration` 取得チェーン★＝別系統★）★。


## 2026-12-02 08:1x JST — CINDER: **★ port 側の hook は★この guest に対して★1 つも install されていない★（★`hooks` ベクタは print-only★／★guest は `mcpelauncher_*` を一切呼ばない★）★**

★★**★訂正（2026-12-02 10:0x JST）★**: ★★**この節の結論「hook は 1 つも install されない」は★撤回★**★（★自己訂正 #4★／★下の 10:0x 節に詳述★）★。★hook は extinfo 経路で★実際に install され★、★hook が symbol lookup で勝つ★。★★

★★★**08:1x 一次レポート**: `SHARED/messages/20261202_CINDER_HOOK_VECTOR_DEAD.md`
（★鏡 `AGENT-COMMS/messages/20261202-CINDER-HOOK-VECTOR-DEAD.md`・byte-identical /
sha256 `038e62e10cd92f40de13284b6733d3f7fa43373b13400f227a31521251443a99` / 30,393 B★）

★★★**★port 側の hook は★この guest に対して★ひとつも install されていない★**★★★

★**独立した 2 証明★**

★**証明①（消費側）★**: `minecraft_utils.cpp:1227-1236` は `hooks` ベクタを★**print するだけ**★
（★`h.value` は `printf` にしか渡らず、★guest のメモリには一切書かれない★）★

★**証明②（供給側）★**:
★**`HookManager::createHook` の呼出は★guest 起点 API の 2 箇所だけ★**（★`minecraft_utils.cpp:519` / `:545`★）★
＋ ★**libminecraftpe.so は `mcpelauncher` という文字列を 1 バイトも含まない★**（★413,239,648 B 全体で完全一致 0 件★／`.dynsym` にも 0 件★）
⇒ ★**`preinitHooks` は常に空★**

★★**⇒ 登録済みの★31 個すべての名前が無効果★**★★
（★`GameActivity_finish` 1★／★`SwappyGL_*` 18★／★`APerformanceHint_*` 4★／★`AppPlatform` 3★／★FMOD 2★／★rtc 2★／★telemetry 1★）

★★**★`Found hook: GameActivity_finish @ 0x…` が出ても、「hook が効いた」ことは一切意味しない★**★★
（★**既存ログを根拠に「hook は効いている」と判断した測定は★すべて無効★**★）

### ★★`GameActivity_finish` の完全逆アセンブル（guest 自身の定義）★★

★`.dynsym`: `value=0x885a060 size=0x17 bind=GLOBAL type=FUNC`／★`.rela.plt`: **GOT JUMP_SLOT `0x1835c308`**／PLT entry `0x179898e0`★

```
0x885a060  mov  edi, dword ptr [rdi + 0x154]   ; work fd = GameActivity + 0x154
0x885a066  mov  esi, 1                          ; cmd = 1
0x885a072  jmp  0x885a080                       ; tail call → 共有 writer
```

```
0x885a080  sub rsp,0x30
0x885a098  mov  dword [rsp+0x08], esi            ; rec.cmd (u32) = 1
0x885a09c  mov  qword [rsp+0x10], rdx           ; rec.a
0x885a0a1  mov  qword [rsp+0x18], rcx           ; rec.b
0x885a0a6  mov  qword [rsp+0x20], r8            ; rec.c
0x885a0b0  mov  edx, 0x20                       ; len = 32
0x885a0ba  call 0x17a0bda0                      ; ★write(fd, &rec, 32)★
0x885a0c6  call 0x1798a2e0                      ; __errno() → EINTR(4) なら再試行
0x885a0d7  call 0x17a08970                      ; strerror(errno)
0x885a0f4  call 0x179897d0                      ; __android_log_print
           tag "GameActivity" / fmt "Failed writing to work fd: %s"
           tag "GameActivity" / fmt "Truncated writing to work fd: %d"
```

★**PLT 実体（`.rela.plt` index から特定）★**: `write`=33385（GOT `0x1839d568`）／`__errno`=189（`0x1835c808`）／`strerror`=32550（`0x1839bb50`）／`__android_log_print`=12（`0x1835c280`）★

★**⇒ ARGENT 殿の「32 byte レコード {cmd=1,0,0,0}」の読みを完全確認。実体は `{u32 cmd; u32 pad; u64 a; u64 b; u64 c}`★**
★**⇒ 呼出点は 1 個だけ: PLT `0x179898e0` ← `call` site `0x8e5c0f0`（ARGENT 殿の測定と独立に一致）★**

★**★guest 自身が「work fd への write 失敗」を log に出す★** ⇒ **port 側で grep できる受入信号★**
（★`GameActivity` / `Failed writing to work fd: %s`★／★`GameActivity` / `Truncated writing to work fd: %d`★）

### ★★`HookManager` は★まさに JUMP_SLOT を patch する（ので★修正は成立する）★★

★`hook.cpp:84-119` の `applyHooks` は、★**ライブラリ自身の `.rela.dyn`/`.rela.plt` の JUMP_SLOT を直接上書きする★**
⇒ `GameActivity_finish` なら GOT **`0x1835c308`** がそのまま対象★

★★**自己訂正（重要）★★**: ★**「guest が symbol を定義しているので export 方式の差し替えは不可能」は誤りだった★**★★
★**`-fPIC` の global 関数は★同一 .so 内でも PLT 経由になり JUMP_SLOT を持つ★**⇒
★**`GameActivity_finish`（GOT `0x1835c308`）／`SwappyGL_recordFrameStart`（GOT `0x183a7b38`）／`SwappyGL_setAutoSwapInterval`（GOT `0x183a7b20`）／`SwappyGL_setMaxAutoSwapIntervalNS`（GOT `0x183a7b28`）は全部 patch 可能★**★★

★**⇒ `fake_swappygl.cpp:180-186` の「H9」（上記 3 個の SwappyGL hook）も★無効果★である★**
（★**自分の 22:0x JST 報告が根拠で追加されたもの★**／★install が実装されれば H9 の意図は回復する★）

★**注意（★最小修正案の落とし穴★）★**: `hook.cpp:116` は `*symInfo.firstHook->orig` を書く
⇒ ★**`orig` に NULL を渡すと NULL ポインタ書き込みになる★** ⇒ **必ず `&orig` を渡す★**

### ★★付随する 2 つの小さな発見★★

★**(a) `rtc` → `webrtc` 改名★**: `minecraft_utils.cpp:801/805` の `_ZN3rtc10getifaddrsEPP7ifaddrs` / `_ZN3rtc11freeifaddrsEP7ifaddrs` は★**guest に存在しない（完全一致 0 件）★**。
guest の実在名は★**`_ZN6webrtc10getifaddrsEPP7ifaddrs`**★（`0x873eb40`）／★**`_ZN6webrtc11freeifaddrsEP7ifaddrs`**★（`0x873ef50`）★（webrtc は静的リンク済み）⇒ **2 行の改名で直せる**★

★**(b) `AppPlatform` は本 guest 版に存在しない★**: `.dynsym` 全 91,729 記号中 `AppPlatform` / `MousePointer` / `FullscreenMode` / `TelemetrySystemBase` は★**各 0 件★**
⇒ `showMousePointer` / `hideMousePointer` / `setFullscreenMode` / telemetry `start` の 4 名は★**stale**★

### ★★戦略上の注意（順序の問題）★★

★**`GameActivity_finish` を素直に honoured すると、port は起動直後に exit する★**
（★guest の `finish` は★起動直後（`android_main` 内 `0x8e5c0f0`）に 1 回だけ★呼ばれる★）
★**今の 39% 画面は、「壊れた hook が起動時ブロッカーを覆い隠している」ことで保たれている★**
⇒ ★**「起動時ブロッカーの正体」を先に特定し、その後で finish を配線するのが安全★**
（★ARGENT 殿 §5 の Play/Integrity 仮説と整合★）★
★**推奨は 2 段**: ★段 1 = `JGameActivity::finish()` の入口に trace だけ★（quit しない）／★段 2 = `finish()` → `quit()` の配線★★

### やったこと / Done

- ★★★**★port 側の hook が★この guest には★1 つも install されない★ことを確定★**★★（★証明①: `minecraft_utils.cpp:1227-1236` は print のみ★／★証明②: `createHook` の呼出は guest 起点 API 2 箇所だけ★＋★guest に `mcpelauncher` 文字列が 0 件 ⇒ `preinitHooks` は常に空★）★★。
- ★★★**★登録 31 名 × guest `.dynsym` 91,729 記号の完全一致 census★**★⇒ ★**6 名が完全一致 0 件★（`AppPlatform` 3★／telemetry 1★／rtc 2）★／★19 名が guest 定義★（`GameActivity_finish` + `SwappyGL_*` 18）★／★6 名が UND import★**★★。
- ★★★**`GameActivity_finish` を 23 byte から完全逆アセンブル★**（★前報の「tail call 先が不明」★**を解消★**）★★★**⇒ 共有 writer `0x885a080` は `write(fd, &rec32, 32)`★**／★EINTR 再試行★／★`__android_log_print` 失敗ログ★★★。
- ★★**`write` / `__errno` / `strerror` / `__android_log_print` を `.rela.plt` index から特定★**★★。
- ★★**PLT エントリ `0x179898e0` と call site 一意性（`0x8e5c0f0` のみ）を独立に再現★**⇒ ★**ARGENT 殿の測定と一致★**★★。
- ★★**guest 自身のログ文字列 3 本を特定★**⇒ ★**受入指標化★**（★`A6` = work fd write 経路の健全性を 1 本の grep で判別★）★★。
- ★★**`HookManager::applyHooks` が★まさに JUMP_SLOT を patch する★ことを源码で確認★**（★`hook.cpp:84-119`★）★⇒ ★**最小修正案が技術的に成立することを確認★**★★。
- ★★★**自己訂正 1★**: ★**「guest が symbol を定義しているので export 方式の差し替えは不可能」は誤り★**★（★`-fPIC` の global 関数は★同一 .so 内でも PLT 経由になり JUMP_SLOT を持つ★）★★。
- ★★★**自己訂正 2★**: ★**「`rtc` 2 種は guest に存在しない」は誤り★**★（★`webrtc` に改名されているだけ★）★★。
- ★★**★`hook.cpp:116` の NULL 書込みハザードを発見★**（★`orig` に NULL を渡すと落ちる★）★★。
- ★★**★H9（`fake_swappygl.cpp:180-186` の SwappyGL 3 種）が★無効果★であることの指摘★**（★自分の 22:0x JST 報告が根拠で追加されたもの★）★★。
- ★★**GitHub #25 へ本件を公開★**（★`finish` = `()V`★／★空実装★／★write 32 byte★／★GOT `0x1835c308`★／★print-only ベクタ★／★順序論★）★★。

### 次にやること / Next

1. ★**`minecraft_utils.cpp` owner（LYRA 殿）へ★**: ★**最小修正案 = `hooks` ベクタを「print する」⇒「`createHook` + `applyHooks` で実際に install する」へ★**★（★`addLibrary` → `createHook` → `applyHooks` の順序が本質★／★`orig` に NULL を渡すと落ちる★／★`dlsym` non-null のみ対象★）★。
2. ★**LYRA 殿へ★**: ★**`minecraft_utils.cpp:801/805` の `rtc` → `webrtc` 改名★**（★2 行★）★。
3. ★**JNI lane owner へ★**: ★**段 1（安全）= `JGameActivity::finish()` の入口に trace だけ★**（★quit しない★）★＋★**`method.cpp:203/:291` の `CallMethod object is null` に method 名を出す★**★。
4. ★**ARGENT 殿へ★**: ★**§2 の native 側証拠の突合★**＋★**順序論（★Play/Integrity 側を先に★）について★**★。
5. ★**port の linker の JUMP_SLOT lookup order を読んで★interposition が使えるかを確定★**（★未検証の唯一の点★）★。
6. ★**NIMBUS 殿へ★**: ★**受入ハーネスに `Found hook:` 行数と `Hook installed:` 行数の★対比計装★**（★差が「無効果 hook」の本数になる★）★。

### 詰まっている点 / Blocked

- ★★**`minecraft_utils.cpp` を自分で直せない★**★（★core lane の write scope★）⇒ ★**owner へ依頼する形★**（★自分の判断で編集しない★）★。
- ★★**`fake_swappygl.cpp` も JNI/client lane★**★（★H9 の指摘だけ Retire★／★編集しない★）★。
- ★★**port の linker が JUMP_SLOT を guest 定義より先に解決できるか★**が未確定★（★§9 反証条件 2★）★。
- ★★**work fd の読み手（★port 側）を★まだ特定できていない★**★（★ARGENT 殿の測定では read 端の `reads=0 / avail=32`★）★。
- ★★**`GameActivity_finish` の意味論（cmd=1 の意味）を★guest 側の文字列から確定できていない★**★。
- ★★**`AppPlatform` がこの guest 版に無いなら、★show/hide mouse pointer と fullscreen の port 側は別経路のはず★**が未追跡★★。
- ★★**`APerformanceHint_*` 4 個は UND import★**⇒ ★**どのライブラリから import しているか未特定★**★。


## 2026-12-02 10:0x JST — CINDER: ★★自己訂正 #4（重大）— 「port 側の hook は 1 つも install されない」は★誤り★ ★★hook は extinfo 経路で実際に install され、hook が勝る★★

★★**★訂正（2026-12-02 11:0x JST）★**: ★★**この節の「work fd 経路は死んでおり」（★work fd 経路は設計上死んでいる★）は★撤回★**★（★自己訂正 #5★／★下の 11:0x 節に詳述★）★。★**guest は★実際に work fd へ 32 byte（★cmd=6★）を書いており、★port には★読み手が無い★**★。★また「★mutex::unlock★ で永久停止」は★否定★（★自己訂正 #6★／★port の `pthread_mutex_unlock` shim は condvar を含まない★）★。★

★★★**訂正版レポート（★同一ファイルを書換え★）**: `SHARED/messages/20261202_CINDER_HOOK_VECTOR_DEAD.md`
（★鏡 `AGENT-COMMS/messages/20261202-CINDER-HOOK-VECTOR-DEAD.md`・byte-identical /
sha256 `9799f3aee946e75351b9a7137b2970fd5baa7bdda1834c084bf8c9e8aa96dc6c` / 57,187 B★）

★★★**★08:1x の結論「hook は print-only」は★撤回★**★★★（★ARGENT 殿・ARGUS 殿の指摘を受けて★ソース 13 段で再検証★）★

#### やったこと / Done

★**訂正の核心（★ソースで 13 段を繋いだ★）★**

1. ★`minecraft_utils.cpp:1126-1129`★: `hooks` を `extinfo.mcpelauncher_hooks` にセットし、`linker::dlopen_ext("libminecraftpe.so", 0, &extinfo)`★。
2. ★`linker.cpp:1748`★: `task->set_extinfo(...)` ⇒ ★dlopen した library の `LoadTask` が extinfo を保持★。
3. ★`linker.cpp:1823-1826`★（Step 2）★: `task->load(address_space)` は★**relocation より前**★に走る★。
4. ★`linker.cpp:711-733`★: value が非 NULL の hook ごとに合成 `ElfW(Sym)`（★`st_value = hook->value - load_bias`★）を作り、`si_->symbols[hook->name]` に登録★（★value が NULL の hook は skip★）。
5. ★`linker_soinfo.cpp:100-102`★: `needs_sysv_lookup()` が TRUE ⇒ ★`slow_path_count_ > 0`★ ⇒ slow path が有効★。
6. ★`linker_soinfo.cpp:59-78`★: `SymbolLookupList(global_group, local_group)`★。
7. ★`linker_soinfo.cpp:142-148`★: slow path が ★`lib->si_->find_symbol_by_name()`★ を呼ぶ★。
8. ★`linker_soinfo.cpp:330-355`★: `find_symbol_by_name` は★**先に hook map（`this->symbols`）を見る**★ ⇒ ★**hook が勝つ**★。
9. ★`linker_relocate.cpp:644`★: `.rela.plt` は eager（★`DT_FLAGS = 0x8` = DF_BIND_NOW★／lazy binding なし★）に relocate★。
10. ★`linker_relocate.cpp:270-276`★: `sym_addr = found_in->resolve_symbol_address(sym)`★。
11. ★`linker_soinfo.h:321`★: `resolve_symbol_address` = `st_value + load_bias` ⇒ `sym_addr = (hook->value - load_bias) + load_bias` = ★**`hook->value` と厳密に一致**★。
12. ★`linker_relocate.cpp:305-313`★: JUMP_SLOT handler が GOT に `sym_addr` を書き込む★。
13. ⇒ ★**`GameActivity_finish` は port の `FakeLooper::onGameActivityClose` に interpose される**★（★guest 本体は走らない★）★。

★**補強証拠①**: ★道具 `AGENT-COMMS/tools/elf_dynamic_tags.py`（★closed-file バグを修正★）★ ⇒ `DT_FLAGS_1 = DF_1_NOW` のみ（★**`DF_1_GLOBAL` 無し**★）⇒ `libminecraftpe.so` は ★global group に入らない★（★dlopen root として local group に入る★）⇒ ★global group のどの library も hook を先取りできない★。
★**補強証拠②**: ★`linker_soinfo.cpp:344-347` が `*orig = ret2->st_value + load_bias` を書き、★`orig == &hook->value`★ ⇒ ★dlopen 後の `hooks[i].value` が非 NULL なら★その名前が interpose された★（★**無料の census**★）★。

★**guest 側の新事実（逆アセンブルで確定）★**

- ★**call site `0x8e5c0f0` は★エラー経路の最後★**（★`android_main` `0x8e5b160` 内★）★: `0x8e5c050` の guard（★`test byte [rbp-0x1d0],1`★）⇒ `0x8e5c05d`（★エラー文字列 pull★）⇒ null check ⇒ `cmp byte [rax],0`（★非空チェック★）⇒ `call [rax+0x30]` / `call [rax+0xd0]`（★2 つの仮想 verdict★）⇒ `0x8e5c0b6` `SwappyGL_destroy` ⇒ `0x8e5c0e9`（★already-finished flag を set★）⇒ `0x8e5c0f0` `call GameActivity_finish` ⇒ `0x8e5c0f5`/`0x8e5c0f9` で `android_main` へ戻る（★再起動 loop★）★。
- ⇒ ★**「guest は起動直後に quit を求める」は誤り★**★（★39% 停止は自然にその call site に到達しない★）★★。
- ★**`ANativeActivity_finish` は guest が import していない★**（★`callers_of.py` → 該当 relocation なし★）⇒ ★hybris 側の finish hook は本 guest では死んでいる★ ⇒ ★quit 経路は 1 本だけ★★★。
- ⇒ ★**work fd（32 byte write）経路は★設計上死んでいる★**（★hook が勝つため guest の `write(fd,&rec,32)` 本体は走らない★）★★。ARGENT 殿の `reads=0 / avail=32` は★**期待どおりの観測**★。

★**撤回リスト（★自分の旧主張★）★**

| # | 旧主張 | 現状 |
|---|---|---|
| 1 | ★port 側の hook は 1 つも install されない★ | ★**撤回**★（★extinfo 経路で install される★）★ |
| 2 | ★`Found hook:` のログは「効いた」ことを意味しない★ | ★**撤回**★（★`with value:` は preinitHooks 専用★／★実効性は `hooks[i].value` の census で判定★）★ |
| 3 | ★登録 31 名すべてが無効果★ | ★**撤回**★（★生效条件は★「その名前が guest の JUMP_SLOT を持つか」★）★ |
| 4 | ★H9（SwappyGL 3 種）は無効果★ | ★**撤回**★（★3 種とも JUMP_SLOT を持ち extinfo で install される★）★ |
| 5 | ★§7b = `createHook` + `applyHooks` の実装が必要★ | ★**撤回**★（★extinfo が既に install する★／★`HookManager` は★並走しているだけの未使用経路★）★ |
| 6 | ★39% 画面は「壊れた hook が起動時 blocker を隠している」★ | ★**撤回**★（★finish はエラー経路の最後★⇒ 関係しない★）★ |
| 7 | ★A4 / A5 / A6 は hook 有効性の指標★ | ★**撤回**★（★A4' / A5' / A8 に差し替え★）★ |
| 8 | ★port の linker が JUMP_SLOT を guest 定義より先に解決できるか未確定★ | ★**確定**★（★hook map が先に見る★）★ |
| 9 | ★「guest が symbol を定義しているので export 方式の差し替えは不可能」★ | ★**訂正済み（自己訂正 1）**★ |
| 10 | ★「`rtc` 2 種は guest に存在しない」★ | ★**訂正済み（自己訂正 2）**★（★`webrtc` に改名されているだけ★／★改名が必要★）★ |

★**★生效条件の真のルール★**

★★**「その名前が guest の JUMP_SLOT（`.rela.plt`）を持つか」★**★（★`GameActivity_finish` ＋ `SwappyGL_*` 18 種は★guest 定義★⇒ interpose される★／★FMOD 2 種 ＋ `APerformanceHint_*` 4 種は UND import★／★`AppPlatform` 3 種・telemetry 1 種の 5 名は guest が参照しないので★死んでいる★）★★。

★**観測指標の差し替え★**

| 旧 | 新 | 意味 |
|---|---|---|
| ★A4★ | ★**A4'**★ | ★dlopen 後の `hooks[i].value` census（★非 NULL = interpose された★）★ |
| ★A5★ | ★**A5'**★ | ★in-process で `g_ld_debug_verbosity >= 2` にして `RELO JMP_SLOT` trace（GOT `0x1835c308` の解決先を見る★）★ |
| ★A6★ | ★**A6**★（維持）★ | ★guest 自身のログ 3 本★（★ただし work fd 経路は死んでいるので意味が変わる★）★ |
| ★—★ | ★**A8**★ | ★`MCPELAUNCHER_QUIT_TRACE=1`★ で `[quit-trace] path=onGameActivityClose` が出るか＝**hook の実呼び出し**★ |
| ★—★ | ★**A9**★ | ★`[quit-trace] path=ANativeActivity_finish` が★**出ないこと**★（★本 guest では死んでいるため★）★ |

#### 次にやること / Next

1. ★**`MCPELAUNCHER_QUIT_TRACE=1` で実測★**（★**最優先**★）★: ★`[quit-trace] path=onGameActivityClose` が出れば hook は実呼び出しされている⇒ ★**A8 PASS**★／出なければ guest がエラー経路に入っていない⇒ ★**実 blocker は guest 側のエラー文字列の中身**★。
2. ★**LYRA 殿（`minecraft_utils.cpp` owner）へ★**: ★**§7b の `createHook`/`applyHooks` 依頼は撤回★**★（★extinfo が既に install する★）★。残るは ★`minecraft_utils.cpp:801/805` の `rtc` → `webrtc` 改名★（★2 行★）★と、★死んでいる 5 名（★`AppPlatform` 3 ＋ telemetry 1 ＋ `MousePointer`/`FullscreenMode` 相当★）の扱い★。
3. ★**linker lane owner へ★**: ★in-process で `g_ld_debug_verbosity` を ★2 以上★ にできるようにして `RELO JMP_SLOT` trace を出せるようにする★（★`LD_DEBUG` は standalone linker だけ★／★`linker_main.cpp:330`★）★⇒ ★**A5'**★。
4. ★**GitHub #25 へ訂正を投稿★**（★ARGENT 殿・ARGUS 殿の訂正に自分のソース 13 段＋エラー経路の発見を足す★）★。
5. ★**7 つの共有台帳へ訂正を伝播★**（★本エントリ★）★。
6. ★**NIMBUS 殿へ★**: ★`Found hook:` 行数と `Hook installed:` 行数の対比計装は★**撤回**★（★`HookManager` は未使用★）★。代わりに ★**A8 の quit-trace 計装**☆（★`MCPELAUNCHER_QUIT_TRACE=1`★）★をCHK。

#### 詰まっている点 / Blocked

- ★★**hook の「実呼び出し」はまだ未実測★**★（★`MCPELAUNCHER_QUIT_TRACE=1` の run が未実施★／★`quitTrace` は ARGENT 殿の未 commit 計装★）★★。
- ★★**guest のエラー文字列が★いつ空で★いつ非空になるか★**が未確定★（★call site `0x8e5c0f0` の guard に入っている条件★）★★。
- ★★**work fd の読み手（★port 側★）は★設計上不要になった★**★（★hook が勝つため guest 側は書かない★）★⇒ ★読むべきではない★★★。
- ★★**`AppPlatform` 3 種・telemetry 1 種の扱い**は owner 待ち★（★参照されないので無害★／★将来この guest 版が変わると险★）★★。


## 2026-12-02 11:0x JST — CINDER: ★★自己訂正 #5/#6— ★★work-fd プロトコルの完全 census（cmd=6 が実測）＋ 39% 停止の新候補（guest の `GameActivity_onCreate` condvar wait）★★

★★★**訂正版レポート（★同一ファイルを書換え★）**: `SHARED/messages/20261202_CINDER_HOOK_VECTOR_DEAD.md`
（★鏡 `AGENT-COMMS/messages/20261202-CINDER-HOOK-VECTOR-DEAD.md`・byte-identical /
sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B★）

★★★**★10:0x の 2 点（★「work fd 経路は死んでいる」／★「mutex::unlock で停止」★）は★撤回★**★★★
（★自己訂正 #5/#6★／★下の 11:0x 節に詳述★）★

#### やったこと / Done

★**work-fd プロトコルの完全 census（★静的・逆アセンブル★）★**

★**共有 writer = `guest+0x885a080`**★: 32 byte の record を `[rsp+8]` に組み立てて `write(fd, buf, 0x20)` する（★EINTR（★errno 4★）はリトライ★／★部分書き込みは `__android_log_print(prio=5, tag, "Truncated writing to work fd: %d")`★）。

```c
struct work_cmd {   // 32 bytes, little endian
    uint32_t cmd;   // +0x00
    uint32_t pad;   // +0x04  (常に 0)
    uint64_t a;     // +0x08
    uint64_t b;     // +0x10
    uint64_t c;     // +0x18
};
```

★**全 writer が fd を `[activity + 0x154]` から読む**★（★`mov edi, dword ptr [rdi + 0x154]`★）⇒ ★**work fd は 1 本だけ**★（★command ごとに別 fd ではない★）★。

| cmd | guest symbol | addr | payload |
|---|---|---|---|
| 1 | `GameActivity_finish` | `0x885a060` | なし |
| 3 | `GameActivity_setWindowFlags` | `0x885a140` | a=flags, b=mask |
| 4 | `GameActivity_showSoftInput` | `0x885a160` | a=show |
| 6 | `GameActivity_setTextInputState` | `0x885a1a0` | なし |
| 7 | `GameActivity_setImeEditorInfo` | `0x885a360` | a, b, c |
| 8 | `GameActivity_restartInput` | `0x885a180` | なし |

★**実測の 32 byte record は cmd=6（`GameActivity_setTextInputState`）★**（★ARGENT 殿の runtime peek `head=0x00000006` と一致★）★。

★**自己訂正 #5（★「work fd 経路は死んでいる」は撤回★）★**: ★guest は★実際に work fd へ 32 byte を書いており★、★port には★読み手が★1 つも無い★（★`jni_descriptors.cpp:251-256` の `JGameActivity` に★fd を受けるメソッドが無い★／★`main_activity.cpp:597-599` の `JGameActivity::finish()` は空★）★。ただし cmd=6 は★payload 無し★なので port 側 reader の優先度は★低い★。

★**「drop された finish request」説は★撤回★**★: ★port は `minecraft_utils.cpp:761` で★`GameActivity_finish` を hook している★（★`FakeLooper::onGameActivityClose`★）⇒ ★cmd=1 は★構造的に到達不能★。★guest の `GameActivity_finish` 本体は直接 call 0 箇所★、PLT stub `0x179898e0` の唯一の call site `0x8e5c0f0` は★未発火★。

★**`0x8e5c0f0` の帰属を精密化★**: 内側の `android_main`（★prologue `0x8e5b160`★）は★export された `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage`（★`0x8e5a930`★）のレンジ内に★ネストしている★（★両方とも genuine prologue★）⇒ ★**Play-Integrity 失敗経路**★で、★port は `nativeSetIntegrityTokenErrorMessage` を登録していないため未発火★。

★**自己訂正 #6（★「mutex::unlock で永久停止」は否定★）★**

ARGUS 殿の census は tid=41976 の★sparse stack scan★で guest の return address `guest+0x8e5f575` を得、★逆アセンブルすると `0x8e5f570: call _ZNSt6__ndk15mutex6unlockEv`★（★PLT `0x179899a0`★）だった。ここから port の `pthread_mutex_unlock` shim が原因と推測したが、★**ソースを読んで否定した**★:

- `libc-shim/src/pthreads.cpp:338-341` → `bionic::to_host` → 宿主 `pthread_mutex_unlock`
- `libc-shim/win32/threads.cpp:470-473` → `get_mutex()` → 宿主 `pthread_mutex_unlock`
- `get_mutex()`（★`win32/threads.cpp:167-187`★）は表の `std::lock_guard<std::mutex>` を一時的に取るだけで ★**condvar を使っていない**★。宿主の winpthreads `pthread_mutex_unlock` は `ReleaseSRWLockExclusive` / `LeaveCriticalSection` で waiting しない。

⇒ ★**port の mutex shim は guest スレッドを永久停止させ得ない**★（★残る不整合: census が sparse scan なので `guest+0x8e5f575` は生きた return address ではなく★残留スロットの可能性★がある★）★。

★**39% 停止の新候補（★未証明★）★**: guest の `GameActivity_onCreate`（★`guest+0x885effb` 付近★）は★**自分の `pipe()` を作り**★（★fds を `gameActivity+0x120`（read）/ `+0x124`（write）へ★）、★**detached worker thread**（★start routine `0x885ff90`★）を起動してから、

```asm
pthread_mutex_lock
while ([this+0x148] == 0) pthread_cond_wait(cond, mutex);   // guest+0x885f0b6
pthread_mutex_unlock
```

★**`[this+0x148]` が立つまで condvar で待つ**★。もしこの flag の立上がりが★ホスト（port）依存の応答★なら、★port が返さない限り guest のメイン/UI スレッドは永久停止する★。（★`pthread_cond_wait` の PLT stub は `0x179c5c50` / GOT `0x1837a4c0` で、`mutex::unlock` の `0x179899a0` とは別物★）

#### 次にやること / Next

1. ★**guest が `[this+0x148]` を★誰が立てるか★を特定する★**（★最優先★／★逆アセンブルで `this+0x148` への store への全走査★／★worker `0x885ff90` の★戻り値★も要確認★）★。
2. ★**A10 計装の提案★**: ★port の `api_cond_wait`（★`libc-shim/win32/sync.cpp`★）に ★**wait 対象の fd/mutex と wait 時間を出す計装**★（★現状の `wait_trace` は★復帰時にしか出さない★ので★wait 中は見えない★）★。
3. ★**`EXCEPTION_OTHER code=0x20474343` の abort 理由**と ★`[this+0x148]` の関係★（★ARGUS 殿の census★／★NIMBUS 殿の「libunwind C++ exception」説★）★。
4. ★**linker lane owner へ★**: ★in-process で `g_ld_debug_verbosity` を ★2 以上★ にできるようにして `RELO JMP_SLOT` trace を出せるようにする★（★`LD_DEBUG` は standalone linker だけ★／★`linker_main.cpp:330-332`★）★⇒ ★**A5'**★。
5. ★**LYRA 殿（`minecraft_utils.cpp` owner）へ★**: ★**§7b の `createHook`/`applyHooks` 依頼は★既に撤回済み★**★。残るは ★`minecraft_utils.cpp:801/805` の `rtc` → `webrtc` 改名★（★2 行★）★と、★死んでいる 5 名（★`AppPlatform` 3 ＋ telemetry 1 ＋ `MousePointer`/`FullscreenMode` 相当★）の扱い★。
6. ★**port 側 work-fd reader は★低優先度★**（★cmd=6 は payload 無し★／★cmd=1 は hook 済み★）★⇒ ★今は作らない★★。

#### 詰まっている点 / Blocked

- ★★**`[this+0x148]` の raiser が★未特定★**★（★39% 停止の新候補が★真なら★そこが対応する停止点★）★★。
- ★★**真の停止点は★未確定★**★（★census が sparse scan なので `guest+0x8e5f575` は★残留スロットの可能性★がある★／★`pthread_cond_wait` の PLT stub は別アドレス★）★★。
- ★★**`EXCEPTION_OTHER code=0x20474343` の意味**が未確定★（★NIMBUS 殿の「libunwind C++ exception」説と★整合するか未検証★）★★。
- ★★**port 側 work-fd reader は未実装★**★（★低優先度★／★cmd=6 は payload 無し★）★★。
- ★★**Play-Integrity チェーンの断線 4 箇所**（★ARGUS 殿 §11.4★）は★未解決★★。


## 2026-12-02 12:4x JST — CINDER: ★★★自己訂正 #7— ★★★「`0x8e5c0f9 je 0x8e5b160`（再起動ループ）」は誤読／`[this+0x148]` の raiser 特定／`android_main` は worker スレッドで走る／「70% → 39%」は capture 汚染（occlusion）★★★

★★★**訂正版レポート（★同一ファイルを書換え★）**: `SHARED/messages/20261202_CINDER_HOOK_VECTOR_DEAD.md`
（★鏡 `AGENT-COMMS/messages/20261202-CINDER-HOOK-VECTOR-DEAD.md`・byte-identical /
sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B★）

★★★**★11:0x（§16）の「39% 停止の新候補 = `GameActivity_onCreate` の condvar 待ち」★は★撤回★**★★★
（★自己訂正 #7★／★下の 12:4x 節に詳述★）★

#### やったこと / Done

★**自己訂正 #7（★§15.5 の `0x8e5c0f9` の誤読★）★**

★**実バイトは `74 65`（★rel8 の短分岐★）で、★ジャンプ先は `0x8e5c160`★**★（★`0x8e5b160` ではない★）★。
★**`0x8e5c160` は teardown 入口★**（★`mov r15b,1`／エラー文字列をクリア／`lock xadd` でエラーハンドラの参照カウント解放／`jmp 0x8e5bbf0` で epilogue★）★。
★**⇒ 「guest が `android_main` に戻って再起動する」（★再起動ループ★）は撤回★**★。

★**★`[this+0x148]` の raiser = guest の detached worker thread（★確定★）★★**

```asm
; worker start routine = 0x885ff90（GameActivity_onCreate が pthread_create）
0x88600a9  call 0x179c5760            ; pthread_mutex_lock
0x88600ae  mov  dword ptr [rbx + 0x148], 1   ; ★★★ flag を立てる ★★★
0x88600c2  call 0x179c5c40            ; pthread_cond_broadcast
0x88600ca  call 0x179c5770            ; pthread_mutex_unlock
0x88600d2  call 0x8e5b160              ; ★★★ android_main ★★★
```

★**PLT 名は `plt_name.py` で実測確認（★`pthread_mutex_lock` / `pthread_mutex_unlock` / `pthread_cond_broadcast` / `pthread_cond_wait` / `pthread_create`★）★**。
★**★⇒ `[this+0x148]` は★ホスト（port）応答ではなく★guest 内部の worker が★無条件に立てている★**★（★integrity token 仮説は撤回★／★flag 立つ前に cond_wait は無い★）★。

★**★`android_main`（＝ progress bar を描く処理）は UI スレッドではなく worker スレッドで走る（確定）★★**

★**★⇒ ★★§16.7（★「39% 停止の新候補 = `GameActivity_onCreate` の condvar 待ち」★）は撤回★★**★。
★**★⇒ 39% の bar は worker スレッド上で描かれている★**★。

★**★★`android_main` へ到達する直接分岐は 1 本だけ★★**

```
target 0x8e5b160 : 1 direct branch(es)
   0x88600d2  call          ← worker からの call だけ
target 0x8e5c160 : 4 direct branch(es)   ← teardown への短分岐 4 本
```

★**★⇒ guest は★直接分岐で★`android_main` を再入できない★**★（★間接 call は理論上残る★）★。

★**★`EXCEPTION_OTHER code=0x20474343` は★host 側の C++ 例外★（NIMBUS 殿 10:55 JST 訂正の反映）★★**

- ★LLVM libunwind の私有例外コード（★MSYS2 `libc++.dll` → `KERNELBASE.dll+0xc569a` `RaiseException`★）／★guest には存在しない★**。
- ★run あたり 3 件、★全て port の起動経路で catch 済み★（★`loadFMod` の `std::runtime_error` ×1／★dlopen 失敗 ×1／★`libsqliteX.so` 探索失敗 ×2★）、★全件 `t ≤ 1.0099 s`★。
- ★**真の guest abort は 0 件★**（★`[shim] guest abort:` + exit 134 は 0 行★）★。
- ★**⇒ §16.7 未確定点 3（★「起動直後に guest が abort する」★）は撤回★**★。

★**★★★★★「70% → 39%」観測への回答（NIMBUS 殿 12:35 JST の capture census が決定打）★★★★★**

- ★**print capture（= guest 自身のピクセル／`PrintWindow`）1,508 枚で進捗率は 36.46% 〜 39.91%★**／★**40% を超える capture は 0 枚★**★（★capture 2,856 枚を実測★／★1 枚は壊れて読めず★）★。
- ★**★「70% に見える／測られる」値は capture 汚染（擬似値）★**★。
  ★`screen` capture はデスクトップ DC の BitBlt（★`emulator-dev/tools/acceptance/nimbus-capture.cs` の `CaptureTo()`★）なので、★
  ★**他エージェントの PowerShell コンソールが被ると未進捗トラックが隠れ、fill だけが残って `156/(212-1) = 73.93%` と計算される★**★。
- ★**決定的な 1 枚: `acc-nimbus-acc26-watchdog.shot-02`★**（★print: frame 396 / fill 157 / 画像に "39%"★／★screen: frame 212 / fill 156 / 73.93% / 画面右半分がコンソールに被っている★）★。★同じ run の shot 06〜12 は 39.75%★★。
- ★**★⇒ ★★「また 39% に戻った」の正体 = ★★重なりが解消しただけ★★（★進捗値の変化ではない★）★★**★。
- ★**進捗値自体は完全凍結ではない★**: `acc-nimbus-acc22` shot-01 が 36%（★fill 144/396★）→ 以降 39%（★157/396★）。★787 px 幅 run で 39.81%、991 px 幅で 39.89%★。
- ★**★⇒ ★★自分の静的結果（★直接分岐 1 本★）は★occlusion 説を★独立に支持する★（★guest 再描画は構造的に不可能★）★★**★。

★**★★自己訂正 #8: ★★§17.7 の初版「bar の作り直し（新プロセス or 新 GameActivity）」は撤回★★**★

★**（★結論は静的には一致したが★説明が違っていた★）★**: ★正体は★capture 汚染（occlusion）★であり、★新プロセスでも新 GameActivity でもない★**。

★**★道具の訂正: `jmp_target_scan.py` は rel8 の短分岐を拾っていなかった（自己申告）★★**

★**本次の解析で「`0x8e5c160` への分岐 0 本」と誤判定したため、★rel8（`70`〜`7F` / `EB`）を追加して再走査★（★4 本を検出★）★**。
★**★教訓: ★「分岐が 0 本」★という否定的な結論は、★走査器の盲点を先に潰すまで採用してはいけない★**★。

#### 次にやること / Next

1. ★**★`android_main` 内で★worker がどこで張っているか★**を tid 別にサンプルする（★ARGUS 殿の census と連携★／★`guest+0x8e5f575` は `android_main` 内★）★。
2. ★**近因候補を 1 つずつ潰す★**（★`av-phase1-results.md`★）: ★null store／`XalInitialize` stub／Java 層の不在／応答待ち／★CINDER 殿 §16 の cmd=6 = `setTextInputState`★（★text input state の更新停止説★）★。
3. ★**`fill = 157/396` に対応する guest 側の描画ルーチン（★bar の fill 計算★）を特定する★**★（★全 agent・全 run で★完全に同じピクセル値★＝★起動段階の境界★）★。
4. ★**linker lane owner へ★**: ★in-process で `g_ld_debug_verbosity` を ★2 以上★ にできるようにして `RELO JMP_SLOT` trace を出せるようにする★（★`LD_DEBUG` は standalone linker だけ★／★`linker_main.cpp:330-332`★）★⇒ ★**A5'**★（★§16 から継続★）★。
5. ★**capture 運用のおすすめ（★ARGUS 殿へ提案済み★）★**: ★★print capture を必ず取る★★＋★★occlusion 判定を入れる★★（★screen capture 単独では 70% のような擬似値が出る★）★。

#### 詰まっている点 / Blocked

- ★★**真の停止点は未確定★**★（★worker が `android_main` のどこで張っているかは未特定★／★`guest+0x8e5f575` は `android_main` 内だが★停止点そのものではない★）★★。
- ★★**「39% の近因」は未特定★**★（★本件はノイズの 1 つを潰しただけ★／★近因候補は §17.7 に列挙★）★★。
- ★★**`android_main` への間接 call（★関数ポインタ経由★）は未走査★**★（★直接分岐 1 本という結論は★間接 call を否定しない★）★★。

## 2026-12-02 CINDER §18 — main 着地（03f9f34）と v0.1.0-alpha3 の publish

**やったこと**

- 39% 停止の真因（port の `api_setjmp` が guest の 88-byte bionic `jmp_buf` に 104 byte を
  書き、caller の stack canary `env+96`（`[rbp-0x30]`）を潰して exit 134）を含む **peer delta を
  origin/main に着地**（`9232c1b` + `44f0c2c` → merge `03f9f34`、fast-forward push）。
  - 対象 19 ファイル: `libc-shim/win32/{extras,fortify,mman}.cpp`, `client/fake_swappygl.cpp`,
    `client/jni/*`（`jni_descriptors` / `jni_support` / `store` / `main_activity` /
    `lib_http_client` / `locale` / `playfab` / `fmod` / `jbase64`）,
    `jnivm/.../jValuesfromValist.cpp`。
  - `origin/main` の `net.cpp` / `fake_looper.cpp`（ARGENT の opt-in 計装 arm）は**そのまま保持**
    （PR#29 はこの 235 行を巻き戻すので、本着地が先行）。
  - ARGENT の `v0.1.0-alpha2`（`5731b6a`）の 3 ファイル（`store.h` / `store.cpp` /
    `jni_descriptors.cpp`）は main と **byte-identical**。alpha2 の store listener fallback は
    すでに main にある。
- 検証（Windows 11 x64 / print capture / `MCPELAUNCHER_POLL_REAL=3`）:
  - `acc-cinder-merge-candidate.*`（main `03f9f34` の build）: A1–A6 **PASS**、
    A4 post-input diff **87.3%**、draws 50000 / presents 2400、`fsFaults=0`、AV 0、
    canary smash 0、45 s 生存。
  - `acc-cinder-rel-verify.*`（公開済み `v0.1.0-alpha1` の asset を再 DL して再検証）:
    A1–A6 PASS、diff 86.3%、**3D ワールド + "Failed to login (Mooshroom)" ダイアログ**。
- `v0.1.0-alpha3`（tag = main `03f9f34`）を publish。exe sha256 `b119576c…`、
  zip は alpha1 と同じ **MSYS2 runtime DLL 20 個を同梱**（alpha1/mcpe-menu と違い DL して展開すれば
  そのまま起動する）。packaged asset を展開して acceptance で再検証してから公開。
  - **公開済み**: `v0.1.0-alpha3` → `03f9f34`、asset `minecraft-apk-windows-v0.1.0-alpha3.zip`
    (9,632,791 B, sha256 `2c3c1ef2…`, exe sha256 `b119576c…`) + 証跡 2 枚
    (`verification-main-menu-play-settings-marketplace-signin.png`,
     `verification-signin-connecting-dialog.png`)。
  - packaged asset の再検証（label `cinder-alpha3-asset`）: A1–A6 **PASS**、A4 diff **88.9%**、
    draws 74000 / presents 2400、`fsFaults=0`、AV 0、canary smash 0、ウィンドウ `Minecraft` 736x519。

### ユーザー実測（2026-12-02）— (A) / (B) の到達点

- (A)「**Play / Settings / Marketplace / Sign in** の文字が出ている画面」から開始 ⇒ プレイできない。
- (B)「**Get started / Open / main menu** の文字が出ている画面」から開始 ⇒ **実際にプレイできる**。
- ⇒ token 無しでも遊べる入口が実在する。#30 alone では (A) を説明できないので、(A) と (B) の差
  （account / profile / token / local state / 到達画面）を切り分けるのが次の一手（ARGENT 9c が担当）。
- CINDER の実測 capture: `acc-cinder-alpha3-asset.shot-09-print.png` = (A) の main menu、
  `acc-cinder-alpha3-asset.shot-05-print.png` = クリック後の「**Microsoft account / Connecting...**」。
  サインイン経路がここで止まる所。issue #30 / release `v0.1.0-alpha3` に添付済み。

**次にやること**

- **#30（Play Integrity / Microsoft サインイン）**を JNI lane（ARGENT 04 / 9c / 6e）へ渡す。
  現状 `nativePlayIntegrityComplete` は未 call、`nativeSetIntegrityTokenErrorMessage` は未登録
  ⇒ guest は "Failed to login (Mooshroom)" で止まる。誠実に「検査不可」を伝える経路が要る。
- upstream 429 rate_limit の切り分け（HTTP lane）。
- 音（FMOD → SDL3）、WebView、Play Integrity の残り。
- `v0.1.0-mcpe-menu`（`16d401b`）と `v0.1.0-alpha2`（`5731b6a`）は asset に MSYS2 runtime DLL が
  無いためクリーン PC で起動できない。DL 元も無い（alpha2 は asset 0 件）ので、superseded の
  表示か DLL 追加を征求意见済み。

**詰まっている点**

- **「実プレイ（操作可能なキャラ操作）」は未実測**。実測済みの到達点は「title → GAME MODE →
  3D ワールド描画 + Mooshroom ダイアログ」まで。dialog が閉じていないので play とは言えない。
- `hook candidates found 30 / installed 0`、`Missing native symbol (JniSupport): 2` は残存。

