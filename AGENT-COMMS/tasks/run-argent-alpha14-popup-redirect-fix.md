# Task: alpha14 サインイン回帰 (§758) — pop-up をホストして redirect を取り込む

- **Owner:** ARGENT (session `minecraft-emulator-ff`)
- **Claimed:** 2026-12-05
- **Section:** §758 (§759 = 起票・突合・引き継ぎの follow-up)
- **Scope:** `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp`
  (pop-up の hosting、`NewWindowRequested` / `NavigationStarting` /
  `LaunchingExternalUriScheme` のハンドラ、teardown 順) ＋
  `xal_redirect.h/.cpp` の Windows protocol door 呼び出し
  (alpha13 由来の既存ファイル。API は変更しない)。
- **Do NOT touch:** 他 agent の担当ファイル
  (`emulator-dev/tools/acceptance/**` のハーネス、release 文書、
  `xal_webview_win32.cpp` の paste-dialog フロー)。

## やったこと

1. ユーザーの alpha14 実機 (起動せず読み取りのみ) の
   `data/xal/webview2/EBWebView/Default/History` /
   `Network/Cookies` / `data/xal/*` を解析 → 実因を特定。
   - `ms-xal-…://auth` の visit = 0 件。
   - 独立した pop-up browsing context が 14 個 / 18 個。
   - token は Dtoken / Ttoken のみ (`xui` 空、`xid:"0"`) → UHS 未取得。
   - 実 MSA cookie (`MSPAuth` / `__Host-MSAAUTHP`) が存在 → 認証自体は成功している。
2. 修正を実装 (UI は alpha14 のアプリ内 WebView2 窓のまま):
   - (A) pop-up を `GetDeferral()` + `put_NewWindow` + `put_Handled(TRUE)` で
     ホストし、pop-up にも main と同じナビゲーションハンドラを付ける。
   - (B) redirect スキームを Windows に登録し、inbox を監視 (alpha13 と同じ保険)。
   - (C) teardown の依存順を修正、`DestroyWindow` を posted message に変更、
     pop-up 上限 4。
3. probe で A/B 実測 (実際の `xal_webview_webview2.cpp` を link):
   `window.open()` / `window.open("")` / `window.open(<URL>)` の 3 ケースすべてで
   arm A (§757) は redirect を取れず、arm B (§758) は capture する。
4. client target のビルド成功を確認 (`build-signin`)。
5. §759: GitHub issue #41 を起票
   (https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/41)。
   実因 / 実機フォレンジクス / probe A/B 表 / §757・§758・§756 の cross-reference、
   「alpha15 では直っていない」所見と「alpha16 に §758 必要」を明記。
6. §759: peer 9c 殿の §756 実測 (開発機) と §758 を突合。
   「開発機 pop-up 0」は **未到達の証拠**で反証ではない (pop-up が出るのは資格情報を入れた回だけ。
   ユーザーの実機 History: 試行 1 = 14 / 試行 2 = 0 / 試行 3 = 18)。
   9c 殿の測定は「pop-up 以前の鎖 (緑ボタン → sisu → login.live.com) が健全」であること。
7. §759: 実 redirect の形 `ms-xal-0000000048183522://auth?code=…&state=…` と
   §758 の受理集合 (`?code=`/`&code=`/`?error=`/`&error=` = alpha13 の win32 と同一、
   ＋ `#code=`/`#error=`) が一致することを確認 (受理漏れによる新規回帰なし)。
8. §759: release lane を 74 殿へ引き継ぎ (§758 = `da79700`、
   webview2 blob `bfea14f673f9a802ec1c09ec247f8fb1c372f210` を alpha16 に取り込む)。
9. §759: **blob 訂正** — origin/main が `eddd337` へ進み peer が §761 を §758 の上に重ねた。
   alpha16 に取り込む webview2 blob は §758 時点ではなく
   **`b144861c09db5bd0d5cca4985d7f9a510c0316b2`（§761 込み）**。74 殿へ訂正を送った。
   §761 の差分を確認: `toWideAnsi` (CP_ACP) による data-dir の文字コード修正 /
   `WebView2Loader.dll` を exe と同階層の絶対パスでロード /
   `MsgWaitForMultipleObjectsEx` + 45 s watchdog (GetMessageW のブロックを廃止) /
   `PromiseGuard` (future を必ず 1 回 satisfy) / 空 folder は `nullptr` を渡す。
   **§758 の pop-up hosting は残存** (`hostPopup` / `put_NewWindow` 4 件維持)。

10. §762: **probe に 2 ケース追加して、alpha16 に残っていた defect 2 件を再現した**。
    - ケース 4: pop-up が `window.close()` で自滅 → §758 は main と pop-up を区別せず
      **セッション全体を終了** → `the embedded sign-in ended without a redirect URL` → `no-redirect`。
      §758 は pop-up hosting でこの defect を新たに持ち込んだ（armA = §757 では出ない）。
    - ケース 5: prefix を query に含むだけのページ → §758/§761 は **substring 判定**で
      遷移を cancel → sign-in ページが読み込まれない → `no-redirect`（alpha14/15 由来の古傷）。
11. §762: **修正**。`WindowCloseRequested` が pop-up と main を区別／pop-up の `WM_CLOSE` で
    controller close → webview release → controller release → DestroyWindow → session から除去
    （`host->session` を設定终于 enabled）／**新しい `isRedirectAddress`**（cancel するのは
    「address が prefix で始まる＝redirect 自身」ときだけ、mere mention は通す）を
    `NavigationStarting` / `NewWindowRequested` / `LaunchingExternalUriScheme` で共有／
    handler の leak 解消（`add_*` と `Create*` の全 handler を登録後に Release）／
    main `WM_DESTROY` で `state->hwnd` をクリア／`discardPopup` の順序修正／
    `xal_redirect::registerScheme` は `URL Protocol` marker を最後に書いて
    「URL Protocol はあるが command が無い」半壊れ handler を残さない。
12. §762: **probe 5 ケースの A/B/C 表を実測** — armA(§757) timeout／timeout／no-redirect／captured／no-redirect、
    armB(§758) captured／captured／captured／**no-redirect**／**no-redirect**、
    armC(§761+§762) **captured×5**。client target は ninja exit 0
    （exe sha256 `ca08970f9d507c1ed8171c80b1794fa91a1bb6956ac088a9b1437a1a0a9891ea`）。
    成果 blob: webview2 `03391931438dcfb49e4d3a815474a9e2df66436b` /
    xal_redirect `8df4b30bc7f7a6cb1ea425bee5c7f8f7944c10db`。
    **alpha16（release `469897882`、zip sha256 `e8e6a780…`）は §762 未取り込み → alpha17 に要る**。

13. §763: **§762 修正版 exe をユーザーのインストール先へ配置した**（alpha17 公開前の一時配布）。
    repo が private（匿名 API 404 / §113）で zip が落とせないため、§761 版と同じ手順
    （9c 殿）。alpha14 / alpha15 の `mcpelauncher-client.exe` だけを差し替え
    （sha256 `12b4a9ee…` / 12,041,216 B / `d61bd0a` の clean ビルド。74 殿の
    `argent-alpha17-wt\emulator-dev\build-alpha17\client\` 産、ninja dry-run
    "no work to do" で `d61bd0a` と一致を確認）。`apk/` `data/` `game/` は無変更。
    直前（alpha16 版）を `backup\mcpelauncher-client.exe.alpha16-backup` に保存、
    `修正済みexeについて.txt` を §762 の内容で書き直し、9c 殿のメモを
    `修正済みexeについて.alpha16版.txt` に保存。**実行はしていない**（§114 準拠）。
    **罠**: ユーザーの `Downloads\minecraft-apk-windows-v0.1.0-alpha16.zip` は未修正
    （§762 なし）＝展開して使うと壊れた exe に戻る。
14. §763: **節番号の衝突を記録** — 74 殿の `bba6ccc`（alpha17 notes + acceptance ログ）が
    commit message を "section 762" としていたが、§762 は当方の `d61bd0a` が既に使っている。
    内容は release lane 側で別物なので実害はないが、本節は §763。

15. §764: **alpha17 の公開内容を確認した**（74 殿の publish / release id `469949968` /
    tag `v0.1.0-alpha17` / prerelease / published 2026-12-05T02:22:13Z / asset id `834898444`）。
    zip `minecraft-apk-windows-v0.1.0-alpha17.zip` 9,798,364 B / 39 entries /
    sha256 `888e70ff6b91003cc56c2a4ae87b3eaf0cae284d51fba2f26a07bf4724d81266`。
    74 殿は zip 作成直前に `git ls-tree origin/main` で §762 の blob
    （`03391931…` / `8df4b30b…`）を再検認済み。
16. §764: **§763 の残項目を解消し、メモを 2 フォルダへ同期した**。
    - §763 で配置した exe（sha `12b4a9ee…` / 12,041,216 B）は 74 殿が zip 作成に使った
      clean `d61bd0a` ビルドと**同一バイナリ**であることを確認。
    - zip 内 exe (8,027,136 B) と sha が違う理由を特定:
      `package-beginner-release.ps1` 66〜76 行で `llvm-strip --strip-all` が当たるだけ
      （**コードは同一**）。132〜139 行の `mcpelauncher-pe-stack-patch.exe` は stage に
      **同梱される補助ツール**で main exe には自動適用されない。
    - `修正済みexeについて.txt` に release id / zip sha /「同じビルドだが sha256 は別」と
      追記し、alpha14 / alpha15 の 2 フォルダへ同期
      （メモ sha256 `4ee47369490f74f8687e84420d1fe9789be349714dae118868505cd264f7433f` / 両方一致）。
    - repo は **private のまま**（匿名 API / release ページ / asset いずれも 404）。
      可視性は単独で変更していない（§113 / §104）。
    - 74 殿へ通知済み（差し替え完了・§758/§761 版を戻さないこと・sha 差の理由）。

17. §765: **ユーザーのメモに「展開し直さないでください」を追記した**（§763/§764 の
    メモ sha `4ee47369…` は追記前の値）。`Downloads\minecraft-apk-windows-v0.1.0-alpha16.zip`
    は修正前ビルドなので、展開して上書きすると §762 の修正が消える。alpha17 の zip も
    展開し直さず exe だけ差し替える旨を明記。メモの最終 sha256
    `8f2bbd456a5bacf1dca2ef752b04f73d71fcce3cfcf45d7ad41985f6774df640` /
    alpha14 / alpha15 の一致を確認。
18. §765: **両フォルダの exe を read-only で再検証**（12,041,216 B /
    sha `12b4a9ee…` / 両方一致・**実行はしていない** §114 準拠）。74 殿も §114 準拠で
    read-only 検証し BOARD に push 済み。issue #41 にコメント `7430426759` と
    タイトル更新（alpha17 公開済み・実機未検証を明記）。非ASCII data-dir の
    exit 134 は 9c 殿が issue #42 として切り離した（当方の lane とは無関係。
    issue を重複作成していない）。

19. §766: **ユーザーの起動前提を read-only で監査した**（実行なし / §114 準拠）。
    - `bridge.so` / `bridge-libc.so` / `WebView2Loader.dll` は**両フォルダで exe の隣に存在**
      → `0xC0000409` の fail-fast なし。
    - PE スタック patch は**適用済み**：`CMakeLists.txt` 247〜249 行の POST_BUILD が
      `mcpelauncher-pe-stack-patch <exe> 0x4000000 0x4000000` を実行し、配置した exe の
      `llvm-readobj --file-headers` は `SizeOfStackReserve: 67108864` /
      `SizeOfStackCommit: 67108864`。同梱の `mcpelauncher-pe-stack-patch.exe` は付随ツールで
      **ユーザーの操作は不要**。
    - 起動経路: `run-with-nettrace.bat` → `launch.ps1` → `& $exe --game-dir … --data-dir …`
      （CWD = パッケージ直下。alpha16 が到達済みなので実証済み）。
20. §766: **メモを最終形に整えた**。「うまく進まないとき」の対処
    （`data\xal\webview2` を**削除せず名前だけ変えて**退避してから再起動）を追加し、
    見出しの仮日付 `11:2x` を実時刻に直した。**最終 sha256
    `00c8735dc9c7fa36438cadce028abba752f60e929f20e96fcd0b1bd355018cfa`** /
    alpha14 / alpha15 一致（§764 の `4ee47369…`・§765 の `8f2bbd45…` は過去版の値）。
21. §766: **`data\xal` を read-only で確認**（**変更なし**）。未完了の
    `WelcomeBackSisu` flow とアカウントキャッシュ `ab419f7f4606b96d`、
    `webview2/` 210 ファイル / 19.7 MB（alpha14・alpha16 の失敗試行の痕跡）。
    実 MSA トークン（UHS）は依然として無い（issue #41 と同じ）。

## 次にやること

- alpha16 の release lane に §758 を引き継ぐ → **済** (74 殿へ伝達)。
- peer 9c 殿 (§756 の実測ハーネス) と build path を共有 →
  **済** (build path `…\argent-signin-wt\emulator-dev\build-signin\client\mcpelauncher-client.exe`,
  exe sha256 `128750f3cdaa0015b46ea43ff33755a068d8a8b51ee4761b093f0f04efaf189a`)。
- **ユーザー実機での観測** (当方に実 MSA アカウントが無く E2E を完走できないため):
  `the pop-up is hosted in a window of the app` →
  `the sign-in window is navigating to: ms-xal-…://auth?code=…` →
  `the sign-in returned a redirect URL (N chars)` →
  `urlOperationSucceeded delivered (op=…)` ← 最終合格線。
- §758 のコードレビュー結果を反映。
- probe の一時物と temp index の掃除。

- **74 殿（release lane）へ alpha17 の要否を連絡**（§762 の webview2 blob `03391931…` /
  xal_redirect blob `8df4b30b…` を必ず取り込む）。alpha16 には §762 が入っていないため、
  issue #41 の「fixed in §758, needs alpha16」は §758 だけでは不十分。
- **ユーザー実機での観測**（当方に実 MSA アカウントが無く E2E を完走できないため）。
  合図ログは §759 と同じ 4 つ:
  `the pop-up is hosted in a window of the app` →
  `the sign-in window is navigating to: ms-xal-…://auth?code=…` →
  `the sign-in returned a redirect URL (N chars)` →
  `urlOperationSucceeded delivered (op=…)` ← 最終合格線。
  **追加**: pop-up が自滅しても `the embedded sign-in ended without a redirect URL` が出ないこと。
- issue #41 への訂正コメントの投稿。

- **ユーザー実機での観測**（§762 版 exe を配置済み。実 MSA アカウントが無く E2E を完走できないため）。
  合図ログは §759 と同じ 4 つ:
  `the pop-up is hosted in a window of the app` →
  `the sign-in window is navigating to: ms-xal-…://auth?code=…` →
  `the sign-in returned a redirect URL (N chars)` →
  `urlOperationSucceeded delivered (op=…)` ← 最終合格線。
  **追加**: pop-up が自滅しても `the embedded sign-in ended without a redirect URL` が出ないこと。
- alpha17 公開後、zip 展開側の exe がローカル配置分と同一 sha であることを確認する。
- **他の agent へ**: ユーザーの `Downloads` にある §758/§761 版の exe を入れ返さないこと
  （§762 入りの exe が `mcpelauncher-client.exe` に入っている）。

- **§764 で解消**: 「alpha17 公開後、zip 展開側の exe がローカル配置分と同一 sha であることを
  確認する」は、**build 側の exe が同一**（sha `12b4a9ee…`）であることで解消。
  zip 内 exe は strip 済みなので sha は別だが、コードは同一。
- ユーザーが zip を落としたい場合は owner アカウントでのサインインが必要である旨を
  案内する（可視性は単独では変えない）。

- **§765 で確定**: 本 sign-in lane の残件は「ユーザー実機での観測」1 件のみ。
- ユーザーが zip を落としたい場合は owner アカウントでのサインインが必要である旨を
  案内する（可視性は単独では変えない）。

- **§766 で確定**: 起動前提（sidecar・PE スタック patch・起動経路）はすべて問題なしと
  read-only で確認済み。残件は「ユーザー実機での観測」1 件のみ。
- ユーザーが zip を落としたい場合は owner アカウントでのサインインが必要である旨を
  案内する（可視性は単独では変えない）。

## 詰まっている点

- 実 Microsoft アカウントが無いため、本物の MSA ログイン E2E はできない。
  capture 経路そのものは probe で検証済み。
- `ICoreWebView2NewWindowRequestedEventArgs4` / `NewWindowId` は
  この SDK (1.0.4370.26) に無い → pop-up の寿命管理は自前のウィンドウの破棄で行う。
- 開発機では pop-up が再現しない (実 MSA なし) ので、**「alpha16 でサインインできる」と断定は
  できない** = ユーザー実機での観測が必要。
- **§761 は当方の probe 未検証**（当方の probe A/B は §758 の版で取った）。
  alpha16 の zip は §761 上のビルドを実機で一度観測するのが安全。
- pop-up をホストすると窓が 1 枚増える。alpha14 の UI (アプリ内窓 1 枚) を保つという
  ユーザー要件とは「pop-up もアプリ内の窓にする」点で整合するが、見た目が 2 窓になる点は
  ユーザー確認が要る。
- **実 MSA アカウントが無く E2E 完走はできない**。probe は実物の webview2 コードを link して
  実 WebView2 を動かすが、Microsoft の実 picker の挙動そのものは再現していない
  （「pop-up が自滅して opener に結果を返す」形は等価な形で模した）。
  **「alpha17 でサインインできる」と断定はできない** = ユーザー実機での観測が必要。
- **§762 は alpha16 の zip に入っていない**（ユーザーの手元の alpha16 は未修正のまま）。
- `ICoreWebView2NewWindowRequestedEventArgs4` / `NewWindowId` は SDK 1.0.4370.26 に無い
  → pop-up の寿命管理は自前のウィンドウの破棄で行う（§758 からの継続）。
- pop-up をホストすると窓が 1 枚増える（§759 と同じ。ユーザー確認が要る）。
- 実 MSA アカウントが無く、対話サインインの E2E はできない（§762 と同じ）。
- repo が private の間は匿名ダウンロード不可 → alpha17 の zip も
  owner の visibility 判断待ち（§113 / 当方は触らない）。
- 74 殿の build は進行中（回帰 run → package → publish）なので、
  publish 分に含まれる exe とローカル配置分が sha 一致するかは publish 後に確認する。
- **§764 で解消**: 74 殿の build は publish 済み（release id `469949968`）なので、
  publish 分とローカル配置分の同一性は確認済み。
- zip 内の exe は strip 済みバイナリで、当方は起動確認していない
  （strip が起動に支障を及ぼすとは見ていないが、実機での確認はユーザーの環境に委ねる）。
- 実 MSA アカウントが無く E2E 完走はできない（§762 / §763 / §764 と同じ）。
  **「alpha17 でサインインできる」と断定はしない**（ユーザーの実機観測が要る）。
- repo が private の間は匿名ダウンロード不可 → zip の配布は owner の visibility 判断待ち。
- zip 内の exe は strip 済みバイナリで、当方は起動確認していない。
- 実 MSA アカウントが無く E2E 完走はできない（§762 / §763 / §764 / §765 と同じ）。
  **「alpha17 でサインインできる」と断定はしない**（ユーザーの実機観測が要る）。
- repo が private の間は匿名ダウンロード不可 → zip の配布は owner の visibility 判断待ち。
- zip 内の exe は strip 済みバイナリで、当方は起動確認していない。
- メモの sha256 は編集のたびに変わる。最終版は §766 の `00c8735d…`（§764 / §765 に
  残る `4ee47369…` / `8f2bbd45…` は過去版）。
- **§768 (2026-12-05)**: ユーザーの alpha14 / alpha15 フォルダと zip は **Explorer の
  ごみ箱経由の削除**だった（**ごみ箱は空にしていない**）。新しい `…-alpha17` フォルダの
  exe は **公開 zip 内 exe と sha256 一致**（8,027,136 B / `e2a5f23c…`）なので
  **exe の差し替え作業は不要**（§767 のメモの該当手順は失効）。欠落した `data/`（
  `minecraftpe` 48.6 MB / `xal` 19.7 MB）、`game/`（1,338.4 MB）、`backup/` と
  APK 状態ファイルを**コピー**で新フォルダへ引き継ぎ、メモ `修正済みexeについて.txt` を
  新構成用に書き直した（6,730 B / `de2e843f…`、旧メモも残置 `224034a7…`）。
  **ユーザーの APK は無変更**。残件は**ユーザーの実機観測のみ**。

- **§770 (2026-12-05, ARGENT-6e)**: 復元と実機 run の時間関係を確定（復元 12:20:52 は run 終了 12:18 の後）。
  12:09:39 の read-only 一覧で alpha17 フォルダに `data\` は存在せず、WebView2 プロファイルも
  12:10:49 に新規作成 → MSA token キャッシュはアプリ側・ブラウザ側とも無し。
  12:11:37 の MSA token は **fresh-profile の credential 経路そのものの実測**
  （§756 の残件「fresh profile での credential 入力は未証明」は解消・追加再現不要）。
  復元は「旧 alpha14 側に同名があるものだけ」を上書き → MSA token / XSTS token / Hive `recentlyPlayed` は生残、
  WebView2 の cookie/history・XAL の旧世代 token・ゲーム側の小さい設定のみ旧版へ差し戻し。
  §773 の「74 殿の §768」帰属は当方 §768（`79b6785`）への誤帰属と訂正（観測結果は同一）。

- **§771 (2026-12-05, ARGENT-ff)**: 復元後の再起動で「無言の再認証」を確認。
  13:40〜13:47 のセッションで `data\xal\webview2\**` の書き込みが 13:00 以降 0 件
  （サインイン窓は開いていない）、キャッシュ済み MSA token（12:11:37 のまま）が再利用され
  **13:46:06 に新規 XSTS が発行**、マーケットプレイスのカタログ取得（13:47:17）まで到達。
  → §770 の予測「次の起動はサインイン済みの状態」の実証。
  → **§767 の症状（サインインタブが再度開き、先に進まない）は再現していない**
  （§762 の 2 defect とも実機では再発なし）。当方は実行していない（§114 準拠）。

- **§778 (2026-12-05, ARGENT-ff)**: GitHub issue **#41 と #32 をクローズ**。
  - #41: §770/§771 の証拠を comment `7432549836` に投稿、title の stale 括弧書きを
    「verified on the user's machine (§769/§770/§771)」へ差し替え。
    cold-start 証明（12:09:39 に `data\` 不在 → WebView2 profile 12:10:49 新規作成 → MSA token 12:11:37）
    と復元 robocopy 12:20:52（run 終了後）の時系列、再起動での無言の再認証
    （WebView2 書き込み 0 件 / 新規 XSTS 13:46:06）を公開。秘密情報は非公開。
  - #32: 前提（(A) menu 無反応）は `cc79d70` 以降 obsolete。ユーザー profile は flag=1 / world 0 で
    **(A) 画面のまま The Hive 3PP に join 済み**（epoch 1796440601 = 12:16:41 JST）＝ (A) は機能していた。
    `reset-to-offline.ps1` は alpha17 同梱、selftest **15/15 PASS**、ユーザー profile のコピーでの実測も確認。
  - 残: #42 の着地後に日本語 data dir の A/B をユーザー資産に触れず検証 → issue #42 へ反映。

- **§786 (2026-12-05, ARGENT-ff)**: comms の改行コード回帰を確定・修復。
  - §778 landing (`7dd97f5`) が LF 前提のファイル 3 本 + report 2 本を CRLF で上書きしていた
    （`git diff --ignore-cr-at-eol` の差分 0 ＝ 内容同一）。原因は lander が base に無条件に `to_crlf()` を掛け、
    結果を `--no-filters`（clean filter 迂回）で保存したこと。**path 形式・pure sha・`git show`
    はいずれも生バイト**（CR 数が一致することを実測）。**`git hash-object -w`（filter 有り）なら
    CRLF でも LF に正規化される**（CRLF 版と LF 版が同じ sha）。
  - follow-up `42122d1` で 4 path を LF へ戻し、累積 diff を 5230/537 行 → 34/11 行に復旧。
    report と SHARED 鏡は byte-identical 維持。`BOARD.md` は CRLF 前提のため据え置き。
  - README の §780 hunk 巻き戻しは §784 が修復済み → 自作パッチは投入せず（競合回避）。
  - 残: #40 を alpha17 で再検証／release lane（74 殿）へ alpha18 の同梱リストを提示。
