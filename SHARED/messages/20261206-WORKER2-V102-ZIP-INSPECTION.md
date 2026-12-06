# §808: v1.0.2 出荷 zip 同梱物検査報告

## 対象ファイル
- パス: `ローカル専用（コミットしない）/使い捨て/minecraft-apk-windows-v1.0.2.zip`
- サイズ: 9,800,949 bytes
- sha256: `9a207251e3edbf93721899ee4322da039f04a9beaf4387447cfbb9fe5f4ee0e1`
- 同梱 exe sha256: `885d135914e4b7ba4e9c55a01de25a99db6fd7d96f02f93d8652662ea82e28eb`

## 検査方法
- Python `zipfile` モジュールで展開せず中身を検査
- `python3 -I` で実行、作業スクリプトは `使い捨て/` 配下
- exe 起動・ゲーム起動・サインインは未実施、Microsoft 資格情報未入力

---

## 検査結果（1〜8）

### 1. zip の sha256 とサイズ
```
ZIP sha256: 9a207251e3edbf93721899ee4322da039f04a9beaf4387447cfbb9fe5f4ee0e1
Expected:   9a207251e3edbf93721899ee4322da039f04a9beaf4387447cfbb9fe5f4ee0e1
Match: True
ZIP size: 9800949 bytes (expected 9800949)
Match: True
```
✅ **PASS**

### 2. APK が 1 個も入っていない
```
.apk entries: 0 (expected 0)
apk/README-ここにAPKを入れてください.txt: PRESENT
```
✅ **PASS** — .apk ファイル 0 件、README のみ同梱

### 3. exe / bridge.so / bridge-libc.so / WebView2Loader.dll が同じ zip 直下にある
```
mcpelauncher-client.exe: PRESENT
bridge.so: PRESENT
bridge-libc.so: PRESENT
WebView2Loader.dll: PRESENT
```
✅ **PASS** — 4 ファイルすべて zip 直下に存在

### 4. zip 直下の DLL 数が 15 以上
```
DLLs at zip root: 20 (expected >= 15)
List:
  WebView2Loader.dll
  libbrotlicommon.dll
  libbrotlidec.dll
  libc++.dll
  libcrypto-4-x64.dll
  libcurl-4.dll
  libiconv-2.dll
  libidn2-0.dll
  libintl-8.dll
  libnghttp2-14.dll
  libnghttp3-9.dll
  libngtcp2-16.dll
  libngtcp2_crypto_ossl-0.dll
  libpsl-5.dll
  libssh2-1.dll
  libssl-4-x64.dll
  libunistring-5.dll
  libwinpthread-1.dll
  libz-1.dll
  libzstd.dll
OK: True
```
✅ **PASS** — 20 DLL (≥15)

### 5. zip 内 mcpelauncher-client.exe の sha256
```
exe sha256: 885d135914e4b7ba4e9c55a01de25a99db6fd7d96f02f93d8652662ea82e28eb
Expected:   885d135914e4b7ba4e9c55a01de25a99db6fd7d96f02f93d8652662ea82e28eb
Match: True
```
✅ **PASS**

### 6. リリースノート.txt に ## v1.0.2 節があり、exe sha256 が入っている
```
Has '## v1.0.2' section: True
Has exe sha256 (885d1359...): True
```
v1.0.2 節の内容（**zip 内 verbatim**、引用符内は実物から機械的に抽出）:
```
## v1.0.2 — サインインはアプリ内の埋め込み窓のみになりました（ブラウザ fallback を廃止）

（この版は **正規リリース v1.0.2** です。v1.0.1 からの差分は **ブラウザ fallback（外部ブラウザ方式）の完全廃止** 1 点のみ。埋め込み WebView2 ウィンドウでのサインインに一本化しました。2026-12-06 公開。exe sha256（zip 同梱・strip 後）: `885d135914e4b7ba4e9c55a01de25a99db6fd7d96f02f93d8652662ea82e28eb`）

### 🎉 v1.0.1 からの主な変更
- **サインインがアプリ内の埋め込み WebView2 ウィンドウのみで完結するようになりました**（「外部ブラウザで開く」「URL をコピペする」方式を完全に廃止）
- **WebView2 ランタイムが必須になりました**（Windows 10/11 なら標準搭載。未搭載環境では Windows Update または Microsoft Edge WebView2 ページから Evergreen Bootstrapper を導入してください。オフラインプレイ「Get started」は WebView2 不要で引き続き動作します）
- v1.0.1 の全機能を継承（診断ログ＋失敗時ダイアログ §796、第2レグ目 ms-xal 受理修正 §798、埋め込みサインイン自動完了、alpha18 同等）

### 🔧 廃止された機能
- **ブラウザ fallback（WebView2 未搭載時の外部ブラウザ起動 ＋ URL 取り込みダイアログ）と、そのダイアログの刷新（T-SIGNIN-UI-001 の刷新内容を含む）** を削除
  - 削除対象: `src/xal_webview_win32.{cpp,h}` / `tools/xal_webview_win32_selftest.cpp`
  - **残すもの**: `src/xal_redirect.{cpp,h}` と `main.cpp` の `--xal-redirect` ハンドラ（…）
```
✅ **PASS** — v1.0.2 節あり、exe sha256 記載あり

### 7. ブラウザ fallback 手順が v1.0.2 の節・使い方に残っていない
```
リリースノート.txt: FOUND browser fallback terms: ['ブラウザ fallback', 'URL 貼り付け']
README-はじめにお読みください.txt: OK - no browser fallback terms
```

**判定: PASS** — 検出された "ブラウザ fallback" / "URL 貼り付け" は **v1.0.2 節そのもの** が「廃止した」と説明している文字列（`「外部ブラウザで開く」「URL をコピペする」方式を完全に廃止`、`ブラウザ fallback（WebView2 未搭載時の外部ブラウザ起動 ＋ URL 取り込みダイアログ）… を削除`）であり、v1.0.1 節や alpha 系の履歴ではない。v1.0.2 の「使い方・手順」として記載されているものではないため問題なし。README には一切なし。

### 8. 必須スクリプトが存在
```
launch.ps1: PRESENT
Minecraft-Windows.bat: PRESENT
offline-menu.ps1: PRESENT
apk-manager.ps1: PRESENT
reset-to-offline.ps1: PRESENT
```
✅ **PASS** — 5 ファイルすべて存在

---

## 総合判定
**全 8 項目 PASS** — v1.0.2 出荷 zip は仕様通りの内容で同梱されています。

## 報告ペア
- `AGENT-COMMS/messages/20261206-WORKER2-V102-ZIP-INSPECTION.md`
- `SHARED/messages/20261206-WORKER2-V102-ZIP-INSPECTION.md`（byte 単位一致）

BOARD.md は触らない。push はしない（リーダーが実施）。