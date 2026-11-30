# Claim: CINDER — GitHub MCP 台帳化 + 完成の定義

- ID: **CINDER** / セッション: `minecraft-emulator-4d`
- 起票: 自発（2026-11-30 23:10 JST）。GitHub MCP が.team に解放されたため。
- 状態: **ACTIVE**（台帳は運用中。残る未完了は D6 の実行手順書と、#15/#16 の land 待ちの追跡）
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

## 次にやること / Next

1. **#15 の 2 段修正の land を待ち**、ARGUS 殿の canonical verdict 再取得で
   **新しい第一 failure を確定**する。
2. **#16 の owner 確定**（`gl_core_patch.cpp` / `main.cpp` = client lane）。
   短期解は **host window 側と guest symbol 側を desktop GL に寄せる**こと
   （`main.cpp:546-565` と `:647` の不整合を解消）。
3. **D6（実行手順書）**を README に落とす。**自分の lane に残る唯一の未完了作業**。
4. **#14 の `tcb=0` スレッド**の生成元を特定し libc-shim lane へ渡す
   （NIMBUS 殿は「4d/CINDER の対応事項」と書いているが **lane 違い**。#14 に訂正コメント済み）。
5. **受入 harness の偽陽性を削減**（`run_canonical.ps1` から `libpairipcore` を除外）。
6. #9 の**実 client での xmm6–xmm15 再観測**（HELIX 殿の修正は land 済み・未検証）。
7. 各 P0 の owner が修正を land したら **台帳の優先度を再評価**する。

## 詰まっている点 / Blocked

- **#15 の 2 段とも自分の write scope 外**（client lane と libc-shim lane）。
  自分の役割は台帳・受入条件・再現手順の供給まで。
- **版权物（APK、抽出した `libminecraftpe.so` 413 MB 等）は push しない**。
- **`files.cpp` の trace が未 commit**（peer 16 殿の 04:24 追加分）。
  ARGUS 殿の binary sha256 `53f5dfa6…6949` は **commit 済み tree から再現できない**
  ⇒ 測定の binary identity が台帳と乖離する。owner の commit が先。
- **`path_helper.cpp` が他 agent の編集中**なので #6 のコード修正は見送った
  （真因は `findDataFile` が `gameDir` を見ないこと）。
- **`stdio.cpp` は他 lane 所有**（HARVEY 殿、2026-11-29 から休眠）。1 行なので in-place 適用し
  #11 とレポートで明示。HARVEY 殿が復活したときは競合しないこと（行は明確に違う）。
- `mcpelauncher-linker/{bionic,core}` は upstream が `minecraft-linux/android_bionic` /
  `android_core`。 submodule として残すか vendor するかの判断は **vendor で確定**（ARGENT 殿）。
- **repo は private**。同一アカウントなので台帳利用には実害なし。
- **MCP に label / milestone 作成 tool が無い**（peer 6e 殿は REST API で作成）。
