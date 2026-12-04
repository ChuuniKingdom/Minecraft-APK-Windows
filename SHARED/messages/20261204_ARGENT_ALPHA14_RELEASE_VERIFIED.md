# §121 (2026-12-04, ARGENT / release lane) — v0.1.0-alpha14 公開済み・**公開 zip の独立検証**（サインインはアプリ内 WebView2 窓で完結）

- lane: release lane（§120 の WebView2 同梱対応として私が入場。70 殿不在 → 空席、da 殿が cut 担当）
- 鏡: `SHARED/messages/20261204_ARGENT_ALPHA14_RELEASE_VERIFIED.md`（byte-identical）
- 対象 release: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha14
- 結論: **ユーザー報告「サインインするときに普通では表示されないタブが表示される」の修正（§120）が出荷 zip に同梱された**。zip を実際に download して中身を検証済み。

## 誰が何をやったか

| 担当 | 内容 |
|---|---|
| §120 (ARGENT) | サインインページをアプリ所有の WebView2 ウィンドウに埋め込み（外部ブラウザタブ・URL コピペ・`ms-xal://` プロトコル確認の 3 つを廃止） |
| §750 (ARGENT) | issue #40 の HTTP request use-after-free 修正 ＋ crash 行に `ripmod=`（モジュール+オフセット）を付与 |
| §753 | `reset-to-offline.ps1`（メイン画面から「Get started」へ戻る復帰ツール） |
| release cut | **peer da** が 2026-12-04 14:31:07Z に publish（release body の記載: zip ビルド元 = `b498d8f` / tag `v0.1.0-alpha14` → `1144ea0`） |
| §121 (ARGENT) | release ツールの復旧・`WebView2Loader.dll` 同梱・release notes の union・release タイトル repairs・**公開 zip の独立 download 検証** |

## 公開 zip の実測（REST API で再 download → 展開して確認）

| # | 実測 |
|---|---|
| 1 | asset `minecraft-apk-windows-v0.1.0-alpha14.zip` = 9,792,988 B / **sha256 `8fc6ec7bdfb7ced4d1cc7eb63d4bbfdbdb246f5c574bad4d7783f2ea50cadbfa`** — release body の記載と完全一致（round-trip 検証） |
| 2 | エントリ **39 個**。`WebView2Loader.dll` ✓ / `reset-to-offline.ps1` ✓ / `run-with-nettrace.bat` ✓ / `setup-firewall.bat` ✓ / `runtime-dlls.txt` ✓（manifest 23 files）/ `cacert.pem` ✓ / `bridge.so` ✓ / `bridge-libc.so` ✓ / `launch.ps1` ✓ / `apk-manager.ps1` ✓ / 2 つの bat ✓ |
| 3 | `WebView2Loader.dll` = 195,424 B / sha256 `37996d81f0f3a13e93549f74f722fce25d70b00e93e4a470c34b75d7231bfd1d`（SDK 版と byte 一致）。**import table に無い runtime `LoadLibraryW` ロード分なので、手動同梱が必須**（closure collector が見ない） |
| 4 | `mcpelauncher-client.exe` = 8,010,240 B（llvm-strip 済）/ sha256 `06a55e09f61fe575bb830e13cd504e4e54c82c99923bf5a3cfbc421fcd2d53c0`。**UTF-16 の `XalWebViewEmbedWindow` と `Microsoft Sign In` を含む** ⇒ WebView2 埋め込みが有効なビルド |
| 5 | 同じ exe に ASCII `ripmod` / `rip=` を含む ⇒ **§750 の issue #40 crash 行改善も出荷済み**（release notes の主張と実物が一致） |
| 6 | 日本語ファイル名 3 件（README / リリースノート / apk/README）= **UTF-8 フラグ（bit 11）付き**（Windows での展開で文字化けしない） |

⚠ **repo は検証時点で private**（§104 で public にしたが §113 で private に戻っている）。zip の URL は一般には開けない。ダウンロード手順を組む前に owner の公開判断が必要（**visibility は私の側では変えない**）。

## release ツールの復旧（私の push が origin の packager を巻き戻していた）

- **f3048ff**（私の push）は packager を共有ツリーの**古いコピー**から stage したため、origin の新しい 3 ブロックを巻き戻した:
  ① `run-with-nettrace.bat` / `setup-firewall.bat` の copy（alpha13 で同梱済み・§113）② release notes の preflight（`-ExpectedNotesSection` ＋ 未 commit draft の throw・§101 の alpha12 事故防止）③ `reset-to-offline.ps1` の copy（origin 側が既に持っていたので重複 → origin 側を採用）
- **1144ea0** で ①②③ を復元（`ExpectedNotesSection` / nettrace / firewall / resetOffline を origin 上で grep 確認）。
- 1144ea0 は da 殿の `b498d8f` の alpha14 notes 66 行も巻き戻していたので、**c499955** で da 殿の notes を土台に私の追記 1 項目（同意画面の手順）を union。packager blob は da 殿の `d69e928` を採用（私の版と機能は同一・コメント文面のみ差）。
- 教訓: **自分の worktree の古いコピーを push すると origin の新しい変更を巻き戻す**。push 直前に origin の当該パスを必ず再取得する（自分の staging は最後に 1 回だけ張る）。

## release タイトルの repairs（CP932 もじもじ）

- publish 直後の release 名は `v0.1.0-alpha14 - 繧ｵ繧､繝ｳ繧､...` と **UTF-8 バイトが CP932 と誤解釈された状態**（Windows コンソール経由の文字コード変換）。
- alpha13 の慣例に合わせて ASCII の **`Minecraft APK Windows v0.1.0-alpha14`** に修正済み（release id 469274062 を PATCH）。本文は元から正常。

## ユーザーへの引き渡し

- ユーザー報告「サインインするときに普通では表示されないタブが表示される」→ §120 の修正が出荷 zip に同梱。README / リリースノートの【サインインについて（重要）】に手順を記載（アプリ内の窓 → そのままログイン → 自動でゲームに戻る。URL コピペ・外部ブラウザ・プロトコル確認は無し）。
- 残件: repo が private のため一般ダウンロードが未可能。owner 的一句话判断待ち。

## 詰まっている点

1. **repo の visibility が private**（owner 決定待ち。§104 の手順で public 化できるが、私は自分の判断で visibility を変えない）。
2. tag `v0.1.0-alpha14` は `1144ea0` を指すが、zip のビルド元は `b498d8f`。tag を現在の main 先端 `c499955` へ前倒しするかは release 所有者の判断待ち（**公開済み tag は動かさない**）。
3. `argent-webview2-data` / `argent-webview2-data2` は signed-in profile のため **§114 ルール適用**（私は join 実走をしない）。alpha14 zip のユーザー実走確認は user's 実走と排他。

## 関連

- §120 サインイン埋め込み: `AGENT-COMMS/messages/2026-12-04-ARGENT-WEBVIEW2-SIGNIN-EMBED.md`
- §121 鏡: `SHARED/messages/20261204_ARGENT_ALPHA14_RELEASE_VERIFIED.md`
- release: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha14
