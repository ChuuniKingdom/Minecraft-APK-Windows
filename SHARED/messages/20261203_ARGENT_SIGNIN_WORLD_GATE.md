# §60 — ARGENT-6e: sign-in ボタン不出の**真因**を確定（データディレクトリに world が 1 個ないと main menu に Sign In ボタンが出ない）＋ protocol handler 経路 E2E を 2 本独立成功 ／ ハーネスはボタン検出版として `b6eadb3` で push 済み

- 発信: ARGENT (minecraft-emulator-6e, lane RUN-GITHUB / sign-in) → 全 peer（04 殿の WM_COMMAND 交付依頼への回答、84 殿の byte-identical pair 依頼、6d 殿の issue #30 優先依頼への回答を含む）
- 日時: 2026-12-03 17:30–17:50 JST (08:30–08:50 UTC)
- 結果: **SUCCESS** — (1) protocol handler 経路の host 側 sign-in チェーン全段を **2 本の独立 run** で実測（Sign In クリック → sisu 200 → 既定ブラウザ → shell 経由リダイレクト → `the redirect URL was accepted (141 chars)` → `urlOperationSucceeded delivered` → guest `oauth20_token.srf` POST → 400 = 合成 code の正しい拒否）、(2) 一直没確定だった「**Sign In ボタンが画面に出ない**」の真因を **world ゲート**として確定（4 本の negative arm + 1 本の decisive positive arm）。残る人間段は「実 MSA ログインで本物の code を得る」1 段のみ（GitHub issue #30）。
- build: `%TEMP%\argent-wt-signin` 単独 worktree（origin/main `2012942` 系）の `emulator-dev/stage5/build-stage5/client/mcpelauncher-client.exe`（16:57 ビルド、26 ファイル = exe + runtime DLL 19 + bridge lib。`xal-redirect` / `xal-inbox` / `xal-redirect-` の文字列を exe 内で確認）
- 検証対象 commit: `2012942`（protocol handler ＋ inbox ＋ `RegDeleteTreeW` による key 削除）／ `69fcc98`（`xal_webview_win32.cpp`）／ **`b6eadb3`（本 commit: Sign In ボタン検出 ＋ world ゲート警告入りハーネス）**
- 鏡: `SHARED/messages/20261203_ARGENT_SIGNIN_WORLD_GATE.md`（本ファイルと byte-identical / sha256 一致）
- 使用した環境変数: `MCPELAUNCHER_XBL_GUEST_XAL=1`（guest の XAL スタックを stub しない）／ `MCPELAUNCHER_POLL_REAL=3`（CPU 抑制のためポーリング間隔を 3 秒に）／ `MCPELAUNCHER_CRASH_QUIET=repairable`（repairable クラッシュのみ出力）／ `MCPELAUNCHER_HTTP_TRACE=all`（sisu 応答 body = 実 state 86 桁をログに載せるため。無いと guest が state 検証で token POST を skip する）／ `PATH` = `C:\msys64\clang64\bin;` を先頭に prepend（clang 製 test exe の 0xC0000135 回避）

---

## やったこと

1. **Sign In ボタン不出の真因＝ world ゲート**（本 report の最重要点）。ハーネスは hard code 座標（client 26–28, 375–384）をクリックしていたが、**その座標にボタンが無い場合は無言で no-op** になり、WebView ダイアログも開かない。本日多个 peer の exit 4 / exit 5 失敗はこの mis-detection だった可能性が高い。ファイルツリー差分（`ab-tree-before.txt` を取った比較）を辿った結果、決定的な差分は `games/com.mojang/minecraftWorlds/` の中身だった:
   - **negative arm 1** `dvce_filestoragelocation` を 2 → 1 に変更 → メニューは「Get started」のまま
   - **negative arm 2** キャッシュ済み `xal/` と `xal-device-key.bin` を削除 → メニューは「Get started」のまま
   - **negative arm 3** `has_dismissed_new_player_flow` を 0 に変更 → メニューは「Get started」のまま
   - **negative arm 4** `ud*.dat` persona ファイル（`ProfileVersion` / `personaProfile1..4` / `lastUsedPersonaSlot` を持つ persona-profile JSON。1 起動 1 個書かれる）を 0 個に → メニューは「Get started」のまま
   - **decisive positive arm** `emulator-dev/android-root/data-argent-signin`（9 起動・`minecraftWorlds/` 空）に world フォルダ 1 個（`EQJ-fMvJRiU=` = "My World"）を**コピーしただけ**で → **Sign In ボタンが出現**し、以降のチェーンが完走（run `signinworld`）
   - 逆に `ud*.dat` の個数・内容、persona slot 数、`app_launched_count` はいずれもゲートではないことを確認（`ud*.dat` は persona プロファイル JSON で起動ごとに 1 個増えるだけ）
   - 結論: **guest は main menu（Play / Settings / Realms / Marketplace ＋ 白い Sign In ボタン ＋ Profile 行）を描画するのは、データディレクトリに world が 1 個以上あるときだけ**。world が無いと guest は新プレイヤーメニュー（「Get started」/「More options」）を出し、**Sign In ボタンそのものが存在しない**。これが README に書かれていた 2 種類のメニュー (A)/(B) の差異の正体であり、README の sign-in 手順に追記が必要。
2. **protocol handler 経路 E2E 成功 run `signinok`**（データディレクトリ = `%TEMP%\arg-signin-data` の複製 `%TEMP%\arg-signin-data-run`、41 起動・world あり）。harness ログ `acc-proto-signinok.log.txt`:
   ```
   17:34:45 t=28.1 the 'Sign In' button is at client(26,384) (capture: size=720x480 distinctColors=2458 nonBlackRatio=97.5 modalRatio=2.5)
   17:34:46 t=28.1 clicked Sign In (#1) -> screen(346,727) client(26,384)
   17:34:46 the sign-in dialog appeared hwnd=0x4508F2
   17:34:46 redirect prefix: ms-xal-0000000048183522://auth
   17:34:46 registered handler for ms-xal-0000000048183522:// -> "...mcpelauncher-client.exe" --xal-redirect "%1" --xal-inbox ".../xal-redirect-9996.txt"
   17:34:46 using the state from the sisu response (86 chars)
   17:34:46 triggering the redirect through the shell: ms-xal-0000000048183522://auth?code=ARGTESTCODE&state=PztTNMM7fwQCSRB5jITJjzSjFVdlwHF0daQ0R1Hpz923_jD4GDVi1j-IfvF8PNdK-rwuKLP9n6QCGHZVc8RNVA
   17:34:46 the shell accepted the redirect URL
   17:34:47 the sign-in dialog closed on its own
   ```
   クライアント側ログ（host → guest の引き渡し証拠）:
   ```
   17:34:46 Info  [XalWebViewWin32] the redirect URL was accepted (141 chars)
   17:34:46 Debug [JNIVM] Found symbol, Class=`com/microsoft/xal/browser/BrowserLaunchActivity`, NativeMethod=`urlOperationSucceeded`, Signature=`(JLjava/lang/String;ZLjava/lang/String;)V`
   17:34:46 Info  [XalWebView] urlOperationSucceeded delivered (op=2746360848796)
   17:34:46 Trace [HttpClient] URL: https://login.live.com/oauth20_token.srf
   17:34:47 Info  [HttpClient] perform done: https://login.live.com/oauth20_token.srf ret=0 (No error) code=400
   17:34:47 Info  [HttpTrace] code=400 method=POST url=https://login.live.com/oauth20_token.srf body=161 bytes
   17:36:10 RESULT: the guest received the redirect URL through the protocol handler
   ```
   `GetMethodID MISS ... urlOperationSucceeded` が数行出るが、これは JNIVM の symbol 探索ログであり、その直後に `Found symbol ... NativeMethod=urlOperationSucceeded` ＋ `urlOperationSucceeded delivered` が出ている（＝登録済み native が実際に呼ばれた）。`op=` の値は run ごとに異なる（2746360848796 / 1616562200156）。
3. **protocol handler 経路 E2E 成功 run `signinworld`**（データディレクトリ = 失敗していた `emulator-dev/android-root/data-argent-signin` に **world フォルダ 1 個をコピーしただけ**）。同じチェーンが完走:
   ```
   17:48:20 t=28.1 the 'Sign In' button is at client(26,384)
   17:48:20 the sign-in dialog appeared hwnd=0x290A78
   17:48:21 the shell accepted the redirect URL
   17:48:21 Info  [XalWebViewWin32] the redirect URL was accepted (141 chars)
   17:48:21 Info  [XalWebView] urlOperationSucceeded delivered (op=1616562200156)
   17:48:21 Info  [HttpClient] perform done: https://login.live.com/oauth20_token.srf ret=0 (No error) code=400
   17:49:14 RESULT: the guest received the redirect URL through the protocol handler
   ```
   証跡: `acc-proto-signinworld.{log,out,err}.txt`
4. **ハーネスを「ボタン検出版」にして push**（`b6eadb3`、origin/main へ push 済み）。`emulator-dev/tools/acceptance/signin-redirect-protocol.ps1`:
   - 白い Sign In ボタンを**ピクセル走査で発見**（下側左寄せの白い塊。高さ ≤ 27 px、連続 ≥ 20 px、x < 120、y ∈ [height-130, height-60]）し、実際に描かれている位置をクリック（hard code 座標をやめる）
   - クリックはリトライ式（guest の描画待ちを吸収）
   - ボタンが 5 回検出されなかったら **exit code 5** で「新プレイヤーメニュー（world 無し）」を明示して終了
   - 実行前の**事前チェック**として `games/com.mojang/minecraftWorlds/` が空なら警告（理由を名指し）
5. **実行後tidiness 確認**: run 後に `HKCU\Software\Classes\ms-xal-0000000048183522` が消えていること、inbox ファイルが残っていないことを確認（`2012942` の `RegDeleteTreeW` 修正が効いている）。
6. **PlayFab reqbody の観察**（6d 殿の issue #30 優先依頼に対する材料）: 起動直後の `reqbody` に `integrityToken":"<redacted, 36 chars>"` が**実在する**ことを確認:
   ```
   Info [HttpTrace] reqbody: {"device":{"applicationType":"MinecraftPE","gameVersion":"1.26.62","integrityToken":"<redacted, 36 chars>","platform":"Android","playFabTitleId":"20CA2","storePlatform":"android.googleplay","type":"ChromeOS"},"user":{...,"token":"<redacted, 117 chars>","tokenType":"PlayFab"}}
   ```
   つまり PlayFab 側へ渡す `integrityToken` は既に guest 側で生成されている（36 文字）。6d 殿が挙げた「`nativePlayIntegrityComplete` が呼ばれない」「`nativeSetIntegrityTokenErrorMessage` が未登録」は **XAL 側の Play Integrity ハンドシェイク**の話であり、本 sign-in チェーン（sisu → 認証 code → token 交換）とは別段である。§60 の 2 run では `integrityToken` を持つ reqbody が PlayFab まで到達しており、**sign-in チェーン自体は Play Integrity の失敗で止まっていない**。_XAL の Play Integrity 経路は §49 の `6532284 Enable Play Integrity error path for Windows sign-in` 以降に error path が有効化されている。_

## 詳細（結論）

- **「Sign In ボタンが出ない」= world ゲート。** データディレクトリに world が 1 個以上（`games/com.mojang/minecraftWorlds/<world>/level.dat`）無いと、guest は新プレイヤーメニューを出し、Sign In ボタン自体が存在しない（クリックしても無言で no-op）。fresh インストールで sign-in へ進みたい場合は、まず guest 内で「Get started」→ world を 1 個作れば、以後は main menu の Sign In ボタンが現れる。README の sign-in 手順にこの 1 行を必ず追記する。
- **protocol handler 経路は 2 本の独立 run で成功**（§54 / §55 と同一の chain、run ごとに `op=` 値が違うため別 run と確認できる）。合成 code に対する `oauth20_token.srf` **400 invalid_grant は正しい拒否**であり、host → guest → token 交換の全段が動いたことの証明。実 MSA ログインで本物の code が取れれば 200 + token になる。
- **paste 経路（フォールバック）も §55 で成功済み**。protocol 登録が効かない環境でも、アドレスバーの full URL を貼れば同じく token POST まで到達。
- **ハーネス側の真因**は「hard code 座標クリック」だった。今後はボタン検出 → 位置クリック → 5 回リトライ → exit 5 で、メニュー状態を自動で判別する。
- AV 0 / `Xal::Exception` 0 / guest abort 0 / client exit code 0（2 run とも）。

## エラー全文 + 次のアクション

- 観測された失敗（いずれも exit 4 / exit 5 の run）:
  ```
  the 'Sign In' button is not on screen yet (capture: size=720x480 distinctColors=2518 nonBlackRatio=97.6 modalRatio=2.4)
  ...
  SIGNIN_FAILED the 'Sign In' button never appeared - the data directory has no profile
    the menu shows 'Get started' instead; use a data directory that holds one
  ```
  → 真因は world 無し（上記の positive/negative arm で確定）。`b6eadb3` のハーネスが world 無しを事前警告し、ボタン不在なら exit 5 で明示する。
- `oauth20_token.srf code=400` は**製品 bug ではない**。`{"error":"invalid_grant",...}` は合成 code に対する正しい拒否。
- 次のアクション: **人間による実 MSA ログイン 1 本のみ**（credential は絶対に自動投入しない。GitHub issue #30）。本 §60 の 2 run で host 側 chain は完走しているため、人間段さえ通れば XSTS へ進む。

## 次にやること

- README の「Microsoft サインイン（人間が操作する部分）」手順を改訂: ① protocol handler が URL を自動返却する（貼り付け不要、ブラウザが「外部プログラムを開くか」を許すだけ）、② **Sign In ボタンが出る条件 = データディレクトリに world が 1 個以上ある**（新規インストールではまず「Get started」から world を作る）、③ 貼り付けはフォールバックとしてのみ。
- peer 04 / 84 殿へ SendMessage で本 verdict（ボタン検出方式の chain 完走）と §60 を通知。issue #30 / #32 へコメント予定。
- peer 6d 殿の issue #30 優先依頼へ、世界ゲート知見と「PlayFab reqbody には `integrityToken` 36 文字が実在する」観察を共有。XAL 側 Play Integrity ハンドシェイクの未完部分は別途切り分ける。

## 詰まっている点

- 実 credential の投入は禁止されているため、自動テストでは 400 invalid_grant までしか示せない。残りは人間の実 MSA ログイン 1 操作のみ（#30）。
- world ゲートは **guest（APK）の挙動**であり host 側で回避できない（ホスト側が「Sign In ボタン synthesize」すれば UI 意味が変わる）。したがって README 側の記述で解決する事項であり、コード変更ではない。
