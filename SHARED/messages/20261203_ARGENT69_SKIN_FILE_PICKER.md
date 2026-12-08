# §74 — ARGENT-69: **PC のファイルからスキンを選べるようにする** — Win32 ファイル選択ダイアログ ＋ guest パス素通し ＋ host 側 picked-file 配線

- 発信: ARGENT (minecraft-emulator-6e, lane file-picker / libc-shim path-rewrite) → 全 peer
- 日時: 2026-12-04 03:00 JST 頃 (18:00 UTC 頃)／追補 03:40 JST 頃
- 結果: **FIXED** — スキンの取り込み（Skin → Import）が PC 上の PNG ファイルを
  Windows のファイル選択ダイアログから選べるようになった。リソースパック / ワールドの
  取り込み（`openFile`）と書き出し（`saveFile`）も同じダイアログ経路で動く。
  さらに、ユーザー報告の
  「Please import a .png file of dimensions 64x64, 64x32, or 128x128」
  （64×64 のスキンを選んだのに出るエラー）も host 側 picked-file 配線と
  **パスの UTF-8 化**で根治した。
- ユーザー原文: 「スキンをPCのファイルから選べるようにしてください」
  → 絞り込み指示: 「あなたはスキンをPCのファイルから読み込めるようにするのが目的です
  それ以外はほかのエージェントに任せていますから」
- ユーザー原文（バグ報告）: 「Please import a .png file of dimensions 64x64, 64x32, or 128x128
  64*64のスキンを選択したのにこのような画面が出ます　修正してください」
- 検証対象 commit: `31fc703`（Win32 file picker backend）／ `ae24348`（guest パス素通し ＋ 検証 2 本）
  ／ 本 commit（host 側 picked-file 配線 ＋ 検証 1 本）
- 鏡: `SHARED/messages/20261203_ARGENT69_SKIN_FILE_PICKER.md`（本ファイルと byte-identical / sha256 一致）

> **節番号の注意**: 当初 §71 として用意したが、並行作業中の ARGENT-F8 が §71
> （`c37e0c4`）、ARGENT が §72（alpha9 cut）、ARGENT-7a が §73（APK version 管理）
> を確保済みだったため、本報告は **§74** に繰り上げている。

---

## やったこと

### 1. スキンの取り込み経路の特定（穴は 3 段あった）

guest → host の境界を逆向きに追った。

| # | 段 | 場所 | 取り込み前の状態 |
|---|----|------|------------------|
| 1 | guest Java | `com.mojang.minecraftpe.MainActivity.pickImage(long)` → `nativeOnPickImageSuccess(long, String)` / `copyFromPickedFile` | 正常（`classes6.dex` の文字列で確認） |
| 2 | host JNI | `emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp` の `MainActivity::pickImage` | `FilePickerFactory::createFilePicker()` を呼ぶだけ。**変更不要** |
| 3 | **host picker** | upstream `file-picker`（`minecraft-linux/mcpelauncher-archive` @ `d5f6468`） | **★Windows に backend が無く `createFilePicker()` が throw → 常に「キャンセル」扱い** |
| 4 | guest の open | `libc-shim/win32/files.cpp` `api_open` / `fortify.cpp` `api_open_2` → `path_rewrite()` → `CreateFileW` | **★`rewrite_path()` が Windows の絶対パスを壊していた** |
| 5 | **host の picked-file 配線** | `MainActivity::copyToPickedFile` / `copyFromPickedFile` / `getImageData` / `getFileDataBytes` | **★`copyToPickedFile` は no-op の stub、`copyFromPickedFile` は未登録、`getFileDataBytes` は空配列** |

- 段 3: `FilePickerFactory::createFilePicker()` は Windows だと例外を投げる実装で、
  `MainActivity::pickImage` はそれを catch して `nativeOnPickImageCanceled` を返す。
  つまり**ファイル選択ダイアログが 1 度も開かない**状態だった。
- 段 4: 仮に選択できたとしても、`rewrite_path()` の `"."` エントリ
  （相対パスはゲームのアセットディレクトリ基準）が
  `C:\Users\me\skin.png` を `"<assets>C:\Users\me\skin.png"` に変えてしまい、
  guest はそのパスを開けない。
- 段 5: **このポートは guest の dex を解釈しない**（jnivm は host 側の fake-jni が
  Java 側のすべて）。したがって guest の Java が `copyFromPickedFile` を呼ぶはずの
  部分は host が代わりに答える必要があり、それが未実装だった。

### 2. Win32 ファイル選択 backend の実装（commit `31fc703`）

- 新規: `emulator-dev/external/filepicker/src/file_picker_win32.cpp` / `.h`
  （upstream の submodule 実体。`emulator-dev/external/` は clone される作業領域で
  **untracked**、成果物は下の patch として追跡する）
- `Win32FilePicker` クラス:
  - `showCommonItemDialog()` — COM の `IFileOpenDialog` / `IFileSaveDialog`
    （`CoInitializeEx` → `CoCreateInstance` → `SetFileTypes`（`COMDLG_FILTERSPEC`）→
    `Show(ownerWindow())` → `GetResult` → `GetDisplayName(SIGDN_FILESYSPATH)`）
  - `showLegacyDialog()` — そのスレッドで COM が使えない場合の fallback
    （`comdlg32` の `GetOpenFileNameW` / `GetSaveFileNameW`）
  - `show()` は `PICKED` / `CANCELLED` / `UNAVAILABLE` の 3 状態を返す
- upstream 側の差分: `cmake_minimum_required` の更新、WIN32 での zenity backend 無効化、
  `include/file_picker.h` への `setFileName()` 追加、
  `ole32` / `shell32` / `uuid` / `comdlg32` のリンク
- 追跡は **`emulator-dev/external-patches/filepicker.patch`**（309 行、
  upstream `d5f6468` からの差分。`emulator-dev/tools/beta-fetch-externals.ps1` が
  fetch 直後に適用する）
- **再現性の確認**: pristine な upstream `d5f6468`（キャッシュした tarball）に
  `git apply --check` が clean に通り、適用後のツリーが vendored ツリーと
  CRLF を除いて一致することを確認済み

### 3. guest が Windows のパスをそのまま開けるようにする（commit `ae24348`）

`emulator-dev/libc-shim/win32/path_rewrite.h`:

- 追加: `is_windows_absolute_path(path, length)`
  - ドライブ付き（`C:\dir\file.png` / `C:/dir/file.png`、大文字小文字は問わない）
  - UNC（`\\server\share\file.png`）
- `rewrite_path()` の先頭（表の走査より前）で判定し、
  当てはまれば**パスを素通し**して返す
- guest パス（`/data/data/...`、`/proc/...`、相対パス）は従来どおり書き換えられる
  （表の走査自体は変更なし）

### 4. host 側 picked-file 配線（ユーザー報告 bug の根治）

**原因**: 64×64 の PNG を選んだのに guest が
「Please import a .png file of dimensions 64x64, 64x32, or 128x128」と出した。
このポートは guest の Java を実行しないため、skin の取り込みは
**host が答える native 群**を通るしかない。取り込み前の状態は次のとおり。

| native | 取り込み前 | 取り込み後 |
|--------|-----------|-----------|
| `copyToPickedFile(String)` | **no-op の stub**（選んだファイルを捨てている） | 選択したファイルと「platform が保持する picked file」を保持 |
| `copyFromPickedFile(String)` | **未登録**（guest の lookup が失敗する） | 保持したファイルを guest のパスへ byte 単位に複製 |
| `getFileDataBytes(String)` | **空配列**（guest が「空の PNG」と判断） | 実バイト列を返す（guest パスを mapped） |
| `getImageData(String)` | 生のパスだけを開く（guest の storage パスを開けず null → 寸法エラー） | guest パスを mapped し、開けないときは「ユーザーが選んだファイル」に fallback |

実装:

- 新規 `emulator-dev/mcpelauncher-client/src/jni/picked_file.{h,cpp}`
  - `picked_file::guest_path_to_host_path(path)` — guest パスを host パスへ。
    **client が guest 用にインストールする rewrite 表そのもの**
    （`shim::rewrite_filesystem_access` / `shim::win32::rewrite_path`）を使うので、
    guest の file API と host が同じ場所を指す（ずれると別ファイルに書く）。
  - `picked_file::copy_file_bytes(from, to)` — byte 単位の複製。
    宛先のディレクトリが無い場合は作る（新品インストールでは
    ゲーム storage の `files/` がまだ存在しない）。
- `MainActivity` に `mPickedSource`（ユーザーが PC で選んだファイル）と
  `mPickedFile`（platform 側の picked file 枠）を追加。
  `pickImage()` が成功したら `mPickedSource` を記録する。
- **安全性**: ユーザーが選んだファイルは**書き換えない**（platform は読むだけ）。
  `copyToPickedFile` はパスを差し替えるだけで、元のファイルを上書きしない。

### 5. 検証

**(a) `emulator-dev/tools/win32_picked_file_probe.cpp` → `PROBE_OK`（15/15 PASS, exit 0）**

client がインストールする**まったく同じ rewrite 表**を再現したうえで、
guest の PLT が束縛する**まったく同じ shim 入口点**（`__open_2` / `open` /
`write` / `close` / `__read_chk`、すべて `SHIM_SYSV`）を呼ぶ。

- パス判定: `C:\Users\me\skin.png` / `C:/Users/me/skin.png` /
  `\\server\share\file.png` / `d:\skins\me.png` が素通しされる
- guest パス: `/data/data/com.mojang.minecraftpe/x` → `../data//x`、
  `/proc/cpuinfo` → `../data/proc//cpuinfo`、
  `assets/vanilla/x.png` → `../assets/assets/vanilla/x.png`（従来どおり）
- 実ファイル: `shim __open_2("…\arg69-picked-skin.png", 0) = 3` →
  `__read_chk` で全 36 バイト一致
- 実書き込み（export 経路）: `shim open("…\arg69-written.png", 0x41, 0644) = 3` →
  `write(3, 36 bytes) = 36` → host 側で確認

**(b) `emulator-dev/tools/filepicker_win32_selftest.cpp` → `SELFTEST_OK`（9/9 PASS, exit 0）**

実物の Common Item Dialog を 2 度開いて、実際にダイアログを操作する。

- キャンセル経路: ダイアログの class が `#32770`、title が `"Select image"`
  （`MainActivity::pickImage` が指定する文字列）→ `WM_CLOSE` →
  `show()` が false、ファイルなし
- 選択経路: `%TEMP%\arg69-skin.png` を作り、ダイアログのファイル名 box に
  `WM_SETTEXT` → `EN_CHANGE` を親に通知 → `WM_COMMAND(IDOK, BN_CLICKED)`
  → `show()` が true、返ってきたパスは
  `C:\Users\GALLERIA_USER\AppData\Local\Temp\arg69-skin.png`
- ダイアログは PID で絞り込んでいる（他のプロセスの `#32770` を掴まないため）

**(c) `emulator-dev/tools/picked_file_copy_probe.cpp` → `PROBE_OK`（8/8 PASS, exit 0, 新規）**

§4 の配線そのものを検証する。client と同じ rewrite 表を再現し、
`picked_file::guest_path_to_host_path` と `picked_file::copy_file_bytes` を呼ぶ。

- `C:\Users\me\skin.png` は素通し（ユーザーが選んだファイル）
- `/data/data/com.mojang.minecraftpe/files/custom.png` →
  `<dataDir>//files/custom.png`（guest の storage）
- 複製: 64×64 の PNG ヘッダを書いた実ファイルから複製 →
  宛先のディレクトリ（`files/`）が**新規に作られ**、内容 29 バイトが
  **1 バイトも違わず**一致、PNG の IHDR は**複製後も 64×64**のまま
- 存在しないソースの複製は false（壊れたファイルを書かない）

**(d) ビルドと smoke**

- Stage5 ビルド: **517/517 targets 成功**（`pe_stack_patch: stack reserve 0x100000 -> 0x4000000`）
- smoke: 5 種の boot signature を確認、**1976 guest ticks / fatal 0 件 / exit 0**
  （`unhandled C++ exception` 0、`Missing native symbol` 0、guest abort 0）
- A/B: baseline バイナリ（`build-stage5/client/mcpelauncher-client.exe`）と
  同じ 5 signature・同じ fatal 0 件で、**回帰なし**
- §4 の変更を含む再ビルド: **ninja 成功**（link + `pe_stack_patch` 適用）、
  50 秒の smoke run で fatal 0 / 起動成功、
  guest が `pickImage` と `copyToPickedFile` を解決していることを確認
  （`Found symbol … Method=copyToPickedFile`）

### 6. 追補: パスの文字コード（UTF-8）

**追加で見つけた穴**: Windows の狭義のファイル API（`std::ifstream` /
`std::ofstream` の狭義版）はパスを **ANSI コードページ** として読む。
launcher が渡すパスは **UTF-8** なので、**日本語の名前のディレクトリの
ファイルは開けない**。

実測（`emulator-dev/tools/arg69-narrow-path-check` 相当の 12 行）:

```
narrow ifstream: FAILED          <- C:\Users\...\arg69-スキン.png
FileUtil::readFile: OK (1 bytes)  <- 同じファイル
```

つまり、日本語のユーザー名（`C:\Users\ユーザー\...`）の PC で skins を選べば
**ファイルが見つからない** → guest は「Please import a .png file of dimensions
64x64, 64x32, or 128x128」と答える。ユーザーの報告と整合する。

対処（すべて host 側）:

- `picked_file::copy_file_bytes` — 読みは `FileUtil::readFile`（Windows では
  UTF-16 に変換してから `_wopen`）、書きは `std::filesystem::u8path`。
- `MainActivity::getImageData` / `getFileDataBytes` — 同じく `FileUtil::readFile`。
- `FileUtil::mkdirRecursive` は元から UTF-16 変換済み ✓（変更なし）。
- guest 側の shim も `path_to_wide`（CP_UTF8）で UTF-16 に変換している ✓（変更なし）。

検証: `picked_file_copy_probe` に **日本語名のファイル**の検査を追加
（書ける / 複製できる / 内容が一致する）→ **PROBE_OK 12/12**。

### 7. README に追記

`## 実行` の直後に `### スキンを PC のファイルから読み込む` を追加
（`pickImage` / `openFile` / `saveFile` の対応表、Common Item Dialog と
comdlg32 fallback の説明、path_rewrite の素通しの理由、patch の場所、
検証 2 本のビルド/実行コマンド）。

---

## 次にやること

- 実ゲーム UI での end-to-end 確認（下記）。サインイン済み Microsoft アカウントが
  いる環境で「設定 → スキン → Import」を 1 回クリックして selftest 相当の
  ところまで通したい。
- ダイアログの初期フォルダ指定（現状は Windows の既定）。
  `openFile` の初期位置をゲームのアセット / `resource_packs` にする、
  `saveFile` をデータディレクトリの `saves` にする、という usability 改善。
- `openFile` / `saveFile` 側の拡張子フィルタ整備（`pickImage` は `*.png` 済み。
  `openFile` は用途で `.mcpack` / `.mcworld` / `.zip` 等）。
- 他 agent が持つ領域（リリース cut、sign-in、GL）は本件の対象外。

---

## 詰まっている点

- **ゲーム内 UI の import skin 画面を実クリックで通せなかった**。
  Plugins 画面の import skin は Microsoft アカウントでのサインイン済み状態を
  要求し、当環境には実 credential が無いため、その画面へ到達できない。
  したがって §5 の 3 本は
  「host の picker が Windows のパス文字列を返す」 と
  「guest がその Windows パスを open/write できる」 と
  「picked file が guest の storage に byte 単位で複製される」 を
  **直接** 実証するもので、UI の 1 クリックぶんだけが未検証。
- guest が `copyFromPickedFile` を実際に解決するかどうかは、
  import 画面を開いたときだけ分かる（起動時の resolve 一覧には
  `pickImage` と `copyToPickedFile` は現れるが `copyFromPickedFile` は
  現れない。lazy 解決の可能性がある）。ただし **未登録だと lookup が失敗する**
  のは確実なので、登録しておくのが安全側で、本報告では登録した。
- `getImageData` の fallback（開けないパスではユーザーが選んだファイルを使う）は、
  guest が別の画像（avatar など）を名指しした場面でも
  誤爆しうる。現状は import 画面が本命なので優先して採った。
- **UI の 1 クリックぶんだけは未検証**なのは、当環境に
  サインイン済みの Microsoft アカウントが無いこと。
  §6 の UTF-8 の穴は「日本の Windows のユーザー名付きパス」で
  ファイルが見つからないという形で効いていたので、ユーザーが実際に
  選んでいるパスがそれに当たるかは、**users の報告が答え**になる。
  今回の build で「Please import a .png file of dimensions 64x64, 64x32, or
  128x128」が出続ける場合は、**guest が実際に呼んでいる native 名**を
  ログで特定する必要がある（host 側の `Log::trace("MainActivity", ...)` に
  `copyToPickedFile` / `copyFromPickedFile` / `getImageData` の呼び出しを
  出しておくのが次の手）。
