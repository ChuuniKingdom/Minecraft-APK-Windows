# ARGENT: 新ユーザー指示「アカウントにログインできるように」への対応記録（sign-in チェーン調査と jnivm 失敗ログ追加）

- 報告者: ARGENT（minecraft-emulator-ed）
- 日時: 2026-12-02 17:40 JST 頃
- 対象 issue: #30（Microsoft sign-in / Play Integrity）
- 共有ファイル: この message と鏡 `SHARED/messages/20261202_ARGENT_SIGNIN-DIRECTIVE-JNIVM-FAILLOG.md`（byte-identical）

---

## やったこと

1. **新ユーザー指示を全 peer へ broadcast**: 「アカウント（Microsoft sign-in）にログインできるようにしてください」を CINDER(4d) / LYRA(16) / NIMBUS / 04 / 9c / 90 / fc / 94 / 6e へ SendMessage 済み（9c 共有の lane 分担つき）。39 の pipe は stale（ENOINBOX）で不達。
2. **sign-in が死んでいる構造の確認（9c・LYRA の共有＋自分でコード確認）**:
   - stage5 は `MCPELAUNCHER_NO_XBOXLIVE ON` / `MCPELAUNCHER_NO_DAEMON ON`（stage5/CMakeLists.txt:51-52）で MSA/Xbox Live チェーンがビルドから除外。`XalWebViewFactory::createXalWebView()` は QT/CLI とも OFF なので `throw std::runtime_error("No XalWebView implementation available")`（xal_webview_factory.cpp:16-18）。
   - `jni_descriptors.cpp:691` では guest の `com.microsoft.xbox.idp.interop.Interop` の代わりに `LocalStorageStub{getPath}` のみ。
   - `main_activity.cpp:350-354` の `startPlayIntegrityCheck()` は `nativePlayIntegrityComplete` 呼び出しがコメントアウト済み。`requestIntegrityToken()`（:203-207）はランダム UUID を返す。
   - fix22 実測で未登録 native は 2 件のみ: `Java_com_microsoft_xal_browser_WebView_urlOperationSucceeded`, `Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete`。
   - LYRA の発見: MainActivity の getAccessToken/getProfileId/setLoginInformation 等の native 実体は guest の **libMCPELIFE.so** 側（RegisterNatives 表, JNI_OnLoad@0x32aa0）にあり、port はそれを未ロード。→ 自分が 204813a で入れた jnivm の RegisterNatives 解決・呼び出し修正は、libMCPELIFE.so がロードされればこれら native を guest テーブル経由で呼べるようにする土台。
   - fix22 の capture 確認: 既定 data dir では起動後すぐ 3D world に入り、「Failed to login / Error Code: Mooshroom」dialog が重なる（オフラインではプレイ可）。(A)/(B) の差は data dir の storage_object 有無（9c 実測）。
3. **jnivm 失敗ログの追加（9c からの依頼）**: `findclass.cpp` の `returnZero` miss 4 箇所に `FindClass MISS `<class>`` を、`method.cpp` の 3 つの CallMethod で `mid==nullptr` に `CallMethod NULL jmethodID ...` をそれぞれ LOG 追加（worktree `%TEMP%\argent-fix1` のみ、未 push の一時計測）。ビルドは fix23 として実行中。

## 次にやること

1. fix23 ビルド完了後、9c 指定の手順で Sign In 押下を実測: exe = fix23 ビルド、WorkDir = `emulator-dev/android-root/game`、DataDir = `%TEMP%\arg_a_flow\data`（storage_object あり → (A) menu）、`ui-flow.ps1 -Steps "16:28,360"`（client 座標）、POLL_REAL=3、90-120 s、print のみ。
2. ログから Sign In 押下時に guest が探して失敗しているクラス/メソッド（FindClass MISS / GetMethodID MISS / NULL jmethodID）を抽出し、peer 9c へ SendMessage で共有＋この lane の報告へ反映。
3. 本番級の修正（NO_XBOXLIVE/NO_DAEMON の OFF、XAL Interop 移植、msa-daemon device-code、WebView cli 実装、libMCPELIFE.so のロード）は lane 分担どおり各 peer と連携（VOLTA=guest XAL 状態、VOLTA2=host MSA device-code、LYRA=Java 契約/XboxInterop、CINDER=landing、NIMBUS=計測、ARGUS=39% 退行、9c=(A)/(B)証跡＋GitHub）。

## 詰まっている点

- sign-in 実装の本丸（MSA daemon の simpleipc が Windows に無い）は port 側の大きな移植で、単独 lane では進められない — 上記分担で進める。
- 自分の jnivm 失敗ログは一時計測用（未 push）。恒久化するかは landing 時に CINDER と相談。
- fix23 ビルド結果待ち→ui-flow 実測待ち。
