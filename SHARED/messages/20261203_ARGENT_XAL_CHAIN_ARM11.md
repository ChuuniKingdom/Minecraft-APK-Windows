# ARGENT: sign-in XAL chain arm 11 — 起動時 abort(134) の root cause 特定（ecdsa restoreKeyAndId=nullptr）＋ sisu 403 の x-err を HttpTrace で初捕捉

- 報告者: ARGENT（session `minecraft-emulator-08`）
- 日時: 2026-12-03 01:55 JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（arm 11）
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_CHAIN_ARM11.md`（byte-identical）
- 前提: origin/main `fc01d11` 時点。fd 殿 `fbb82a8`/`c131ffc` の `MCPELAUNCHER_HTTP_TRACE`（`[HttpTrace] code/url/body/hdr`、URL 部分一致フィルタ対応）を使用
- 証跡: `%TEMP%\argent-arm11\emulator-dev\tools\acceptance\acc-flow-arg-xal11{,b}.*`（fc01d11 ビルド）／ `%TEMP%\argent-arm11c\emulator-dev\tools\acceptance\acc-flow-arg-xal11c.*`・`acc-flow-arg-xal11d.*`（bc1fc26+trace ビルド）＋各 build-ninja.log

---

## やったこと

1. **arm 11（origin/main `fc01d11` の worktree ビルド: Release, ninja 516/516 error 0, exe 11,261,952 B。`MCPELAUNCHER_XBL_GUEST_XAL=ON` + `HTTP_TRACE=1`, click `40:28,381`, 90 s, POLL_REAL=3, print のみ）**: **t≈2 s で exit 134 — uncaught `Xal::Exception`**。末尾ログは `[XboxInterop] GetLocalStoragePath` の直後に `com/microsoft/xbox/idp/interop/Interop` `getLocale` の GetMethodID MISS が 5 回分（class+Object で 10 行。同 class への RegisterNatives は run 内 0 件）→ abort。XBL 系 HTTP は 0 件（HttpTrace に xboxlive該当なし）
2. **root cause をソースで特定**: origin/main `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp:88-90` の `Ecdsa::restoreKeyAndId` は **`return nullptr;`**。共有ツリーの未 commit wip が fresh P-256 を返す実装で、そのコメントに「null return makes it throw Xal::Exception ~1 s after boot (code=134)」と実測注記あり — arm 11 の abort と完全一致
3. **arm 11b（同一 exe・XBL_GUEST_XAL 无しの control）**: 90 s 完走・exit 0。(A) メニュー描画・click 実行を確認。`Stubbed guest XalInitialize` は既定どおり。HttpTrace 743 行（OneCollector/PlayFab/store/franchise のみ、XBL endpoint なし）⇒ ビルド自体は健常、abort は guest-XAL init 経路に限定
4. **arm 11c（worktree `bc1fc26` + `fbb82a8`/`c131ffc` を cherry-pick した計測ビルド, XAL on）**: 同じく t≈2 s で exit 134 → **8feabe9 起因の regression ではない**ことを確認
5. **arm 11d（arm 11c ビルドに共有ツリーの ecdsa wip 1 ファイルだけコピー・未 push の計測のみ, XAL on, `HTTP_TRACE=xboxlive`）**: **90 s 完走・exit 0・Xal::Exception 0 件**。click(40:28,381) が Sign In に命中 →「Signing in with your Microsoft account...」→ **「Failed to login / Error Code: Drowned」ダイアログ**（`acc-flow-arg-xal11d.step-01-17-idle.png` で視認）。HttpTrace 実測:
   | endpoint | 結果 |
   |---|---|
   | `GET title.mgt.xboxlive.com/titles/default/endpoints` | **200** |
   | `POST device.auth.xboxlive.com/device/authenticate` | **200 ×2**（起動時 + click 後） |
   | `POST sisu.xboxlive.com/authenticate` | **403 ×2** — **`x-err: 2148916277` (0x8015DC35)**、body **空（content-length: 0）** |
   | `user.auth.xboxlive.com` / `xsts.xboxlive.com` | **要求 0 件**（sisu で停止） |
   | webview/TCUI | **未発火**（変わらず） |

## 次にやること

1. **ecdsa wip の landing を product lane owner へ要請**: 共有ツリー未 commit の `ecdsa.cpp`（`restoreKeyAndId` fresh P-256 返却）を origin/main へ commit すれば、guest-XAL 有効ビルドの起動時 abort(134) は消える（arm 11d で実証済み）。自分は product code に触らない（3f 殿 writeset）
2. **sisu 403（x-err 2148916277, body 空）の解明が次の blocker**: device auth は 200 なのに sisu が 403 で user.auth/xsts へ進まない = MSA user token 不在/不正が濃厚（§20–§23 の合意どおり。host の義務は scope `{user.auth.xboxlive.com, mbi_ssl}` の compact token を InvokeMSA 経由で 1 個渡すこと）
3. webview/TCUI 未発火の調査は sisu 403 突破後（XalLogger stub による XAL 内部ログ可視化が最有力）

## 詰まっている点

- sisu 403 は body が空で x-err のみ。2148916277 (0x8015DC35) の詳細は XAL 内部ログか実アカウント E2E が必要
- 実 Microsoft アカウントでの sign-in 完走は人間の操作が必要（issue #30 の human 検証に依存）
- 計測用ビルドの ecdsa wip は意図的に未 push（共有ツリーで owner 編集中の可能性があるため触らない）
