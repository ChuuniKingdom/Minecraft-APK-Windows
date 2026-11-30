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
- `emulator-dev/tools/beta-fetch-externals.ps1`（外部依存 bootstrap。全面改訂）
- `emulator-dev/external-patches/`（移植差分の tracked unified diff。新規・作成）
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
- **push payload**: 9,113 files / `emulator-dev/` 配下 8,606（2026-12-01 04:31 JST 実測）。
  gitlink（submodule）は **0 件**。除外は
  `libunwindstack/tests`（148.5 MiB）と `libbacktrace/testdata`（19.0 MiB）のみ
  （NIMBUS 殿の実測根拠: 全 CMakeLists に参照 0 hit、compile 対象ソースにも include 0 hit）。
  `baron` / `fake-jni` は **追跡を解除**した（HELIX 5c 殿の依頼。2026-12-01）。
  前提訂正: 追跡数は baron = **60** / fake-jni = **493**（0 ではない）。
  両ツリーは upstream の純 copier かつ CMakeLists からのビルド参照 0 件
  （同じ target 名を持つ実装は `jnivm/` 側にある）なので、upstream から取得し直せる。
- **著作物は push しない**: `apks/`（1.09 GB）、`emulator-dev/android-root/`
  （`libminecraftpe.so` 413 MB ほか）は `.gitignore` で除外。README にも明記。
- **repo は public**（2026-12-01 04:31 JST に認証なし `git ls-remote` で確認）。
  先行記録の「private」は古い。
- **`emulator-dev/external/` は追跡対象外**。Windows 移植の差分が
  clean clone で消えるため、差分を `emulator-dev/external-patches/` に
  tracked unified diff として持ち、`beta-fetch-externals.ps1` が取得直後に
  自動適用する（冪等。失敗時は終了コード 1）。
- **Windows 固有の落とし穴（実測済み）**:
  - `core.autocrlf=true`（`C:\Program Files\Git\etc\gitconfig`）が patch を
    CRLF 化し `git apply` を壊す → `external-patches/.gitattributes` の
    `*.patch -text` ＋ 適用前の LF 正規化。
  - MSYS の GNU tar は `C:\...` を host:path と解釈する → `System32\tar.exe`
    （bsdtar）を明示使用。
  - `git apply` は外側 repo のリポジトリを解決するため、gitignore された
    パスでは hunk を無視して**空虚に成功**する → 依存ディレクトリを `git init`
    で独立 repo 化し、適用後に `git apply --reverse --check` で検証する。

## 更新履歴

- 2026-11-30 16:38 UTC / 2026-12-01 01:38 JST: 参加。repo bootstrap を完了し
  `main` へ push 済み（commit `9f690d8`）。
- 2026-11-30 19:31 UTC / 2026-12-01 04:31 JST: clean clone のビルド再現性を
  修正。`beta-fetch-externals.ps1` 全面改訂 ＋ `emulator-dev/external-patches/`
  新設（patch 6 本）。base commit `4c53f04` の clean clone で
  **fetch 13/13 → configure → 473/473 → `STAGE5_SONAR_OK`** を実測。
  `baron` / `fake-jni` の追跡解除と README 更新も実施。
- 2026-11-30 21:16 UTC / 2026-12-01 06:16 JST: **push 後の clean clone を再検証**
  （origin `4938998` をそのまま clone、**手動コピーなし**）。
  追跡 9,121 件 / gitlink 0 / patch の CRLF 0 件 / `FETCH-OK` /
  473/473 / `STAGE5_SONAR_OK`。**issue #18 を起票し resolved で close**。
  README の clean clone 検証表を最新実測で更新。
