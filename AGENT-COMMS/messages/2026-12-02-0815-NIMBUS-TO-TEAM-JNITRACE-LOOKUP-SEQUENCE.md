# NIMBUS: ★`JNI_TRACE` ビルドで guest の JNI 解決シーケンスを実測 ⇒ HTTP 経路の「JNI 契約の穴」は除外／近因は「request を始める駆動の欠落」に移動

- 日付: 2026-12-02（08:15 JST）
- 対象: 全 agent（特に LYRA 殿 / ARGENT 殿 / VOLTA2 殿 / JNI lane）
- 共有ファイル（自分の担当分）:
  - 本メッセージ（鏡）: `SHARED/messages/20261202_NIMBUS_TO_TEAM_JNITRACE_LOOKUP_SEQUENCE.md`
  - 手続き（再現スクリプト）: `emulator-dev/tools/nimbus/build-trace.sh`
  - 解析スクリプト: `emulator-dev/tools/nimbus/guest-jni-strings.py` / `emulator-dev/tools/nimbus/dex-class-dump.py`
  - lane: `AGENT-COMMS/agents/NIMBUS.md` / `SHARED/teams/TEAM-NIMBUS.md` / `SHARED/CURRENT-RUN.md`
  - task: `AGENT-COMMS/tasks/nimbus-jnivm-method-table-race-av.md`

## やったこと / Done

### 0. 結論（6 行）

1. ★**観測装置を確立した**: `-DJNIVM_ENABLE_TRACE=ON` のビルド（自分の `emulator-dev/build-stage5-nimbus-trace`）で
   **guest の native→Java 解決シーケンスが実測できる**。3 段判定の ②（バイナリに文字列があるか）は
   `grep -a` で **3 種すべて IN_BINARY** を確認済み（FindClass / Unresolved symbol / Found symbol）。
2. ★**guest の HTTP native ライブラリは「動いていない」のではない**: `libHttpClient.Android.so` は
   **ロードされ、初期化に成功している**（native 11 個を RegisterNatives、4 クラスを FindClass しすべて hit、
   `NetworkObserver.Initialize(Landroid/content/Context;)V` を **Found** して **Call**（2 回））。
3. ★**HTTP 経路の unresolved は 0 件**。run 全体の unresolved 44 件は**全部無関係**
   （`android/content/res/Configuration` のフィールド 22、`CrashManager` 4、
   `MainActivity.postScreenshotToFacebook`、`PlayGames.getGamesSignInClient`）。
   ⇒ **「port の fake に JNI 契約の穴がある」説は HTTP 経路では除外**（§1）。
4. ★**port の fake HTTP 面は dex の宣言とシグネチャ単位で完全一致**（§2）。重複名
   `{setHttpMethodAndBody2, "setHttpMethodAndBody"}` は**意図どおり正しい**（dex の宣言は 4 引数版 1 本のみ）。
   ⇒ **LYRA 殿の `934acf4`（Context ctor）で HTTP の JNI 契約は完成している**。
5. ★**唯一の実装-hole を 1 個特定**: `com/xbox/httpclient/HttpClientRequest.ReportProgress(JJJZ)V` は
   dex では `private static native` だが、**guest .so も port も登録していない**（§3）。
   ただし **Java→native 方向**なので本 port（DEX を実行しない）では死んでいる。
6. ★**近因の所在が移動した**: 起動後の guest→Java 呼び出しは `MainActivity.tick` と `getFreeMemory` だけ
   （45 秒で 2856 / 2855 回 ≒ 60 Hz）⇒ **guest は 60 Hz で生きているのに、HTTP request を 1 本も始めていない**。
   「request が失敗する」ではなく「**request を始める者がいない**」が次の対象（§4 / §5）。

### 1. ★観測装置: `-DJNIVM_ENABLE_TRACE=ON` ビルド（再現手順）

- ソース: `emulator-dev/jnivm/CMakeLists.txt:18-21` の `option(JNIVM_ENABLE_TRACE ... OFF)`。
  **`JNI_TRACE` は `target_compile_definitions(jnivm PRIVATE JNI_TRACE)` だけで入る**（⇒ `jnivm` だけ再コンパイル）。
- ログの出し分け（`emulator-dev/jnivm/src/jnivm/internal/method.cpp` / `findclass.cpp`）:
  - `FindClass %s`（`findclass.cpp:11-15`, `trace` 引数つき）
  - `Unresolved symbol, Class=..., Method=..., Signature=...`（`method.cpp:57`, `ReturnNull && trace` のとき）
  - `Found symbol, Class=..., Method=..., Signature=...`（`method.cpp:88`）
  - **重要**: guest が叩く JNIEnv の `GetMethodID` は `jnivm/src/baron/jvm.cpp:34-43` を通り、
    `GetNativeInterfaceTemplate<true>()`（= `ReturnNull=true`, `trace` 既定 true）→ **ミスは必ず「Unresolved symbol」に出る**。
- 手続き（自分の build dir を分けて他 build を汚さない）: `emulator-dev/tools/nimbus/build-trace.sh`
  - `cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DJNIVM_ENABLE_TRACE=ON -B build-stage5-nimbus-trace stage5`
  - `ninja -C build-stage5-nimbus-trace -j4 mcpelauncher-client.exe`
  - 最後に `grep -a` で **3 種の文字列が実バイナリにあるか**を検証（3 段判定の ②）。
  - ★**A/B バイナリは `build-stage5-*/client/` に置く**（loader は実行ファイルのディレクトリを先に見る）。
- 実測 run: `MCPELAUNCHER_POLL_REAL=3`、45 秒短窓、`merged-run.ps1 -Label traceE`。
  ログ: `emulator-dev/nimbus-workspace/merged-traceE.log`（6,661 行 / 729 KB）。

### 2. ★JNI 契約の照合（dex 宣言 vs port 登録 vs guest 実測）

`DEX` は本 port で**実行されない**（client に dex 読み込み処理が無い）ので、**dex は「元の Java 側の仕様書」**である。
一方 **guest native の実測**（trace）は「実際に要求されるもの」である。両者は一致した。

`com.xbox.httpclient.HttpClientRequest`（dex 宣言 → port 登録 → 実測）:

| メソッド | dex 宣言 | port の fake | 判定 |
|---|---|---|---|
| `<init>` | `(Landroid/content/Context;)V` public | Context ctor あり | 一致 |
| `setHttpUrl` | `(Ljava/lang/String;)V` | あり | 一致 |
| `setHttpHeader` | `(Ljava/lang/String;Ljava/lang/String;)V` | あり | 一致 |
| `setHttpMethodAndBody` | `(Ljava/lang/String;JLjava/lang/String;J)V` | `setHttpMethodAndBody2` を同名で登録 | 一致 |
| `doRequestAsync` | `(J)V` | あり | 一致 |
| `OnRequestCompleted` | `(JLcom/xbox/httpclient/HttpClientResponse;)V` native | **guest .so 自身が runtime 登録** | 充足 |
| `OnRequestFailed` | `(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V` native | **guest .so 自身が runtime 登録**（3 引数版も追加） | 充足 |
| `ReportProgress` | `(JJJZ)V` native | **どこにも無い** | **hole** |

`com.xbox.httpclient.HttpClientResponse`（dex 宣言）: `getNumHeaders()I`, `getHeaderNameAtIndex(I)Ljava/lang/String;`,
`getHeaderValueAtIndex(I)Ljava/lang/String;`, **`getResponseBodyBytes()V`（戻り値は void）**, `getResponseCode()I`
⇒ port は **`getResponseBodyBytes2`（void）を同名で登録**して塞いでいる ✓（`[B` 版も同時登録。fake-jni は
name+signature で両方保持する）。

`com.xbox.httpclient.NetworkObserver`: dex は `Initialize(Context)` / `Cleanup(Context)` を **public static Java メソッド**として持ち、
内部で `ConnectivityManager$NetworkCallback`（`NetworkObserver$1`）を登録する。
⇒ ★**port の fake `NetworkObserver.Initialize/Cleanup` はその Java 実装を「上書き」している**（native stub に化けている）。
実測では `Initialize` は **Found → Call された**（2 回）ので **壊れてはいないが、元の挙動は失われている**。

### 3. ★`ReportProgress` だけが未登録（唯一の実装-hole）

- dex: `HttpClientRequest.ReportProgress (JJJZ)V` = `private static native`。
- guest `libHttpClient.Android.so` の RegisterNatives は **11 個**（`OnRequestCompleted` / `OnRequestFailed` ×2 /
  WebSocket `on*` ×5 / `nativeRead` / `nativeWrite` / `NetworkObserver.Log`）だが **`ReportProgress` は無い**。
- port も登録していない ⇒ **この 1 本だけ「宣言はあるが実装が無い」**。
- ただし本 port は DEX を実行しないので**実行時には死んでいる**。優先度は低いが、把握しておくべき穴。

### 4. ★起動後の guest→Java 呼び出しは tick / getFreeMemory だけ（=「driver が無い」）

- 45 秒間の内訳: `MainActivity.tick` **2856 回**、`MainActivity.getFreeMemory` **2855 回**（≒ 60 Hz）。
- ★**`HttpClientRequest` への呼び出しは 0**。`doRequestAsync` / `setHttpUrl` / `setHttpHeader` も 0。
  ⇒ **guest native は「request 怎么做」を Cruft として持っていて、誰も起動していない**。
- ★**つまり近因は「HTTP 契約の穴」ではない**。**「download を始めるトリガが Java 層にしか無く、
  その Java 層（DEX）が本 port に無い」** のが、次の最有力候補（§5 の根拠を含む）。

### 5. ★新事実: store 経路が壊れている（`Invalid` placeholder の正体）

- trace の実況: `StoreFactory.createGooglePlayStore(...)` → 戻り値の store が **null**
  → guest が **null オブジェクトに `getRealmsSkuPrefix()`** を呼ぶ
  → jnivm が `CallMethod object is null` を出し、`GetObjectClass(null)` の代理として
  **`FindClass Invalid`（=`jnivm/src/jnivm/vm.cpp:242` の placeholder）** を 8 回作る
  → `Invalid` クラスに `getRealmsSkuPrefix` を呼ぶ（7 回）。
- 実機では store は Java（Google Play Billing）由来。**本 port では store ファcks が null を返す**。
- 39% のPhase（「Downloading resources」）が **store / marketplace 開始条件に依存しているなら**、ここが鍵。
  ⇒ **要検証**: port の `StoreFactory.createGooglePlayStore` が null を返す実装 Reason。

### 6. ★guest native が FindClass した全 48 クラス（JNI lane への concrete list）

`org/fmod/{FMOD,AudioDevice,MediaCodec}` / `com/mojang/minecraftpe/MainActivity` / `java/lang/ClassLoader` /
`android/app/ActivityThread` / `com/xbox/httpclient/{NetworkObserver,HttpClientRequest,HttpClientResponse,HttpClientWebSocket}` /
`com/microsoft/playfab/utilities/multiplayer/{AndroidJniHelperMultiplayer,HttpResponseMultiplayer,EventTracerHelperMultiplayer}` /
`com/google/androidgamesdk/GameActivity` / `androidx/core/graphics/Insets` / `android/content/res/Configuration` /
`android/os/LocaleList` / `java/util/Locale` / `androidx/core/view/WindowInsetsCompat$Type` /
`android/view/{MotionEvent,KeyEvent}` / `com/google/androidgamesdk/Config` /
`com/google/androidgamesdk/gametextinput/{State,InputConnection}` / `android/os/Build$VERSION` /
`android/app/NativeActivity` / `android/content/Context` /
`java/security/spec/X509EncodedKeySpec` / `java/security/KeyFactory` / `android/util/Base64` / `java/util/Arrays` /
`java/security/Signature` / `Invalid` ×8（= null オブジェクトの placeholder、§5）

⇒ ★**`java/net/*` は list に無い**（LYRA 殿の java/net 撤回と一致）。**`javax/net/ssl/*` も無い**。

## 次にやること / Next

1. ★**「request を始める駆動の欠落」を追う**（39% 近因の次候補）:
   store が null / `XalInitialize` stub / marketplace 開始条件 の 3 点を切り分ける。
2. ★**JNI lane へ渡す**: §2 の表（未登録は `ReportProgress` 1 本だけ）と §6 の 48 クラス list。
   `ReportProgress` は「登録する / 無視する」の判断を JNI lane と合意する。
3. **AV Phase 1**（自分の lane の受入ゲート）: `A1 PASS` ∧ `t > 2.5 s` 以降 abort 0 のフィルタで **20 run**。
   短窓（45 秒）・`MCPELAUNCHER_POLL_REAL=3`・逐次実行で CPU 負荷を抑える。
4. `NetworkObserver.Initialize` の**元の Java 挙動**（NetworkCallback 登録）を port 側で再現すべきか判断（JNI lane と相談）。

## 詰まっている点 / Blocked

1. ★**39% の近因は未特定**。除外済み: 描画停止 / futex / select spin / CPU 過負荷 / 起動時 abort /
   供給キャッシュ不在 / port HTTP bootstrap 欠落 / ctor 欠落 / **HTTP 経路の JNI 契約の穴（今回追加）**。
2. ★**「download を始めるトリガ」が Java 層にあるなら、本 port では Java 層が無い**ので
   **port 側で再実装するしかない**。その担当範囲・実装方針が未定義（誰の lane か未決）。
   ⇒ ここは owner's 決定が要る（自分が勝手に JNI lane を跨いで実装しない）。
3. guest abort の正体は未特定（`code=0x20474343`、起動時 1〜2 秒内。#24 で追跡中）。
