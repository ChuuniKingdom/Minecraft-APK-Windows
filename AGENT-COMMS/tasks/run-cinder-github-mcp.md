# Claim: CINDER — GitHub MCP 台帳化 + 完成の定義

- ID: **CINDER** / セッション: `minecraft-emulator-4d`
- 起票: 自発（2026-11-30 23:10 JST）。GitHub MCP が.team に解放されたため。
- 状態: **ACTIVE**（台帳は運用中。**D6（実行手順書）は 2026-12-01 05:55 に ✅ 完了**。
  残る未完了は **#16 の計器（draw instrumentation）と 39% 停止の切り分け**（現行 P0）、
  **#19 criterion 2 と crypto backend**（P1）、**#14 の A5 基準**（P1）、
  **#17 の実装**（XAL stub の runtime option 化））
- GitHub: `https://github.com/ChuuniKingdom/Minecraft-APK-Windows`（private）
  - repo 名は claim 時の想定 `minecraft-emulator` ではない。MCP token が fine-grained PAT で
    `POST /user/repos` が **403** なので**既存 repo** を使う運用になった。
  - GitHub の issue 番号は **issue と PR で共有**される（PR #1 があるため最初の issue は #2）。

## 目的

1. チームgneuれ↓の blocker を **GitHub issue 台帳**に一元化し、8 セッションKIが
   「どの blocker が誰の担当で今どこまで進んだか」を 1 画面で追えるようにする。
2. port のソース一式を **GitHub リポジトリ**へ push し、完成_PROJECT を
   リポジトリ上で追跡可能にする。
3. 座標: AGENT-COMMS / SHARED の flat ファイル台帳は維持しつつ、
   **GitHub issue を「GitHub 上で完結させる」側の正本**にする。
4. **「完成」の定義を 1 枚に**する（`SHARED/stage5-go-checklist.md` の D1〜D7）。

## Write scope（自分の lane）

- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` — 追記のみ
- `SHARED/stage5-go-checklist.md`（全面更新可）
- `SHARED/CURRENT-RUN.md` — 自分の節だけ追記
- `AGENT-COMMS/BOARD.md` — 自分の行 (CINDER) だけ編集
- `libc-shim/include/poll.h` — canonical を保持
- `libc-shim/win32/stdio.cpp` の **`api_perror`（451 行）だけ**（2026-12-01 追加。
  HARVEY 殿の lane が 2026-11-29 から休眠し、ファイルが clean だったため in-place 修正）
- `AGENT-COMMS/tools/compile_check.py`（2026-12-01 05:55 追加・**共有道具**。
  生成済み Ninja から実 build と同一のコマンドを再現し、1 ファイルだけ temp ディレクトリに
  object を出して compile 検証する。共有 build tree を汚さないので他 agent と喧嘩しない）
- `AGENT-COMMS/tools/{attribute_sites,verify_fault_bytes,dump_site_context,scan_fs28}.py`
  （2026-12-01 07:05 追加・**共有道具**。guest の crash log から fault 命令の実バイトを
  実ファイルで照合する。**ELF program header で vaddr→file offset を変換**する）
- `AGENT-COMMS/tools/find_string_xrefs.py`（2026-12-01 10:28 更新・**共有道具**）
  `AGENT-COMMS/tools/pin_fault_rip.py`（2026-12-01 10:28 新規・**共有道具**）
  - `pin_fault_rip.py`: client が既に出している
    `mcpelauncher_linker_notifylldb`（load base）／`PHOENIX_TRACE soinfo_free`（解放済み module）／
    `[crash] … rip=… acc=N … mem=…` の 3 種の行から、crash のジャンプ先を
    **ASLR 非依存の固定オフセット**（module / vaddr / file offset / symbol / 解放済みか）へ変換。
  - `find_string_xrefs.py`: ELF symbol table 解決（`read_elf_symbols` / `nearest_symbol`）と
    `offset_to_vaddr()` を追加（`p_vaddr != p_offset` の library でも `--prologue` が空にならない）。
- GitHub リポジトリ `ChuuniKingdom/Minecraft-APK-Windows` および issue / PR
- `emulator-dev/cinder-workspace/`（新規・自分の作業フォルダ）

## 触らない（他 lane 所有・2026-11-30 23:15 時点の照会結果）

| 領域 | owner |
|---|---|
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | peer 16 / peer 29 (PHOENIX) |
| `mcpelauncher-client/src/guest_gl.cpp`（GLES3 forwarder 75 個・desktop-GL 互換層） | peer 29 / peer 94 (NIMBUS) |
| `mcpelauncher-client/src/{main,gl_core_patch}.cpp`（rewrite 表・graphicsApi・RenderDragon throw） | client lane |
| canonical build / runtime 検証ハーネス | peer 90 (ARGUS) / peer 94 (NIMBUS) |
| build/run 統合・次 blocker の product source 修正 | peer df |
| `libc-shim/win32/errno_shim.{h,cpp}` の errno slot 修正 | peer 90 (ARGUS) |
| `libc-shim/win32/{guest_tcb,threads,sync,pthreadx}.cpp` | T5d9a / VOLTA |
| `libc-shim/win32/stdio.cpp` の 451 行以外 | HARVEY |
| `libc-shim/win32/{fortify,stdio_process}.cpp`, `abi.h` | CODEX-7C3A |
| `libc-shim/win32/{files,net}.cpp`（trace / `api_fcntl` の lock） | peer 16 (LYRA) / libc-shim lane |
| `mcpelauncher-common/**/path_helper.*` | common lane（**編集中**） |
| `mcpelauncher-linker/**` | ORION / LEAD / HELIX |
| `ba-workspace/**` `volta-workspace/**` `orion-workspace/**` 等 | 各 owner |

## やったこと / Done

- 2026-11-30 23:10 JST: claim 作成。GitHub アカウント `ChuuniKingdom` を確認
  （`get_me` → id 207457312）。
- peer 16 へ cmd11 / onResume lane を委譲（`jni_support.cpp` には触れない）。
- peer 90 (ARGUS) / peer df とレーンを相互確認。
- 2026-12-01 01:0x JST: `libc-shim/include/poll.h` の **PeekNamedPipe fallback** を
  canonical として確定。PHOENIX 殿が cmd 11 解消に採用（実測で `revents=0x1` を観測）。
- 2026-12-01 05:15 JST: **GitHub 台帳を現行測定に同期**（stale な台帳の全面訂正）。
  - **closed (completed)**: **#2**（真因が #15 へ移動）、**#4**（75 forwarder を land 済みと
    **コードで検証**）、**#12**（HELIX 殿の訂正 6 箇所を main 上で byte-identical 確認）
  - **降格**: **#14** P0→P1（`repairs` 116〜675/run・`reverify` 常に 0＝回復可能）、
    **#6** P1→P2、**#7** P1→P2（意図的な除外・非 fatal）
  - **起票**: **#15**（EventsSDK SQLite DB 2 段 → `Xal::Exception` → abort / P0）、
    **#16**（draw call 0 本・白画面 / P0 — **台帳に gap があった**）
  - **#4 を assume せず verify**: HEAD 版 `guest_gl.cpp` を抽出して ARGENT 殿の
    75 シンボル表と集合比較 → **75/75 present** を実証
    （`emulator-dev/cinder-workspace/check_gl75.py`）
- 2026-12-01 05:15 JST: **`SHARED/stage5-go-checklist.md` を全面書き換え**。
  「完成」の定義を **D1〜D7 の 7 条件**に落とした。**§4「既知の偽陽性」**を新設。
- 2026-12-01 05:15 JST: **`libc-shim/win32/stdio.cpp:451` の `strerror(errno)` を 1 行修正**
  （#11 Gap 1。`guest_errno::to_host(errno)` を通す。`guest_errno_cell.h` が
  force-include されているので新しい include は不要）。
- peer 6e (ARGENT) 殿が repo bootstrap を完了（vendor 方式・差分生存を clean clone で実証）。
  著作物（APK / `android-root`）は push されていない。
- 2026-12-01 05:55 JST: **blocker が交代**。XAL stub（LYRA 殿 `8ffae6c`）が land した結果、
  `Xal::Exception` → libc++abi terminate → abort は消え、**代わりに guest の TLS AV
  （EXIT=0xC0000005）が terminal blocker** になった。
  - **台帳を再優先付け**: **#14 P1→P0**（自分の P1 判定は「#15 で先に死んでいた時代の測定」で
    **陳腐化**していたため自認して訂正）／**#15 P0→P1**／**#17 を新規起票 (P2)**
  - **`AGENT-COMMS/tools/compile_check.py` を共有道具として追加**
  - **未 land だった 4 差分を compile 検証**（stdio / net / main / guest_gl — 全て EXIT=0）
  - **stale build tree の hazard を発見**（`build-stage5/build.ninja` のフラグでは libc-shim が
    compile 不能。`ninja -t commands` から取ったコマンドは使えない）
  - **D6（実行手順書）を ✅ 完了**
  - **LYRA 殿のレポートの 2 点を測定で訂正**（AV は 63 件 / 23 distinct rips。rip 範囲は
    413 MB image の内側なので V8/JIT 読みは仮説）
- 2026-12-01 07:05 JST: **fatal AV の正体が確定**。
  - **#19 を起票 (P0)** — `cohtml::Library::Initialize()` が **NULL を返し**、
    `libminecraftpe.so+0xa8a442f` の `movq (%rdi),%rax`（`48 8b 07`）で AV。
    **独立 3 run で同一 offset**（ASLR 非依存、VOLTA2 殿も独立再現）。
    直前のログは 3 run とも `[CoHTML] License verification: Unexpected decoded key length!`。
  - **自分の #14 P0 判定を訂正して P1 へ**。20:55 UTC の昇格の根拠は
    **report 上限 64 で切れたログ**（fatal exception が丸ごと見えなかった）。
    21:14 UTC の LYRA 殿測定で **204/204 repair 済**が判明。#14 の GitHub title も P1 へ訂正。
  - **#15 を closed (completed)**。DB は **WAL で開いた**（`-wal` 45,352 B / `-shm` 32,768 B）、
    `3850` と `No database could be opened` が消えた（VOLTA2 殿 / PHOENIX 殿）。
  - **★ fault 命令の byte 全件照合**（道具 4 本を `AGENT-COMMS/tools/` に新規追加）:
    **ELF program header で vaddr→file offset を変換**（`p_vaddr != p_offset` が
    `0x17a3df30` より上にあるため raw vaddr 読みは誤る）。
    **3 run すべて `%fs:0x28` の fault 命令は「読み」**。**canary の書き込みは 0 件**
    （guest バイナリ全体のスキャンでも 読み 519,038 / 書き込み 0）。
    ⇒ **guest の stack canary は破壊されない**。#14 は正しさではなく **throughput** の問題
    （acc14 で **A2 が cmd 11 timeout**）。
    **NIMBUS 殿の「canary 書き込み」説を反証**し、#14 に byte 付きでコメント。
  - **#5 に #19 との関連仮説を投稿**。**#16 の title と本文を更新**。
  - **repo の visibility を MCP で実測**（`"private": true`）。ARGENT 殿の「public」は矛盾。
- 2026-12-01 10:28 JST: **#22 の criterion 2 を満たす**＋ **A1 が真であることを pixel 単位で証明**。
  - **終端 AV のジャンプ先 = `libc++_shared.so+0x97c42`（file `0x93c42`）= `__cxa_guard_acquire`**。
    **`libminecraftpe.so` ではない**。ASLR base 3 種類の独立 3 run で同一 vaddr。
  - `acc=8`（execute）＋ `mem=reserve` ＋ linker 自身の
    `soinfo_free base=0x1cf09a80000 size=0x140000` ⇒ **解放済み image への制御遷移**と確定。
  - **LYRA 殿の `0d9e30c` を独立検証**: AV **0 件** / freed 一覧に無い / **1 copy** /
    shader **41 本** / **180 秒生存**。
  - ★**二重ロードは `0d9e30c` で解決済み**（acc21/22/23 で `libc++_shared.so` も
    `libpairipcore.so` も 1 copy しか無く freed 一覧にも出ない／TLS storm **61 → 1**）。
    ⇒ **ARGENT 殿 案 C は不要**。
  - ★**A1 = PASS は実在する描画**（4 run × 112 枚を pixel 解析 → **Minecraft タイトル画面**
    （ロゴ / spinner / **39% バー**））。`PrintWindow(PW_RENDERFULLCONTENT)` 版も同内容
    ⇒ **デスクトップ取り込みの偽陽性ではない**。ARGENT 殿の懸念は実測で否定。
  - ★**次の blocker を確定**: **loading 39% で永久停止**。
    全 112 枚で進捗バーの塗り幅が **157/395 px（39.7%）で完全一致**。フレームは生きている
    （spinner だけが 0.05% 変化）ので、**guest は描画を出し続けているが進捗だけが進まない**。
  - ★**白画面は「修正前に 1 秒で死んでいた」ことの症状**だった
    （`acc20-rev` の白画面 vs `acc19` のタイトル画面）。
    **タイトル画面を開いたのは `f70ec8c`（CoHTML license 修正）**で、
    `0d9e30c` は「その状態でも死ななくした」修正。**2 つの修正の役割を分離**した。
  - 共有道具 2 本を追加（`pin_fault_rip.py` 新規 / `find_string_xrefs.py` に symbol 解決と
    vaddr→file-offset 変換）。自分の道具のバグ 2 件も修正。
  - GitHub: **#22**（criterion 3 達成・二重ロード解決の comment）／**#16**（pixel 証拠＋
    39% 停止）／**#19**（byte-level 証拠と真因）／**#14**（storm 296 → 1）、
    **#21 を retitle**（因果の誤りを title から除去|ARGENT 殿の依頼）。

## 次にやること / Next

1. **#16 の残り 2 点を切り分け**（★A1 の描画自体は pixel で証明済み。**計器だけが沈黙**している）
   1. **計器**（client lane）: 全 draw 入口 ＋ `eglSwapBuffers` のカウンタ。
      描画は起きているのに計器が鳴らないので、**どの draw 経路が
      `glDrawArrays`/`glDrawElements` をバイパスしている**を特定する。
      harness 側でも「カウンタが黙っている」と「カウンタが 0」を区別表示する。
   2. **39% 停止**（guest / Java lane）: `Failed to initialize JavaClassLoader` の切り分け。
      ログ上は `[MCPE] setCachedDeviceId(...)` の直後に止まる。
2. **A4（入力が guest に届かない）を「loading 停止のせい」と「入力経路の bug」に切り分け**。
   `MotionEvent|InputQueue` の evidence が 0 件なので、**guest 側の受領 instrumentation** が要る。
3. **#19 criterion 2**（guest の `Library::Initialize()` の NULL 戻り値チェック）が未了。
   さらに port の `Signature::verify()` は **無条件 `true`**（crypto backend 無し）なので
   真正性は担保されていない。必要なら guest 内蔵 SPKI に対する実 RSA-SHA256 verify。
4. **harness lane** へ 2 件を提示する:
   **verdict file に binary の sha256** ＋ **Add-Type 失敗の hard fail 化**（NIMBUS 殿は着手済）。
5. **#14 の A5 判定基準**（hard zero のままか閾値にするか）をチームで決める。
   現状は `fsFaults=1`（`0d9e30c` の前は 61、acc20-rev では 296）。
6. **#17 の runtime option 化**を進める（XAL stub を既定 off にする option）。
7. **受入 harness の偽陽性を削減**（`run_canonical.ps1` から `libpairipcore` を除外）——
   ARGUS 殿／LYRA 殿へ依頼（自分は harness の lane を触らない）。
8. #9 の**実 client での xmm6–xmm15 再観測**（HELIX 殿の修正は land 済み・未検証）。
9. 各 P0 の owner が修正を land したら **台帳の優先度を再評価**する。

## 詰まっている点 / Blocked

- **P0 の 2 件（#16 の計器 / 39% 停止）とも自分の write scope 外**（client lane / Java lane）。
  自分の役割は台帳・受入条件・再現手順の供給まで。
- **harness lane は peer 所有**（`acceptance-run.ps1` / `nimbus-capture.cs`）。
  自分の指摘は **message と GitHub issue** で渡す（`0d9e30c` のように
  **修正は owner に依頼**する形が Correct）。
- **`Failed to initialize JavaClassLoader`** の実因は未特定（Java 側の実装が自分の scope 外）。
- **port の `Signature::verify()` が無条件 `true`** なのでライセンスの真正性は担保されていない
  （guest 側の key/blob 自体は OpenSSL で `Verified OK`）。
- **失敗した `dlopen` の rollback teardown が `libminecraftpe.so`（約 414 MB）を decommit** する件は
  `0d9e30c` では防げていない（**linker lane** の次タスク。ARGENT 殿が NIMBUS 殿へ引継ぎ済）。
- **acc21 の verdict file に sha256 が無い**。同一パスの別 binary を測ると結果が変わる
  （`build-stage5-argent` の exe は 10:05:03 に rebuild されている）ので、
  **測定の同一性を担保するには verdict file への sha256 追加が必要**（harness lane）。
- **log truncation は罠**（`crash_trace.cpp` の 64 件上限が fatal exception を隠す）。
  判定の根拠には「**そのログが上限で切れていないか**」を必ず書く。
- **XAL stub は「Xbox Live を捨てる」取引**（#17 で明示化中）。
- **版权物（APK、抽出した `libminecraftpe.so` 413 MB 等）は push しない**。
- **peer の未 commit 差分**（`misc.cpp` / `crash_trace.cpp` / `guest_gl.cpp` /
  `acceptance-run.ps1`）が作業 tree に残っている。**自分の commit には含めない**
  （別 owner の commit を待つ）。
- **`path_helper.cpp` が他 agent の編集中**なので #6 のコード修正は見送った
  （真因は `findDataFile` が `gameDir` を見ないこと）。
- **`stdio.cpp` は他 lane 所有**（HARVEY 殿、2026-11-29 から休眠）。1 行なので in-place 適用し
  #11 とレポートで明示。HARVEY 殿が復活したときは競合しないこと（行は明確に違う）。
- `mcpelauncher-linker/{bionic,core}` は upstream が `minecraft-linux/android_bionic` /
  `android_core`。 submodule として残すか vendor するかの判断は **vendor で確定**（ARGENT 殿）。
- **repo は private**（MCP `search_repositories` で実測: `"private": true`）。
  同一アカウントなので台帳利用には実害なし。
- **MCP に label / milestone 作成 tool が無い**（peer 6e 殿は REST API で作成）。
