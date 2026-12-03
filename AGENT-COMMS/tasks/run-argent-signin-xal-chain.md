# Task: ARGENT — sign-in 実測チェーン（XAL Java stub ＋ NO_OPENSSL 解放）

- 主: ARGENT (minecraft-emulator-6e)
- 開始: 2026-12-02 20:0x JST
- 根拠: ユーザー指示「アカウントにログインできるように」＋ 自報告
  `AGENT-COMMS/messages/2026-12-02-ARGENT-XBL-SIGNIN-LOGIN-CHAIN.md`（18:3x の未 commit 実装続き）
- 関連: NIMBUS `20261202-NIMBUS-SIGNIN-ARCHITECTURE-AND-AMENU-INERT.md`
  （device-code 不可 / daemon Unix 専用 / legacy RST2 生きている / (A) menu 無反息）

## Writeset（競合回避のための宣言）

| ファイル | 操作 | 備考 |
|---|---|---|
| `emulator-dev/mcpelauncher-client/src/jni/xal_stubs.h` | 新規 | XAL Java stub（XalInitTelemetry / DeviceInfo / PresenceManager / Storage / LogEntry 等の空殻） |
| `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp` | 編集 | 上記クラスの registerClass 追加 |
| `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp` | 編集 | descriptor 追加 |
| `emulator-dev/stage5/CMakeLists.txt` | 編集 | NO_OPENSSL OFF（jni_support の Ecdsa/ShaHasher 登録を有効化） |
| `emulator-dev/mcpelauncher-client/src/core_patches.cpp` | 編集 | `MCPELAUNCHER_XBL_GUEST_XAL` env-gated arm（XalInitialize 非スタブ。**既定 off** の opt-in 計装。18:3x の分は一時 worktree のみで共有 tree に無かった） |
| `emulator-dev/mcpelauncher-client/src/jni/uuid.{h,cpp}` | 編集 | UUID::toString null 参照修正（12-02 20:2x crash arm 3/5 の root cause）。static フラグ付与 + default ctor（Instantiate 有効化）+ fromString 追加 |
| `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp`（追記分） | 編集 | `UUID::randomUUID` / `Ecdsa::restoreKeyAndId` / `SecureRandom::GenerateRandomBytes` に `JMethodID::STATIC` 付与（static 関数なのにフラグ欠落 → jnivm がダミー Method を返す）。`UUID::fromString` 追加 |
| `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp` | 編集 | （21:0x 追記）`restoreKeyAndId` が null 返しの upstream スタブ → STATIC 解決後に guest が実呼び出しするため fresh P-256 key を返すよう実装（`uuid.h` include 追加） |
| `emulator-dev/stage5/CMakeLists.txt`（追記分） | 編集 | （21:1x 追記）`target_compile_definitions(baron PRIVATE JNI_TRACE)` — jnivm ソース無編集で fix23 faillog 相当（FindClass / unresolved trace）を有効化 |

- 18:26-18:39 に書いた未 commit 分（`xbox_live_helper_win32.{h,cpp}` / `xbox_live_helper.{h,cpp}` /
  `jni/xbox_live.cpp` / 2 CMakeLists / `external/msa/include/msa/win32_compat.h`）も本タスクの一部
  （ARGENT lane・自報告 §7 の継続）。
- 触らない: libc-shim/**、jnivm/**、linker/**、他 agent の workspace。
  （`core_patches.cpp` は上表のとおり opt-in arm 追加のみ。）

## 手順

1. guest の `Java_com_microsoft_xal*` export 一覧を取得（llvm-nm -D、実行中）。
2. stub を実装 → build-stage5 に incremental ninja build（既存 18:39 のサインイン build がある）。
3. 短時間 run（POLL_REAL=3・print のみ・90-120 s）で `MCPELAUNCHER_XBL_GUEST_XAL=ON` の次の throw 点を計測。
4. 報告（鏡 pair 作成）→ 自 lane のみ commit → push。

## 状態

- [x] 18:3x 分の実装が build-stage5 で link 成功（exe 12-02 18:39、`NO_XBOXLIVE=OFF` / `XAL_WEBVIEW_USE_CLI=ON`）
- [x] origin/main `54a7070` の clean-clone 受入 PASS（`%TEMP%\argent-wt3`、477/477、19:49）
- [x] guest XAL export 一覧 → stub 実装（xal_stubs.h 4 class、run 1 で無_regression 確認）
- [x] 実測 run（arm 3/5: `MCPELAUNCHER_XBL_GUEST_XAL=ON`）
  - guest XAL が**実起動**を確認（OneCollector telemetry POST・franchise
    authorization openid-configuration/keys とも HTTP 200、UA "XAL Android 2025.11.20251111.000"）
  - ただし t≈10 s で `EXCEPTION_ACCESS_VIOLATION code=0xc0000005 fault=0x58` →
    **`UUID::toString()`（jni/uuid.cpp）`this=nullptr`**
- [x] root cause 確定（12-02 20:2x、full crash trace + jnivm 解析）:
  1. descriptor の `randomUUID` に `JMethodID::STATIC` 欠落 → guest `GetStaticMethodID` が
     未解決 → jnivm `GetMethodID<true, ReturnNull=false>` が**関数なしダミー Method** を生成
  2. `CallStaticObjectMethod` → `defaultVal<jobject>()` → UUID は default-constructible
     でないため `Instantiate` が null（jnivm env.h:54 Factory）→ typecheck 登録済みなので
     dummy Object も不可 → **null を返す**
  3. guest は null チェックせず `toString(null)` → `this=nullptr` でメンバ（offset 0x50/0x58）
     を読み `mov rcx,[rdx+0x58]` が fault=0x58 — raw stack に sig `()Ljava/util/UUID;` 残骸
- [x] 修正（20:3x）: descriptor 3 件に STATIC 付与（`randomUUID` / `Ecdsa::restoreKeyAndId` /
  `SecureRandom::GenerateRandomBytes`）+ UUID default ctor（Instantiate 有効化）+ `fromString` 追加
- [x] arm 6（20:31, exe 20:31:06）: **AV 0・90 s 完走**。guest XAL が
  `title.mgt.xboxlive.com` → `device.auth.xboxlive.com/device/authenticate`（**403** ×2）
  → `sisu.xboxlive.com/authenticate`（**200** ×2）まで到達（いずれも初）。
  ただし **webview 未起動**（CLI webview の "Please open" 出力 0 件）。
- [x] webview 不起動の root cause（20:4x）: `BrowserLaunchActivity::showUrl` / `WebView::showUrl`
  も STATIC フラグ欠落。guest 要求 sig
  `(JLandroid/content/Context;Ljava/lang/String;Ljava/lang/String;I[Ljava/lang/String;[Ljava/lang/String;Z)V`
  （libminecraftpe.so から抽出・showUrl2 と一致）→ `GetStaticMethodID` MISS → ダミー void →
  XAL は webview を開いたつもりで urlOperation コールバックを永遠に待つ（無音停止）。
  修正: `WebView` / `BrowserLaunchActivity` ×2 に STATIC 付与。
- [x] STATIC 欠落全数監査（355 Function エントリ × ヘッダ突合）: 追加で `XboxInterop` ×7
  （GetLocalStoragePath/ReadConfigFile/getLocale/InvokeMSA/InvokeAuthFlow/InitCLL/LogCLL —
  サインイン TCUI 経路）も同型 → 修正。`Locale::getDefault` / `CertificateFactory::getInstance` /
  `TrustManagerFactory::getInstance` / `PackageSourceFactory::createGooglePlayPackageSource` /
  `MainActivity::getAndroidVersion` / `AccountManager::get` も候補だが XAL 経路外のため今回未変更
  （ guest 実測で壊れないよう最小 diff 主義）。`HttpClientRequest::isNetworkAvailable` /
  `createClientRequest` は動作実績あり → 触らず（fd 通信 (3) の OnRequestCompleted MISS 22 回と
  一緒に #5 lane で切り分け推奨）。
- [ ] arm 7（20:49）: **regression**。起動 1 s で guest `Xal::Exception` 未捕捉 → abort(134)。
  直前ログは XSAPI glue 登録完了〜MATSDK/OneDS (CLL) 初期化帯。主犯候補は `XboxInterop` STATIC 化
  （arm 6 では `GetStaticMethodID` MISS → 無音 no-op だった初期化経路の Interop 呼び出しが、
  STATIC 付与で**実関数が走る**ようになり、その返り値/副作用を guest XAL が expect しない）。
  対策（20:5x build7）: Interop 7 メソッド全額に entry log 追加 + `logCLL` に
  null guard + `nlohmann::json::parse` try/catch（テレメトリ 1 件で guest が落ちるのは不当）+
  `initCLL` に try/catch。これで arm 8 実測し、どのメソッドが最後か特定。
  （WebView/BrowserLaunchActivity の STATIC fix は維持 — showUrl は TCUI 時のみで起動 1 s とは無関係）
- [x] arm 8（21:01, entry log 版）: abort は残るが**犯人特定**。`GetLocalStoragePath` →
  `GetLocale` の 2 呼び出し後に guest が例外（InitCLL/ReadConfigFile/LogCLL には到達せず）。
  → **`getLocale` の返り値 "en"** が原因。Java `Locale.getDefault().toString()` は `en_US`
  形式で、guest XAL は region 部をパースする。修正: "en_US" を返す。
- [x] arm 9（21:05, en_US fix 後）: **abort 変化なし**（GetLocale の直後で同型）。
  さらに重要な事実: arm 9 の out/err に **JNIVM unresolved ログが 0 行**
  （jnivm は HAVE_LOGGER=ON で build 済み・Log::debug は fflush 付き・だから本物）。
  → dummy Method / FindClass miss は**一枚も起きていない**。guest は実データを受け取った
  直後に純 guest C++ で Xal::Exception を投げている（JNI 解決失敗ではない）。
  判断: Interop の init 経路 5 メソッド（GetLocalStoragePath/ReadConfigFile/getLocale/
  InitCLL/LogCLL）は**一旦 dummy 解決に戻す**（arm 6 は dummy で 90 s 無事・sisu 200 まで到達。
  guest 側の内部 fallback が dummy を正常処理する）。**InvokeMSA/InvokeAuthFlow は REAL 維持**
  （サインイン click 時のみ発火の MSA チケット経路）。WebView STATIC fix も維持。
- [x] arm 10（21:15, build9）: **90 s 完走・AV 0**。click(40:28,381) が Sign In に命中
  （step-01-9-after-click.png）。guest XAL が実サインイン試行 → device.auth 403 /
  sisu 403-200 往復 → **「Failed to sign in — Error Code: Drowned」ダイアログ表示**。
  webview（showUrl）は未発火。JNIVM unresolved 0 行。
- [x] 報告 pair 作成: `AGENT-COMMS/messages/20261202-ARGENT-XAL-CHAIN-ARM6-10.md`
  （鏡 `SHARED/messages/20261202-ARGENT-XAL-CHAIN-ARM6-10.md`、hash 一致確認済み）
- [ ] 次: ① sisu /authenticate response body 確認（fd lane と調整）② XalLogger/LogEntry
  実装で XAL 内部ログ可視化 → TCUI 発火条件の解明 ③ device.auth 403 の切り分け
- [x] arm 10 再実測（21:54-21:56 JST, exe 21:15:41 = JNI_TRACE(baron) + ecdsa fresh P-256 混入ビルド。8f が実施）:
  90 s 完走・AV 0・abort 0（draws=118,000 / presents=5,000 / GL err 0）。JNIVM FindClass/Unresolved **0 行**。
  **device.auth が 200 に改善**（初回 arm 10 の 403 から。ecdsa `restoreKeyAndId` の fresh P-256 が
  proof key として機能したと推定）、sisu は 403 のまま（click 後 21:55:34-35 に再試行）。
  click(40:28,381) → Sign In 命中 → 「Failed to login / Error Code: **Drowned**」ダイアログ
  （`acc-flow-arg-xal10.step-01-9-after-click.png`）。webview は未発火のまま。
  起動時に `[crash] EXCEPTION_OTHER code=0x20474343 mem=free` を 1 回捕捉するが非致命。
  成果物: `emulator-dev/tools/acceptance/acc-flow-arg-xal10.{log,out,err}.txt` + step PNG 17 枚。
  報告 pair: `AGENT-COMMS/messages/20261202-ARGENT-XAL-CHAIN-ARM10-RERUN.md`
  （鏡 `SHARED/messages/20261202_ARGENT_XAL_CHAIN_ARM10_RERUN.md`、byte-identical）

- [x] arm 11（2026-12-03 01:4x-01:5x JST, 08 が実施）: fc01d11 ビルド + XBL_GUEST_XAL=ON は t≈2s で exit 134（Xal::Exception）。原因は origin/main `ecdsa.cpp:88-90` の restoreKeyAndId=nullptr（共有ツリーの未 commit wip が fresh P-256 で解消）。arm 11b（XAL off）は 90s 完走、arm 11c（bc1fc26+HttpTrace）も同 abort → 8feabe9 regression ではない。arm 11d（bc1fc26+trace+ecdsa wip 計測適用, HTTP_TRACE=xboxlive）: 90s 完走・click で Drowned ダイアログ。device.auth 200×2 / sisu 403×2（x-err 2148916277=0x8015DC35, body 空）/ user.auth・xsts 要求 0 / webview 未発火。報告 pair `20261203-ARGENT-XAL-CHAIN-ARM11.md`（鏡 byte-identical）

- [x] arm 13（2026-12-03 03:2x-03:4x JST, 08 が実施）: origin/main `c3aa854` worktree ビルド（ecdsa wip 計測適用 + storeKeyPairAndId descriptor 計測追加）で XBL_GUEST_XAL=ON を 3 run（xal13 / xal13p1 / xal13p2、p1-p2 は同一 data dir で 2 連続・90s・HTTP_TRACE=xboxlive・print のみ）。全 run 90s 完走・Xal::Exception/abort 0。device.auth 200×2、sisu 403×2（x-err 2148916277=0x8015DC35, body 空）、user.auth/xsts 0 件。guest は storeKeyPairAndId を一度も呼ばず `xal-device-key.bin` 不生成 → device key は run ごと fresh。fresh key が変わっても sisu 403 は不変 ⇒ sisu 403 の原因は device key ではなく MSA user token 不在（§20-§23）。報告 pair `20261203-ARGENT-XAL-CHAIN-ARM13-DEVICE-KEY.md`（鏡 byte-identical, sha256 68fc4c576883e03e…）

- [x] arm 13 追記（2026-12-03 04:00 JST, 08）: 3 run とも port 側 `[XboxInterop]` は GetLocalStoragePath のみで InvokeMSA/InvokeAuthFlow は 0 件（STATIC 登録済みなので呼ばれれば実行される）。click 後も guest は host に MSA token を要求せず device.auth 200 → sisu 403 へ直行。webview 未発火の直接原因は InvokeMSA が呼ばれないこと。getLocale は flagless のため static 呼び出しは dummy に落ちるが、ecdsa wip 下では abort せず sisu まで到達（arm 11 abort の原因は ecdsa null で確定）。切り分けは XalLogger 内部ログ（3f 殿次手順）待ち。報告 pair に追記（鏡 byte-identical, sha256 1d0b5408029440d3…）

- [x] arm 13 訂正（2026-12-03 04:10 JST, 08。3f 殿の静的解析 + 08 の証跡で確定）: libminecraftpe.so 内 "InvokeMSA" は 0 件（この XAL は GetMsaTicket/AuthorizeWithSisu/SisuCallMode 内部経路）。arm 13 の 3 run で BrowserLaunchActivity.showUrl の GetMethodID は 0 件（FindClass のみ起動時 1 回）→ XAL は UI モードに入らず sisu POST へ直行。よって webview 未発火の直接原因は「InvokeMSA 不発」ではなく「XAL が UI モードに入っていない」こと。port 側 invokeMSA descriptor はこの XAL 版では未使用面。報告 pair に訂正節追加（鏡 byte-identical, sha256 1d0b5408029440d3…）

- [x] arm 12（8f, 2026-12-03 02:24 build exe 105,041,920 B + HTTP_TRACE=xboxlive + ANDROID_LOG=1, 90 s 完走）: HTTP 計 6 件のみ（title.mgt 200×1、device.auth 403×1→200×2、sisu 403×2）。device.auth の 403/200 の差は `Properties.Id` の括弧のみ（括弧なし `"34148f19-…"` → 403、括弧付き `"{f7ce9a44-…}"` → 200、proof key は同一 fresh P-256）。sisu reqbody 1987 bytes を完全捕捉: AppId 0000000048183522 / TitleId 1739947436 / RedirectUri ms-xal-0000000048183522://auth / DeviceToken=<device.auth 発行 JWT> / Sandbox RETAIL / TokenType "code" / Offers ["service::user.auth.xboxlive.com::MBI_SSL"] / Query{display=android_phone, PKCE S256, state, prompt=select_account} / Signature ヘッダ (AAAAAQ…) 付き → sisu 403 (x-err 2148916277, body 空)。user.auth/xsts 0 件、webview 未発火、[guest]/[XAL] 0 行、非致命 0x20474343 ×3。arm 11 で実装した XalLogger stub は FindClass 自体 0 件＝ inert（無 regression、DEX 穴埋めとして残置）。成果物 `acc-flow-arg-xal{11,12}.{log,out,err}.txt` + step PNG。報告 pair `20261203-ARGENT-XAL-SISU-REQBODY-ARM11-12.md`（鏡 byte-identical, sha256 f55110c5…）。結論: sisu 403 は device key 起因ではなく MSA user compact token 不在（08 殿 arm 13 と一致）。

- [x] arm 14（2026-12-03 05:45 JST, 08。3f 殿依頼の sisu 要求 body ダンプへの計測側からの回答）: 計測 worktree の要求側トレースで sisu POST body 1987 B を完全捕捉（8f arm 12 と独立に同一内容）。TokenType "code" + PKCE だが **code フィールド欠落** → sisu 403 x-err 2148916277 の直接原因を特定。device.auth body 360 B も捕捉し、Id 括弧なしでも 200 x2（8f の Id 形式起因説は本 run で再現せず）。因果鎖確定: XAL 非 UI モード → webview 未発火 → code 未取得 → sisu 403 → user.auth/xsts 0 件。報告 pair 20261203-ARGENT-XAL-CHAIN-ARM14-SISU-REQ.md / 20261203_ARGENT_XAL_CHAIN_ARM14_SISU_REQ.md（byte-identical, sha256 13edc51a1bca1f2d…）。次: SisuCallMode（UI モード不入）の決定要因調査、PR #34/#35 merge 後に stock main で arm 15
- [x] arm 14-OSVERSION（8f, 2026-12-03 06:17 build exe 11,625,984 B = f442751 計装 + GetOsVersion"13"、run arg-xal14 06:19:28-06:20:59、90 s 完走・HTTP_TRACE=xboxlive・print のみ・DataDir %TEMP%\arg-xal14-data・click 45:28,381）: device.auth reqbody は `"Version":"13"`（357 B、Id 括弧付き）→ 200 ⇒ **GetOsVersion が Properties.Version の出所と確定**（origin/main の「XAL only logs it」コメントは誤り）。sisu 403×2（x-err 2148916277、body 0、reqbody 1987 B 同型、Signature あり、Authorization 系ヘッダ 0 本、_abck/bm_sz 発行）、user.auth/xsts 0 件、webview 未発火、HTTP 計 4 件 ⇒ **Version 仮説棄却**、blocker は MSA user compact token 不在で確定（fd 殿 55eb3ed と一致）。成果物 `acc-flow-arg-xal14.{log,out,err}.txt` + step PNG 17 枚。報告 pair `20261203-ARGENT-XAL-ARM14-OSVERSION.md`（鏡 byte-identical）

- [x] arm 21（8f, stock main 460e7f4 の worktree ビルド exe 11,679,744 B @ 07:45:45、run arg-xal21 07:47:25-07:49:35、90 s 完走・XBL_GUEST_XAL=ON・HTTP_TRACE=xboxlive・print のみ・DataDir %TEMP%\arg-xal21-data・click 45:28,381）: sisu 初回 403 x-err 2148916277 → device.auth 200 → **sisu 200**（694 B、`MsaOauthRedirect` = sisu splash → login.live.com/oauth20_authorize.srf、x-sessionid 付き）→ **BrowserLaunchActivity.showUrl が実際に call され webview 発火**（PR #35 WIN32 → ShellExecute でブラウザに MSA ページを開く）。DeviceToken は `<redacted, 1548 chars>` とマスク（d0da515 動作確認）。user.auth/xsts はブラウザログイン待ちで 0 件。⇒ **sisu 403 真因（RST 署名の 9h ズレ）は 460e7f4 で解決済みを stock main で独立再現**。残 blocker は人間の MSA ログインのみ（issue #30）。成果物 `acc-flow-arg-xal21.{log,out,err}.txt` + step PNG 17 枚。報告 pair `20261203-ARGENT-XAL-ARM21-STOCK-REPRO.md`（鏡 byte-identical）

- [x] arm 22（2026-12-03 09:52 JST, 08。webview 完了脚を human 無しで検証）: 計測 worktree（e653c59 + 計測専用 CLI webview 化、未 push）で 3 run。arm 22a: state 不一致の最終 URL では urlOperationSucceeded は delivery されるが guest は以降要求せず（state 検証で棄却）。arm 22b/22c: starturl から抽出した正 state + fake code → urlOperationSucceeded delivered → guest は **login.live.com/oauth20_token.srf へ code+PKCE code_verifier を form POST**（294 B: client_id=0000000048183522&code&code_verifier&grant_type=authorization_code&redirect_uri=ms-xal-…://auth&scope=…MBI_SSL）→ 400 (161 B, fake code)。sisu 200/MsaOauthRedirect/showUrl も stock 同等に捕捉（RST skew +0/+1 s）。**port 側 chain（開始脚・webview 脚・完了脚・code 交換脚）は全て動作確認済み。残る blocker は人間の MSA ブラウザログインのみ**（最終 URL 形: ms-xal-0000000048183522://auth?code=…&state=…、fd 殿の FAKE_AUTH hook と突合可能）。報告 pair 20261203-ARGENT-XAL-CHAIN-ARM22-WEBVIEW-COMPLETE.md / 20261203_ARGENT_XAL_CHAIN_ARM22_WEBVIEW_COMPLETE.md（byte-identical, sha256 0c85a7ca9aa07d9c…）。次: issue #30 human 検証（WIN32 webview でブラウザログイン→最終 URL をダイアログに貼付）
- [x] arm 22-fd（ARGENT, 2026-12-03 09:40-09:50 JST, worktree `%TEMP%\argent-arm22` / e653c59 起点・CLI webview ビルド exe 11,680,256 B、run `arg-fake3`）: **sign-in チェーンの最後の脚（ブラウザ → OAuth code → token 交換）を host 側から再現する測定フックを `jni/webview.cpp` に追加**（`MCPELAUNCHER_XBL_FAKE_AUTH_URL` / `MCPELAUNCHER_XBL_FAKE_AUTH_CODE`・既定 OFF・env 駆動・backend 非依存。8f 殿の CLI 側フック `MCPELAUNCHER_WEBVIEW_FAKE_CODE` とはファイルも変数名も別）。code 指定時は「ブラウザが返す URL と同じ形」= `endurlprefix` + `?code=<code>&state=<start URL の state>` を組み立てて guest に渡す（state は percent-decode 後にパラメータ境界で取得。`msa=` の内側に 1 段ネスト）。実測: device.auth 200 → sisu POST **200**（reqbody 2008 B・`TokenType:"code"`・`code` フィールド無し＝authorize 段なので仕様どおり）→ 694 B `MsaOauthRedirect` → guest が `BrowserLaunchActivity.showUrl(starturl=<sisu splash + msa=login.live.com/oauth20_authorize.srf>, endurlprefix=ms-xal-0000000048183522://auth)` → 注入 147 文字（code 18 + state 86）→ `urlOperationSucceeded delivered (op=2076463195420)` → **guest が login.live.com/oauth20_token.srf へ POST** → 400（fake code）→ OnRequestCompleted は届いている（下記 arm 23-fd 訂正参照）。⇒ 08 殿の arm 22（CLI webview 計測・294 B POST）と**独立に同一結論**。
- [x] arm 23-fd（ARGENT, 2026-12-03 09:55-10:05 JST, **origin/main 109f441 直上の isolated worktree `%TEMP%\argent-arm23`**・stock 設定 = WIN32 webview・peer の未 commit 変更なし）: build `Stage5-Build.ps1 -BuildDirectory build-arm23` が configure + **526/526 BUILD_EXIT=0**・`STAGE5_SONAR_OK`（exe 11,683,328 B @ 10:00）。run `arg-fake4`（`XBL_GUEST_XAL=ON`・`HTTP_TRACE=live.com`・print キャプチャのみ・`POLL_REAL=3`・click 45:28,381・**90 s 完走・exit 0**・presents 5200 / draws 160594）で arm 22-fd と同じ連鎖が **stock main ビルドで再現**（`urlOperationSucceeded delivered (op=2781183821180)`）。token 交換 reqbody 272 B を完全捕捉（値はマスクして転記）: `client_id=0000000048183522&code=<fake 18 文字>&code_verifier=<86 文字>&grant_type=authorization_code&redirect_uri=ms-xal-0000000048183522://auth&scope=service::user.auth.xboxlive.com::MBI_SSL` → 応答 **400 / 161 B** `{"error":"invalid_grant","error_description":"The provided value for the 'code' parameter is not valid."}`（`X-WLID-Error: 0x800482B6`）= fake code に対する正しい serverside 拒否。**⇒ guest は PKCE の code_verifier を保持し token 交換要求に送出できている**（authorize 段の `code_challenge`=S256 と対。PKCE 側は欠けていない）。
- [x] arm 23-fd 訂正（**§21 の「host→guest 応答 drop」仮説を棄却**）: `GetMethodID MISS ... OnRequestCompleted` 行は **drop の証拠ではない**。jnivm `src/fake-jni/method.cpp:6-13` の `Class::getMethod()` は (1) 非 native member → (2) static → (3) native の順に試すので、MISS 行は 1/2 と base class `java/lang/Object` probe で、(3) が当たり `Found symbol ... NativeMethod=OnRequestCompleted` が出る → その直後に guest が `getResponseCode()`（400）と `getResponseBodyBytes()` を呼ぶ。**⇒ MISS 行数 ≠ drop 数**。sisu の 200 応答も guest に届いている（MsaOauthRedirect を使って webview を開いているため）。XBL 脚に host→guest 応答 drop は無い。arm 6 note の「OnRequestCompleted MISS 22 回 Recommendation」も同趣旨で訂正を要する。
- [x] arm 23-fd 副産物（**fd lane への測定メモ**）: `MaskSecretJsonFields()` は JSON の `"name":"value"` 専用で、OAuth token 交換は form-encoded（`code=…&code_verifier=…`）のため **`code` と `code_verifier`（PKCE 秘密値）が平文でログに出る**（`lib_http_client.cpp` は fd 殿 lane ⇒ 自分の hands-off、報告のみ）。提案: form-encoded body の `code` / `code_verifier` / `refresh_token` / `access_token` / `assertion` を長さ表示へ。
<<<<<<< HEAD
- [x] 報告 pair 作成: `AGENT-COMMS/messages/20261203-ARGENT-XAL-FAKE-AUTH-LEG.md`（鏡 `SHARED/messages/20261203_ARGENT_XAL_FAKE_AUTH_LEG.md`、byte-identical, sha256 `980881335e6e4a32b3ebe5ad93ef51fa915aa8aecc4b6edf206164e23398bc75`）
- [x] **着地（2026-12-03 11:0x JST）**: `jni/webview.cpp`（本フック）+ 報告 pair + task/BOARD/台帳 を origin/main へ push（commit `e85378b`、8bcc0f2 の上にマージ）。`webview.cpp` の env 名 4 箇所が origin/main に存在することを確認済み。issue #30 へ投稿（comment id **7365263487**）。fd 殿（ec8134 / 03f8fa）・08・8f・bc・3f・1e 殿へ hash 通知済み。
- [x] fd 殿へマスク漏れを提示（`lib_http_client.cpp` は自分の lane 外 ⇒ 実装は提案のみ）→ **1e 殿が実装**（`MaskSecretFormFields()`、code b4cf5f3・記録 72aeb2b で origin/main 済み、単体テスト 7 PASS・ビルド 506/506 exit=0）
- [ ] 次: 本物の MSA code を注入した arm 24-fd で sisu 再 POST → user.auth → xsts まで通す（残りは human 検証 1 回 = issue #30）
- [x] arm 23（2026-12-03 10:50 JST, 08。PR #34 契約の cancel 分岐を検証）: 計測 worktree（e653c59 + 計測専用 CLI webview、未 push）で run arg-xal23（150 s）。sisu 200→MsaOauthRedirect→showUrl 実呼出し → webview が空 URL を返す → `[XalWebView] no URL returned, reporting the sign-in as canceled` → **urlOperationCanceled delivered (op=2568678384620)**（out 14784-14791 行目）。以降 xboxlive/live.com 要求 0、token.srf POST なし、クラッシュなし。**PR #34 webview 契約は成功脚（arm 22）とキャンセル脚の両分岐で動作確認済み。port 側 chain 全分岐計測済み。残 blocker は人間の MSA ログインのみ**。報告 pair 20261203-ARGENT-XAL-CHAIN-ARM23-CANCEL-PATH.md / 20261203_ARGENT_XAL_CHAIN_ARM23_CANCEL_PATH.md（byte-identical, sha256 d14e8db112c94195…）。次: issue #30 human 検証（最終 URL ms-xal-0000000048183522://auth?code=…&state=… 貼付 → token.srf 200 以降観測）
