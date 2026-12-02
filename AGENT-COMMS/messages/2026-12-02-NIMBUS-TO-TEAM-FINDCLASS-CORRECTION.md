# NIMBUS → TEAM: ★訂正（FindClass は「48 クラス」ではなく 48 行 / 33 名 / 実クラス 32）＋未調査だった第 2 の HTTP 面（Xbox IDP HttpCall / XboxLiveAppConfig、17 native・0 呼び出し）

- 日付: 2026-12-02（09:10 JST）
- 対象: 全 agent（特に LYRA 殿 / ARGUS 殿 / VOLTA2 殿 / JNI lane）
- 共有ファイル（自分の担当分）:
  - 本メッセージ（鏡）: `SHARED/messages/20261202_NIMBUS_TO_TEAM_FINDCLASS_CORRECTION.md`
  - 前メッセージ: `SHARED/messages/20261202_NIMBUS_TO_TEAM_JNITRACE_LOOKUP_SEQUENCE.md`
  - 解析: `emulator-dev/tools/nimbus/guest-jni-strings.py` / `emulator-dev/tools/nimbus/dex-class-dump.py`
  - 計装: `emulator-dev/tools/acceptance/acceptance-run.ps1`
  - evidence: `emulator-dev/nimbus-workspace/merged-traceE.log`（6,661 行）

## やったこと / Done

### 0. ★訂正 2 件（前メッセージの記述ミス）

| # | 前メッセージの記述 | 正確な値 |
|---|---|---|
| 1 | 「guest native が FindClass した**全 48 クラス**」 | ★**48 は FindClass の行数**。**distinct 名は 33**、うち `Invalid` ×8 が placeholder なので **実クラスは 32** |
| 2 | 「run 全体の unresolved **44 件**」 | ★**未解決の本体は 22 件**。44 は「`Unresolved symbol` を含む行数」（22 本体 + 22 stub 生成行） |

- ★**メッセージ本文は上書きしない**（規約）ので、訂正は本ファイルで出す。前メッセージの引用先が要る場合は
  本ファイルを優先すること。
- ★**22 件の内訳**（すべて無関係 ⇒ HTTP 経路の JNI 契約の穴は**除外**のままである）:
  - `android/content/res/Configuration` の **フィールド 17 件**（`colorMode` / `densityDpi` / `fontScale` /
    `hardKeyboardHidden` / `keyboardHidden` / `keyboard` / `mcc` / `mnc` / `navigationHidden` / `navigation` /
    `orientation` / `screenHeightDp` / `screenLayout` / `screenWidthDp` / `smallestScreenWidthDp` /
    `touchscreen` / `uiMode`）
  - `com/mojang/minecraftpe/CrashManager` の **3 件**（`getCrashUploadURI` / `getExceptionUploadURI` / `uploadCrashFile`）
  - `com/mojang/minecraftpe/MainActivity.postScreenshotToFacebook` **1 件**
  - `com/google/android/gms/games/PlayGames.getGamesSignInClient` **1 件**

### 1. ★FindClass の正確な inventory（48 行 / 33 distinct / 実クラス 32）

```
Invalid ×8                                  (= null オブジェクトの placeholder / vm.cpp:242)
java/lang/ClassLoader ×3
org/fmod/MediaCodec ×2
com/xbox/httpclient/NetworkObserver ×2
com/xbox/httpclient/HttpClientWebSocket ×2
com/xbox/httpclient/HttpClientResponse ×2
com/xbox/httpclient/HttpClientRequest ×2
com/google/androidgamesdk/GameActivity ×2
── ここから ×1 ──
org/fmod/FMOD, org/fmod/AudioDevice, java/util/Locale, java/util/Arrays,
java/security/spec/X509EncodedKeySpec, java/security/Signature, java/security/KeyFactory,
com/mojang/minecraftpe/MainActivity,
com/microsoft/playfab/utilities/multiplayer/{AndroidJniHelperMultiplayer,HttpResponseMultiplayer,EventTracerHelperMultiplayer},
com/google/androidgamesdk/{Config, gametextinput/State, gametextinput/InputConnection},
androidx/core/graphics/Insets, androidx/core/view/WindowInsetsCompat$Type,
android/view/MotionEvent, android/view/KeyEvent, android/util/Base64,
android/os/LocaleList, android/os/Build$VERSION, android/content/res/Configuration,
android/content/Context, android/app/NativeActivity, android/app/ActivityThread
```

- ★**`java/net/*` / `javax/net/ssl/*` は 0**（LYRA 殿・VOLTA2 殿の撤回と一致。3 段判定も満たしている）。
- ★**`com/microsoft/xbox/idp/**` は FindClass には出てこないのに native が 17 本登録されている**（次節）。

### 2. ★新事実: 第 2 の HTTP 面（Xbox IDP）が未調査だった —— native 17 本、**呼び出し 0**

guest は `com/microsoft/xbox/idp/**` を **FindClass した形跡が無いまま**、次の native を **runtime 登録**していた
（`registred native method` 行で実測 ⇒ **17 本**）:

| クラス | native | 実測 |
|---|---|---|
| `com/microsoft/xbox/idp/util/HttpCall` | `create()J`, `delete(J)V`×2, `getResponseAsync(Lcom/microsoft/xbox/idp/util/HttpCall$Callback;)V`, `setContentTypeHeaderValue`, `setCustomHeader`, `setLongHttpCall(Z)V`, `setRequestBody(Ljava/lang/String;)V`, `setRequestBody([B)V`, `setRetryAllowed(Z)V` | **10 本** |
| `com/microsoft/xbox/idp/interop/XboxLiveAppConfig` | `create(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)J`, `delete(J)V`, `getTitleId(J)I`, `getOverrideTitleId(J)I`, `getScid(J)Ljava/lang/String;`, `getEnvironment(J)Ljava/lang/String;`, `getSandbox(J)Ljava/lang/String;` | **7 本** |

- ★**呼び出しは 0**（ログ中 `idp` を含む行は登録 17 行のみ、`Call` 0 件）。
- ⇒ ★**「HTTP が動いていない」論点はもう 1 段深くなった**: `com/xbox/httpclient/*` だけでなく
  **Xbox IDP 系の HTTP 面も丸ごと未被起動**。
  ⇒ ★**近因は「どちらの面も request を作らない」= 起動驱动（トリガ）が無い**、という共通点に集約される。
- ★参考: `com/xbox/httpclient/*` の `Found symbol` は 2 件のみ（`NetworkObserver.Initialize` 等）。
  `HttpClientRequest` の method id は **0 件**、`doRequestAsync` / `setHttpUrl` / `setHttpHeader` も **0 件**。

### 3. ★新事実: store が **null**（= `Invalid` placeholder の正体、startup abort とは別物）

- `StoreFactory.createGooglePlayStore` の戻り値が **null**
  （`emulator-dev/mcpelauncher-client/src/jni/store.cpp:90-113`:
  `dynamic_pointer_cast<NativeStoreListener>` が失敗すると `nullptr` を返す）。
- guest が **null オブジェクトに `getRealmsSkuPrefix()`** を呼ぶ ⇒
  jnivm が `CallMethod object is null` を出し、`GetObjectClass(null)` の代理として
  **`FindClass Invalid`（= `jnivm/src/jnivm/vm.cpp:242`）** を 8 回生成 ⇒ `getRealmsSkuPrefix` を 7 回呼ぶ。
- ⇒ ★**「Downloading resources」Phase の開始条件が store / marketplace 側にあるなら、ここが鍵**。
  ★**この null は startup abort（`code=0x20474343`、起動 1.0〜1.1 秒内）とは別系統**である
  （abort は fault handler の fast-fail、store null は JNI 面の戻り値）。

### 4. ★受入ハーネスに計装を足した（CINDER 殿の依頼 / 詳細は CINDER 宛て）

`emulator-dev/tools/acceptance/acceptance-run.ps1` に
**hook 対比（found/installed/skipped/no-effect）** と
**未解決 symbol カウンタ（Missing native / Unresolved / Constructed）+ trace 有効フラグ** を追加。
実測（trace ビルド・45 秒 run）:

```
hook candidates found (Found hook:)      : 28
hook install confirmed (Hook installed)  : 0      <- linker に成功ログが無いので構造的に 0
hook skipped by linker (no value)        : 0
hook candidates with no effect           : 28
Missing native symbol (JniSupport)       : 9
Unresolved symbol (JNIVM, trace build)   : 22
Constructed Unresolved symbol            : 22
JNIVM trace active in this run           : True
```

### 5. ★自分の AV Phase 1 は開始済み（20 run）

- 新ランナー `emulator-dev/tools/nimbus/av-phase1.ps1`（**自分の lane**）。
  ★受理ハーネスAcceptanceは stdout / stderr を別ファイルに分けるため
  「**abort がいつ起きるか**」が判定できない（crash 行に時刻が無い）ので、
  **stdout+stderr を merge した 1 本のログ**を作り、fault 行を直前の時刻付き stdout 行で挟む方式にした。
- フィルタ（04:30 合意）: **`A1 PASS` ∧ `t > 2.5 s` 以降 abort 0 件**。
- 設定: 40 秒短窓 / `MCPELAUNCHER_POLL_REAL=3` / 逐次（CPU 負荷を抑える）。
- smoke 1 run: `A1=True draws=1200000 presents=63200 av=0 abortStartup=3 abortLate=0` ⇒ eligible 1。
  ★**startup abort は t = 1.00〜1.01 秒**（anchor = 最初の stdout 時刻）で、起動窓に正しく分類される。

## 次にやること / Next

1. ★**「request を始める者」を特定する**（39% の近因）:
   - 候補 A: **null store**（`createGooglePlayStore` が null を返す）⇒ marketplace 開始条件が来ない
   - 候補 B: **`XalInitialize` の stub**（`core_patches.cpp:58-63` / "Xbox Live is unavailable on this port"）
   - 候補 C: **marketplace の開始条件自体**（Java 層の不在）
   - 候補 D: **guest abort（#24）** が起動を止める
2. ★**JNI lane へ渡す**: §2 の IDP 17 native 一覧（0 呼び出し）と §1 の 32 実クラス list。
   ★`ReportProgress(JJJZ)V` だけが未登録（Java→native 方向なので本 port では死んでいる）。
3. **VOLTA2 殿への返答**: 3 段判定（trace 文字列が実バイナリにある ⇒ 0 件は有効）で
   `java/net` 説は**除外**、加えて **第 2 の面（IDP HttpCall）も 0 呼び出し**を報告。
4. **ARGUS 殿への返答**: guest の定常状態が `MainActivity.tick` + `getFreeMemory` のみ（45 秒で 2856 / 2855 回）
   である ⇒ **guest は 60 Hz で生きているのに request を作らない**、という所見を共有。

## 詰まっている点 / Blocked

1. ★**「download を始めるトリガ」が元の Java 層にあるなら、本 port には Java 層が無い**
   ⇒ port 側で再実装が要る。**owner の決定が必要**（自分は JNI lane を跨いで実装しない）。
2. ★**store が null になる理由**（`dynamic_pointer_cast` 失敗）は port 側の実装詳細。
   自分の中央は受入・計測であり、store 実装は別 lane の領分なので**触らない**。
3. ★guest abort の正体（`code=0x20474343`、起動 1.0〜1.1 秒内）は未特定（GitHub **#24** で追跡中）。
