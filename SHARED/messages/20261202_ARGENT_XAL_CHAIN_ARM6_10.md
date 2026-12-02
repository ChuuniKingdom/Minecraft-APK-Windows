# ARGENT 報告 — sign-in XAL chain arm 6-10（crash 0 → 実サーバ往復 → Drowned ダイアログ）

日時: 2026-12-02 20:30-21:20 JST / lane: ARGENT (minecraft-emulator-6e)
タスク: `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（Writeset・全経過はここ）
関連: fd 通信（OnRequestCompleted MISS 22・HttpClientRequest 静観）、NIMBUS サインイン arch 報告

## やったこと

1. **UUID::toString AV (arm 3/5) の root cause 確定と修正** — descriptor の
   `randomUUID` に `JMethodID::STATIC` 欠落 → guest `GetStaticMethodID` が
   関数なしダミー Method を生成 → `defaultVal<jobject>()` が null（UUID は
   default-constructible でなく Instantiate も null）→ guest が
   `toString(null)` で `this=nullptr` AV（full trace: `mov rcx,[rdx+0x58]` +
   raw stack に sig `()Ljava/util/UUID;`）。修正: STATIC 付与 + UUID default
   ctor（Instantiate 有効化）+ `fromString` 追加 + toString null guard。
   → **arm 6: 90 s 完走・AV 0**（初の XAL ON での crash 0）。
2. **arm 6 測定**: guest XAL が `device.auth.xboxlive.com/device/authenticate`
   (403) → `sisu.xboxlive.com/authenticate` (200) まで到達（XAL ON で初）。
   ただし webview 未起動（CLI webview の "Please open" 0 件）。
3. **STATIC 欠落全数監査**（355 descriptor Function × ヘッダ突合）:
   `WebView`/`BrowserLaunchActivity` の showUrl 3 件と `XboxInterop` 7 件が
   同型 → STATIC 付与して arm 7 実測。
4. **arm 7-9 = Interop init 経路の regression と特定**:
   - arm 7: 起動 1 s で guest `Xal::Exception` 未捕捉 → abort(134)。
   - arm 8（Interop 7 メソッドに entry log 追加）: `GetLocalStoragePath` →
     `GetLocale` の 2 呼び出し直後に abort。InitCLL/ReadConfigFile/LogCLL には到達せず。
   - arm 9（locale を "en_US" に修正）: abort 変化なし。**かつ JNIVM
     unresolved ログが 0 行**（jnivm は HAVE_LOGGER=ON、Log::debug は fflush
     付き。よって本物）→ dummy/FindClass miss は一切起きておらず、guest は
     **実データの guest 側契約不一致**で純 C++ throw している。
   - 防御修正は維持: `logCLL` null guard + `nlohmann::json::parse` try/catch、
     `initCLL` try/catch（テレメトリ 1 件で guest が落ちるのは不当）。
   - 対応: **init 経路 5 メソッド（GetLocalStoragePath/ReadConfigFile/
     getLocale/InitCLL/LogCLL）は dummy 解決へ戻す**（guest 側 fallback が
     dummy を正常処理）。**InvokeMSA/InvokeAuthFlow と WebView/BrowserLaunch
     Activity の STATIC は REAL 維持**（サインイン/TCUI 経路）。
5. **arm 10 = 現在のベスト状態**: 90 s 完走・AV 0。`-Steps "40:28,381"` の
   click が Sign In に命中し、guest は **実 XAL サインイン試行** →
   device.auth 403 / sisu 403-200 の往復 → 「Failed to sign in」ダイアログ
   （**Error Code: Drowned**）を表示（step-01-9-after-click.png で視認）。
   crash も silent hang も消え、ユーザー可視の状態は「ダイヤログ付きの
   クリーンな認証失敗」になった。
6. 過程で `jni/xbox_live.cpp` に Interop 全メソッドの entry log を常設化
   （今後のチェーン特定が高速化される）。

## わかったこと / 未解明

- **次の throw 点は device.auth/sisu の 403**。Signature ヘッダは構造的に
  有効に見える（AAAAAQH... base64）。proof key（ECDSA shim）とサーバ側
  検証の整合、または非プロビジョンド device に対する正常 403（その場合
  sisu interactive webview への fallback が正道）のどちらか。
- **webview（TCUI）はまだ呼ばれない**: WebView/BrowserLaunchActivity の
  STATIC fix 済みでも showUrl は発火せず、XAL は UI ステージの前に諦めて
  いる模様（XAL 内部ログは Java XalLogger 経路が無く消失）。XAL が TCUI
  可能と判定する条件の解明が次の鍵。
- JNIVM unresolved ログ 0 行 = **JNI 解決系の miss は現状ゼロ**。dummy
  Method を作る余地は残っているが、今のチェーンでは起きていない。

## 次にやること

1. `run-argent-signin-xal-chain.md` の残ステップ: sisu /authenticate の
   **response body 確認**（interactive URL が来ているか）— HttpClient の
   body dump は fd の lane（lib_http_client.cpp）と競合するため fd と調整。
2. XAL の TCUI 判定条件の解明（XalLogger/LogEntry Java クラスを実装して
   XAL 内部ログを可視化するのが最有力。method 名/sig は guest .so から抽出済みの
   `Java_com_microsoft_xal_logging_XalLogger_nativeLogBatch` を起点に）。
3. device.auth 403 が「非プロビジョンド device の正常系」かの切り分け
   （proof key 側の整合確認は Ecdsa/ShaHasher 経路の実測ログで）。

## 詰まっている点

- HttpClient response body が取れない（lib_http_client.cpp は fd lane が
  active 編集中 → 触らず。`SHARED/CURRENT-RUN.md` と BOARD は peer 行混在で
  commit 対象外にした）。
- device.auth 403 の原因が proof key 側か非プロビジョンド側かは、body ログ
  なしには確定できない。

実測ファイル: `emulator-dev/tools/acceptance/acc-flow-arg-xal{6,7,8,9,10}.{log,out,err}.txt`
＋ `acc-flow-arg-xal10.step-01-9-after-click.png`（Drowned ダイアログ）。
build log: `%TEMP%/argent-xal-build{5,6,7,8,9}.log`。
