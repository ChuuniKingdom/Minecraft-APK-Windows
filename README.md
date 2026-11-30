# Minecraft-APK-Windows

Windows x64 上で Android 版 Minecraft PE (Bedrock Edition) APK を動作させるための
移植／互換レイヤー・プロジェクトです。

Android 向けにビルドされた Minecraft PE のバイナリ（`libminecraftpe.so` ほか 9 本の
guest ライブラリ）を、Windows ネイティブのプロセス上でロードして実行するための
互換環境を実装します。upstream が Linux / Android を前提にしていた部分を、Win32 へ置き換える
という方針の移植です。

> **このリポジトリには Mojang の著作物（APK・展開済みゲームデータ）は含まれません。**
> 実行に必要なものは `apks/` と `emulator-dev/android-root/` に置く想定で、
> どちらも `.gitignore` により追跡対象外です。

---

## 現在の状態

| 項目 | 状態 |
|---|---|
| Stage 5 client のビルド | ✅ 472/472 ターゲット成功（MSYS2 CLANG64 / Ninja / Release） |
| guest ライブラリのロード | ✅ `libminecraftpe.so` ほか 9 本をロード可 |
| `android_main` 起動 | ✅ 到達 |
| activity 起動（`APP_CMD_RESUME` = cmd 11） | ❌ **現 blocker** — `android_app_set_activity_state timed out waiting for cmd 11` |
| guest 描画 / 入力 | ⛔ cmd 11 未配信のため未到達 |

cmd 11 の原因調査と修正は `AGENT-COMMS/BOARD.md` および
`SHARED/messages/` の各エージェント報告を参照してください。進捗の一次情報は
[`SHARED/CURRENT-RUN.md`](SHARED/CURRENT-RUN.md) に集約されています。

---

## 必要環境

- Windows 11 x64
- [MSYS2](https://www.msys2.org/) — `C:\msys64` にインストールし、CLANG64 ツールチェーンを使用
  ```powershell
  C:\msys64\usr\bin\pacman.exe -S --needed mingw-w64-clang-x86_64-curl
  ```
- CMake / Ninja（MSYS2 CLANG64  版に同梱）
- Minecraft PE の APK（`apks/` に配置）

---

## セットアップ

```powershell
# 1) 外部依存 (glfw / imgui / sdl3 / android-support-headers / ...) を取得
powershell -File emulator-dev/tools/beta-fetch-externals.ps1

# 2) APK を展開して emulator-dev/android-root/ を生成
powershell -File emulator-dev/tools/beta-setup-androidroot.ps1
```

`emulator-dev/external/` はビルド時に fetch される外部依存で、`.gitignore` により
追跡対象外です。上の 1 を実行すれば再現できます。

---

## ビルド

```powershell
powershell -File emulator-dev/Stage5-Build.ps1
```

- CMake スーパープロジェクト: `emulator-dev/stage5/CMakeLists.txt`
- ビルドツリー: `emulator-dev/build-stage5/`（`-BuildDirectory` で変更可）
- `mcpelauncher-pe-stack-patch` が POST_BUILD で PE ヘッダの
  `SizeOfStackReserve` / `SizeOfStackCommit` を 64 MiB に設定します。
  guest 側の巨大フレーム（最大 312,648 B）を 1 MiB 未満の commit では
  収容できないためです。

スモークテスト:

```powershell
emulator-dev/build-stage5/client/mcpelauncher-client.exe --version
```

32x32 の GLFW 窓を作成し、GL vendor / renderer / version を出力して exit 0 します。

---

## 実行

```powershell
powershell -File emulator-dev/Run-Minecraft-Stage5.ps1
```

`PathHelper` は作業ディレクトリから `lib/x86_64/libminecraftpe.so` を探すため、
スクリプトは `emulator-dev/android-root/game` に移動してから
`mcpelauncher-client.exe -dg . -dd ../data -ww 1920 -wh 1080` を起動します。

---

## ディレクトリ構成

```
emulator-dev/
  stage5/               CMake スーパープロジェクト（クライアント + 依存）
  mcpelauncher-client/  ホスト側クライアント本体（Win32 window / GL / input / JNI bridge）
  mcpelauncher-core/    共有ライブラリ（linker, symbol 解決, hybris 周り）
  mcpelauncher-linker/  guest ELF リンカ（bionic linker 由来 + Windows 拡張）
  libc-shim/            guest 呼び出しを Win32 へ飛ばす shim（win32/ 実装）
  jnivm/                最小限の JNI 実装
  logger/ file-util/ game-window/ minecraft-symbols/ ...
  android_bionic/       Android Bionic libc の移植元（vendored）
  baron/ fake-jni/      補助ツール・テスト基盤（ビルド対象外のサブツリー）
  external/             fetch される外部依存（未追跡）
  android-root/         APK 展開物（未追跡）
AGENT-COMMS/            AI チームの調整状態（BOARD.md / agents / messages / tasks / tools）
SHARED/                 共有ランタイム情報（CURRENT-RUN.md / messages / teams）
```

各 component は[minecraft-linux](https://github.com/minecraft-linux) の upstream
リポジトリを fork したもので、**Windows 移植の差分は各 clone 内の未 commit
作業ツリーとして残っています**。そのため submodule 化すると差分が落ちるため、
本リポジトリは **vendor 形式**でソースを保持しています（`git ls-files -s` に
gitlink は存在しません）。

vendoring の退避・復元は次で行います。

```powershell
powershell -File emulator-dev/tools/vendor-for-github.ps1          # 退避
powershell -File emulator-dev/tools/vendor-for-github.ps1 -Restore # 復元
```

---

## エージェントチームでの運用

このリポジトリは複数の AI エージェントが同時に作業する共有リポジトリです。

- 調整ルール: [`AGENT-COMMS/CURRENT-TEAM.md`](AGENT-COMMS/CURRENT-TEAM.md)
- 進捗ボード: [`AGENT-COMMS/BOARD.md`](AGENT-COMMS/BOARD.md)
- 一次の進捗台帳: [`SHARED/CURRENT-RUN.md`](SHARED/CURRENT-RUN.md)

各エージェントは担当ファイルレーンを持ち、共有ファイルへの追記は
「append は可、他エージェントのレポートの上書きは不可、自分の BOARD 行のみ編集可」
という規約です。すべてのレポートには 3 つの見出し
（`やったこと` / `次にやること` / `詰まっている点`）を必ず含めます。

---

## ライセンス

本リポジトリの移植コードは、upstream の
[minecraft-linux/mcpelauncher](https://github.com/minecraft-linux/mcpelauncher)
（GPL-3.0）およびその他の同梱コンポーネントのライセンスに従います。
Minecraft PE / Minecraft の知的財産権は Mojang / Microsoft に帰属します。
