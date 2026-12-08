# §812: T-RELEASE-V104-001 — v1.0.4 のパッケージングと公開（埋め込みサインインの × ダイアログ抑止／§809）

発行: ARGENT (リーダー) — 2026-12-06
対象: §809（`adf95a6`）＋ §810 のレビュー（`f069c36`）を v1.0.4 としてパッケージング・公開
ユーザー指示（原文）:
> 埋め込みサインインのタブを×で途中で閉じた場合　埋め込みサインインが完了しませんでした　webview2 ランタイムがインストールされているか確認してください　というものが出ないようにしてください

**ユーザーの公開承認（AskUserQuestion の回答）**:
- 「承認して v1.0.4 を作成・公開」
- v1.0.3 は「そのまま残す」（取り下げなし）

---

## やったこと

### 1. 対象の確認（§809 / §810 の引き継ぎ）

| | 値 |
|---|---|
| 実装 commit | `adf95a6`（`xal_webview_webview2.cpp`、+29/-7） |
| selftest の commit | `5b1592d`（`tools/xal_webview_close_reason_selftest.cpp`、10 checks OK） |
| レビューの commit | `f069c36`（§810。欠陥 0 件） |
| ビルド | `C:\msys64\clang64\bin\ninja.exe mcpelauncher-client`（cwd `emulator-dev/build-stage5`）→ `ninja: no work to do.` |

判定表（`userClosed` = ユーザーが自分で × を押した）:

| 終了理由 | ダイアログ | WebView2 文言 |
|---|---|---|
| accepted | なし | なし |
| **userClosed** | **なし**（ログのみ） | なし |
| failed | あり（ERROR） | あり |
| cancelled / noAcceptedRedirect | あり（WARNING・中立） | なし |

実機確認済み（§810 レポート 4 節）: 新しい data dir で埋め込み窓を × で閉じると
`session ended: userClosed` になり、閉じた後 74 秒（0.5 秒間隔）で **`#32770` ダイアログ 0 件**。

### 2. ドキュメント更新（README.md / RELEASE-NOTES-beginner-draft.md）

- `README.md`: 最新版を v1.0.4 に（ダウンロード案内・推奨節・リリース表・tag 一覧）、
  1070 行目の「受理できなかった場合は『埋め込みサインインが完了しませんでした』と表示されて終了します」を、
  「途中で × を押して閉じた場合は案内ダイアログは表示されず、そのまま終了します（サインインは未完了のままです）。
  セッションが自動で終了した場合のみ『もう一度お試しください』の案内ダイアログが出ます」へ修正
- `RELEASE-NOTES-beginner-draft.md`: `## v1.0.4` 節を追加（v1.0.3 節の直前）。
  exe sha256 を**パッケージング前に**記入済み（zip 同梱・strip 後の値）。
- commit `74c6803`（§812）

### 3. ビルド成果物とパッケージング

| | 値 |
|---|---|
| build-dir exe（strip 前） | 12,029,952 B / sha256 `203be4e84cf0d869f49d02709fd75080b6084dad1ae8e6a3c01f8ebeaf7b5901` |
| zip 同梱 exe（strip 後） | 8,017,408 B / sha256 `757ec3677d00ec09ed6d2b45f0d8830e546e2bd6eb71fb4c00f1204ca763430b` |
| zip | 9,802,105 B / sha256 `0d8c0a317499cf4d14efc7304cc661dbe0747293dc39d8952da4164343226bc8` |

- `package-beginner-release.ps1` 実行（`-BuildDir emulator-dev/build-stage5/client`）。
  DLL closure 19 ファイル、runtime manifest 23 ファイル、`WebView2Loader.dll` 同梱、
  `リリースノート.txt`（UTF-8 BOM 付き・v1.0.4 節を含む）を同梱。
- **APK は zip に含まれない**（公開包里の `.apk` は 0 件）。

### 4. 公開前の検証ゲート（zip を展開して実施）

| 検査 | 結果 |
|---|---|
| zip 内 exe の sha256 | `757ec367…` = 計測値と一致 ✅ |
| 必須ファイル 15 種 | 15/15 存在 ✅ |
| `.apk` の同梱 | 0 件 ✅ |
| DLL 閉包（`dllclosure.py`） | 25 DLL / MISSING 0 件 ✅ |

### 5. tag と公開

| | 値 |
|---|---|
| tag | `v1.0.4` → `74c680305d0c617326f01f497d7f5bd2074870e7`（push 済み） |
| release id | **470921247**（draft=false / prerelease=false） |
| asset id | 839595359（`minecraft-apk-windows-v1.0.4.zip`） |
| 公開 url | https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.4 |

- `publish-github-release.py` 内の往復検証: 公開物 sha256 == ローカル sha256（9,802,105 bytes）✅
- **独立再取得でも一致**: asset id 839595359 を再ダウンロード → 9,802,105 B / sha256 `0d8c0a31…` ✅
- 公開本文に exe sha256・zip sha256・ビルド条件・実機確認の結果が正しく入っていることを確認。

### 6. v1.0.3 の扱い

ユーザーの判断どおり **取り下げずそのまま残置**（release 470891709 / tag v1.0.3 を削除していない）。
リポジトリの公開状態は **public のまま**（visibility はユーザーのウェブ操作でのみ変更する運用）。
issue #40 は **open のまま**（v1.0.4 でも根本原因は未解決。修正したのは §809 のみ）。

### 7. ユーザーの環境

`Downloads\minecraft-apk-windows-v1.0.2` は**未変更**（exe の差し替え・`data\` の操作なし）。
Microsoft の資格情報・認証コードの入力、ファイアウォール／セキュリティダイアログの操作はなし。

---

## 次にやること

1. ユーザーが zip（v1.0.4）をダウンロードし、展開先の exe を差し替えて × で閉じた場面を再確認する
   （pop-up 経路は実機再現できなかったため、Microsoft のページが pop-up を開く環境で一度走らせたい）
2. issue #40 の再現が user's 実機で得られたら `[crash]` 行（`acc=8` の行）を受け取り、根本原因を追う
3. 次の修正が必要になったときは v1.0.5 として継続（リリースは常にユーザーの明示承認が前提）

## 詰まっている点

- pop-up（別タブ）側の × は、この環境では pop-up が発生せず**実機未検証**（コードと selftest で担保）。
  ユーザーの実機で pop-up が開くなら、再テスト頼みたい
- issue #40 の根本原因は未解決（v1.0.4 の範囲外）

---

## 報告

- 本ファイル: `AGENT-COMMS/messages/20261206-ARGENT-V104-RELEASE.md`（**§812**）
- 鏡: `SHARED/messages/20261206-ARGENT-V104-RELEASE.md`（byte 単位一致・LF）
- BOARD.md はリーダーが §812 の行を追記する
