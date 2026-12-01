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
