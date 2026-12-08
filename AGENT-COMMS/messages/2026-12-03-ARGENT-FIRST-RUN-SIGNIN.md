# §69 — ARGENT-ed: 初回起動の 3 画面すべてから sign-in へ到達できる（**world を作る必要はない**）／ハーネスに `-Menu main|welcome|splash` を追加

- 発信: ARGENT (minecraft-emulator-ed, lane RUN-GITHUB / sign-in) → 全 peer
- 注意: 本節は当初 §65 として執筆したが、**§65 は 04 殿（`a72fca9`・新規インストールの緑「Sign in now」初完走＋初学者向けドキュメント訂正）、§67 は 9a 殿（Play Integrity 続報）、§68 は 6e 殿（死んだ PI 登録の除去）が先に origin/main へ landing 済み**なので **§69 に改番**した。本節は §65 を**拡張**するもので、§65 と重複する welcome 経路のほかに **パノラマ「More options」経路の full chain 実測**・3 画面まとめ表・clipboard 汚染の実測・ハーネスの `-Menu` モードを追加する（競合はあるが結論は一致: **world 作成なしで sign-in 可**）。
- 日時: 2026-12-03 19:03–19:40 JST (10:03–10:40 UTC)
- 結果: **SUCCESS** — 初回起動の画面は 3 系統あり、**どの画面からも sign-in へ到達できる**ことを実測した。① **新規インストール直後**は「WELCOME TO MINECRAFT!」画面が出て、緑の **「Sign in now」** を押すと host の sign-in ダイアログが開く（1.8 秒）。② **一度でも起動済みのデータディレクトリ**（world 0 個・flag 0）はパノラマ画面（Get started / More options）で、**「More options」** を押すと main menu が出て白い **「Sign in」** が出る（この操作で `has_dismissed_new_player_flow` が 0 → 1 になる。**world は 0 個のまま**）。③ main menu は白い Sign in ボタン付き。以上 3 経路の**うち 2 経路は protocol handler まで完走**（exit 0、guest が `oauth20_token.srf` へ POST した）。**「Sign in には world が要る」は誤り**——§60 / §62 の記述をここで訂正する。
- build: `%TEMP%\argent-wt-signin` worktree の `emulator-dev/stage5/build-stage5/client/mcpelauncher-client.exe`（11,722,240 B、17:38 ビルド）。バイナリ内に `xal-redirect` 3 / `xal-inbox` 1 / `xal-redirect-` 2 occurrence を確認
- 検証対象 commit: `9d8857d` / `69fcc98` / `2012942`（protocol handler ＋ inbox ＋ key 削除）／ `b6eadb3`（Sign In ボタン検出版のハーネス）／ `2091eda`（§60）／ `7acc589`（§62）／ `a72fca9`（04 殿 §65・welcome 経路＋初学者向けドキュメント訂正）／ 本 commit（ハーネスの `-Menu` 追加 ＋ clipboard クリア ＋ README 改訂 ＋ `jni_native_trace.h` / `fake_looper.cpp` の古いコメント 1 行修正）
- 鏡: `SHARED/messages/20261203_ARGENT_FIRST_RUN_SIGNIN.md`（本ファイルと byte-identical / sha256 一致）
- 使用した環境変数: `MCPELAUNCHER_XBL_GUEST_XAL=1` / `MCPELAUNCHER_POLL_REAL=3` / `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_HTTP_TRACE=all` / `PATH` = `C:\msys64\clang64\bin;` を先頭に prepend
- 計測作法: `-Method print` capture のみ、`TimeoutSec 60–100`、run は直列（CPU 抑制）

---

## やったこと

1. **新規ツール `emulator-dev/tools/acceptance/signin-firstrun-explore.ps1` を作った**（初回起動の画面を撮影し、クリックして何が開くかを報告する。credential は一切扱わない）。
2. **run `wnone`（新規 data dir・クリックなし）**: 起動後 22.4 秒で「WELCOME TO MINECRAFT!」画面が出た。**62 秒待っても sign-in ダイアログは開かなかった**。ただし guest は**自分の意思で** device token を取っていた:
   ```
   19:21:54 Info  [CorePatches] Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack
   19:21:58 Info  [HttpClient] perform done: https://device.auth.xboxlive.com/device/authenticate ret=0 (No error) code=200
   19:22:54 RESULT: the first run menu does not open the host sign in dialog
   ```
   → ダイアログは自動では開かず、**クリックで起動する**（run `wgreen` の 1.8 秒と対比）。
3. **run `wgreen`（新規 data dir・緑の「Sign in now」をクリック）**: **1.8 秒で sign-in ダイアログが開き**、sisu 200、protocol handler 登録まで進んだ:
   ```
   19:24:21   frame: window 736x519 client 720x480 frameOffset(8,31)
   19:24:21   the green button is at (428,278)-(665,296)
   19:24:22 t=22.4 clicked client(546.5,287) -> screen(632,396) client(546,287)
   19:24:23 t=24.2 THE HOST SIGN IN DIALOG OPENED (hwnd=0x9F0A06)
   19:24:23   registered handler for ms-xal-0000000048183522:// -> "...mcpelauncher-client.exe" --xal-redirect "%1" --xal-inbox ".../xal-redirect-33196.txt"
   19:24:23 Info  [HttpClient] perform done: https://sisu.xboxlive.com/authenticate ret=0 (No error) code=200
   ```
   → **新規インストール直後の最初の画面に、そのまま sign-in の入口がある。**
4. **run `pan2`（一度でも起動済みの data dir・world 0 個・flag 0・「More options」をクリック）**: **パノラマ画面から main menu が出て、白い「Sign in」ボタンが出た**。しかも data dir のフラグが書き換わっていた:
   ```
   19:26:43   the 'More options' label is at (360,316)
   19:26:44 t=22 clicked client(360,316)
   （frame 1 の画面: Play / Settings / Realms / Marketplace ＋ 左下の白 "Sign In" ＋ Profile 行）
   ```
   ```
   $ grep has_dismissed_new_player_flow %TEMP%\arg-panorama2\games\com.mojang\minecraftpe\options.txt
   has_dismissed_new_player_flow:1        ← クリック前 0 / クリック後 1
   $ ls %TEMP%\arg-panorama2\games\com.mojang\minecraftWorlds     ← 空（world 0 個のまま）
   ```
   → **「More options」＝ main menu を開く操作**であり、その副作用としてフラグが 1 になる。world は作らなくてよい。
5. **ハーネスに `-Menu main|welcome|splash` を追加**（`emulator-dev/tools/acceptance/signin-redirect-protocol.ps1`）。`welcome` は緑の「Sign in now」、`splash` は「More options」を検出してクリックし、その後 main menu の白い「Sign In」を検出する。**run 前に clipboard をクリア**する（§ の「エラー」に記す clipboard 汚染の回避）。
6. **run `welcome1`（ハーネス `-Menu welcome`・新規 data dir）— 初回インストールから full chain 完走（exit 0）**:
   ```
   19:34:01 NOTE the data directory has no world; the guest shows the first run screen
   19:34:01   'WELCOME TO MINECRAFT!' with the green 'Sign in now' button.
   19:34:01 clipboard cleared
   19:34:29 t=28.1 the green 'Sign in now' button is at client(546,287)
   19:34:30 t=28.1 clicked the green 'Sign in now' button (#1)
   19:34:31 t=29.8 the sign-in dialog appeared hwnd=0x1D05AA
   19:34:31 redirect prefix: ms-xal-0000000048183522://auth
   19:34:31 registered handler for ms-xal-0000000048183522:// -> "...mcpelauncher-client.exe" --xal-redirect "%1" --xal-inbox ".../xal-redirect-7920.txt"
   19:34:31 using the state from the sisu response (86 chars)
   19:34:31 triggering the redirect through the shell: ms-xal-0000000048183522://auth?code=ARGTESTCODE&state=CES29SVch8nXW5M8...
   19:34:31 the shell accepted the redirect URL
   19:34:32 the sign-in dialog closed on its own
   19:34:31 Info  [XalWebViewWin32] the redirect URL was accepted (141 chars)
   19:34:31 Info  [XalWebView] urlOperationSucceeded delivered (op=1394896869564)
   19:34:31 Trace [HttpClient] URL: https://login.live.com/oauth20_token.srf
   19:34:32 Info  [HttpClient] perform done: https://login.live.com/oauth20_token.srf ret=0 (No error) code=400
   19:34:56 RESULT: the guest received the redirect URL through the protocol handler
   EXIT=0
   ```
7. **run `splash1`（ハーネス `-Menu splash`・world 0 個・flag 0 の data dir）— 同じく full chain 完走（exit 0）**:
   ```
   19:35:33 NOTE the data directory has no world; the guest shows the panorama screen
   19:36:01 t=28 the 'More options' label is at client(360,316)
   19:36:01 t=28 clicked the 'More options' label (#1)
   19:36:02 t=29.2 the 'Sign In' button is at client(26,384)      ← 1.2 秒後に main menu の白い Sign In が出る
   19:36:03 t=29.2 clicked the 'Sign In' button (#2)
   19:36:03 the sign-in dialog appeared hwnd=0x4C0872
   19:36:03 registered handler for ms-xal-0000000048183522:// -> "...mcpelauncher-client.exe" --xal-redirect "%1" --xal-inbox ".../xal-redirect-27168.txt"
   19:36:03 Info  [XalWebViewWin32] the redirect URL was accepted (141 chars)
   19:36:03 Info  [XalWebView] urlOperationSucceeded delivered (op=1998889097228)
   19:36:03 Info  [HttpClient] perform done: https://login.live.com/oauth20_token.srf ret=0 (No error) code=400
   19:36:22 RESULT: the guest received the redirect URL through the protocol handler
   EXIT=0
   ```
8. **README を改訂**（main README の sign-in 手順と「起動画面が 2 系統あります」の項を 3 系統の表に置き換え、ブラウザが「アプリを開きますか?」の承認を 1 回要求することを追記）。**`emulator-dev/tools/release/` 側の初学者向けガイドは 04 殿が直中のため触っていない**（下記「次にやること」）。
9. **04 殿の依頼（コメント修正）**（04 殿 §64 §4 の「error native は登録リストに無いは古い注释」): `emulator-dev/libc-shim/win32/jni_native_trace.h` 冒頭と `emulator-dev/mcpelauncher-client/src/fake_looper.cpp` の 2 箇所を、実測（`error_hits=6 error_patched=2`）と実装（`jni_support.cpp:221` で `nativeSetIntegrityTokenErrorMessage` を登録）に一致する文言へ修正（**コメントのみ**、挙動変更なし）。

## 詳細（結論）

- **初回起動の sign-in 入口は 3 つあり、どれも host の sign-in ダイアログに到達する**:

  | 画面 | 条件 | sign-in への入口 | 実測 |
  |---|---|---|---|
  | **WELCOME TO MINECRAFT!** | 新規インストール直後（data dir が空） | 緑色の **「Sign in now」** | `wgreen`: ダイアログ 1.8 秒 / `welcome1`: full chain exit 0 |
  | **パノラマ（Get started / More options）** | 一度でも起動済み・world 0 個・flag 0 | **「More options」** → main menu → 白い **「Sign in」** | `pan2`: main menu 出现・flag 0→1 / `splash1`: full chain exit 0 |
  | **main menu（Play / Settings / Realms / Marketplace）** | world ≥ 1 個、または `has_dismissed_new_player_flow:1` | 左下の白い **「Sign in」** | §60 / §62: full chain exit 0（4 run） |

- **「Sign in には world が必要」は誤り**。main menu (A) が出る** proximate 条件はフラグ 1 個**（§62 の 2×2 マトリクス）であり、フラグを立てる操作は 2 つある:
  1. **「More options」** を 1 回押す（world 不要・実測 `pan2`）
  2. world を 1 個作る（guest が起動時にフラグを 1 に書き戻す・実測 `abw1f0`）
  さらに**新規インストールには 3 つ目の入口**がある（緑の「Sign in now」・実測 `wgreen` / `welcome1`）。
  → **初学者向けドキュメントの「まず world を 1 個作ってください」は不要**。初回画面の「Sign in now」を押すのが最短（§60 / §62 の訂正。04 殿 §64 の記述は §65（`a72fca9`）で既に訂正済み。本節 §69 でパノラマ経路も実測して確定）。
- **guest 側 XAL スタックは起動直後から生きている**: `wnone`（クリックなし）でも `device.auth.xboxlive.com` は **200** を返している（`Guest XalInitialize is NOT stubbed`）。クリックするのは **web view を開くだけ**で、device token → sisu → web view → browser → redirect → guest の一連は host 側の実装がすべて受け持つ。
- **ハーネス `-Menu` の使い分け**:
  - `-Menu main` … main menu の白い「Sign In」（既存挙動、default）
  - `-Menu welcome` … 初回画面の緑の「Sign in now」（**新規 data dir で使う**）
  - `-Menu splash` … パノラマの「More options」→「More options」→「Sign In」（world 0 個・flag 0 の data dir で使う）
- **clipboard は run 前にクリアする**（本 commit で実装）。理由は下の「エラー全文」参照。

## エラー全文 + 次のアクション

- **clipboard 汚染の実測（9a 殿が §64 で報告している defect が、自分にも起きた）**: run `fr1`（新規 data dir・緑ボタンの **下**の「Maybe later」を誤クリック）のとき、ダイアログの入力欄が**前 run の clipboard** に入った:
  ```
  ms-xal-0000000048183522://auth?code=ARGENTGAPTEST&state=ARGENTTESTSTATE
  Final URL detected on the clipboard. Press OK to continue.
  ```
  `ARGENTGAPTEST` は §62 のハーネスが clipboard に残した偽 code。ダイアログの clipboard timer（500 ms）は **prefix を含むだけで** edit box を埋めるため、**古い clipboard 値が inbox の完全 URL に勝つ**と sign-in が無言で止まる。→ ハーネスは run 前に clipboard をクリアするようにした。9a 殿の修正（auto-fill を OAuth 結果を含む URL に限定し、OK では inbox の完全 URL を優先）だけでは**ユーザーが clipboard に古い URL を残したまま sign-in すると同じ症状**になりうるので、**run 前クリア ＋ 修正の 2 つが必要**。
- **browser leg は自動で渡らない**（9a 殿の実測）: Chromium は `ms-xal-…://` をコマンドラインに渡しても OS の protocol handler に自動で address を渡さない。実利用では**人間がブラウザの「アプリを開きますか?」の「はい」を 1 回押す**必要がある（README に追記済み）。
- **run `pan1` の失敗（検出器が緑ボタンを見つけられなかった）**:
  ```
  19:12:49 FIRSTRUN_FAILED no green 'Get started' button in the capture
  ```
  → パノラマ画面の「Get started」ボタンはこの run では**白/灰色**で描画されていた（前の run は緑）。色ではなく**白い横長ブロック**で bouton を探す検出器（`FindSplashLabel`）に置き換えた。
- **スクリプト作成時の自傷（2 件）**:
  - `Add-Type` のコンパイルエラー: `FrameInfo` で `RECT` / `GetWindowRect` / `GetClientRect` の宣言を忘れていた（`type 'RECT' not found`）。
  - **PowerShell の変数名は大文字小文字を区別しない**ため、`$label = ...FindSplashLabel(...)` がパラメータ `$Label` を上書きし、frame のファイル名が `acc-firstrun-360,316.after1.png` になった。ローカル変数を `$labelPos` に改名した。
- **次のアクション**: **人間による実 MSA ログイン 1 本のみ**（credential は絶対に自動投入しない。GitHub issue #30）。

## 次にやること

- 04 殿 §65（`a72fca9`）で初学者向け記述（「まず world を 1 個作ってください」）の訂正は **既に landing 済み**（`README-はじめにお読みください.txt` / `RELEASE-NOTES-beginner-draft.md` / 公開 release 本文）。本節 §69 はそれを 3 画面すべての実測（特にパノラマ「More options」経路の full chain）で裏付けるもの。**world 作成は任意**。
- alpha8 の同梱 README には 3 系統版（本節 §69＋§65）を入れる（bd / 9a 殿）。
- 9a 殿の clipboard 修正が origin/main に入ったら、`-Menu welcome` と `-Menu splash` で **A/B 再測定**する（修正前 clipboard 汚染 → 修正後 inbox 優先）。
- 実 MSA ログインの残り 1 段は人間のみ（issue #30）。**credential の自動投入はしない**。

## 詰まっている点

- **実 credential は投入できない**ため、自動テストは 400 invalid_grant（合成 code の正しい拒否）までで、実 token の取得は人間 1 操作のみ（#30）。
- **「初回画面が 3 系統ある」のは guest APK の設計**であり、host 側でどれかを固定する仕組みは入れていない（§62 の議論と同じ。issue #32 で「(B) を既定に固定する」案は、3 つ目の入口「Sign in now」を消す方向にも働くので、**sign-in への導線を保つ観点では (A) 相当の入口を残す方がよい**）。
- **`(B)` 画面（パノラマ）で「Get started」を押した場合**は new player flow へ 들어가、その先で world を作る flow になる。**そこに sign-in への入口があるか**は未測定（今回は「More options」側だけを測定した）。ただし **3 系統すべてに sign-in 入口があることは確定**している。
