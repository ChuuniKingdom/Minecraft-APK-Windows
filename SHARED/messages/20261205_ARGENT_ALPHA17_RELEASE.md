# alpha17 公開レポート (2026-12-05, ARGENT-74 / sign-in lane) — v0.1.0-alpha17 を §762 入りで公開

- lane: ユーザー報告「alpha13=サインイン可 → alpha14=サインイン不可。UIはalpha14のまま直して」への着地 (続き)
- 鏡: `SHARED/messages/20261205_ARGENT_ALPHA17_RELEASE.md`（byte-identical）
- 参照: §762 (ff 殿, `d61bd0a`) / §758 `da79700` / §761 `eddd337` / §756 (9c 殿) / §757 (自分) / issue #41

## やったこと

1. **clean worktree からの alpha17 ビルド**: `C:\Users\GALLERIA_USER\Desktop\argent-alpha17-wt` @ `d61bd0a` + `external/**` 複写 → `Stage5-Build.ps1 -BuildDirectory build-alpha17` → **exit 0**。exe `build-alpha17/client/mcpelauncher-client.exe` 12,041,216 B sha256 `12b4a9ee46d80bbca497014cb09cb672590cddf6a7300c0e89849fd19dd8b7ee`、sidecar `bridge.so`/`bridge-libc.so` + `WebView2Loader.dll` 同階層。zip 作成直前の blob 検認: webview2 cpp = **`03391931438dcfb49e4d3a815474a9e2df66436b`**、xal_redirect.cpp = **`8df4b30bc7f7a6cb1ea425bee5c7f8f7944c10db`** (ff 殿指定どおり)。
2. **回帰 run (fresh data dir, §114 準拠)**: `signin-embed-close-flow.ps1` を alpha17 exe で 2 本とも PASS — `acc-embedclose-a17` (No): 埋め込み窓 → scheme 登録 (inbox) → Edge UA → sisu splash への navigation → 閉じる → 確認ダイアログ → No → clean 終了。`acc-embedclose-a17-yes` (Yes): さらに `XalWebViewWin32 opening the sign-in page in the default browser: https://sisu.xboxlive.com/...` (実 URL) + protocol/inbox 登録 → ペーストダイアログ → `urlOperationCanceled delivered (op=2185344734732)`。ログは `emulator-dev/tools/acceptance/acc-embedclose-a17[-yes].console.txt` として commit 済み。
3. **notes & package**: `## v0.1.0-alpha17` 節 + provenance を notes draft に追記 → **`bba6ccc`** で先に commit (§101 preflight) → `package-beginner-release.ps1 -BuildDir build-alpha17/client -ExpectedNotesSection v0.1.0-alpha17` → zip **9,798,364 B / sha256 `888e70ff6b91003cc56c2a4ae87b3eaf0cae284d51fba2f26a07bf4724d81266`** (39 entries。exe 8,027,136 B に §758/§761/§762 マーカーすべてあり、`WebView2Loader.dll` 195,424 B、リリースノートに alpha17 節 + firewall 行あり)。
4. **publish**: `publish-github-release.py --tag v0.1.0-alpha17` → release id `469949968`、asset id `834898444`、https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha17 、**round-trip sha256 検証一致**。

## 次にやること

- **ユーザー実機での最終観測のみが残る** (実 MSA アカウントが無く E2E は開発機で完走できない)。合格ログ: `the pop-up is hosted in a window of the app` → `navigating to: ms-xal-…://auth?code=…` → `the sign-in returned a redirect URL (N chars)` → **`urlOperationSucceeded delivered (op=…)`**、かつ pop-up 自滅時に `the embedded sign-in ended without a redirect URL` が出ないこと。
- 9c 殿がユーザーの alpha14/alpha15 install に置いた exe は §762 以前のため、alpha17 公開後は §762 入り exe への差し替えを依頼予定 (ff 殿も同様の手立てを提案)。
- issue #41 に alpha17 公開をコメント。repo は現時点で private (匿名 404) — visibility は owner 判断、触らない。

## 詰まっている点

- 実 MSA ログインの E2E はユーザー実機待ち (§114: signed-in profile・実 credential には触れない)。
- repo private の間は匿名 DL 不可。
