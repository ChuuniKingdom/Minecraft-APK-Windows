<!--
  ARGENT (7a) 2026-12-04: APK のバージョン管理（選択・更新・ダウングレード）を追加。
  alpha9 からの差分:
    - apk/ フォルダに複数の APK を置いて、起動するバージョンを選べるようにした
      （Minecraft-Windows-choose.bat / 対話メニュー）
    - アップグレード（新しい APK への自動切替）とダウングレード
      （警告 + 確認）を実装
    - 1 つ前のバージョンへのロールバック（launch.ps1 -Rollback）を実装
    - versionCode の復号を汎用化（train 99 以降の APK でもバージョン判定が壊れない）
  ARGENT-69 2026-12-04: スキンを PC のファイルから選べるようにした（§74）。
  alpha9 からの差分:
    - Windows のファイル選択ダイアログ（Common Item Dialog）を使い、
      スケンの取り込み / リソースパック / ワールドの取り込み・書き出しに対応
    - 「Please import a .png file of dimensions 64x64, 64x32, or 128x128」
      のエラーを根治
    - パスの読み書きを UTF-16 変換する API に変更（日本語の名前のフォルダの
      下にある PNG でもスキンを取り込める）
  根拠:
    AGENT-COMMS/messages/2026-12-04-ARGENT7A-APK-VERSION-MANAGEMENT.md（§73）
    AGENT-COMMS/messages/2026-12-03-ARGENT69-SKIN-FILE-PICKER.md（§74）
  ARGENT (6e/84) 2026-12-04: マルチプレイ接続失敗 (codeword Door) の port 側 2 穴と
  issue #38 の guest GL no-op forwarder の out パラメータを修正。
  alpha10 からの差分:
    - websocket (Xbox Live RTA / Minecraft signaling) に CA 証明書が設定されておらず
      すべて curl=77 (Problem with the SSL CA cert) で失敗していた → HTTP と同じ
      CA bundle を websocket にも渡す (§85 / commit 6b9ae17)
    - socket 上の read / fortified __read_chk / write / ioctl(FIONREAD) が
      ファイル実装 (ReadFile) のまま必ず失敗し、UDP probe の応答が 1 バイトも
      読めていなかった → socket 層への fallback と recvmsg 実装 (§85 / commit 6b9ae17)
    - apk/ の APK 選択が「最も大きいファイル」だったのを「versionCode が
      最も新しいもの」へ修正 (§85 / commit 6b9ae17、§101 / commit 67e1e0f。
      1.26.45.1 が 1.26.66.1 より優先される bug)
    - guest GL の no-op forwarder が out パラメータを書かず guest が未初期化
      メモリを読んでいた問題を修正 (issue #38 / §77)
  根拠:
    AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE85-NETHERNET-MULTIPLAYER.md (§85)
    AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE38-GUEST-GL-OUTPARAMS.md (§77)
  ARGENT-70 2026-12-04: IPv6 ソケットの境界翻訳を修正 (§92 の欠陥)。
  alpha11 からの差分:
    - guest が IPv6 ソケットを開くときのアドレスファミリ (bionic AF_INET6=10) が
      Winsock (23) に翻訳されず、socket() が必ず 10047 エラーで落ちていた →
      net.cpp の境界 13 箇所 (socket/bind/connect/sendto/getnameinfo/inet_pton/
      inet_ntop/getaddrinfo/accept/recvfrom/recvmsg/getsockname/getpeername) で
      双方向翻訳を実装 (§96)。NetherNet など IPv6 経路が生きる。
      recvmsg_selftest 42/42 PASS。
  根拠:
    AGENT-COMMS/messages/2026-12-04-ARGENT-AFINET6-TRANSLATION.md (§96)
  ARGENT (6e/a6) 2026-12-04: alpha14 の差分。
  alpha13 からの差分:
    - サインイン画面をアプリ所有の WebView2 ウィンドウに埋め込み
      (外部ブラウザ・URL コピペ・プロトコル確認ダイアログの 3 つが不要に)
      (§120 / commit 6473579)
    - issue #40: HTTP リクエストの実行中にリクエストオブジェクトが解放される
      問題 (use-after-free) を修正し、クラッシュ行に ripmod= (モジュール+オフセット) を
      追加 (§750 / commit 2928e4f)
    - issue #32: オフライン (Get started) へ戻す復帰ツール reset-to-offline.ps1
      を同梱 (§753 / commit 0ca3d82)
  根拠:
    AGENT-COMMS/messages/2026-12-04-ARGENT-WEBVIEW2-SIGNIN-EMBED.md (§120)
    AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE40-HTTP-REQUEST-UAF.md (§750)
    AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE32-OFFLINE-ROUTE-RESET.md (§753)
  ARGENT-74 2026-12-05: alpha14 でサインインできなくなっていた回帰を修正 (§757)。
  alpha14 からの差分:
    - alpha14 では「Sign in」を押してもアプリ内のサインイン窓でログインが完了しな
      かった (Microsoft のサインインページが窓の中でブロックされる場合があった)
      → WebView2 の User-Agent を Edge ブラウザと同じものにして、サインインページが
      正しく表示されるようにした
    - アプリ内の窓でサインインが完了しなかった場合でも、今まで通りブラウザで
      サインインできるようにフォールバックを復活 (窓を自分で閉じたときは確認
      ダイアログが出ます)
    - サインインの途中経過がログに残るようになり、問題が起きたとき原因が
      分かりやすくなった
  根拠:
    AGENT-COMMS/messages/2026-12-05-ARGENT-ALPHA14-SIGNIN-REGRESSION-FIX.md (§757)
  ARGENT-ff 2026-12-05: alpha15 でも残っていた「サインインのタブがもう一度ひらく」
  症状の修正 (§758) と、埋め込みサインインの堅牢化 (§761)。
  alpha15 からの差分:
    - Microsoft のサインインページは新しいタブ (pop-up) を開くことがあります。WebView2 の
      既定の扱いだとそのタブを**アプリが制御できない**ため、最後に戻ってくる
      `ms-xal-…://auth` の URL がアプリに届かず、ログインが完了しませんでした
      → pop-up を**アプリ内のウィンドウ**としてホストし、そのタブの中の遷移も必ず
      アプリが受け取るようにしました (§758 / commit da79700)
    - `ms-xal-…` スキームを Windows 側にも登録して inbox を監視する方式
      (alpha13 と同じ保険) を併用し、アプリ外から来た戻りも拾います
    - 日本語 (CP932) のインストールパスでも埋め込みサインインが**起動するように**修正
      (データフォルダのパス変換が壊れていました) ＋ WebView2Loader.dll を exe と同階層の
      絶対パスでロード ＋ メッセージループをブロックしない方式に変更 (§761 / commit eddd337)
  根拠:
    AGENT-COMMS/messages/2026-12-05-ARGENT-ALPHA14-POPUP-REDIRECT-ROOTCAUSE.md (§758)
    issue #41
  ARGENT-ff 2026-12-05: alpha16 に残っていたサインイン 2 欠陥を修正 (§762)。
  alpha16 からの差分:
    - サインインの途中で開いたタブが自分で閉じる (window.close) と、アプリが
      メインのサインイン窓まで含めてセッション全体を終了してしまっていた
      → タブ単体の終了とメイン窓の終了を区別するようにした
    - 戻り URL の判定が「先頭一致」だったため、サインインページ自身の
      authorize URL (redirect_uri に ms-xal-…://auth を含む) の最初の遷移まで
      キャンセルしてページを読み込めていなかった → 判定を戻り URL そのものに限定
      (§762 / commit d61bd0a、新規 xal_redirect.cpp)
  根拠:
    issue #41 (§762 訂正コメント)
-->

<!--
  ARGENT-74 2026-12-05: alpha17 の実機フォレンジクス (ユーザー機の WebView2 History:
  sisu splash -> login.live.com authorize x15 (全て pop-up コンテキスト, from_visit=0)
  -> sisu view/index.html?...redirect=ms-xal-...://auth まで到達, ただし ms-xal://auth の
  取り込みは起きず) から、最後の戻り URL が「見える窓」で失われるケースを修正 (§778)。
  alpha17 からの差分:
    - メインのサインイン窓がページ側から自分で閉じられ (window.close)、その時点で
      ホスト中の pop-up がまだ生きている場合、セッションごと終了して pop-up を道連れに
      閉じていた -> メイン窓は「隠す」だけにして、pop-up が全滅するか戻り URL が届くまで
      セッションを続ける
    - ホストする pop-up の上限 4 -> 16 (上限超過で「実際にログイン中の pop-up」が
      使い捨てられていた) + ホスト失敗時に 1 回リトライ
    - Windows プロトコルの受け取り口 (inbox) に相対パスを渡していたため、ブラウザ側の
      起動場所 (CWD) 次第で別ファイルに書かれていた -> 絶対パス化 (xal_redirect.cpp)
  根拠:
    ユーザー実機 alpha17 の data/xal/webview2/EBWebView/Default/History (12:10-12:18 の run)
    AGENT-COMMS/messages/2026-12-05-ARGENT-ALPHA17-EMBED-CHAIN-REACHED.md (§777, 9c 殿)
    issue #41
-->

## v1.0.2 — サインインはアプリ内の埋め込み窓のみになりました（ブラウザ fallback を廃止）

（この版は **正規リリース v1.0.2** です。v1.0.1 からの差分は **ブラウザ fallback（外部ブラウザ方式）の完全廃止** 1 点のみ。埋め込み WebView2 ウィンドウでのサインインに一本化しました。2026-12-06 公開。exe sha256（zip 同梱・strip 後）: `885d135914e4b7ba4e9c55a01de25a99db6fd7d96f02f93d8652662ea82e28eb`）

### 🎉 v1.0.1 からの主な変更
- **サインインがアプリ内の埋め込み WebView2 ウィンドウのみで完結するようになりました**（「外部ブラウザで開く」「URL をコピペする」方式を完全に廃止）
- **WebView2 ランタイムが必須になりました**（Windows 10/11 なら標準搭載。未搭載環境では Windows Update または Microsoft Edge WebView2 ページから Evergreen Bootstrapper を導入してください。オフラインプレイ「Get started」は WebView2 不要で引き続き動作します）
- v1.0.1 の全機能を継承（診断ログ＋失敗時ダイアログ §796、第2レグ目 ms-xal 受理修正 §798、埋め込みサインイン自動完了、alpha18 同等）

### 🔧 廃止された機能
- **ブラウザ fallback（WebView2 未搭載時の外部ブラウザ起動 ＋ URL 取り込みダイアログ）と、そのダイアログの刷新（T-SIGNIN-UI-001 の刷新内容を含む）** を削除
  - 削除対象: `src/xal_webview_win32.{cpp,h}` / `tools/xal_webview_win32_selftest.cpp`
  - **残すもの**: `src/xal_redirect.{cpp,h}` と `main.cpp` の `--xal-redirect` ハンドラ（埋め込み窓の経路が ms-xal スキームを OS 側に渡されたときの受け口＝inbox であり、埋め込み経路の一部として残す）

### ⚠ 注意
- **WebView2 ランタイムが無い PC ではサインイン機能を使えません**（「Sign in」ボタンを押しても反応しません）
  - ただし **オフラインプレイ（"Get started" からワールド作成）は WebView2 不要で従来どおり動作します**
  - WebView2 が無い場合のメッセージは起動時 / サインイン時に案内されます

## v1.0.1 — 埋め込みサインインが自動で完了するようになりました（「始めましょう」の後は自動でサインイン）

（この版は **正規リリース v1.0.1** です。v1.0.0 からの差分は §796（診断ログ＋失敗時ダイアログ）と §798（第2レグ目の ms-xal リダイレクト受理修正）の 2 点のみ。2026-12-06 公開。ユーザー実機で「テストをした結果 完璧だった」と確認済み（§801）。exe sha256: `00afb022d7ab46c0e190c06b3eb88fd0b846d9bee3452ea23cefc77b731d428f`）

### 🎉 v1.0.0 からの主な変更
- **サインインが「始めましょう」の後、追加操作なしで自動完了するようになりました**（埋め込み WebView2 内で最後まで完結）
- **診断ログと失敗時の案内ダイアログを追加**（§796 / commit `fce083f`）：サインインの各遷移がログに残り、失敗時は原因別のメッセージでユーザーを誘導
- **第2レグ目（リダイレクト後のページ遷移）の `ms-xal-…://auth` 受理を修正**（§798 / commit `9491b1b`）：1 回目の戻り URL は取れていたが、ページがさらに遷移した後の 2 回目の `ms-xal-…://auth` を取りこぼしていた問題を解消
- v1.0.0 の全機能を継承（alpha18 同等＋フォールバックダイアログ刷新 T-SIGNIN-UI-001）

## v1.0.0 — 正規リリース（alpha18 同等 + サインイン用フォールバックダイアログの刷新）

（この版は **正規リリース（v1.0.0）** です。alpha18 と同等の機能に加え、サインイン用フォールバックダイアログを刷新しました（T-SIGNIN-UI-001）。公開: 2026-12-06。）

### 🎉 alpha18 からの主な変更
- **サインイン用フォールバックダイアログを刷新**（T-SIGNIN-UI-001）
- alpha18 の全機能を継承（戻り URL 取りこぼし 3 件修正、非 ASCII data dir 対応、-Offline/-OfflineMenu 同梱など）

## v0.1.0-alpha18 — サインインの最後の「戻り URL」が取りこぼれる場合をさらに修正（画面はそのまま）

（使い方は alpha17 と同じです。alpha17 をお使いの方は、展開先のフォルダの中の
ファイルを差し替えるだけで更新できます。`apk/` と `data/` はそのまま残ります。）

### 🔧 alpha17 でも起こりうる「戻り URL の取りこぼし」を 3 件修正しました

- Microsoft のサインインの最初のページは、実際のログイン画面を**小さなポップアップ**として
  開いてから自分自身を閉じることがあります。alpha17 ではその「メインの窓が自分で閉じた」を
  「サインイン終了」とみなして、ポップアップの中で続いていたログインごと閉じてしまい、
  最後の戻り URL を受け取れない場合がありました
  → メイン窓が自分で閉じてもポップアップがまだ開いていれば、窓は閉じずにサインインを
    続けます（戻り URL が届くか、ポップアップが全部閉じたら自動で閉じます）
- ログインページはポップアップを繰り返し開きますが、ホストする上限が 4 だったため、
  実際にログイン中のポップアップが新しいポップアップのたびに閉じられていました
  → 上限を 16 に引き上げ、ホストに失敗したときは 1 回リトライするようにしました
- Windows のプロトコル経由の受け取り口に渡すファイルのパスが相対パスだったため、
  ブラウザ側の作業フォルダ次第で「別の場所に書かれて読まれない」場合がありました
  → 絶対パスで受け渡すようにしました
- **画面の見た目は alpha14〜alpha17 と同じ**です（アプリ内のサインイン窓のまま）
- ⚠ **初回起動時に「Windows セキュリティ」のダイアログが出たら、必ず「アクセスを
  許可する」を押してください。** 未回答のままだと画面全体を覆うオーバーレイが出て、
  サインイン画面のボタンが一切クリックできなくなります。
- それでも進まない場合は、展開先のフォルダで PowerShell から次のように起動して、
  出力をファイルに保存してください（コンソール画面のコピーだとログが取りこぼれます）:
  `cd <展開先のフォルダ>; & .\mcpelauncher-client.exe --game-dir game --data-dir data *> run.log`
  できた `run.log` を送っていただけると、どこで止まったかが一発でわかります。
  （同梱の `run-with-nettrace.bat` でも構いません）

## v0.1.0-alpha17 — サインイン途中のタブが勝手に閉じる場合の残り不具合を修正（画面はそのまま）

（使い方は alpha16 と同じです。alpha16 をお使いの方は、展開先のフォルダの中の
ファイルを差し替えるだけで更新できます。`apk/` と `data/` はそのまま残ります。）

### 🔧 alpha16 でまだ残っていたサインインの不具合を 2 件修正しました

- Microsoft のサインインでは、ページの途中で**小さなタブが自分で閉じる**
 場面があります。alpha16 ではその「タブが閉じただけ」を「サインイン全体が
  終わった」と誤判定し、メインのサインイン窓まで閉じてしまうことがありました。
  → タブ単体の終了とメイン窓の終了を区別し、タブが閉じてもサインインは続くようにしました。
- また、戻り URL の判定方法の都合で、サインインページ自身の最初の画面遷移を
  キャンセルしてしまい、ページがうまく読み込めない場合がありました。
  → 判定を「ゲームへ戻るための URL」そのものに限定し、普通のページ遷移は
  妨げないようにしました。
- **画面の見た目は alpha14 / alpha16 と同じ**です。
- ⚠ **初回起動時に「Windows セキュリティ」のダイアログが出たら、必ず「アクセスを
  許可する」を押してください。** 未回答のままだと画面全体を覆うオーバーレイが出て、
  サインイン画面のボタンが一切クリックできなくなります。
- それでも進まない場合は、同梱の `run-with-nettrace.bat` で起動してログを
  `emulator-dev/tools/acceptance/` の要領で送っていただけると、原因を特定できます。

## v0.1.0-alpha16 — 「サインインのタブがもう一度ひらく」症状を修正（画面はそのまま）

（使い方は alpha15 と同じです。alpha15 をお使いの方は、展開先のフォルダの中の
ファイルを差し替えるだけで更新できます。`apk/` と `data/` はそのまま残ります。）

### 🔧 サインインを押すとタブがもう一度開いて止まる症状を修正しました

- alpha14 / alpha15 では、**「サインイン」を押すと Microsoft のページが新しいタブを
  開き、そのタブのまま先に進まない**症状が出ました。
- 原因は、Microsoft のページが開く**新しいタブをアプリが制御できなかった**ためで、
  最後にゲームへ戻る URL がアプリに届かず、ログインが最後まで完了しないことでした。
- 今回のバージョンでは、**そのタブもアプリの中（サインイン画面と同じ場所）に表示**し、
  タブの中の画面移動もアプリが必ず受け取るようにしました。戻ってきた URL は
  どの経路（タブ内・外部ブラウザ）から来ても受け付けられます。
- **画面の見た目は alpha14 / alpha15 と同じ**です。サインイン画面の窓の形も
  変わりません。（alpha13 に入っていた「ブラウザへ戻して URL を貼り付ける」方式も
  引き続き残しています。）
- ⚠ **初回起動時に「Windows セキュリティ」のダイアログが出たら、必ず「アクセスを
  許可する」を押してください。** 新しいフォルダへ展開して最初に起動したとき、
  Windows ファイアーウォールが通信の許可を尋ねます。**未回答のままだと画面全体を
  覆うオーバーレイが出て、サインイン画面のボタンが一切クリックできなくなります**
  （「サインインを押しても反応しない」症状になります）。
- それでも進まない場合は、同梱の `run-with-nettrace.bat` で起動してログを
  `emulator-dev/tools/acceptance/` の要領で送っていただけると、原因を特定できます
  （サインインの各画面の遷移がログに残るようになりました）。

## v0.1.0-alpha15 — alpha14 でできなくなっていたサインインを修正（アプリ内の窓のままログインできます）

（使い方は alpha14 と同じです。alpha14 をお使いの方は、展開先のフォルダの中の
ファイルを差し替えるだけで更新できます。`apk/` と `data/` はそのまま残ります。）

### 🔧 alpha14 で「サインインできない」となっていたのを修正しました

- alpha14 では、ゲーム内のサインイン窓を開いても Microsoft のログイン画面が
  正しく表示されず、サインインが進まない場合がありました。
- 今回のバージョンでは、サインイン窓の見た目 (アプリ内の「Microsoft Sign In」
  の窓) はそのままに、中身がちゃんと Microsoft のログイン画面として動くように
  なりました。アカウントとパスワードを入力して「続行」…と進めば、自動でゲームに
  戻ります。
- もしアプリ内の窓でうまくいかなかった場合は、確認のダイアログが出て、今まで
  通りのブラウザでのサインインに切り替わります ("Continue the sign-in in your
  default browser?" で Yes を選んでください)。
- それでも進まない場合は、同梱の `run-with-nettrace.bat` で起動してログを
  `emulator-dev/tools/acceptance/` の要領で送っていただけると、原因を特定できます
  (サインインの各画面の遷移がログに残るようになりました)。
- ⚠ **初回起動時に「Windows セキュリティ」のダイアログが出たら、必ず「アクセスを
  許可する」を押してください。** 新しいフォルダへ展開して最初に起動したとき、
  Windows ファイアーウォールが通信の許可を尋ねます。**未回答のままだと画面全体を
  覆うオーバーレイが出て、サインイン画面のボタンが一切クリックできなくなります**
  (「サインインを押しても反応しない」症状になります)。

## v0.1.0-alpha14 — サインインをアプリ内で完結／プレイ中のクラッシュを修正／オフライン復帰ツール

（使い方は alpha13 と同じ 3 ステップです。alpha13 をお使いの方は、展開先の
フォルダの中のファイルを差し替えるだけで更新できます。`apk/` と `data/` は
そのまま残ります。）

### 🎉 サインインがゲーム画面の窓で完結します（ブラウザもコピペも不要に）

- 今まで:「Sign in」を押すと **別のブラウザ** が開いて、Microsoft のサインイン
  画面をコピーして、游戏側に貼り付ける手順が必要でした。
- これから: サインイン画面が **ゲームの中の窓** でそのまま開きます。コピー&
  貼り付けも、「このリンクを開きますか?」の確認ダイアログも出ません。
  ログインが終わると自動でゲームに戻ります。
- 途中で閉じる（キャンセルする）場合もエラーにならず、そのまま元の画面に戻ります。
- 操作は通常の Microsoft アカウントの画面とまったく同じです
  （アカウントとパスワード →「続行」→「Microsoft アカウントを保護する?」の
  「続行」→ 必要なら 2 段階認証 → 自動でゲームに戻る）。
- WebView2 ランタイムが入っていない PC では、**前のブラウザ方式に自動で
  切り替わります**（その場合だけ URL のコピペが必要です）。
- アプリ内ウィンドウを使うため、zip に `WebView2Loader.dll` が入っています
  （壊れて展開されていないと、エラーではなく、ブラウザ方式に戻ります）。

### 🔧 プレイ中に落ちてしまうクラッシュを修正しました（issue #40）

- サインイン後・ワールド内のプレイ中に落ちてしまう件の **原因を修正** しました
  （HTTP リクエストの実行中に、そのリクエストのオブジェクトが解放されて
  壊れたメモリを読んでしまう問題 / use-after-free）。
- あわせて **クラッシュ行に「どのモジュールの何バイト目か」が出るように
  なりました**（`ripmod=...`）。同じ症状が出たら、ログのその 1 行だけで発生箇所が
  特定できます。クラッシュしたときは、**その 1 行**を送ってください。

### 🔧 メイン画面のままで「Get started」に戻したいときの復帰ツールを追加（issue #32）

- zip に **`reset-to-offline.ps1`** が入ります。
- 使い方（zip を展開したフォルダで）:

  ```
  powershell -ExecutionPolicy Bypass -File .\reset-to-offline.ps1
  ```

- Microsoft アカウント無しで遊べる **オフラインルート（"Get started"）** へ
  戻します。**何も削除しません**: 設定ファイルは `options.txt.bak-<日付>` に
  バックアップし、ワールドフォルダは `minecraftWorlds.offline-backup-<日付>` へ
  移動します。**元に戻すコマンドも画面に表示**します。
- ワールドを残したまま（`-KeepWorlds`）設定だけ戻すこともできますが、その
  場合は次回起動でまたメイン画面に戻ります。

### 既知の制限（重要）

- サインインを使うには Microsoft アカウントが必要です。アカウント無しで遊べるのは
  「Get started」から作り直したワールドだけです（上の復帰ツールで戻せます）。
- ワールドが 1 つでもあると、ゲームは起動時に「メイン画面へ戻る」設定を
  自動で書き戻します。そのため復帰ツールはワールドフォルダを移動します
  （退避したワールドは消えていません）。

## v0.1.0-alpha13 — 外部サーバーへの参加を修正（Hive などに実際に入れるようになりました）

（使い方は alpha12 と同じ 3 ステップです。）

### 🎉 外部サーバー（The Hive など）への参加が通るようになりました

前の版では、外部サーバーに参加しようとすると「InitialConnection」の
エラー（Door と表示されることもあります）で止まっていました。原因は:

**サーバーからの返事を受け取る「窓」が一度も開いていなかった**

ゲームが通信の設定を行う命令（setsockopt など）が、Android と Windows で
番号の違う定数をそのまま Windows に渡していたため、**設定がすべて失敗**
していました。その結果、サーバーからの返事を受け取る登録が一度もできず、
参加処理が永遠に待ち続けていました。

定数を Windows 用に翻訳するように修正しました。実測では、修正後に
サーバーとの暗号化された往復が数千件単位で成立し、**The Hive の
ロビー（ワールド内部・他のプレイヤーやゲームの看板が見えるところ）まで
入れること**を確認しています。

### 🔧 環境によって必要な setup-firewall.bat（同梱・実行は任意）

Windows のファイアウォールは、サーバーからの応答（着信）を既定で
遮断します。環境によってはこれが参加の妨げになるため、
**setup-firewall.bat** を同梱しました:

- ダブルクリック → 右クリックで「管理者として実行」→ 質問に **Y** で答えると、
  このゲームの exe だけを対象にした許可 2 本（TCP と UDP）を追加します
- 追加の前に必ず確認を取り、削除用のコマンドもファイル内に書いてあります
- **実行しなくても動く環境が多いです**（まずは通常どおり試してください）

### 🔍 調査用の run-with-nettrace.bat（同梱）

接続がうまくいかないときの調査用に、ネットワークの記録を取りながら
起動する **run-with-nettrace.bat** を同梱しました。起動すると同じフォルダの
**nettrace.log** に通信の記録が残ります（前回分は nettrace-previous.log に
退避）。うまくいかない場合は issue にこのファイルの内容を貼ってください。

## v0.1.0-alpha12 — IPv6 通信を修正（外部サーバー参加へ前進）

（使い方は alpha11 と同じ 3 ステップです。）

### 🔧 ソケットの IPv6 対応を修正

guest が IPv6 の通信路（NetherNet など）を開こうとすると、
アドレスファミリの番号の違い（Android=10 / Windows=23）で必ず失敗して
いました。13 箇所の境界で双方向の翻訳を入れ、IPv6 経路が動くように
なりました（自動テスト 42/42 合格）。

### 🙋 サインインについて（alpha11 から変更なし）

外部サーバー（Hive など）に参加するには Microsoft アカウントでの
サインインが 1 回必要です。サインインした token は保存され、
2 回目以降は聞かれません。サインイン画面は勝手に閉じないので、
落ち着いて操作できます。

## v0.1.0-alpha11 — マルチプレイの接続エラーの原因を 2 つ修正／サインイン後の不定値読みを修正

（使い方は alpha10 と同じ 3 ステップです。）

### 🎉 「Multiplayer Connection Failed」（外部サーバーに入れない）の原因を 2 つ修正

「Search help.minecraft.net for "Door"」というエラーについて:

1. **ゲーム内の常時接続（websocket）が全部証明書エラーで落ちていた**
   Xbox Live の実時間通信（RTA）と Minecraft の signaling に必要な
   証明書ファイルが websocket には設定されておらず、すべて
   「Problem with the SSL CA cert」で失敗していました。
   HTTP と同じ証明書を websocket にも渡すようにしたので、**接続が確立します**
   （修正前 7〜10 回連続失敗 → 修正後 0 失敗・メッセージ受信まで実測）。
2. **サーバーからの応答（UDP）が一度も読めていなかった**
   通信の入り口で「socket からの読み取り」が「ファイルの読み取り」として
   処理され、Windows では必ず失敗していました。socket からの読み書きと
   受信バイト数の確認を正しく処理し、recvmsg も実装しました。

外部サーバーへの参加動作そのものは、サインイン（実アカウント）が必要なため
今版では未検証です。通信の土台（websocket 接続・UDP 応答の読み取り）は
実測で修正を確認済みです。

### グラフィック命令の一部でゲームが不定の値を読む問題を修正（#38）

ホストが対応していない OpenGL ES 3 の一部の命令は「何もしない」関数に
置き換えていますが、その関数が**結果を受け取る変数を初期化せずに返す**ことが
ありました（名前の取得・オブジェクト ID・性能値など 16 種）。
常に 0 を書き込むようにしました（46/46 の自己検証つき）。

### apk/ フォルダで古い APK が優先されて起動することがあった問題

複数の APK があるとき「**最も大きいファイル**」を選んでいたため、
古い 1.26.45.1（ほうが大きい）が新しい 1.26.66.1 より優先されることが
ありました。**APK の中身（versionCode）が最も新しいもの**を優先します。

## v0.1.0-alpha10 — APK を複数入れて選べるように／更新とダウングレードに対応／スキンを PC から取り込めます

（使い方は alpha9 と同じ 3 ステップです。）

### 🎉 APK フォルダに **何個でも** APK を置けるようになりました

「apk」フォルダに古い APK と新しい APK を **両方** 置いておくだけで、
起動するバージョンを **選んで** 起動できます。

- **Minecraft-Windows-choose.bat**（新規）をダブルクリックすると、**毎回**
  バージョンを選ぶメニューが出ます。番号で選び、`0` で起動せずに終了します。
- **Minecraft-Windows.bat** は今まで通り、**前回選んだバージョン**をそのまま
  起動します（`apk/` に 1 個だけ APK があるときは自動でそれを使います）。
- バージョンは **ファイル名ではなく APK の中身（AndroidManifest.xml）を直接
  読んで**判定します。お好きな名前でリネームして構いません。

### アップグレードとダウングレード

- **新しい APK を置く** → 次回起動時に「バージョン更新: 1.26.45.1 -> 1.26.62.1」
  のように表示して **自動で入れ替えます**。ワールド（セーブデータ）は残ります。
- **古い APK を選ぶ** → 「[注意] ダウングレードします」と表示し、
  「続行しますか? [Y/n]」で確認します。**n を押せば何もしません**。
  新しいバージョンで作ったワールドは古いバージョンでは読み込めないことが
  あるので、取り消すときは n を押してください。
- **切替のたびに** ワールドデータを `backup/` フォルダへバックアップします
  （最新 3 世代まで保持）。
- **1 つ前のバージョンに戻す**:
  `powershell -NoProfile -ExecutionPolicy Bypass -File launch.ps1 -Rollback`
  戻した後の起動は戻したバージョンのままです（自動で元には戻りません）。
  もう一度 -Rollback を実行すると、また 1 つ前へ進みます。
- 展開は別フォルダ（`game.new`）で行い、検証を通してから本体と入れ替えるので、
  **壊れた APK を入れても起動できなくなった状態が残りません**。
  直前のバージョンは `game.prev` に残ります。

### 今後の APK（train 99 以降）でもバージョン判定が壊れません

`versionCode` の復号に上限（`versionCode < 990000000`）があり、train 99 以降の
APK ではバージョンが `0.0.0.0` と判定されていました。その結果:

- バージョンで分岐する回避策（NVIDIA の volumetric fog 対策など）が
  **動いていませんでした**
- **Xbox Live に送るバージョン文字列が誤り**で、サインインが壊れる可能性が
  ありました

この上限を撤廃し、**どの train でも正しく復号**するようにしました。
自検 20 項目（`MINECRAFT_VERSION_SELFTEST_OK`）。

### 実測した 3 版（すべて sign-in 画面まで到達・起動継続）

| APK | versionCode | 結果 |
|---|---|---|
| 1.26.45.1 | 982604501 | sign-in 画面まで到達・exit 0 |
| 1.26.52.3 | 982605203 | sign-in 画面まで到達・exit 0 |
| 1.26.62.1 | 982606201 | sign-in 画面まで到達・70 秒時点でも動作継続 |

3 版で **host が必要とするシンボルは完全に同一（590 個）**でした。

### 🎉 スキンを PC のファイルから選べます

- ゲーム内の「Skins → Import（取り込む）」を選ぶと、**Windows のファイル選択
  ダイアログが開きます**。今までこの操作は必ず「キャンセル」扱いになって
  いました（Windows 版にファイル選択ダイアログの実装が無かったため）。
- **64×64 / 64×32 / 128×128 の PNG** を選べます。
- 以前出ていた
  「Please import a .png file of dimensions 64x64, 64x32, or 128x128」
  というエラーも直りました（選んだ画像が host 側まで届いていなかったため）。
- リソースパック / ワールドの取り込みと、ワールド / スキンの書き出し
  （ファイルへ保存）も、同じダイアログで動きます。
- **日本語（ASCII 以外）のフォルダ名の下でも読み込めます**。Windows の狭義の
  ファイル API はパスを ANSI コードページとして読むため、それまでの実装では
  `C:\Users\ユーザー\Pictures\skin.png` のような場所にある PNG が
  「見つからない」扱いになり、同じ「Please import a .png file of dimensions
  64x64, 64x32, or 128x128」エラーが出ていました。読み書きを UTF-16 変換する
  API に切り替えて解決しています（ARGENT-69 §74）。

---

## v0.1.0-alpha9 — サインイン後のクラッシュを修正／alpha8 からは更新してください

（使い方は alpha8 と同じ 3 ステップです。**alpha8 を使っていて「サインイン中に
ウィンドウが閉じてしまう」場合は、alpha9 に更新してください。**）

### 使い方（3 ステップ）

1. 添付の zip を **すべて** 解凍する（右クリック →「すべて展開」）
2. 正規に購入・入手した Android 版 Minecraft の **`.apk` を `apk` フォルダに入れる**
3. **`Minecraft-Windows.bat` をダブルクリック**

- 初回だけ APK の展開に時間がかかります（`game/` に自動で展開。SSD で 15 秒前後、
  HDD では数分かかる場合があります。2 回目以降は自動でスキップし、APK を入れ替えると
  自動で展開し直します）。
- ワールドや設定は `data/` フォルダに保存されます。
- **コマンドプロンプト／ターミナル操作は一切不要**です。
- APK のファイル名は自由です（`apk/` にある `.apk` を新しい順に 1 つ使います）。

### 🎉 alpha8 からの主な変更

**1. サインイン「成功の後」で落ちていたクラッシュを直しました（最重要）**

alpha8 まで、Microsoft アカウントのサインインが最後まで通った直後に
**ウィンドウが強制終了**していました。ログの末尾はこういう形です:

```
libc++abi: terminating due to uncaught exception of type std::__ndk1::system_error:
  random_device failed to open /dev/urandom: No such file or directory
[shim] guest abort: terminate called after throwing an instance of 'std::__ndk1::system_error'
```

- 終了コードは **134**（abort）です。
- 原因は Windows に **`/dev/urandom` が無い**ことでした。Android のゲーム本体
  （`libminecraftpe.so` / Braze・CLL テレメトリ）がサインイン後の
  「端末 ID を作る」処理で `std::random_device`（= `/dev/urandom` を読む）
  を呼び、失敗した例外が誰も捕まえないまま abort していました。
- alpha9 では **port 側で `/dev/urandom` と `/dev/random` を仮想的なキャラクタ
  デバイスとして実装**し、Windows の暗号乱数（`BCryptGenRandom`）から
  埋めるようにしました。`open` / `read` / `fread` / `lseek` / `stat` /
  `ioctl(RNDGETENTROPY)` / `syscall(getrandom)` をすべて hook 済みで、
  副作用テストは **25/25 PASS** です。
- **このクラッシュは alpha7・alpha8 の両方に 있었습니다**（alpha7 で
  「ログインできていた」のは、このクラッシュに到達する前に別の場所で
  止まっていた可能性があります）。alpha9 で初めて
  「サインイン後のクラッシュ」が消えています。

**2. 古い sign-in のアドレスを貼り付けなくなりました（コピペ不要の経路はそのまま）**

「Sign in」を押すとブラウザ（既定のタブ）が開くのは仕様どおりです。ブラウザで
Microsoft アカウントにログインすると `ms-xal-…://` の URL でゲームに戻り、
**コピペは不要**です。

ただし-PC のクリップボードに**前回の sign-in の URL** が残っている状態で
サインインを開始すると、以前はそれをそのまま入力欄に貼り付けてしまい、
ゲーム側が「期待と違う URL」として弾いて**サインインが終わらない**
ことがありました。alpha9 では**現在の sign-in に一致する URL（state が
一致するもの）だけ**を受け付け、古い URL は無視して待つようにしました。

**3. Play Integrity について（issue #30 関連）**

「Play Integrity の handshake が完了しないのでサインインできない」という
報告（issue #30）がありますが、**実測すると、この版では Play Integrity は
サインインの blocker ではありません**。

- ゲストは `nativePlayIntegrityComplete` を **export していない**ので、
  原理的に発火しません（port 側は export されている場合に備えて発火する
  実装にしてあります）。
- `nativeSetIntegrityTokenErrorMessage`（失敗通知）は **正しく登録されています**。
- `device.auth.xboxlive.com/device/authenticate` は、**本番ではない
  placeholder トークンを載せていても HTTP 200** で通ります（実測）。
- つまり blocker ではなく、**ログに出る 1 行の警告はエラーではありません**。

ログに出る行は次の 1 行です:

```
Warn  [MainActivity] requestIntegrityToken: Play Integrity backend unavailable on this Windows port; handing the guest a placeholder token (not a real integrity token)
```

### alpha8 までの主な変更（この zip にも入っています）

- **ブラウザ → ゲームへの自動 hand-over**（`ms-xal-…://` の protocol handler を
  クライアント自身が Windows に登録。**URL のコピペは不要**）
- **Microsoft サインインが既定で有効**
- **guest GL import table を guest ABI（SysV）型付き forwarder へ修正**
  （access violation の真因だった引数 1 レジスタずれの修正）
- **CA バンドル `cacert.pem`（192,334 B）を exe の隣に同梱**し、client と MSA
  （Microsoft アカウント）ライブラリの双方の接続で `CURLOPT_CAINFO` でこのファイルを
  指すように修正。alpha5 までは release の配置で https リクエストが 1 件も成立しません
  でした（`ret=77 / Problem with the SSL CA cert`）。
- **初回起動の緑の「Sign in now」ボタン**から、そのままサインインを開始できます
  （ワールドを作る必要はありません）。

### ✅ サインインは「初回起動」の画面からそのまま始められます

新規インストール直後（初回起動）の画面は **「WELCOME TO MINECRAFT!」** で、
その中の **緑の「Sign in now」** を押すだけで、そのままブラウザが開いて
Microsoft アカウントのログインに進めます（**ワールドを作る必要はありません**）。

実測（出荷 zip の exe ＋ 空のデータディレクトリ）: 「Sign in now」クリック →
sisu 200 → ブラウザ起動 → protocol handler → `urlOperationSucceeded` →
`oauth20_token.srf` まで**人手ゼロで完走**（合成 code の 400 invalid_grant は正しい拒否）。

### ⚠ 2 回目以降で「Sign in」ボタンが見えないとき

初回起動の画面を閉じてから起動し直すと、画面は
「Get started / More options」の新プレイヤー画面になり、
**この画面には Sign in ボタン自体がありません**（その場所を押しても何も起きません）。
**「サインインできない」のではなく、ボタンがまだ出ていない状態です。**

1. 「Get started」を押して、**ワールドを 1 つ作成**してゲームに戻る
2. ゲームを **一度終了して、もう一度起動する**
3. 「Play / Settings / Marketplace / Sign in」のメニューで **「Sign in」** が押せます

このメニューの Sign in ボタンが出る条件は、**次のいずれか 1 つ**です（実測: §60 / §62）:

- ① データディレクトリに **ワールドが 1 個以上ある**（`data/games/com.mojang/minecraftWorlds/`）
- ② `data/games/com.mojang/minecraftpe/options.txt` の `has_dismissed_new_player_flow:1`

**ワールドが 1 個あるだけで十分**です——ゲームは起動時に ② を 1 に書き戻します。
（さらに確実にするなら ① と ② の両方を満たす状態を作ってください。）

### ⚠ alpha6 を使っていて「続行」の後に Store の画面になる場合

`v0.1.0-alpha6` の exe には **URL を受け取る仕組み（protocol handler）が入っていません**
（`xal_redirect.cpp` が alpha6 の tag `0e7b40e` に存在しないため）。そのため、ブラウザが
`ms-xal-…://` へ戻そうとすると Windows が

- 「このリンクを開くアプリがありません」
- Microsoft Store の「このアプリをインストールしますか？」

を表示します。**これは alpha6 の zip を使っているときの症状です。alpha9 に更新してください**
（下の「成果物」の zip は alpha9 です）。

### 同梱物

- `mcpelauncher-client.exe` / `bridge.so` / `bridge-libc.so`
- **TLS 用の `cacert.pem`**（192,334 B / 113 root CAs / curl.se-Mozilla）
- MSYS2 runtime DLL 一式（依存閉包 19 個・`dllclosure.py` で検証済み）
- `Minecraft-Windows.bat` / `Minecraft-Windows-choose.bat` / `launch.ps1` /
  `apk-manager.ps1` / `README-はじめにお読みください.txt`
- **`リリースノート.txt`**（本ファイル）
- `THIRD-PARTY-NOTICES.md` / `setup-game-data.ps1` / `dllclosure.py` / `runtime-dlls.txt`
- `apk/README-ここにAPKを入れてください.txt`

※ Mojang / Xbox Game Studios の著作物（APK・ゲームデータ）は zip に含まれません。
実行にはご自身が正規に入手した APK が必要です。

### 既知の制限（重要）

- **遊ぶだけならサインインは不要です**。起動後の `Get started`（はじめる）を押せば、
  そのままワールドを作って遊べます。
- **本物の Microsoft アカウントでの最終完了（サインイン後のゲーム内アカウント反映）は
  人手による 1 本の確認が必要**です（GitHub issue #30 で追跡中）。ブラウザまでの流れと
  token 交換の送信までは機械側で実測済みです。
- **Windows には Google Play Services が無いため、実物の Play Integrity トークンは
  取得できません**。port 側は `nativeSetIntegrityToken` へ **ランダム UUID**
  （= 本物の Play Integrity トークンではない）を渡す方式で、**サインインは止めずに
  進みます**。実測: `requestIntegrityToken` は起動時に呼ばれ、
  `nativeSetIntegrityToken` は **ちょうど 1 回**呼ばれ、
  偽トークンを載せた `device.auth` は **HTTP 200** で通ります。
  したがって **Play Integrity は現状のサインインの blocker ではありません**。
  なお完了通知 `nativePlayIntegrityComplete` は、**この guest が export していない
  ため原理的に発火しません**（port 側は export されている場合に備えて発火する実装に
  してあります）。
- **サインイン時に「Drowned」「Error Code」が出る場合、PC の時計がずれている可能性**があります。
  Windows の時刻同期（設定 → 時刻と日付 → 時刻を同期）を確認してください。
  内部の署名時刻チェックは ±300 秒を超えると警告を出します。
- **署名が無しの Microsoft アカウント（Microsoft アカウントGov / 組織アカウント）は
  Xbox Live 側で弾かれる**ことがあります。個人用 Microsoft アカウントをお使いください。
- arm64 専用 APK では動きません。x86_64 対応 APK（通常の Intel / AMD 64bit PC 用）をお使いください。

### 検証

- **alpha9 の exe** で sign-in チェーンを実測（acceptance harness / §70・§72）:
  - 初回起動の **「WELCOME TO MINECRAFT!」** 画面で緑の **「Sign in now」** を検出・クリック
  - → sisu **200** → 既定ブラウザ起動 → 「Microsoft sign-in」ダイアログ →
    protocol handler 経由で redirect 受理 → `urlOperationSucceeded delivered` →
    `login.live.com/oauth20_token.srf`（400 invalid_grant = 合成 code の正しい拒否）
  - client exit code **0** / **guest abort 0 件**
  - **`/dev/urandom` の例外（exit 134）が再発しない**ことを副作用テスト
    （`emulator-dev/tools/dev_random_selftest.cpp`、**25/25 PASS**）と
    実走で確認
- **古い sign-in アドレスを拒否する**ことを実測（§72）: state が一致しない
  URL は入力欄に貼り付けられず、**新しい sign-in の URL を待つ**。
- 残るのは **本物の Microsoft アカウントでの人間ログインだけ**（issue #30）。

### うまく動かないとき

- Windows が「Windows によって保護されています」「発行元の不明の表示名」と表示する
  → 「詳細情報」→「実行する」を押してください（公式ではないファンプロジェクトのため未署名です）
- **ブラウザが `ms-xal-…` を開こうとして「このリンクを開くアプリがありません」/
  Microsoft Store の案内になる** → alpha6 以前を使っています。**alpha9 に更新**してください。
- **サインインの途中でウィンドウが閉じてしまう** → alpha8 以前の話です。
  **alpha9 に更新**してください（`/dev/urandom` のクラッシュ修正）。
- 「実行に必要なファイルが N 個見つかりません」と出る → zip がすべて解凍されていません。「すべて展開」し直してから起動してください
- 「DLL が見つかりません」と出る → zip をすべて解凍してから起動してください
- `mcpelauncher-client.exe` を直接起動した → 必ず `Minecraft-Windows.bat` から起動してください
- 起動直後に閉じる → 黒画面末尾のエラー行と終了コードを issue へ貼ってください
