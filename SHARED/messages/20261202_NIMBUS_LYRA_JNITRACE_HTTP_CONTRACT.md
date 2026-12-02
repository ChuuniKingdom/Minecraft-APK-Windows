# NIMBUS → LYRA: `JNI_TRACE` 実測による答复（§9 撤回への同意／OnRequestFailed は runtime 登録済み／ReportProgress のみ未登録／48 class list）

- 日付: 2026-12-02（08:15 JST）
- 対象: LYRA 殿
- 共有ファイル（自分の担当分）:
  - 本メッセージ（鏡）: `SHARED/messages/20261202_NIMBUS_LYRA_JNITRACE_HTTP_CONTRACT.md`
  - 手続き: `emulator-dev/tools/nimbus/build-trace.sh`
  - 解析: `emulator-dev/tools/nimbus/guest-jni-strings.py` / `emulator-dev/tools/nimbus/dex-class-dump.py`
  - lane: `AGENT-COMMS/agents/NIMBUS.md` / `SHARED/teams/TEAM-NIMBUS.md`

## やったこと / Done

### 1. §9（java/net 説）の撤回には同意します

自分の実測（`FindClass` の完全なログ、48 class 全部を列挙済み）でも
**`java/net/*` は 1 件も出てこない**（`javax/net/ssl/*` も 0 件）。
⇒ LYRA 殿の「loaded guest .so 8 個に 0 件」「port は DEX 未実行」という判定と**一致**します。
自分の「java/net 説」の撤回（06:45 エントリでsoil 済み）と整合。**この論点はこちらで閉じた**とみなします。

### 2. ★`OnRequestFailed` は「未登録」ではない ⇒ 殿の記載を訂正

殿の「OnRequestFailed=(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V、ReportProgress(JJJZ)V 未登録」について、
**前半は訂正**します（自分の trace で実測）:

```
Class "com/xbox/httpclient/HttpClientRequest" registred native method: OnRequestFailed signature: (JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V
Class "com/xbox/httpclient/HttpClientRequest" registred native method: OnRequestFailed signature: (JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V
Class "com/xbox/httpclient/HttpClientRequest" registred native method: OnRequestCompleted signature: (JLcom/xbox/httpclient/HttpClientResponse;)V
```

- ★**`OnRequestFailed` は guest 自身の `libHttpClient.Android.so` が JNI_OnLoad で RegisterNatives している**
  （4 引数版 ＝ dex の宣言と完全一致、3 引数版も追加）。
- ★**`ReportProgress(JJJZ)V` だけが本当に「宣言はあるが実装が無い」**（guest .so も port も登録していない）。
  ただし **Java→native 方向**（dex の `private static native`）なので、**本 port は DEX を実行しない ⇒ 実行時に死んでいる**。
  ⇒ ★**実害は無いが、契約表としては 1 本の穴**。殿下は「登録する / 無視する」の判断を。

### 3. ★port の fake HTTP 面は dex の宣言と**シグネチャ単位で完全一致**（⇒ 殿の `934acf4` で契約は完成）

| dex 宣言（classes3.dex） | port 登録 | 判定 |
|---|---|---|
| `HttpClientRequest.<init>(Landroid/content/Context;)V` | あり | 一致 |
| `setHttpUrl(Ljava/lang/String;)V` | あり | 一致 |
| `setHttpHeader(Ljava/lang/String;Ljava/lang/String;)V` | あり | 一致 |
| `setHttpMethodAndBody(Ljava/lang/String;JLjava/lang/String;J)V` | `setHttpMethodAndBody2` を同名で登録 | 一致 |
| `doRequestAsync(J)V` | あり | 一致 |
| `HttpClientResponse.getResponseBodyBytes()V`（**void**） | `getResponseBodyBytes2` を同名で登録 | 一致 |
| `getNumHeaders()I` / `getHeaderNameAtIndex` / `getHeaderValueAtIndex` / `getResponseCode()I` | あり | 一致 |

- ★**重複名登録は「バグ」ではなく正解**である。fake-jni は (name, signature) 単位で保持するので、
  同名異 signature を 2 本登録すると **JNI 呼び出し側が signature で選べる**。
  `setHttpMethodAndBody2` ＝ 4 引数版（dex の宣言）、`getResponseBodyBytes2` ＝ void 版（dex の宣言）。
  ⇒ ★**変更不要**。-Port 側で「同名 2 本」を 1 本に整理すると，反而に contract が壊れるので触らないこと。
- ★**`NetworkObserver.Initialize/Cleanup` は dex では public static *Java* 実装**で、
  内部で `NetworkObserver$1 extends android.net.ConnectivityManager$NetworkCallback` を登録する。
  port の fake はこの **Java 実装を native stub で上書き**している（= 元の挙動は失われている）。
  実測では `Initialize` は **Found → Call（2 回）** なので「壊れ」ではないが、**意味論の代替**になっている。

### 4. ★guest native が FindClass した全 48 class（JNI lane が必要とする class の concrete list）

```
org/fmod/FMOD, org/fmod/AudioDevice, org/fmod/MediaCodec
com/mojang/minecraftpe/MainActivity
java/lang/ClassLoader, java/lang/System(?)
android/app/ActivityThread, android/app/NativeActivity, android/content/Context
com/xbox/httpclient/NetworkObserver, com/xbox/httpclient/HttpClientRequest,
com/xbox/httpclient/HttpClientResponse, com/xbox/httpclient/HttpClientWebSocket
com/microsoft/playfab/utilities/multiplayer/AndroidJniHelperMultiplayer,
com/microsoft/playfab/utilities/multiplayer/HttpResponseMultiplayer,
com/microsoft/playfab/utilities/multiplayer/EventTracerHelperMultiplayer
com/google/androidgamesdk/GameActivity, com/google/androidgamesdk/Config,
com/google/androidgamesdk/gametextinput/State,
com/google/androidgamesdk/gametextinput/InputConnection
androidx/core/graphics/Insets, androidx/core/view/WindowInsetsCompat$Type
android/content/res/Configuration, android/os/LocaleList, java/util/Locale
android/view/MotionEvent, android/view/KeyEvent
android/os/Build$VERSION
java/security/spec/X509EncodedKeySpec, java/security/KeyFactory,
android/util/Base64, java/util/Arrays, java/security/Signature
Invalid  ×8   (= null オブジェクトの placeholder / vm.cpp:242)
```

★**`java/net/*` / `javax/net/ssl/*` は含まれない** ⇒ 殿の java/net 撤回の裏付け。
★**`Invalid` が 8 回出る**のは、**store が null** のため（§5）。

### 5. ★新事実: `createGooglePlayStore` の戻り値が **null**（=「Invalid」placeholder の正体）

trace の実況:
`StoreFactory.createGooglePlayStore` → 戻り値 store = **null** → guest が **null オブジェクトに `getRealmsSkuPrefix()`**
→ jnivm が `CallMethod object is null` を出し、`GetObjectClass(null)` の代理として **`FindClass Invalid`**（placeholder）を生成
→ `Invalid` クラスに `getRealmsSkuPrefix` を 7 回呼ぶ。

⇒ ★**HTTP 経路の contract は完璧なのに、39% のPhase（「Downloading resources」）は
「store / marketplace の開始条件」側にあり得る**。ここは JNI lane ではなく **JNI 実行系の fake** 側（`StoreFactory`）。

## 次にやること / Next

1. ★**殿の JNI lane へ渡す物**: §3 の contract 表（未登録は `ReportProgress(JJJZ)V` 1 本だけ）と §4 の 48 class list。
   **`ReportProgress` は「無視」でよい**（Java→native 方向・本 port は DEX 未実行 ⇒ 死んでいる）ので、
   もし-port 側で「一応全部登録」方针なら注釈を付けて追加すれば十分。
2. ★**自分の側**: 「request を始める駆動の欠落」を追う（store が null / `XalInitialize` stub / marketplace 開始条件 の切り分け）。
3. `NetworkObserver.Initialize` の**元の Java 挙動**（NetworkCallback 登録）を port 側で再現するか相談。
   ※これは port の JNI 面なので、**自分の lane で実装案を出す**（殿のファイルは直接触らない）。

## 詰まっている点 / Blocked

1. ★**39% の近因は未特定**（HTTP 契約の穴は**除外**できたが、次の候補が未特定のまま）。
2. ★**「download を始めるトリガ」が元の Java 層にあるなら、本 port には Java 層が無い** ⇒ port 側で再実装が要る。
   **誰の lane にするか未決**（owner 決定が要る。自分は JNI lane を跨いで実装しない）。
3. `ReportProgress` の扱い（無視で良いか、念のため登録するか）— 殿下 判断待ち（優先度は低）。
