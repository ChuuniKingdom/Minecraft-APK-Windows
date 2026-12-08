# 外部依存の port 差分（Windows 移植パッチ）

`emulator-dev/external/` は `.gitignore` で追跡対象外にしているため、upstream から
fetch しただけの素の依存からは **Windows 移植で加えた変更が消えてしまいます**。
その変更をここに unified diff として追跡し、
`emulator-dev/tools/beta-fetch-externals.ps1` が fetch 直後に適用します。

`emulator-dev/minecraft-linux/*` を submodule 化せず vendor で保持しているのと同じ
考え方です。差分を「追跡される場所」に置く、という点が本質です。

## パッチの一覧

| ファイル | upstream | pin | 移植で加えた変更 | なぜ必要か |
|---|---|---|---|---|
| `android-support-headers.patch` | `minecraft-linux/android-support-headers` | `6c4fe11` | `include/android/guest_abi.h` を新規追加し、コールバック typedef に `ANDROID_GUEST_ABI`（`__attribute__((sysv_abi))`）を付与 | guest (Android x86_64) は SysV ABI、host は Win64。関数ポインタ境界の ABI 宣言が無いと引数が別レジスタに渡る |
| `argparser.patch` | `minecraft-linux/mcpelauncher-archive` の `arg-parser` | `d5f6468` | `cmake_minimum_required` を `2.6...4.0.0` に、`std::bind` + テンプレート特殊化を lambda + `inline` 関数に、`std::vector` 対応を追加 | CMake 4.x は `2.6` を拒否する。`std::bind` を使う実装は MSVC (clang-cl 含む) でビルドできない |
| `axml-parser.patch` | `minecraft-linux/axml-parser` | `0e4d1f5` | `axml_parser_demo` ターゲットを `if(NOT WIN32)` で囲む | demo は `sys/mman.h` (POSIX) を使う。Windows でビルドが壊れる |
| `daemon-server-utils.patch` | `minecraft-linux/mcpelauncher-archive` の `daemon-utils` | `d5f6468` | Windows 向け小修正 | `MCPELAUNCHER_NO_DAEMON=OFF` にした場合に必要 |
| `filepicker.patch` | `minecraft-linux/mcpelauncher-archive` の `file-picker` | `d5f6468` | `WIN32` 用 backend を新規追加（`src/file_picker_win32.cpp` / `.h`：Common Item Dialog = `IFileOpenDialog` / `IFileSaveDialog`、COM が使えないスレッド用に `comdlg32` の `GetOpenFileNameW` / `GetSaveFileNameW` フォールバック）、`WIN32` では zenity backend を無効化、`setFileName()` の追加、`cmake_minimum_required` の更新 | zenity backend は `sys/wait.h` を使うため Windows でコンパイルできない。backend が無いと `FilePickerFactory::createFilePicker()` が throw して、ゲストの「PC からファイルを選ぶ」（カスタムスキン取り込み・ワールド/リソースパック取り込み）が常に「キャンセル」になる。`cmake_minimum_required(2.6)` は CMake 4.x で拒否される |
| `simpleipc.patch` | `minecraft-linux/mcpelauncher-archive` の `simple-ipc` | `d5f6468` | Windows 向け小修正 | `MCPELAUNCHER_NO_DAEMON=OFF` にした場合に必要 |

`glfw` / `imgui` / `sdl3` / `properties-parser` / `cll-telemetry` /
`msa-daemon-client` / `mcpelauncher-errorwindow` には移植差分が **無い** ので
パッチファイルがありません（`imgui` と `cll-telemetry` などの差分は行末
CRLF だけで、意味のある差分ではありません）。

`argparser` / `filepicker` / `simpleipc` / `daemon-server-utils` は
`github.com/minecraft-linux/<name>` として存在しません（404）。これらは
`github.com/minecraft-linux/mcpelauncher-archive`（元 submodule の凍結スナップ
ショット）内の該当ディレクトリから取得します。

## パッチの適用方法

`emulator-dev/tools/beta-fetch-externals.ps1` が自動で適用します。手動で
適用する場合は依存ディレクトリ内で:

```powershell
cd emulator-dev\external\argparser
git apply ..\..\external-patches\argparser.patch
```

すでに適用済みかどうかは逆方向のチェックで判定します。

```powershell
git apply --reverse --check ..\..\external-patches\argparser.patch
```

## パッチの作り直し

パッチは upstream の pin に対する差分です。upstream を更新して差分を取り直す
ときは、次の手順です（`$PG` は作業ディレクトリ）。

```powershell
# 1) 素の upstream を取得する
git clone https://github.com/minecraft-linux/android-support-headers.git $PG\base
git -C $PG\base checkout 6c4fe11f8a4adaa0260a62cd6d5ed80f603f2933

# 2) 移植済みのツリー（emulator-dev\external\<name>）から差分を取り出す
#    行末を LF にそろえてから比較する（patch は LF 前提で生成している）
cd $PG\base
git init -q .
git add -A
git -c user.email=gen@local -c user.name=gen commit -qm base
# ... emulator-dev\external\<name> の内容を上書きコピー ...
git add -A
git diff --cached > $PG\android-support-headers.patch
```

生成後、上述の「適用方法」の手順で検証してから commit してください。
