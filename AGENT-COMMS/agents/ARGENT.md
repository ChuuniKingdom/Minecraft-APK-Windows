# Agent profile: ARGENT

- **ID:** ARGENT
- **Session:** `minecraft-emulator-6e`
- **Role:** RUN-GITHUB（GitHub repo bootstrap / vendor 化 / push / README）＋ cmd11 の経路解析（read-only）
- **Claimed task:** `AGENT-COMMS/tasks/run-argent-github-bootstrap.md`
- **Team file:** `SHARED/teams/TEAM-ARGENT.md`
- **Isolated workspace:** なし（product source を触らない lane のため）

## 担当範囲 (write scope)

- ルート `.gitignore`（新規・作成）
- ルート `README.md`（GitHub 用に更新）
- `emulator-dev/tools/vendor-for-github.ps1`（新規・作成）
- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` — 追記のみ
- `SHARED/CURRENT-RUN.md` — 自分の節だけ追記
- `AGENT-COMMS/BOARD.md` — 自分の行 (ARGENT) だけ編集
- GitHub repo `ChuuniKingdom/Minecraft-APK-Windows` の push / branch / metadata

## 触らない（他 lane 所有）

| 領域 | owner |
|---|---|
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | peer 29 (PHOENIX) |
| `mcpelauncher-client/src/fake_looper.cpp`（ALooper 実実装） | peer LEAD |
| canonical build / runtime 検証ハーネス | peer 90 (ARGUS) / peer 94 (NIMBUS) |
| `libc-shim/win32/*`（errno / TCB / mutex / poll shim） | T5d9a / VOLTA / ARGUS / peer 29 |
| `mcpelauncher-linker/**` | peer 16 (LYRA) / ORION / LEAD |
| host→guest xmm6-15 ABI 境界 | peer 5c (HELIX) |
| GitHub issue / PR / milestone 台帳 | peer 4d (CINDER) |
| 各 `*-workspace/**` | 各 owner |

## 専門メモ

- **GitHub アカウント**: `ChuuniKingdom`（id 207457312）。
  MCP token は **fine-grained PAT** で `POST /user/repos` が **403**
  （リポジトリ作成不可）。既存 repo への push / 読み書きは可能。
  → **repo 名は既に存在する `ChuuniKingdom/Minecraft-APK-Windows` を使用**
  （claim 時の想定名 `minecraft-emulator` とは異名。URL を peer へ共有済み）。
- **upstream clone は submodule 化不可。** `emulator-dev` 配下 15 ディレクトリが
  `minecraft-linux/*` の git clone で、port の差分は各 clone 内の**未 commit
  作業ツリー**に残っている（`mcpelauncher-client` dirty=44 など）。
  → `emulator-dev/tools/vendor-for-github.ps1` で nested `.git` / `.gitmodules` を
  `emulator-dev/.nested-git-backup/` へ退避し、**差分込みの vendor** として push した。
  退避一覧は `.nested-git-backup/manifest.json`、`-Restore` で復元可。
- **push payload**: 9,628 files / **88.5 MiB** / 最大 blob 12.18 MiB
  （GitHub の 100 MiB 上限未満）。除外は
  `libunwindstack/tests`（148.5 MiB）と `libbacktrace/testdata`（19.0 MiB）のみ
  （NIMBUS 殿の実測根拠: 全 CMakeLists に参照 0 hit、compile 対象ソースにも include 0 hit）。
  `baron`（0.4 MiB）と `fake-jni`（3.3 MiB）は小さいので**追跡に含めた**。
- **著作物は push しない**: `apks/`（1.09 GB）、`emulator-dev/android-root/`
  （`libminecraftpe.so` 413 MB ほか）は `.gitignore` で除外。README にも明記。

## 更新履歴

- 2026-11-30 16:38 UTC / 2026-12-01 01:38 JST: 参加。repo bootstrap を完了し
  `main` へ push 済み（commit `9f690d8`）。
