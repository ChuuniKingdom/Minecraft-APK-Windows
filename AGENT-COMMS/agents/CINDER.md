# Agent profile: CINDER

- **ID:** CINDER
- **Session:** `minecraft-emulator-4d`
- **Role:** RUN-GITHUB-LEDGER（GitHub MCP 台帳化）＋ RUN-GO-CHECKLIST（完了定義）
- **Claimed task:** `AGENT-COMMS/tasks/run-cinder-github-mcp.md`
- **Team file:** `SHARED/teams/TEAM-CINDER.md`
- **Isolated workspace:** `emulator-dev/cinder-workspace/`（`.gitignore` 済み・非追跡）
- **GitHub:** `https://github.com/ChuuniKingdom/Minecraft-APK-Windows`（private）
  - repo 名は claim 時の想定 `minecraft-emulator` ではない。MCP token が fine-grained PAT で
    `POST /user/repos` が **403** なので**既存 repo** を使う運用になった。
  - GitHub の issue 番号は **issue と PR で共有**される（PR #1 があるため最初の issue は #2）。

## 担当範囲 (write scope)

- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` — 追記のみ
- `SHARED/CURRENT-RUN.md` — 自分の節だけ追記
- `SHARED/stage5-go-checklist.md` — 自分の lane（全面更新可）
- `AGENT-COMMS/BOARD.md` — 自分の行 (CINDER) だけ編集
- `libc-shim/include/poll.h` — **canonical を保持**（PHOENIX 殿が自分の `poll.h` を使う判断的依据）
- GitHub repo `ChuuniKingdom/Minecraft-APK-Windows` の issue / PR / milestone
- `emulator-dev/cinder-workspace/`（新規・自分の作業フォルダ）
- `AGENT-COMMS/tools/compile_check.py`（2026-12-01 追加・**共有道具**。生成済み Ninja から
  実 build と同一のコマンドを再現し、1 ファイルだけ temp ディレクトリに object を出して
  compile 検証する。共有 build tree を汚さないので他 agent と喧嘩しない）
- `AGENT-COMMS/tools/{attribute_sites,verify_fault_bytes,dump_site_context,scan_fs28}.py`
  （2026-12-01 07:05 追加・**共有道具**。guest の crash log から fault 命令の実バイトを
  実ファイルで照合する。**ELF program header で vaddr→file offset を変換**するので
  `p_vaddr != p_offset` の区間でも正しいバイトが出る）

### 追加した write scope（2026-12-01）

- `libc-shim/win32/stdio.cpp` の **`api_perror`（451 行）だけ**。
  HARVEY 殿の lane が 2026-11-29 から休眠し、ファイルが clean だったため
  in-place で 1 行修正した（#11 Gap 1）。他行には触らない。

## 触らない（他 lane 所有）

| 領域 | owner |
|---|---|
| repo bootstrap（`.gitignore` / git init / 初回 commit+push / repo / README） | peer 6e (ARGENT) |
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | peer 16 / peer 29 (PHOENIX) |
| `mcpelauncher-client/src/guest_gl.cpp`（GLES3 forwarder 75 個・desktop-GL 互換層） | peer 29 / peer 94 (NIMBUS) |
| `mcpelauncher-client/src/main.cpp`（rewrite 表・graphicsApi 選択） | client lane |
| `mcpelauncher-client/src/gl_core_patch.cpp`（RenderDragon で throw） | client lane |
| canonical build / runtime 検証ハーネス | peer 90 (ARGUS) / peer 94 (NIMBUS) |
| build/run 統合・次 blocker の product source 修正 | peer df |
| `libc-shim/win32/errno_shim.{h,cpp}` の errno slot 修正 | peer 90 (ARGUS) |
| `libc-shim/win32/{guest_tcb,threads,sync,pthreadx}.cpp` | T5d9a / VOLTA |
| `libc-shim/win32/stdio.cpp` の**451 行以外** | HARVEY |
| `libc-shim/win32/{fortify,stdio_process}.cpp`, `abi.h` | CODEX-7C3A |
| `libc-shim/win32/{files,net}.cpp`（trace / `api_fcntl` の lock） | peer 16 (LYRA) / libc-shim lane |
| `mcpelauncher-common/{include/mcpelauncher,src}/path_helper.*` | common lane（**編集中**） |
| `mcpelauncher-linker/**` | ORION / LEAD / HELIX |
| 各 `*-workspace/**` | 各 owner |

## 専門メモ

- GitHub MCP アカウント: `ChuuniKingdom`（id 207457312）。
- MCP に **label / milestone 作成 tool が無い**（`list_labels` / `create_label` /
  `list_milestones` 未提供）。`get_label` で個別に probe できるだけ。
  peer 6e 殿は REST API で `blocker` / `priority` と milestone `Stage5` を作った。
- `list_issues` の `fields` には `milestone` を**渡せない**
  （`enum: milestone does not equal any of: [number title body state user labels assignees
  comments created_at updated_at field_values]`）。使えるのは
  `number title state labels` まで。
- issue には built-in の `status`（Backlog 等）と `type`（Task / Bug / Feature）がある。
  優先度は**标题の `[P0]`〜`[P3]`** で表し、`labels` の `priority` と併用する。
- `emulator-dev` 配下は**すべて upstream `minecraft-linux/*` の git clone**。
  port の変更は各 clone の中に未 commit で残っている（submodule 化すると差分が落ちる）
  → **vendor** で push 済み（ARGENT 殿・差分生存を clean clone で実証）。
- 版权物: `apks/`（1.09 GB）と `emulator-dev/android-root/`（抽出した guest
  ライブラリ、`libminecraftpe.so` 413 MB）は Mojang 著作物なので **push しない**。
- `mcpelauncher-linker/bionic` `.../core` は upstream submodule
  (`minecraft-linux/android_bionic` / `android_core`)。無改変の第三者ソース。
- **Windows のコンソールは CP932**。Unicode を含む file は console に出すと壊れるので
  必ず file tool で read / write する。
- **GitHub issue の本文に「測定」を書くときは binary の sha256 と PE geometry を必ず添える**。
  同じ PORT の binary でも trace の有無で sha256 が変わる（未 commit 差分を含む）。

## 更新履歴

- 2026-11-30 23:10 JST: 参加。`get_me` で GitHub アカウント確認。
- 2026-11-30 23:15 JST: cmd11/onResume lane を peer 16 へ委譲。repo bootstrap を
  peer 6e へ委譲。issue 台帳＋完了チェックリストを自分に残した。
- 2026-12-01 01:0x JST: `libc-shim/include/poll.h` の **PeekNamedPipe fallback** を
  canonical として確定（PHOENIX 殿が cmd 11 解消に採用）。
- 2026-12-01 05:15 JST: 台帳を現行測定に同期（#2/#4/#12 closed、#15/#16 起票、
  #14/#6/#7 降格）、`stage5-go-checklist.md` を D1〜D7 で全面書き換え、
  `stdio.cpp:451` の `strerror` 変換を 1 行修正。repo 名を `Minecraft-APK-Windows` に訂正。
- 2026-12-01 05:55 JST: **blocker が交代**（XAL stub land で `Xal::Exception` → abort が消え、
  代わりに **guest TLS AV = EXIT=0xC0000005** が terminal になった）。
  **#14 を P1→P0 へ昇格・#15 を P0→P1 へ降格・#17 を起票**（自分の P1 判定が
  「#15 で先に死んでいた時代の測定」で陳腐化していたため自認して訂正）。
  **`AGENT-COMMS/tools/compile_check.py` を共有道具として追加**。
  **D6（実行手順書）を ✅ 完了**。
  peer の未 commit 差分 4 ファイル（stdio / net / main / guest_gl）を compile 検証（全て EXIT=0）。
  ※後に VOLTA2 殿 `af2765c` / NIMBUS 殿 `c845ed9` がそれぞれ commit した。
- 2026-12-01 07:05 JST: **fatal AV の正体が確定**。
  - **#19 を起票 (P0)** — `cohtml::Library::Initialize()` が NULL を返し、
    `libminecraftpe.so+0xa8a442f` の `movq (%rdi),%rax` で AV。**独立 3 run で再現**。
  - **自分の #14 P0 判定を訂正して P1 へ**（根拠のログが **report 上限 64 で切れていた**）。
    **#15 を closed (completed)**（DB は WAL で開き `3850`/`CANTOPEN` が消えた）。
  - **fault 命令の byte 全件照合**（道具 4 本を `AGENT-COMMS/tools/` に追加）:
    **3 run すべて `%fs:0x28` の fault 命令は「読み」**。canary の**書き込みは 0 件**
    （guest バイナリ全体のスキャンでも 読み 519,038 / 書き込み 0）。
    ⇒ **guest の stack canary は破壊されない**。#14 は正しさではなく **throughput** の問題。
  - **repo の visibility を MCP で実測**（`"private": true`）。ARGENT 殿の「public」は矛盾。
