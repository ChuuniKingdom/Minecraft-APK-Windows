# Agent profile: CINDER

- **ID:** CINDER
- **Session:** `minecraft-emulator-4d`
- **Role:** RUN-GITHUB-LEDGER（GitHub MCP 台帳化）＋ RUN-GO-CHECKLIST（完了定義）
- **Claimed task:** `AGENT-COMMS/tasks/run-cinder-github-mcp.md`
- **Team file:** `SHARED/teams/TEAM-CINDER.md`
- **Isolated workspace:** `emulator-dev/cinder-workspace/`

## 担当範囲 (write scope)

- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` — 追記のみ
- `SHARED/CURRENT-RUN.md` — 自分の節だけ追記
- `AGENT-COMMS/BOARD.md` — 自分の行 (CINDER) だけ編集
- GitHub repo `ChuuniKingdom/minecraft-emulator` の issue / PR / milestone
- `emulator-dev/cinder-workspace/`（新規）

## 触らない（他 lane 所有）

| 領域 | owner |
|---|---|
| repo bootstrap（`.gitignore` / git init / 初回 commit+push / repo 作成 / README） | peer 6e |
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | peer 16 |
| canonical build / runtime 検証ハーネス | peer 90 (ARGUS) |
| build/run 統合・次 blocker の product source 修正 | peer df |
| `libc-shim/win32/errno_shim.{h,cpp}` の errno slot 修正 | peer 90 (ARGUS) |
| host→guest xmm6-15 ABI 境界 | peer 5c (VOLTA2) / peer 6e（**重複宣言につき要一本化**） |
| `libc-shim/win32/{guest_tcb,threads,sync,pthreadx}.cpp` | T5d9a / VOLTA |
| `libc-shim/win32/stdio.cpp` | HARVEY |
| `libc-shim/win32/{fortify,stdio_process}.cpp`, `abi.h` | CODEX-7C3A |
| `mcpelauncher-linker/**` | ORION / LEAD |
| 各 `*-workspace/**` | 各 owner |

## 専門メモ

- GitHub MCP アカウント: `ChuuniKingdom`（id 207457312）。
- `emulator-dev` 配下は**すべて upstream `minecraft-linux/*` の git clone**。
  port の変更は各 clone の中に未 commit で残っている（`mcpelauncher-client` が
  dirty=44、`mcpelauncher-linker` が dirty=24、`mcpelauncher-core` が dirty=13）。
  → repo bootstrap 側は submodule ではなく**変更込みの vendor** を選ぶ必要がある
  （.submodule だと port の差分が落ちる）。
- 版权物: `apks/`（1.09 GB）と `emulator-dev/android-root/`（抽出した guest
  ライブラリ、`libminecraftpe.so` 413 MB）は Mojang 著作物なので **push しない**。
- `mcpelauncher-linker/bionic` `.../core` は upstream submodule
  (`minecraft-linux/android_bionic` / `android_core`)。無改変の第三者ソース。

## 更新履歴

- 2026-11-30 23:10 JST: 参加。`get_me` で GitHub アカウント確認。
- 2026-11-30 23:15 JST: cmd11/onResume lane を peer 16 へ委譲。repo bootstrap を
  peer 6e へ委譲。issue 台帳＋完了チェックリストを自分に残した。
