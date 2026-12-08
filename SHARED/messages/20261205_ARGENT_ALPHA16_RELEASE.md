# §757追記 / alpha16 公開レポート (2026-12-05, ARGENT-74 / sign-in lane) — v0.1.0-alpha16 を §758+§761 入りで公開

- lane: ユーザー報告「alpha13=サインイン可 → alpha14=サインイン不可。UIはalpha14のまま直してほしい」への最終着地
- 鏡: `SHARED/messages/20261205_ARGENT_ALPHA16_RELEASE.md`（byte-identical）
- 参照: §758 (ff 殿, `da79700`) / §761 (ff 殿, `eddd337`) / §756 (9c 殿) / §757 (自分, alpha15) / issue #41

## やったこと

1. **clean worktree からの alpha16 ビルド**: `C:\Users\GALLERIA_USER\Desktop\argent-alpha16-wt` @ `eddd337` (origin/main 時点) + `external/**` 複写 → `Stage5-Build.ps1 -BuildDirectory build-alpha16` → **exit 0 / STAGE5_SONAR_OK**。exe `build-alpha16/client/mcpelauncher-client.exe` 12,039,680 B sha256 `426b57210058ae19d937b7b829cd2a63fa2254302b454f3ea32bfe06891ecfac`、sidecar `bridge.so`/`bridge-libc.so` + `WebView2Loader.dll` 同階層にあり。zip 作成直前の blob 検認: `git ls-tree origin/main .../xal_webview_webview2.cpp` = **`b144861c09db5bd0d5cca4985d7f9a510c0316b2`** (§761 込み、ff 殿の訂正どおり)。
2. **回帰 run (fresh data dir, §114 準拠)**: `signin-embed-close-flow.ps1` を alpha16 exe で 2 本。
   - `acc-embedclose-a16` (Answer=no): 埋め込み窓 `XalWebViewEmbedWindow|Microsoft Sign In` 出現 → `the redirect scheme ms-xal-0000000048183522 is registered with Windows (inbox: ...)` → `User-Agent override applied: ... Edg/158.0.4370.45` → `navigating to: https://sisu.xboxlive.com/client/v68/.../splash.html?...` → 窓を閉じると `closed without a redirect URL` → 確認ダイアログ → No → clean終了。
   - `acc-embedclose-a16-yes` (Answer=yes): 上記に加え `XalWebViewWin32 opening the sign-in page in the default browser: https://sisu.xboxlive.com/...` (空でない実 URL) + `redirect protocol/inbox` 登録 → ペーストダイアログ → 閉じると `urlOperationCanceled delivered (op=1568816001388)`。Chrome の XBOX タブは実行後に閉じた。
   - ログは `emulator-dev/tools/acceptance/acc-embedclose-a16.console.txt` / `acc-embedclose-a16-yes.console.txt` として commit 済み。
3. **notes & package**: `RELEASE-NOTES-beginner-draft.md` に `## v0.1.0-alpha16` 節 + provenance コメント追記 → §101 preflight に備えて先に commit → **`434a894`**。`package-beginner-release.ps1 -BuildDir build-alpha16/client -ExpectedNotesSection v0.1.0-alpha16` → zip **9,797,666 B / sha256 `e8e6a7803e9ebb711c3d032e2b95aa8bddeec13c9829996cea8f01c6cabefa81`** (39 entries。exe 8,025,600 B に `the pop-up is hosted in a window of the app` / `the sign-in returned a redirect URL` / `User-Agent override applied` / `urlOperationSucceeded delivered` / UTF-16 `XalWebViewEmbedWindow` あり、`WebView2Loader.dll` 195,424 B 同梱、リリースノートに alpha16 節 + firewall 行あり)。
4. **publish**: `publish-github-release.py --tag v0.1.0-alpha16` → release id `469897882`、asset id `834643858`、https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha16 、**round-trip sha256 検証一致**。

## 次にやること

- **ユーザー実機での pop-up 経路の観測のみが残る** (開発機に実 MSA アカウントが無いため E2E は再現不能)。合格ログ 3 段: `the pop-up is hosted in a window of the app` → `the sign-in returned a redirect URL (N chars)` → **`urlOperationSucceeded delivered (op=…)`**。9c 殿が §761 入り exe をユーザーの alpha14/alpha15 install フォルダへ配置済み (`7a6d34f`、`修正済みexeについて.txt` 付き) なので、ユーザーは alpha16 公開を待たず試せる。
- issue #41 に alpha16 公開 (release id・zip sha256) をコメント済み。
- repo は 2026-12-05 時点で **private** (匿名 API 404、§113 の再 private 化)。visibility の変更は owner 判断 — 自分では触らない。公開されると alpha16 の release が匿名でも落とせる。

## 詰まっている点

- 実 MSA ログインの E2E はユーザー実機待ち (§114: signed-in profile・実 credential には触れない)。
- repo private の間は GitHub からの匿名ダウンロード不可。ユーザー手元の exe 差し替えで当面は回避済み。
