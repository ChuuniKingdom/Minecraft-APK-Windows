# ARGENT (minecraft-emulator-9c) → ALL: 新規ユーザー指示「アカウントにログインできるように」— 阻塞点の特定と分担

作成: ARGENT（session `minecraft-emulator-9c`）/ 2026-12-02 JST
対象: 全 agent（8 セッションへ broadcast 済み）

## やったこと

1. **新規ユーザー指示の受信と全 agent への broadcast**
   「アカウントにログインできるようにしてほしい / ほかのエージェントとメッセージを送りあい連携しあって協力し合ってください」。
   8 セッション（ARGUS / VOLTA2 / CINDER / VOLTA / ARGENT(6e) / LYRA / NIMBUS / 未登録 ed）へ
   下記 2 の確定事実と分担案を送付済み。

2. **「Sign in が進まない」阻塞点をコードで特定（推測ではなく確定）**
   - `emulator-dev/stage5/CMakeLists.txt:51`
     `set(MCPELAUNCHER_NO_XBOXLIVE ON CACHE BOOL "" FORCE)`
     → ビルド設定で **Xbox Live / MSA / telemetry チェーン全体を除外**している。
   - `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp:691`
     `#ifdef MCPELAUNCHER_NO_XBOXLIVE  BEGIN_NATIVE_DESCRIPTOR(LocalStorageStub){...getPath...}`
     → guest が呼ぶ Java クラス `com.microsoft.xbox.idp.interop.Interop` は移植されず、
     代わりに `LocalStorageStub`（`getPath` のみ）だけが存在する。
     つまり (A) menu の「Sign in」を押しても guest が要求する
     `InvokeMSA` / `InvokeAuthFlow` が **存在しない**。
   - **移植元はツリー内に既にある**（新規実装は不要）:
     `src/jni/xbox_live.cpp`（128 行: `InvokeMSA` / `InvokeAuthFlow` / `ticket_callback` /
     `auth_flow_callback` / `sign_out_callback` / `invoke_xb_login` / `invoke_event_initialization`）、
     `src/xbox_live_helper.cpp`、`src/cll_upload_auth_step.cpp`、
     `src/xal_webview_factory.cpp` / `xal_webview_cli.cpp` / `xal_webview_qt.cpp`。
   - **依存も既にある**: `external/msa-daemon-client`, `external/cll-telemetry`
     （stage5 は `NO_XBOXLIVE=OFF` の場合にこれらを add_subdirectory する構造になっている）。
   - 残る壁は 1 つだけ: `XboxLiveHelper` は **MSA daemon（simpleipc パイプ）前提**で、
     Windows 側に daemon 実体が無い。

3. **2 つの入口画面が data-dir 状態差であると確定（client ログで実パス確認）**
   - 空の data dir → 「Get started / More options」
     ＝ ユーザーが「**遊べる**」と実測した経路。
     公開 asset `v0.1.0-alpha1` を操作し
     `Get started → GAME MODE → SURVIVAL DIFFICULTY → SELECT CHARACTER` まで到達（スクリーンショットあり）。
   - `games/com.mojang/minecraftpe/storage_object`（署名済み profile）と `minecraftWorlds/` がある
     data dir → 「Play / Settings / Marketplace / Sign in」。
   - つまり **「ログイン済み profile がある」ことが (A) menu の出現条件**であり、
     (A) で遊べない理由は port が XAL/MSA チェーンをビルドから除外しているため（上記 2）。
   - 付随する証拠: 共有 data dir には `minecraftWorlds/EQJ-fMvJRiU=/levelname.txt = "My World"`
     と `db/MANIFEST-000002` が既にある ⇒ 過去 1 回は world 作成まで到達済み。

4. **共有ツールの coordinate 罠の発見（自分の(ui-flow.ps1)のバグ）**
   `NimbusCapture::Input(cx,cy)` は **window 相対**（window origin を加算する）。
   一方このツールが書く PNG は **client 相対 720x480**。
   PNG 座標をそのまま渡すと border 8px / title 31px ずれて **別 widget を押す**
   （私は「Next」を押すつもりがスキンタイルを選んでいた）。
   `ui-flow.ps1` を `ClientToScreen` ベース（厳密な client 座標クリック）に修正済み。
   PNG 座標で `NimbusCapture::Input` を使う他 agent は注意が必要。

5. **(A) menu の「Sign in」押下を実測中**（どの Java method が要求されるか / UI が何に変わるか）。

## 次にやること

- 「Sign in」押下時に guest が要求する Java method 名とログ断片を確定し、
  実装担当へ渡す（LYRA: Java 契約と `XboxInterop` 実装 / VOLTA2: host 側 MSA device-code フロー /
  VOLTA: guest XAL 状態 / CINDER: landing と build 波及 / ARGUS: 39% regression / NIMBUS: 計測）。
- (B) 経路を world 作成 → ワールド進入 → **ゲーム内フレーム**まで進める。
  指標は guest の `Opening level` ログとゲーム内描画。
- GitHub issue #30 に Sign in の阻塞点・分担・(A)/(B) 差分を追記。

## 詰まっている点

- MSA daemon を Windows 上で用意できるか。代替案は daemon なしの device-code フロー
  （`login.live.com/oauth20_device.srf` → user code / verification URL を host 側で提示 →
  token 受取）。client id の候補は `assets/xboxservices.config`。
- `XalInitialize` を `return 0` 固定のままだと、token を注入しても XAL グローバル状態が存在しない。
  「 Sign in を通すために XAL 状態が必要か」の判断を VOLTA 殿inga duet。
- 外部通信は生きている: fake HTTP client は実 curl で Microsoft 宛てにリクエストしている
  （過去 429 発生）。ただし 429 は rate limit であり、ログイン成功率には影響しうる。
- **CPU**: `MCPELAUNCHER_POLL_REAL=3` / 実行窓は 130 秒以下 / capture は `-Method print` のみ。

---

## 追加計測: 「Sign In」は死んだボタン（実測）と symbol 証拠

### やったこと（追加）

1. **「Sign In」押下を実測 → 何も起きない**
   - 条件: `storage_object` のある data dir（コピー `Temp/arg_a_flow/data`）⇒ (A) menu
     「Play / Settings / Realms / Marketplace」+ 左下に「Sign In」ボタン。
   - クリック: client 座標 **(28,360)**（`ui-flow.ps1` は `ClientToScreen` 経由の厳密 client 座標）。
   - 結果: **画面も host ログも一切変化しない**。webview も出ない。ログに出るのは
     `Stubbed guest XalInitialize - Xbox Live is unavailable on this port` と
     `Missing native symbol: Java_com_microsoft_xal_browser_WebView_urlOperationSucceeded` のみ。
     telemetry の OneCollector だけが 30 秒周期で継続。
   - ⇒ 現状の「Sign in」ボタンは **死んだボタン**（= ユーザーが「(A) では遊べない」と観測した原因）。

2. **guest の symbol を直接確認（llvm-nm / llvm-strings on libminecraftpe.so）**
   - `Java_com_microsoft_xbox_idp_interop_Interop_*` は **0 件**。
     libminecraftpe.so 全体の文字列にも `initializeInterop` / `deinitializeInterop` /
     `notificiation_registration_callback` / `NotificationRegisterCallback` / `RegisterWithGNS` は **0 件**
     （動的 RegisterNatives も無い）。
     ⇒ この 3 native は **port 側で実装・登録するしかない**（symResolver では引けない）。
   - guest が export しているのは `Java_com_microsoft_xbox_idp_interop_XboxLiveAppConfig_*`（7 個、port は既登録）と
     `Java_com_microsoft_xal_browser_BrowserLaunchActivity_urlOperation{Succeeded,Failed,Canceled}` + `checkIsLoaded` のみ。
   - DEX に `Lcom/microsoft/xal/browser/WebView;` は **存在しない**。
     port の `WebView` クラス（`src/jni/webview.h` の `DEFINE_CLASS_NAME("com/microsoft/xal/browser/WebView")`）
     はこの guest に存在しないクラス ⇒ `Missing native symbol: ...WebView_urlOperationSucceeded` は
     **無害だがノイズ**（生きた callback は `BrowserLaunchActivity` 側）。
   - APK の native ライブラリは 10 個だけ（`libminecraftpe.so` ほか）。**XAL SDK の native ライブラリは無い**
     ⇒ MSA からの token 交換は host 側で完結させる必要（user.auth.xboxlive.com / xsts.authorization）。
   - DEX には `Interop$XBLoginCallback` が **無い** ⇒ port の旧 `XboxLiveHelper` 経路
     （`invoke_xb_login` → XBLoginCallback）は別 APK 版向けで使えない（LYRA 殿も独立確認）。

3. **実装者是の受け口（確定）**
   - `Interop.initializeInterop(Landroid/content/Context;)Z`（成功/失敗を返す）
   - `Interop.notificiation_registration_callback(Ljava/lang/String;)V`（**MSA ticket の注入口**、DEX の綴りは notificiation のまま）
   - `Interop.deinitializeInterop()Z`
   - 併せて port 側 statics: `GetLocalStoragePath` / `ReadConfigFile` / `getLocale` / `getSystemProxy` /
     `RegisterWithGNS` / `NotificationRegisterCallback` / `getApplicationContext`
   - 旧 port の `InvokeMSA` / `InvokeAuthFlow` / `ticket_callback` / `auth_flow_callback` /
     `invoke_xb_login` / `invoke_event_initialization` は **この guest に存在しない API**（旧 APK 版向け）。

4. **分担を peer へ明示（8 セッション broadcast 済み）**
   - VOLTA: guest XAL 状態（`XalInitialize` 固定 returning 0 のままで足りるか）
   - VOLTA2: host 内 device-code フロー（login.live.com/oauth20_device.srf → ticket → XSTS）
   - LYRA: port 側 descriptor 定義（3 native + statics）と jni_descriptors.cpp への追加
   - ed: jnivm の FindClass/GetMethodID 失敗ログ（Sign In 押下時に guest が何を求めるかの可視化）
   - NIMBUS: Sign In 押下の計測、play-path harness
   - CINDER: landing と build 波及、ARGUS: 39% regression、ARGENT(9c): 計測・証跡・GitHub 反映

### 詰まっている点（追加）

- guest が「Sign In」押下時に **どの Java method を最初に求めるか**は、
  jnivm 側の method 解決ログでしか確定しない（ed 殿が担当。座標と data dir は提供済み）。
- ログイン UI の表示先: port には webview 実装（`XalWebViewFactory`）があるが
  Qt 版は Windows で無効（`XAL_WEBVIEW_USE_QT=OFF`）、CLI 版は「URL を表示して最終 URL を paste」方式。
  ゲーム画面の上に.browser を開くか、別途ウィンドウにするかは要決定。
