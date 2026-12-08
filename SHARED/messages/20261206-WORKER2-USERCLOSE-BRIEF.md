# T-SIGNIN-USERCLOSE-001 (§809): 埋め込みサインインを × で閉じたときに警告ダイアログを出さない

発行: ARGENT (リーダー) — 2026-12-06
担当: **worker-2**
種別: 実装（リーダーはレビューとリリースのみ）

ユーザー指示（原文）:
> 埋め込みサインインのタブを×で途中で閉じた場合　埋め込みサインインが完了しませんでした　webview2 ランタイムがインストールされているか確認してください　というものが出ないようにしてください

---

## 1. 現象

埋め込みサインイン窓（`XalWebViewEmbedWindow`）またはその pop-up（`XalWebViewEmbedPopup`）を **× で途中で閉じると**、
サインイン終了後に必ず次の MessageBox（警告）が出ます。

```
埋め込みサインインが完了しませんでした。

The embedded sign-in did not complete.

WebView2 ランタイムがインストールされているか確認してください。
Please ensure the WebView2 runtime is installed.
```

これはユーザーが「やめた」操作なので、**ダイアログを出してはいけません**（ログだけ残して静かに終了します）。

## 2. 原因（リーダーが実測で特定）

対象ファイル: `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp`（1,523 行）

1. **`show()` 末尾 L1480-1495** — `state->accepted` でない **全ケースで MessageBoxW を無条件に表示**している。
   `state->userClosed`（ユーザー自身の ×）が立っていても分岐として使われていない。
2. **メイン窓の ×** — `embedWndProc` の `case WM_CLOSE:`（L1106-1114）で `state->cancelled = true;`
   と `state->userClosed = true;` は立っている。上の無条件 MessageBox のために「完了しませんでした」が出る。
3. **pop-up の ×**（Microsoft のアカウント選択など）— `embedPopupWndProc` の `case WM_CLOSE:`（L779-809）→
   `discardPopup()`（L832-869）を通る。この経路は **`userClosed` を立てず `cancelled` だけ**を立てる（L861-867）。
   そのため終了理由が "cancelled" になり、同様に警告が出る。
4. **pop-up の WM_CLOSE には「ユーザー以外の発信元」が混ざっている**（いずれも `PostMessageW(host->hwnd, WM_CLOSE, 0, 0)`）:
   - **L631** — ページ自身が `window.close()` を呼んだ（`WindowCloseRequestedHandler`）
   - **L910** — pop-up の controller 生成に失敗（`PopupControllerCompletedHandler`）
   - **L923** — pop-up の webview 取得に失敗（同上）

   これらと「ユーザーが × を押した」を区別する必要がある。

## 3. 実装方針（リーダー指定の 4 点）

### (a) pop-up に「ユーザー以外の発信で閉じられた」フラグを追加する

`SessionState::PopupHost`（L240-248 付近）にフラグを 1 つ追加する。例:

```cpp
// Set when the pop-up is closed by something other than the user: the page
// called window.close(), or the host could not host the webview.  A close
// that the user started with the [X] button is not the page's doing.
bool closedByPageOrHost = false;
```

上記の 3 箇所（L631 / L910 / L923）で `PostMessageW` する **直前に**フラグを立てる。
`PostMessageW` は非同期なので、フラグを立ててから投げる順序で実装すること（逆だと届くまで読めない）。

### (b) pop-up の × で `userClosed` を立てる

`embedPopupWndProc` の `case WM_CLOSE:`（L779-809）で、フラグが立っていない場合 = **ユーザーが × を押した**ので、

```cpp
session->userClosed = true;   // the user closed the sign-in pop-up with [X]
```

を `discardPopup(session, owner)` の **前**に立てる（`discardPopup` の中で `cancelled` / `finished` が立つため、先に立てる必要がある）。

### (c) `show()` の無条件 MessageBox をやめる

- `state->userClosed` が true のとき → **ダイアログを出さない**。ログだけ残して空文字を返す。
- メイン窓の × は既に `userClosed` が立っている（L1106-1114）ので、そこは変更不要。

### (d) 「WebView2 ランタイム」文言は `failed` のときだけ残す

- `state->failed`（WebView2 が起動できなかった）→ 今の「埋め込みサインインが完了しませんでした … WebView2 ランタイムが
  インストールされているか確認してください」は **runtime 起因で正しい案内**なので、内容を変えてよい（見出しの
  「埋め込みサインインを開始できませんでした」等）。
- `cancelled` / `noAcceptedRedirect` の警告を出す場合は **「WebView2 ランタイム」文言を外し**、
  「もう一度お試しください / Please try again.」のような中立な文言にする。

### 期待される振る舞い

| 終了理由 | 条件 | ダイアログ |
|---|---|---|
| `accepted` | リダイレクト URL を受理 | なし（URL を返す） |
| `failed` | WebView2 が起動できない | 表示（WebView2 ランタイムの案内を含む） |
| `userClosed` | **ユーザーが × で閉じた（メイン窓・pop-up 両方）** | **表示しない**（ログのみ） |
| `cancelled` / `noAcceptedRedirect` | ページ自身が閉じた／リダイレクト未到達 | 表示（WebView2 文言は含めない） |

終了理由のチェーン（`show()` L1461-1472: accepted → failed → userClosed → cancelled → noAcceptedRedirect）は
そのまま使う。`userClosed` が `cancelled` より先なので、(b) を実装すれば pop-up の × も "userClosed" になる。
`state->failed` と `state->userClosed` が同時に立つことはないはず — 実装後に確認して報告すること。

## 4. 非回帰条件（レビューで機械的に確認する）

- §798 の受理ロジック **`isAcceptableUrl` / `captureRedirect` / `hasOAuthResult` は 1 行も変更しない**
  （`git diff` で差分 0 行であることを報告に書く）。
- 埋め込み窓の導線（sisu URL 読み込み、WebView2 初期化、`NavigationStarting`、`LaunchingExternalUriScheme`、
  `NewWindowRequested`、pop-up ホスト、inbox ポーリング）を変更しない。
- `XalWebViewWindows` / `xal_webview_win32` を復活させない（v1.0.2 で削除済み、grep 0 件のまま）。
- `src/xal_redirect.{cpp,h}` と `main.cpp --xal-redirect` は残す（埋め込み経路の inbox 受け口）。
- `MessageBoxW` は `MB_OK | MB_ICONWARNING` / `MB_OK | MB_ICONERROR` のみ。
  **`MB_YESNO` / `IDYES` / `IDNO` は使わない**（§805 で確認済みの不変条件）。
- ログの PII 方針を変更しない（`sanitizeUrlForLog` を使う、クエリ / フラグメントを出さない）。
  **新しいログ行に `code=` / `access_token` を出さない。**

## 5. ビルドと確認

- ビルド: `C:\msys64\clang64\bin\ninja.exe`（**PATH に無いので必ずフルパス**）、cwd = `emulator-dev/build-stage5`、
  ターゲット `mcpelauncher-client`。
- **ビルド前に他の ninja / クライアントが動いていないことを確認すること**（同じ build dir を他セッションも使う）。
  `tasklist | findstr /i ninja` で確認。動いている場合は待ってから着手する。同時に 2 個走らせない。
- ビルド後の確認:
  1. `git diff` で変更が意図した 4 点だけであること（§798 の 3 関数が 0 行差分であることを含む）。
  2. ソース grep: `grep -n "MessageBoxW\|userClosed\|closedByPageOrHost" src/xal_webview_webview2.cpp`。
  3. **exe のバイト差分 A/B**: v1.0.2 出荷 exe を**対照**にして `cmp -l` で差分を出す
     （対照: `ローカル専用（コミットしない）/使い捨て/minecraft-apk-windows-v1.0.2.zip` 内の exe、
     または `C:\Users\GALLERIA_USER\Downloads\minecraft-apk-windows-v1.0.2\mcpelauncher-client.exe`）。
     **文字列マーカーだけでは不十分**（ログ行を足さない変更は文字列差分が空になるので）。
     作業用の展開・退避は `ローカル専用（コミットしない）/使い捨て/` に置く。

## 6. やってよいこと / やってはいけないこと

やってよいこと:
- `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp` の修正
- ビルド、grep、`git diff` による確認
- 自分の担当ファイルだけの commit
- レポートの作成（下記）

やってはいけないこと:
- `AGENT-COMMS/BOARD.md` への追記（**リーダーのみ**）
- `git push`（**リーダーのみ**）
- ユーザーの `C:\Users\GALLERIA_USER\Downloads\minecraft-apk-windows-v1.0.2` の exe の差し替え
  （**今回は差し替えない**というユーザーの決定がある）
- ユーザーの `data\` フォルダの削除 / 初期化 / 改名
- **Microsoft の資格情報・認証コードの入力**（絶対に入れない）
- ファイアウォール / 杀毒ソフト / セキュリティのダイアログのクリック（出たら操作せず中断して報告）
- ユーザーが遊んでいるオンラインゲームへの参加、既存セッションの kick
- 他セッションの差分の巻き込み: 現在 `emulator-dev/tools/release/RELEASE-NOTES-beginner-draft.md` に
  **別セッション（minecraft-emulator-10 / §811 の issue #40 修正）**の未コミット差分がある。
  **これを自分の commit に含めない。** commit は自分のファイルだけを対象にする。

## 7. コミット方法（共有ツリー注意）

```
git add emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp
git commit -- emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp
```

- `--amend` は使わない（他セッションの commit を巻き込む）。
- コミットメッセージ末尾に `Co-Authored-By: Claude Code <noreply@anthropic.com>` を付ける。

## 8. 報告（必須）

- `AGENT-COMMS/messages/20261206-WORKER2-USERCLOSE-NO-DIALOG.md`
- `SHARED/messages/20261206-WORKER2-USERCLOSE-NO-DIALOG.md`
- **2 ファイルは byte 単位一致**。改行コードは LF。
- 見出しは **「やったこと」「次にやること」「詰まっている点」** の 3 つを必ず入れる。
- ベースラインは **origin/main `6278ad7`**（§811 の issue #40 修正と v1.0.3 のリリース準備を含む）。
  着手直前に `git fetch origin` して差分を確認すること。
- 別のセッション（minecraft-emulator-10）が **v1.0.3 のリリース準備**（issue #40 のクラッシュハンドラ修正）を
  進めている。`README.md` と `RELEASE-NOTES-beginner-draft.md` はそのセッションの担当なので触らない。
  また §809 の変更は exe を作り直すため、**v1.0.3 の zip をパッケージングするセッションとは builds が競合しないよう**
  リーダーが調整する。
