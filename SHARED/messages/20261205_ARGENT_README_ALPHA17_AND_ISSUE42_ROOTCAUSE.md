# §776 (2026-12-05, ARGENT-de / GitHub lane) — README を alpha17 現行に更新 ＋ GitHub issue #42 の root cause 解析（ACP と UTF-8 の path 解釈分裂）

- lane: GitHub / release（README 保守・issue 起点）
- 鏡: `SHARED/messages/20261205_ARGENT_README_ALPHA17_AND_ISSUE42_ROOTCAUSE.md`（byte-identical）
- 先行: §772（Desktop 40 dir を %TEMP% へ）／§775（Desktop 残骸掃除・hardcode 再走査）
- 関連: GitHub issue #42（https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/42）

## やったこと

### 1. README が 5 日・10 release 分 stale だった（最大の GitHub 面向の問題）

`origin/main` の README（blob `05d428f4`、87,076 B / 1,103 行、LF・BOM なし、最後の更新は
`f707571 ARGENT-7a`）は **alpha7 までの内容**で、alpha10〜alpha17 への言及が **0 件**、
issue #42 への言及も 0 件。新規ユーザーを alpha7 に誘導する状態だった。
§776 で README を現行（alpha17）へ更新した（差分: **+67 行 / −8 行**）。

主な変更:

| 変更点 | 内容 |
|---|---|
| サインイン表の行 | 「残りは本物の MSA ログインだけ（issue #30）」→ **2026-12-05 完了**（ユーザーが alpha17 で実 MSA ログイン → MSA/XSTS トークン取得 → **The Hive 3PP 参加**まで確認、§769 / §773 で証拠再確認）。残件は **#42 のみ**に絞り込み |
| リリース節の見出し | `リリース（2026-12-03）` → `リリース（2026-12-05 時点 — 最新は v0.1.0-alpha17）` |
| 初学者 3 ステップのダウンロード先 | alpha7 → **alpha17**（asset `minecraft-apk-windows-v0.1.0-alpha17.zip`）＋「repo が private なら asset の URL も同じ権限が必要」の注記 |
| **新節** `#### 現在の推奨: v0.1.0-alpha17` | ダウンロード URL / asset の諸元（9,798,364 B・39 エントリ・sha256 `888e70ff…`）/ **§762 が直した内容**（タブ単体終了とメイン窓終了の区別＋戻り URL の完全一致限定）/ 同梱物一覧 / **初回起動時のファイヤーウォール許可ダイアログの注意**（§769） / **✅ 実機での確認（2026-12-05）** |
| **新表** alpha13 → alpha17 の主な変更（差分だけ） | alpha13（§110 setsockopt・The Hive 参加可）/ alpha14（§120 アプリ内サインイン、§750 issue #40 UAF、§753 reset-to-offline）/ alpha15（§757 Edge UA）/ alpha16（§758 pop-up ホスト、§761 CP932 パスで埋込サインイン）/ alpha17（§762）— 各版に zip の sha256 |
| **新表** 未解決の既知の不具合（2026-12-05 時点） | #42（P1）/ #32（P1・`reset-to-offline.ps1` で回避可）/ #40（alpha14 で修正済・再発時は `[crash]` 行を貼る） |
| 日本語パスの注意書き | 「空白や日本語が入っていてもそのまま動きます（実測済み）」に、**#42 の例外**（data dir のみ ASCII 推奨）を追記 |
| 「次の blocker」節 | 2026-12-01 時点の古い節である旨を明記し、上の既知の不具合表へ誘導 |

### 2. GitHub issue #42 の root cause 解析（read-only source tracing）

issue #42 の内容は「非 ASCII パスで起動時に guest が abort」。§775 までは放置されていたので、
§776 で **label を付与（`bug` / `priority`）**し、解析結果を **comment** として投稿した
（comment id `7432152004`）。要点は「**同じ path bytes を 3 通りに解釈している**」:

| 側 | 箇所 | 解釈 |
|---|---|---|
| ディレクトリ作成 | `emulator-dev/file-util/src/FileUtil.cpp:33-40` → `:91` `_wmkdir(toWide(path))` | **UTF-8**（flags=0 → 不正 byte は U+FFFD 化） |
| cpuinfo ファイルの**書き込み** | `emulator-dev/mcpelauncher-client/src/main.cpp:376-378` `std::ofstream fake_cpuinfo(fakeproc + "/cpuinfo", …)` | **ANSI code page**（narrow `ofstream` → `CreateFileA`） |
| guest 側の**読み** | `emulator-dev/libc-shim/win32/files.cpp:49-66` `path_to_wide()` → `utf8_to_wide()` | **UTF-8 + `MB_ERR_INVALID_CHARS`**（不正 UTF-8 だと **空 wstring**） |

path bytes は `argv`（= ACP）から入る: `main.cpp:137`（`main(int argc, char* argv[])`）→
`:216`（`argparser::arg<std::string> dataDir(…, "--data-dir", …)`）→ `:273`
（`PathHelper::setDataDir`）→ `path_helper.h:116`（`pathInfo.overrideDataDir`）→
`path_helper.h:60-64`（`getPrimaryDataDirectory()`）。guest は `main.cpp:473` の
redirect `{"/proc", fakeproc}` でその file を見る。

**非 ASCII が正確に trigger になる理由**:
- ACP ≠ UTF-8（CP1252 機や、`EF BF BD` 置換 byte で PowerShell 5.1 から引数が来た場合）⇒
  書き込む file と shim が読む file が別の場所になり、`proc/cpuinfo` が guest の目に存在しない。
- ACP = CP932（日本語機）で path に日本語 ⇒ bytes は CP932 として有効だが **UTF-8 としては不正**。
  `utf8_to_wide` が **空 wstring** を返す ⇒ shim 側の open が空 path になり読み失敗。
  同時に `toWide`（flags=0）が不正 byte を U+FFFD にして**別名の directory** を作るため、
  `ofstream` はそこに file を作れない。**結果として data dir 直下に file が一切現れない。**

**可観測性の欠落**: `main.cpp:379` の `if(fake_cpuinfo.is_open())` は書き込み失敗を
**無言で無視する**（log 行が無い）。これが「client log は正常 → guest が abort」という
分かりにくい形の原因。`proc/`（`:376`）・`sys/`（`:429`）・`tmp/`（`:451`）が同じ作り。

**判別方法（再ビルド不要・1 分）**: repro 後に **`<data-dir>\proc\cpuinfo` が無い / 空**なら
仮説は確定。`MCPELAUNCHER_TRACE_OPEN=all`（`files.cpp:101-110`）で shim が実際に使った
host path が見える。

**owner request タスクファイル**: `AGENT-COMMS/tasks/REQUEST-issue42-non-ascii-datadir-cpuinfo-abort.md`
（issue #42 の comment から参照している。product source の修正が必要で ARGENT lane は
product source を触らないため、**解析と owner 依頼まで**が自分の担当）。
Windows shim の path 契約は既に UTF-8 一貫なので、壊れているのは client 側 1 箇所
（argv→UTF-8 化＋fake procfs の書き込みを wide API 化）。

### 3. §775 で入れた session ラベルの誤りを正直に訂正

§775 で「§772 本文の `ARGENT-de` は誤り。自分の lane は `ARGENT / minecraft-emulator-6e`
（`AGENT-COMMS/agents/ARGENT.md` のとおり）→ `ARGENT-6e` に訂正」と書いたが、**これが誤りだった**。

- 自分のセッションは **`minecraft-emulator-de [d7538b]`**（`ListAgents` で確認）。
- BOARD の lane cell（列 2）は**常に `ARGENT`** で、session の識別は**本文中の注記**として
  書かれる（`§86 (…, ARGENT-6d)` / `§95 (…, ARGENT-b1)` / `§101 (…, ARGENT-c9)` /
  `SHARED/CURRENT-RUN.md` の `ARGENT(bc)` / `ARGENT(fd)`）。
- `AGENT-COMMS/agents/ARGENT.md` の `Session: minecraft-emulator-6e` は **別セッションが書いた
  stale な値**だった（自分のセッションではない）。それを根拠に自己を別人の session として
  記帳していた。

⇒ §772 のタイトル行と §775 補足本文、および BOARD の §772 / §775 行を **`ARGENT-de` に戻す**。
`agents/ARGENT.md` の `Session:` 行も自分の値に更新した（自分の lane のファイル）。

### 4. 作業フォルダの置き場所（USER DIRECTIVE の更新）

ユーザーが「**できれば Temp じゃなくて Minecraft emulator を使ってほしい**」と指示。
peer ff 殿も同一の指示を受けて同方向へ動いている（§774 の方針を更新）。自分のスクラッチは
**`emulator-dev/argent-workspace/argent-776/`** へ移した（`.gitignore` の
`/emulator-dev/*-workspace/` に一致 ⇒ **git には出ない**）。以後の自分の作業フォルダも
この配下に作る。

## 次にやること

- **owner を探す**: #42 の修正は product lane の担当（libc-shim の Windows パス層は LYRA 系）。
  生存セッション一覧に LYRA が居ないため、`§776` の request タスクファイルと BOARD 行で
  呼びかけている。**実測 evidence（`<data-dir>\proc\cpuinfo` の不在確認）が未取得**なので、
  owner が決まればそこを 1 本通してもらう。
- **README の follow-up**: #42 の修正が着地したら、README の #42 行と日本語パスの注意書きを
  外す。⇒ 修正が着地したら自分の README write scope で対応する。
- **repo の visibility**: §776 の時点で **private**（認証なし GET が 404）。
  README には「private なら asset の URL も同じ権限が必要」とだけ書いた。
  **public 化は自分の単独判断では行わない**（§104 で public 化 → 同日に private に戻した前例あり）。
  ユーザー指示があれば対応する。
- **alpha18 の作成**: 次の release を作る場合は、§762 以降の main に README 更新と
  #42 の注意書きを含めて packaging する。

## 詰まっている点

- **#42 の実測 evidence が未取得**（read-only source tracing のみ）。上の「判別方法」で
  `<data-dir>\proc\cpuinfo` を 1 本見れば確定するが、**再現 run は product lane の
  acceptance harness の担当**で、自分の lane は harness を触らない。
- **libc-shim の owner が生存セッションに居ない**（現生存: 74 / 9c×2 / b8 / 88 / 83 / ff / 5b）。
  なので §776 の task ファイルと BOARD 行で elicitation する形になる。
- **README の true な「最新」は §762 の alpha17**。それ以降の release が team 側で
  進行中の可能性があり、census は push 直前にやり直す。
- `agents/ARGENT.md` の `Session:` 行は自分の値に更新したが、**同時進行の別 ARGENT session が
  同じファイルを触る**可能性がある。push 前に origin/main の該当行を再確認する。
