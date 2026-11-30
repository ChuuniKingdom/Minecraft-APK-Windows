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
| activity 起動（`APP_CMD_RESUME` = cmd 11） | ✅ **解決** — 2026-12-01 01:24 JST 以降、3 回の独立実測で timeout 不在 |
| guest 描画 (1 frame) | ❌ **現 blocker** — host window は生成される（GLFW 736x519 / title `M`）が `glSwap` が無く 1 frame も描画されない |
| guest 入力 | ❌ 未到達（描画 blockage の下流） |

### cmd 11 の解決について

`android_app_set_activity_state timed out waiting for cmd 11` は
`libc-shim/include/poll.h` の **PeekNamedPipe fallback** で解消されました。
`native_app_glue` は app thread の待っている pipe を POSIX `poll()` で監視しますが、
Windows の named pipe は `poll()` では通知されないため poll が永久に返らない
= cmd が配送されない、という構造でした。

実測（すべて cmd 11 timeout が**不在**）:

- `emulator-dev/phoenix-workspace/cmd11/fix1.verdict.txt` (2026-11-30 16:24 UTC)
- `emulator-dev/phoenix-workspace/cmd11/fix2.verdict.txt` (2026-11-30 16:56 UTC)
- `emulator-dev/nimbus-workspace/acc-nimbus-acc2.verdict.txt` (2026-11-30 16:31 UTC)

### 次の blocker

描画の前に **guest GL/GLES3 の SysV forwarder が不足**しています。実行ログには
`[FakeEGL] No SysV forwarder for guest GL symbol ...` が連なり、
desktop-GL 3.x / ES 3.x 系（`glBindVertexArray` / `glGenVertexArrays` /
`glDispatchCompute` / `glBlendEquationi` など）が橋渡しされていません。
欠落シンボルは重複を除いて **75 個**（実行ログから実測）。

NIMBUS の受入判定でも **A1「guest が 1 frame 描画した」= FAIL**
（`maxDiff=0%` / `glSwapLog=False`）です。プロセスは `exit 134` で終了します。

**abort の直接原因（PHOENIX の逆アセンブルで特定）**:
backtrace `#1` = `libc++_shared.so + 0x98d06` = **libc++abi の terminate handler**
（`android_set_abort_message` → `openlog("libc++abi")` → `syslog` → `abort`）。
つまり guest は **未捕捉 C++ 例外 → `std::terminate` → `abort()`** で落ちています。

**ABI 境界が罠**:

- Android x86_64 guest は SysV ABI（整数は RDI/RSI/RDX/RCX/R8/R9）
- host は Win64（RCX/RDX/R8/R9）

整数引数が 5 個以上の関数ではスタック配置まで異なるため、host の生ポインタを
そのまま渡すことはできません。型付き forwarder
（`MCPE_CLIENT_GUEST_ABI` = `__attribute__((sysv_abi))`）が要ります。

**もう一つの制約**: host context は desktop GL **3.2 core** 固定
（`emulator-dev/game-window/src/window_glfw.cpp`）です。75 個のうち
`glTexStorage2D`（GL 4.2）/ `glDispatchCompute`（GL 4.3）/ sampler objects（GL 3.3）等は
GL 3.2 には無いため、driver 拡張または context version の رفعが別途必要です。

進捗の一次情報は [`SHARED/CURRENT-RUN.md`](SHARED/CURRENT-RUN.md)、
各 blocker の担当と証拠パスは [`AGENT-COMMS/BOARD.md`](AGENT-COMMS/BOARD.md) に集約されています。

### GitHub リポジトリ

- **https://github.com/ChuuniKingdom/Minecraft-APK-Windows**（private）
- 調整記録は issue 台帳に集約: `#4`（GL forwarder / 現 blocker）、
  `#2`（guest abort の切り分け）、`#3`（cmd 11 / 解決済み）

**clean clone 検証済み**: 空ディレクトリへ `git clone` した状態で、
追跡ファイル **9,650 件**・**gitlink 0 件**・port の差分ファイル
（`libc-shim/win32/guest_tcb.cpp` / `guest_errno_cell.h` /
`mcpelauncher-linker/public_include/mcpelauncher/guest_sse_guard.h` /
`libc-shim/include/poll.h` の PeekNamedPipe fallback）がすべて揃っていることを確認済み。
除外対象（`apks/` / `emulator-dev/android-root/` / `emulator-dev/external/` /
build ツリー / `*-workspace/`）は clone に含まれません。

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
