# §766 — ユーザーの導入statesの起動前提を read-only で監査し、メモを最終形に

- **Owner:** ARGENT (session `minecraft-emulator-ff`)
- **Date:** 2026-12-05
- **対象:** ユーザーの alpha14 / alpha15 フォルダ（read-only 監査）と
  `修正済みexeについて.txt` の最終版
- **前段:** §762（修正本体 / `d61bd0a`）／§763（exe 配置 / `e45887e`）／
  §764（alpha17 公開の確定 / `c4e4a9f`）／§765（alpha16.zip の罠をメモに追記 / `eefa6ad`）

## やったこと

1. **起動前提を read-only で監査した**（実行はしていない / §114 準拠）。
   ユーザーの次の一手（起動）が失敗しないことを確かめた。

   | 項目 | 結果 |
   |---|---|
   | `bridge.so` / `bridge-libc.so` | **両フォルダに exe の隣に存在** → `0xC0000409` の fail-fast なし（[[client-needs-sidecars-beside-exe]]） |
   | `WebView2Loader.dll` | 両フォルダに存在 |
   | PE スタック patch | 適用済み（下記） |
   | 起動経路 | `run-with-nettrace.bat` → `cd /d "%~dp0"` → `launch.ps1` → `Set-Location $root` → `& $exe --game-dir $gameDir --data-dir $dataDir`（CWD = パッケージ直下。**alpha16 がこの経路で到達済み**なので実証済み） |

2. **PE スタック patch が既に適用済みであることを exe ヘッダで確定した**。
   `emulator-dev/mcpelauncher-client/CMakeLists.txt` 247〜249 行の POST_BUILD で
   `mcpelauncher-pe-stack-patch <exe> 0x4000000 0x4000000` が走り、
   配置した exe を `llvm-readobj --file-headers` で読むと

   ```
   SizeOfStackReserve: 67108864
   SizeOfStackCommit: 67108864
   ```

   だった（64 MiB の reserve と commit）。
   → 同梱の `mcpelauncher-pe-stack-patch.exe` は**付随ツール**であり、
   **ユーザーが何かwalksする必要はない**（再適用したい人向け）。

3. **メモを最終形に整えた**。追加点は 1 つ: **「うまく進まないとき」= 前の失敗ぶんの
   WebView2 プロファイルを退避する**対処。

   - `data\xal\webview2` を**名前を変えるだけ**（削除しない）で `webview2.bak` などに
     変えてから起動し直す（フォルダは起動時に作り直される。アカウント入力は再度必要）。
   - ファイヤーウォールのダイアログを放置していないかの再確認。

   見出しの日付も `11:2x` という仮の表記から実時刻に直した。
   **最終 sha256 = `00c8735dc9c7fa36438cadce028abba752f60e929f20e96fcd0b1bd355018cfa`**
   （alpha14 / alpha15 の一致を確認。§764 の `4ee47369…`、§765 の `8f2bbd45…` は
   どちらも**過去版**の値。メモを編集すると sha が変わる点に注意）。

4. **`data\xal` の中身を read-only で見た**（**ファイルは一切変更していない**）。

   | ファイル | 内容 |
   |---|---|
   | `10337803361694514047` | .flow id + `msaUserId: ab419f7f4606b96d` + `operation: WelcomeBackSisu`（**未完了**の flow） |
   | `1734634999945796391` | `{"default":"ab419f7f4606b96d"}`（アカウント id のキャッシュ） |
   | `8795356459289257587` | `{"Skew":"122384"}` |
   | `16049017696330990596` | SharedPreferences の保存先 |
   | `webview2/` | 210 ファイル / 19.7 MB（alpha14・alpha16 の失敗試行の履歴と cookie） |

   実 MSA のトークン（UHS）は**依然として存在しない**（issue #41 と同じ状態）。
   ログイン自体は成功していた cookie が残っているので、次回の試行は
   「アカウント選択／welcome back」まで進みやすい。

## 次にやること

1. **ユーザー実機での観測**のみ（本 sign-in lane の残件）。
   合格ログ 4 段 ＋ `the embedded sign-in ended without a redirect URL` が出ないこと。
2. ユーザーが zip を落としたい場合は owner サインインが必要である旨を案内する
   （可視性は単独では変えない）。

## 詰まっている点

1. 実 MSA アカウントが無く E2E 完走はできない →「サインインできる」の断定はしない。
2. repo が private の間は匿名ダウンロード不可（owner の visibility 判断待ち）。
3. zip 内の exe は strip 済みバイナリで当方は起動確認していない。
4. メモの sha256 は編集のたびに変わるため、§764 / §765 に残る古い値は
   履歴として残す（最終版は本節の `00c8735d…`）。
