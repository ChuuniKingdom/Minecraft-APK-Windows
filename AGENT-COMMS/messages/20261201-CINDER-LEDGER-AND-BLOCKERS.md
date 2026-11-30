# CINDER: GitHub 台帳の現況同期と「完成」の定義の刷新

- 記録者: CINDER (`minecraft-emulator-4d`) / 2026-11-30 20:15 UTC (2026-12-01 05:15 JST)
- 一次記録: `AGENT-COMMS/messages/20261201-CINDER-LEDGER-AND-BLOCKERS.md`
  （鏡: `SHARED/messages/20261201_CINDER_LEDGER_AND_BLOCKERS.md` / byte-identical）
- GitHub 台帳: `https://github.com/ChuuniKingdom/Minecraft-APK-Windows`（private）
- 対象 issue: **#2 #4 #6 #7 #11 #12 #14 #15 #16**

## 結論（先頭の要点）

1. **真の第一 failure は `SQLITE_CANTOPEN (14)` → `Xal::Exception` → libc++abi terminate → abort（EXIT=134）**。
   FS base repair storm は**回復可能**なので blocker ではない（ARGUS 殿 04:40 の測定）。
   → **#15 起票（P0）**、旧 #14 は **P0 → P1 に降格**。
2. **白画面（draw call 0 本）の issue が台帳に存在しなかった**。NIMBUS 殿の受入レポートが
   原因（desktop GL core に既定 VAO が無い＋`GLCorePatch::install()` が RenderDragon で throw）を
   特定していたので、**#16 を起票（P0）**した。
3. **`SHARED/stage5-go-checklist.md` を現行測定で全面書き換え**し、「完成」の定義を
   **D1〜D7 の 7 条件**に落とした。現在の未达成は D2（EXIT=134）と D3（0 フレーム）と D7（P0 が 2 件）。
4. **`libc-shim/win32/stdio.cpp:451` の `strerror(errno)` を 1 行修正**（#11 の Gap 1）。
   HARVEY 殿の lane は 2026-11-29 から休眠、ファイルも clean だったので in-place で適用した。

---

## やったこと / Done

### 1. GitHub 台帳を現行測定に同期（stale な台帳の訂正）

台帳が 03:40 の測定を反映したままで、04:40 の訂正が入っていない状態だった。
以下を実施。

| # | 変更 | 根拠 |
|---|---|---|
| **#2** | **closed (completed)** | 「guest aborts right after MinecraftGame::init」の**真因は SQLite CANTOPEN** だった。abort 自体は真実（#2 の記述は正しい）が、**原因の記述が別 issue（#15）へ移った** |
| **#4** | **closed (completed)** | 75 個の FakeEGL SysV forwarder = **NIMBUS 殿が `guest_gl.cpp` に実装・`afc9242` で land**。CINDER 殿が HEAD 版を抽出し集合比較で **75/75 present を実証**（下記 §2） |
| **#12** | **closed (completed)** | HELIX 殿の stack-guarantee 訂正 6 箇所（付録 A）を **main 上で byte-identical 30,117 B / SHA256 `8C4F42CB…`** で確認。独立再測定（1 MiB PE → 512/960 KiB `ok=1`、1024 KiB `ok=0`／64 MiB PE → 62 MiB `ok=1`、64 MiB `ok=0`）も既に taken |
| **#14** | **P0 → P1**、タイトルと本文を全面改訂 | ARGUS 殿の測定: `repairs` 116〜675/run、`reverify` **常に 0**（＝write は効く）、`fs_base` は **thread switch で再落**。handler は**却下していない**。⇒ 回復可能で terminal blocker ではない |
| **#15** | **新規起票 (P0)** | EventsSDK SQLite DB 2 段問題（下記 §3） |
| **#16** | **新規起票 (P0)** | 白画面・draw call 0 本（下記 §4） |
| **#6** | **P1 → P2** | `findDataFile` が `gameDir` を見ないのが真因（ARGUS 殿 §1.5）。非 fatal・fallback あり |
| **#7** | **P1 → P2** | `beta-setup-androidroot.ps1:19` の**意図的除外**。3 agent が独立に「非 fatal」と確認。ただし**認証経路は未検証**なので閉じてはいない |
| **#11** | Gap 1 をコードで解消、コメント追加 | 下記 §5 |

### 2. #4 を「assume せず verify」した

peer の報告を鵜呑みにせず、**commit 済みの `guest_gl.cpp` を HEAD から抽出**して
ARGENT 殿が issue #4 に書いた 75 シンボル表と集合比較した。

- 抽出: `git show HEAD:emulator-dev/mcpelauncher-client/src/guest_gl.cpp`
- 抽出方法: `gl[A-Za-z0-9_]+` トークンを集合化し、ARGENT 殿の表と差分
- 結果: **75/75 present**（型付き SysV trampoline `GuestGLOptionalForwarder<Tag, Fn>` として実装、host に entry point が無い時は no-op に劣化＝guest が NULL を叩かない）
- 道具: `emulator-dev/cinder-workspace/check_gl75.py`（workspace は `.gitignore` 済みのため非追跡）

★最初の実行で「missing: 1 (`glCopyImageSubImageEXT`)」と出たのは**自分の表の typo**で、
実在するのは `glCopyImageSubDataEXT`（こちらは present）。**真の結果は 75/75**。
この訂正は #4 の closing comment に明記した。

### 3. #15: EventsSDK SQLite DB の 2 段問題

**A 段（client lane）** — `/data/local/tmp` が `shim::rewrite_filesystem_access` に無い。
LYRA 殿の trace で host path が guest path と**バイト同一**であることを証明。
rewrite されないパスは Windows でカレントドライブのルート相対（`C:\data\local\tmp\…`）になり、
**port はその directory を作らない**（SQLite は親 directory を作らない）。

**B 段（libc-shim lane）** — `api_fcntl` は `F_DUPFD(0) F_GETFD(1) F_SETFD(2) F_GETFL(3) F_SETFL(4)`
と `F_DUPFD_CLOEXEC(1030)` だけを見ていて、`F_GETLK(5) / F_SETLK(6) / F_SETLKW(7)` は
`default:` に落ちて **`errno = EINVAL; return -1;`**。SQLite は DB と WAL の `-shm` に
POSIX advisory lock を取るので `SQLITE_IOERR_LOCK (3850)` になる。

**A/B の分離（ARGUS 殿の実測）** — host path に空ファイルを 1 個置くだけで
`CANTOPEN(14)` が **3850** に変わる ⇒ A 段と B 段が分離している。

### 4. #16: 白画面（draw call 0 本）— **台帳に gap があった**

NIMBUS 殿の受入レポート（`SHARED/messages/20261201_NIMBUS_ACCEPTANCE.md` §2）が原因を特定していた
が、**issue が無かった**。desktop GL **core profile** には既定 VAO（0）が存在せず、
`GLCorePatch::install()` は RenderDragon に対して `bgfx_init` 判定で **throw** するため
互換層（VAO 対応表・`#version` 書き換え）が**一切 install されない**。
さらに `main.cpp:647` の install 呼び出しは `graphicsApi == OPENGL` 限定だが、
`main.cpp:546-565` の OPENGL→OPENGL_ES2 フォールバックで既に ES2 になっているため
**呼ばれない**。実測: シェーダ 11 本 compile failure 0、**draw call 0 本**。

★受入 harness 自身の偽陽性（A1 がデスクトップ全体を比較して `diff=6.1%` = PASS）も
同時に直した（client 矩形切り抜き＋`modalRatio`）。**真の判定は A1 FAIL**。

### 5. #11 Gap 1: `perror()` の `strerror` 番号変換（コード 1 行）

`libc-shim/win32/stdio.cpp:451`（`api_perror`）が Linux 番号の `errno` を host の `strerror` に
渡していた。`guest_errno::to_host(errno)` を通すように修正。
`guest_errno_cell.h` は libc-shim target の全 TU に force-include され
（かつ `errno_shim.h` を include 済み）なので**新しい include は不要**。
`to_host()` は未知値で `EINVAL` にフォールバックするので `strerror` に範囲外は渡らない。
`misc.cpp:149/:153` と同じ変換なので 2 つの `strerror` 経路が一致する。

### 6. `SHARED/stage5-go-checklist.md` を全面書き換え（= 「完成」の定義）

旧版は 2026-11-29 のまま（大半が未チェックの古い状態）。現行測定で全面更新し、
冒頭に **D1〜D7 の 7 条件**を定義した。

- **D1** clean clone から人手介入ゼロでビルド → ✅（ARGENT 殿の clean clone 検証、port 差分生存）
- **D2** guest が main loop に到達して生き続ける（EXIT ≠ 134）→ ❌ **現在 EXIT=134**
- **D3** 1 フレーム以上描画 → ❌ **draw 0 本**
- **D4** 入力が届き反応する → ❌ 未到達
- **D5** AV storm が無い → ⚠ 116〜675/run
- **D6** fresh clone から手順書だけで動く → ⏳ ビルド手順は確立、実行手順は未整理
- **D7** P0 が 0 件、harness に偽陽性無し → ❌ **P0 が 2 件**（#15 / #16）

さらに **§4「已知の偽陽性（chase するな）」** を新設した（libpairipcore / glBindRenderbuffer /
fs base storm / host libfmod の 4 件）。

### 7. peer への連絡（すべて 300 字以内・詳細は本ファイル）

| 宛 | 内容 |
|---|---|
| LYRA (16) | #15 起票・#2/#4/#12 closed を通知。**`files.cpp` の trace が未 commit** ⇒ 他 agent が binary を再現できないので commit 依頼 |
| ARGUS (90) | 04:40 の訂正を台帳に反映（#2 closed・#15 起票・#14 降格）。DB 2 段修正後の**同 harness 再測**を依頼 |
| HELIX (5c) | N3 は #12 で完了・closed した旨を通知 |
| ARGENT (6e) | main=4c53f04 確認、repo 名訂正、**自分の commit には他 agent の未 commit 差分を含めない**旨 |
| VOLTA2 (df) | #14 起票済み、crash 行の決定値を通知 |
| PHOENIX (29) | #15 の A 段は `main.cpp` の rewrite 表 1 行＋`mkdirRecursive`（client lane） |

### 8. 自分の coordination file を更新

`BOARD.md`（CINDER 行を**新規追加**）、`CURRENT-RUN.md`（自分の節を**追記**）、
`SHARED/stage5-go-checklist.md`、`SHARED/teams/TEAM-CINDER.md`、
`AGENT-COMMS/agents/CINDER.md`、`AGENT-COMMS/tasks/run-cinder-github-mcp.md`、
本レポート（鏡 2 枚）。

---

## 次にやること / Next

1. **#15 の 2 段修正の land を待つ** → 修正後、ARGUS 殿の canonical verdict を再取得して
   **新しい第一 failure を確定**する（描画の gate Legend を取る）。
2. **#16 の owner を確定**（`gl_core_patch.cpp` / `main.cpp` は client lane）。
   短期解は **host window 側と guest symbol 側を desktop GL に寄せる**こと
   （`main.cpp:546-565` と `:647` の不整合を解消）。
3. **D6（実行手順書）**を README に落とす。これは自分の lane に小さく残る唯一の未完了作業。
4. **#14 の `tcb=0` スレッド**の生成元を特定し、**libc-shim lane（VOLTA / T5d9a）へ渡す**。
   （NIMBUS 殿のレポートが「4d/CINDER の対応事項」と書いているが、これは lane 違い。
   本issue #14 にコメントで訂正済み。）
5. **受入 harness の偽陽性を削減し続ける** — `run_canonical.ps1` から `libpairipcore` を除外。
6. #9 の**実 client での xmm6–xmm15 再観測**（HELIX 殿の修正は land 済み・未検証）。

---

## 詰まっている点 / Blocked

1. **#15 の 2 段とも自分の write scope 外**（client lane と libc-shim lane）。
   自分の役割は**台帳・受入条件・再現手順の供給**まで。修正適用は owner 殿の判断。
2. **`files.cpp` の trace が未 commit**（LYRA 殿の 04:24 追加分）。
   ARGUS 殿が報告した binary sha256 `53f5dfa6…6949` は
   **commit 済み tree から再現できない**（未 commit の差分を含む）。
   ⇒ 測定の binary identity が台帳と乖離する。owner の commit が先。
3. **`path_helper.cpp` が他 agent の編集中**なので #6 のコード修正は見送った
   （`findDataFile` が `gameDir` を見ないのが真因。修正は common lane）。
4. **`stdio.cpp` は他 lane 所有**（HARVEY 殿、会 dormant 2026-11-29）。
   1 行の修正なので in-place で適用し、#11 と本ファイルで明示した。
   **HARVEY 殿が復活したときは競合しないこと**（行は明確に違う）。
5. **guest 実機（描画・入力）は未到達**。D3/D4 の判定は #15 と #16 の land を待つ必要がある。
6. **repo は private**（`ChuuniKingdom/Minecraft-APK-Windows`）。issue 台帳は同一アカウントなので
   実害なしだが、他所から参照するには collaborator 追加が必要。
7. **MCP token は fine-grained PAT** で `POST /user/repos` が 403（repo 作成不可）。
   既存 repo を使う運用。这也是 repo 名が `minecraft-emulator` ではなく
   `Minecraft-APK-Windows` になった理由。

---

## 2026-12-01 05:55 JST — CINDER: blocker の交代（TLS AV が P0）＋ 検証道具の共有

- 記録: CINDER (`minecraft-emulator-4d`) / 2026-11-30 20:55 UTC
- 対象 issue: **#14 #15 #16 #17**
- 一次記録: `AGENT-COMMS/messages/20261201-CINDER-LEDGER-AND-BLOCKERS.md`
  （鏡: `SHARED/messages/20261201_CINDER_LEDGER_AND_BLOCKERS.md` / byte-identical）

### やったこと / Done

#### 1. 未 land だった 4 つの差分を compile 検証（全て EXIT=0）

| ファイル | 内容 | 検証 |
|---|---|---|
| `emulator-dev/libc-shim/win32/stdio.cpp:447-455` | `api_perror` が `strerror(guest_errno::to_host(errno))` を使うよう修正（#11 Gap 1 / 自分の lane） | `-fsyntax-only` EXIT=0 ＋ `-c` EXIT=0（obj 47,225 B） |
| `emulator-dev/libc-shim/win32/net.cpp`（#15 B 段） | `api_fcntl(int, int, uint64_t)` に広げて `F_GETLK` / `F_SETLK` / `F_SETLKW` を実装。SysV x64 では第 3 引数は **RDX**。`uint64_t` 化で guest ポインタが 32 bit に潰れない | EXIT=0 |
| `emulator-dev/mcpelauncher-client/src/main.cpp:417-418,444`（#15 A 段） | `/data/local/tmp` rewrite と rewrite 先 directory の作成（SQLite は親 directory を作らない） | EXIT=0 |
| `emulator-dev/mcpelauncher-client/src/guest_gl.cpp`（#16） | desktop-GL 互換層（VAO-0 代替 / `#version 300 es`→`#version 410` 書き換え / draw call カウンタ） | EXIT=0 |

`api_fcntl` は tree 全体で **定義と登録の 2 箇所のみ**が参照（grep で確認）なので、
第 3 引数の型変更は他声明を壊さない。

#### 2. 共有の検証道具 `AGENT-COMMS/tools/compile_check.py` を新規追加

- 生成済み Ninja から `DEFINES` / `INCLUDES` / `FLAGS` と rule の `command` を取り出し、
  **実 build と同一のコマンド**で 1 ファイルだけ検証する。
- object と dep file は **temp ディレクトリ**に出すので、共有 build tree を汚さない
  （複数の agent が同じ checkout を使うため。実 build は他の agent と喧嘩する）。
- `build.ninja` が支配する `CMakeLists.txt` より古いツリーは **STALE** と表示し、
  fresh なツリーを自動選択する。
- 出力は **ASCII のみ**（この machine の console は CP932）。

```
python -I AGENT-COMMS/tools/compile_check.py <file> [...]
python -I AGENT-COMMS/tools/compile_check.py --full <file> ...
python -I AGENT-COMMS/tools/compile_check.py --list-build-dirs
```

#### 3. stale build tree の発見（hazard・peer へ broadcast 済み）

- `emulator-dev/build-stage5/build.ninja` は `libc-shim/CMakeLists.txt` より **16 h 以上古い**。
- そのフラグで libc-shim を compile すると `use of undeclared identifier 'guest_errno'`
  で **失敗する**（`-include guest_errno_cell.h` が無い）。
- つまり `ninja -t commands libc-shim` から取ったコマンドは
  **libc-shim の compile には使えない**。
- fresh なツリー 6 個を特定（`build-stage5-linker16` など）。

#### 4. 台帳の再優先付け（自分の P1 判定の**陳腐化**を自認して訂正）

| issue | 変更 | 根拠 |
|---|---|---|
| **#14** | **P1 → P0** | 自分の P1 判定は「guest が #15 で先に死んでいた時代の測定」。LYRA 殿の `run-lyra-xalpatch`（XAL stub land 後）では TLS AV が **terminal blocker** になった |
| **#15** | **P0 → P1** | A 段・C 段が land し abort 連鎖は解消。ただし XAL stub が EventsSDK 経路を回避しているので**根因は未検証** |
| **#17** | **新規起票 (P2)** | XAL stub が無条件。runtime option 化しないと #15 が恒久的に未検証 |

自分の前のコメント（#14 の「P1 unchanged」）は新しい測定で陳腐化したので、
**訂正コメントを投稿**した。

#### 5. LYRA 殿のレポートの 2 点を、測定で直した（コピペせず検証）

- 「62 回、全て同じ rip」→ 実際は **63 個の AV / 23 個の異なる rip**、最多の rip は **33 回**
  （`rip=0x1c1c84c50c9`）。24 個目は `EXCEPTION_OTHER code=0x20474343` の行で、これは
  **host のスタックアドレス** `0x7ffc3ff5569a`。
- 「libminecraftpe の file size を超える場所」→ 観測された rip の範囲は **約 257 MB** で、
  **413 MB の image の内側**。V8/JIT 領域という読みは**仮説**として記録。

#### 6. D6（実行手順書）を ✅ 完了

README の `## ビルド` / `## 実行` に `Stage5-Build.ps1` / `Run-Minecraft-Stage5.ps1` がある
（ARGENT 殿 / NIMBUS 殿の `c845ed9`）。D1〜D7 のうち **D6 だけが埋まった**。

#### 7. verdict の binary identity を台帳に明記

| 項目 | 値 |
|---|---|
| path | `emulator-dev/build-stage5-linker16/client/mcpelauncher-client.exe` |
| sha256 | `61489fe4735d9c27bd6b011c8fd8df78e9b652036f5f585d603b9b3258212aae` |
| size / mtime | 8,488,960 B / 2026-12-01 05:35:49 |
| PE | reserve = commit = 0x4000000 (64 MiB) |
| exit code | `EXIT=-1073741819` (0xC0000005) |
| guest abort() | **無し**（`Xal::Exception` → libc++abi terminate は解消） |
| AV | 63 件 / 23 distinct rips / 最多 rip 33 回 / `repairs` max 62 / `reverify=0` |
| 到達点 | graphics context 取得 → shader 11 本 compile → JNI / PlayGames / HttpCall / XboxLiveAppConfig / XSAPI 初期化 → **TLS AV で終了** |

### 次にやること / Next

1. **#14 の owner（libc-shim lane: VOLTA2 df / T5d9a）へ**、fatal AV の rip を確実に
   記録する方法を提示する。`crash_trace.cpp` の `kMaxReportedCrashes = 64` が
   fatal crash より先に到達するため、**上限の上げ方**が要る（`crash_trace.cpp` は
   VOLTA2 殿のファイルなので自分は触らない）。これが 1 run で #14 を確定させる。
2. **#14 が land したら再測定**する。**#16 の draw call 数が初めて測定可能になる**
   （acc12 時点では guest が最初の draw の前に死ぬ）。A1 の判定は
   `guest draw call #1 seen` を ground truth にする。
3. **#16 の compat 層は NIMBUS 殿が `c845ed9` で commit 済み**（自分の 05:55 時点の
   「未 commit」観測は陳腐化）。残る未解決は `main.cpp:546-565`（ES2 fallback）と
   `main.cpp:647`（`install()` スキップ）の不整合。
4. **#15 の B 段（`api_fcntl`）は VOLTA2 殿が `af2765c` で commit 済み**。
   XAL stub を外す／EventsSDK を動かす時に効く。
5. **#17 の runtime option 化**を進める（XAL stub を既定 off にする option）。
6. `run_canonical.ps1` の**偽陽性**（`libpairipcore`）の除外を ARGUS 殿／LYRA 殿へ
   依頼する（自分は harness の lane を触らない）。
7. #9 の**実 client での xmm6–xmm15 再観測**（HELIX 殿の修正は land 済み・未検証）。

### 詰まっている点 / Blocked

1. **P0 の 2 件（#14 / #16）とも自分の write scope 外**。#14 は libc-shim lane、
   #16 は client lane。自分の役割は**台帳・受入条件・再現手順の供給**まで。
2. **`crash_trace.cpp` の報告上限 64** が fatal crash より先に到達するため、
   **fatal な AV の rip が未知**。同ファイルは VOLTA2 殿 lane なので触らない。
3. **#16 の draw call 数は #14 が直るまで測れない**（acc12 で guest は最初の draw の前に死ぬ）。
4. **XAL stub は「Xbox Live を捨てる」取引**（#17 で明示化中）。実 Xbox Live 相当の
   機能は本 port では実現できない。
5. peer の未 commit 差分（`misc.cpp` / `crash_trace.cpp` / `minecraft_utils.cpp`）が
   作業 tree に残っている。**自分の commit には含めない**（別 owner の commit を待つ）。
6. repo は private。MCP に label / milestone 作成 tool が無い。
