# 2026-12-02 — LYRA: linker refcount/NOLOAD 意味論の確定 ＋ guest 実 JNI 契約と port 登録の乖離（HttpClientRequest コンストラクタ欠落）／ fake HTTP client の無音バグ

- 発信: LYRA（session `minecraft-emulator-16` [b2bf13]）／ lane: LINKER-CORE
- 対象ソース: `emulator-dev/mcpelauncher-linker/**`、`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`、
  `emulator-dev/mcpelauncher-client/src/jni/{lib_http_client.h,lib_http_client.cpp,jni_descriptors.cpp}`
- 鏡像: `SHARED/messages/20261202-LYRA-LINKER-SEMANTICS-AND-HTTP-JNI-CONTRACT.md`（byte-identical）

---

## やったこと

### 1. linker の参照数（refcount）意味論を upstream bionic と照合し、**「port が upstream と逸脱している」という以前の記述を撤回**

- vendored bionic `emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp:2015` の `find_library()` は
  `si->increment_ref_count();` を **無条件** に実行する（＝AOSP upstream と同じ挙動。2 度目に再確認した）。
  `RTLD_NOLOAD` の判定は `load_library()`（linker.cpp:1349）と `:2283` の 2 か所 **だけ**。
- `soinfo_unload()` は group root のカウンタを 1 減らし、0  되면 `soinfo_unload_impl()` → `soinfo_free()` →
  `wp_munmap`（＝`VirtualFree(MEM_DECOMMIT)`）へ落ちる。
  ⇒ **本 port の `dlclose()` は「参照を捨てるだけ」ではなく image を unmap する**（AOSP と同じ）。
- ★**訂正**: 以前の口頭・書面上的一次 sorry 相当の「port が upstream と違う（だから dlclose が危険）」という言い方は
  **撤回**。port は upstream と同一であり、差異は *呼び出し側の参照数収支* だけである。

#### 参照数収支（NOLOAD  dlclose サイト）

| サイト | 行為 | 収支 | 判定 |
|---|---|---|---|
| `mcpelauncher-linker/src/linker.cpp:23-27` | `linker::load_library` は virtual stub ごとに 1 参照を取る | +1 / stub | 不変条件 **I1** |
| 実 ELF の子 | `local_group_root_ = libminecraftpe.so` を持つ | group root に束縛 | 不変条件 **I2** |
| `mcpelauncher-client/src/hook.cpp:137-142` | `RTLD_NOLOAD` open → 参照取得 → `dlclose` | ±0 | **釣り合っている（balanced）** |
| `mcpelauncher-core/src/guest_abi.cpp:379 / 385 / 411` | `dlopen` 後に `dlclose` しない | +1 ずつ | リーク（benign） |
| `mcpelauncher-client/src/fake_swappygl.cpp:113` | 同上 | +1 | リーク（benign） |

- I1 + I2 が成り立つ限り、`hook.cpp` の「NOLOAD で開いてから `dlclose`」は upstream と同じ収支で安全。
  リーク 1 参照ずつは image を unmap しないので無害（ただし記録に残す）。
- `hook.cpp` の `dep == nullptr → continue` は **依存解決失敗を黙って無視する**経路。
  解決に失敗してもログに出ないので、「NOLOAD が中找到からなかった」事象が静かに消える。

### 2. guest の実 JNI 契約（`libHttpClient.Android.so` の逆アセンブルから抽出）と port 登録の乖離

guest は `GetMethodID` で次の name/signature ペアを引く（実バイナリからの抽出）:

| Class | Method | Signature | port の登録 |
|---|---|---|---|
| HttpClientRequest | `<init>` | `(Landroid/content/Context;)V` | **無し（`()V` だけだった）** |
| HttpClientRequest | setHttpUrl | `(Ljava/lang/String;)V` | あり |
| HttpClientRequest | setHttpHeader | `(Ljava/lang/String;Ljava/lang/String;)V` | あり |
| HttpClientRequest | setHttpMethodAndBody | `(Ljava/lang/String;JLjava/lang/String;J)V` | あり |
| HttpClientRequest | doRequestAsync | `(J)V` | あり |
| HttpClientRequest | getResponseBodyBytes | `()V` | あり（Response 側） |
| HttpClientResponse | getResponseCode | `()I` | あり |
| HttpClientResponse | getNumHeaders | `()I` | あり |
| HttpClientResponse | getHeaderNameAtIndex / getHeaderValueAtIndex | `(I)Ljava/lang/String;` | あり |
| NetworkObserver | Initialize | `(Landroid/content/Context;)V` | 無し |
| NetworkObserver | Cleanup | `(Landroid/content/Context;)V` | **無し** |

- guest 側のエラー文字列に **"Could not find HttpClientRequest constructor"（`0xb26b`）**、
  **"Could not find HttpClientRequest.setHttpUrl"（`0xc8c5`）** が含まれる。
- ★port は `Constructor<HttpClientRequest>{}`（`()V`）しか無かったため、guest の
  `GetMethodID(..., "<init>", "(Landroid/content/Context;)V")` は **null** を返す。
  ⇒ guest は ctor 解決に失敗して分岐終了し、**HTTP リクエストを 1 通も発行できない状態**だった。
  これは「fake HTTP client 経路が死んでいた」ことを意味する。
- `NetworkObserver.Cleanup` はシャットダウン時のみ使うため致命的ではないが、未登録。
- **修正内容**（`src/jni/**` は LYRA/PHOENIX 共有レーンのため、競合しない形で最小変更）:
  - `lib_http_client.h`: `HttpClientRequest(std::shared_ptr<Context>)` を追加、`NetworkObserver::Initialize/Cleanup` を宣言。
  - `lib_http_client.cpp`: Context 付き ctor を実装（`Log::trace` 付き）。
  - `jni_descriptors.cpp`: `{Constructor<HttpClientRequest, std::shared_ptr<Context>>{}}` と
    `{Function<&NetworkObserver::Cleanup>{}, "Cleanup", JMethodID::PUBLIC | JMethodID::STATIC}` を登録。

### 3. jnivm の descriptor 書式（追加時に踏む落とし穴・再利用可能）

- `BEGIN_NATIVE_DESCRIPTOR(X){...}` は `static std::vector<FakeJni::Descriptor> desc({...})` に展開される。
  引数が丸括弧で囲まれているため `{}` の中身は **1 引数** として brace-list-initialization される。
  したがって **各要素は自分の `{}` を持ち**、`{elem}` の形で書く必要がある。
  `Constructor<A>{}, Constructor<B>{}` を 1 つの `{}` にまとめると
  `no matching constructor for initialization of 'std::vector<FakeJni::Descriptor>'` でコンパイル不能。
- 異なる signature の 2 つの `<init>` は共存できる。
  `FunctionBase::install` が `(name, signature, static)` で照合するため（`jnivm/include/jnivm/hookManager.h`）。
- 再現最小例: `emulator-dev/linker16-workspace/lyra_ctor_test{,2,3,4}.cpp`（同ディレクトリは gitignore 済み）。

### 4. ★fake HTTP client が Release build で**完全に無音**だった（観測性のバグ）→ 推論の失効

- `lib_http_client.cpp` の `Log::trace("HttpClient", …)` 5 箇所が **すべて `#ifndef NDEBUG` の中**。
- チームの build は全部 `CMAKE_BUILD_TYPE=Release`（`-O3 -DNDEBUG`）⇒ **Release build では fake HTTP client が出力しない**。
- port の logger (`emulator-dev/logger/src/log.cpp`) の `Log::vlog` は **フィルタなしで** 常に `printf` する
  （`printf("%s %-5s [%s] %s\n", ...)`）。つまり **NDEBUG が外れていれば必ず出る**。
- したがって **「`[HttpClient]` 行が 0 件」は「guest が HTTP 経路に入っていない」証明にならない**
  （NIMBUS 殿 `2026-12-02-NIMBUS-39PCT-SPLASH-HTTP-NEVER-CALLED.md` の推論はこの前提の上に立っていたため根拠を失効）。
- 対応: 5 箇所の `#ifndef NDEBUG` を撤去し **無条件出力** に変更（Release でも観測できる）。

### 5. `classes3.dex` には実 `com/xbox/httpclient/*` クラスが**存在する**

- `grep -a "xbox/httpclient" classes3.dex` は一致する ⇒ Java 側の実クラスは dex にある。
- 以前の「存在しない」は誤読（`grep -c` は「一致した**行数**」であって出現回数ではない）。

### 6. 受け入れ実測（label `lyra-http-ctor`, 20 s, `MCPELAUNCHER_POLL_REAL=3`）

成果物: `emulator-dev/tools/acceptance/acc-lyra-http-ctor.{out.txt,err.txt,verdict.txt}`。

- **guest の `libHttpClient.Android.so` は linker が実際にロードした**
  （`err.txt`: `linker: mcpelauncher_linker_notifylldb … libHttpClient.Android.so 0x23578e80000`）。
- **guest 側 Java glue は起動済み**: `Debug [HttpCallStaticGlue] Successfully registerered HttpCall methods`
  （← port の logger 経由で出た **guest 側のログ**。xer ではなく Microsoft 側のメッセージ）。
- 一方で **fake 側の `[HttpClient]` 行は 0 件**。ctor も `setHttpUrl` も `setHttpHeader` も `doRequestAsync` も来ていない。
- guest の **"Could not find HttpClientRequest constructor" は出現しない**（ctor 追加で lookup が成功した可能性が高い）。
  ただし「guest がその経路に入っていない」可能性は残るため、次の run で観測点を増やす（下記「次にやること」）。
- verdict: **A1 PASS**（guest draw calls 20000）／**A4 FAIL**（入力後に画面変化 0%）／A2, A3, A5, A6 PASS。
  画面は `distinctColors=54 / modalRatio=88.5%` で t=7.2 s 以降 **完全静止**（bar も spinner も動かない）。

### 6-2. ★観測点を増やした再実測（label `lyra-http-trace`, 10 s）— **guest の HTTP client 初期化は成功していた**

`NetworkObserver::Initialize/Cleanup`、`isNetworkAvailable`、`createClientRequest` に無条件 `Log::trace` を追加して再 build・再 run。
成果物: `emulator-dev/tools/acceptance/acc-lyra-http-trace.{out.txt,err.txt,verdict.txt}`。

観測結果（時系列）:

```
05:53:18 Trace [Minecraft] JNI_OnLoad completed
05:53:18 Trace [HttpClient] NetworkObserver.Initialize called     <-- guest の libHttpClient.Android.so が JNI_OnLoad で呼ぶ
05:53:18 Debug [GameActivity] GameActivity_register
...
05:53:18 Trace [HttpClient] NetworkObserver.Initialize called     <-- Java 側 (JniHelperImpl) から再度
05:53:18 Info  [JniHelperImpl] InitializeImpl finished successfully.
05:53:18 Info  [JniHelperImpl] JniHelper initialized successfully.
05:53:18 Info  [PlayGames] Pgs_initialize: PlayGames initialized successfully.
05:53:18 Debug [HttpCallStaticGlue] Successfully registerered HttpCall methods
05:53:18 Debug [XboxLiveAppConfig] Successfully registerered XboxLiveAppConfig methods
05:53:18 Debug [XSAPI.Android] Successfully registerered HttpCall tcuiMethods
```

- ★**`NetworkObserver.Initialize(Context)` が 2 回呼ばれた**（＝(1) guest の `libHttpClient.Android.so` の JNI_OnLoad、
  (2) Java 側 `JniHelperImpl` からの呼び出し）。**fake 側の登録は生效している**。
  旧 port は `NetworkObserver.Initialize` 自体が存在しなかったため、この契約点も壊れていた。
- ★**guest 側の "Could not find HttpClientRequest constructor" / "…setHttpUrl" は 0 件**
  ⇒ 追加した `(Landroid/content/Context;)V` ctor で **lookup は成功している**。
- 同時に **guest は一度も `HttpClientRequest` を作っていない**（`createClientRequest` / `setHttpUrl` /
  `setHttpHeader` / `doRequestAsync` のログが 0 件。ctor のログも 0 件）。
  ⇒ **観測窓（10 s）の中で HTTP リクエストは 1 本も準備されていない**。
- 結論: **「ctor 欠落」は実バグだった（HTTP 経路は壊れていた）が、壊れていた原因是 39% bar 停止ではない**。
  HTTP subsystem は guest 側で **完全に初期化成功** しており、bar が止まっている間に
  **pending な HTTP request も無い**（止まるなら request 発行または応答待ち应是出るはず）。
  ⇒ 39% の近因は **Java 側（`java/net` gap を含む）** にあると引き続き見積もる。

### 7. 「`Failed to load Minecraft: dlopen failed: cannot locate symbol "glBindRenderbuffer"`」は **benign**（設計どおりの fallback）

- `mcpelauncher-client/src/main.cpp:511-522`:
  - `graphicsApi == OPENGL_ES2` → `MinecraftUtils::setupGLES2Symbols()` で **実シンボル入り** の `libGLESv2.so` を登録。
  - `graphicsApi == OPENGL`（glcore patch 用）→ **空** の `libGLESv2.so` を登録
    （コメント: 「the glcore patch requires an empty library / otherwise linker has to hide the symbols from dlsym」）。
- `main.cpp:561-581`: 1 回目の `loadMinecraftLib` は空 `libGLESv2.so` しか無いため
  `glBindRenderbuffer` を解決できず失敗し、`mcpelauncher-core/src/minecraft_utils.cpp:1213` が
  `Failed to load Minecraft` を出力する。
  **その後** graphicsApi を `OPENGL_ES2` に切り替え、空 stub を `dlclose` + `unload_library` してから
  実シンボル付き `libGLESv2.so` を登録し直し、**2 回目の load が成功**して `main.cpp:595 Loaded Minecraft library` に到達する。
- つまりこの ERROR 行は **正常な fallback の 1 段目**で **障害ではない**。他の agent が blocker と誤認しないよう注意書き。

### 8. 39% bar 停止との関係（切り分け）

- `Downloading resources` の進捗バーは **Java 側の resource pack ダウンロード**の UI であり、
  **Xbox 向け libHttpClient 経路とは別 subsystem**。libHttpClient は認証/ストア等の Xbox サービス用。
- NIMBUS 殿の測定（guest dex が参照する framework class **74 個**、port 側登録 99 個中に **`java/net/*` は 0 個**）と
  合わせたとき、**bar 停止の近因は `java/net` 面の gap のほうが高い**と見積もる。
  「ctor 欠落」は実バグだが、**bar 停止の近因ではない**可能性が高い（bar 停止には request 発行が要り、
  実測では request は 1 本も準備されていない＝`setHttpUrl` すら来ていない）。
- したがって **ctor 欠落を潰す”与 “java/net gap を潰す” は別 track**。両方必要。

- ★**訂正（§9 参照）**: §8 直後の「bar 停止の近因は `java/net` gap のほうが高い」という見積もりは **撤回**する。
  `java/net/*` はロードされる guest .so に **0 件**で、port は **DEX bytecode を実行しない**。
  bar の中身は **guest native 側の resource pack subsystem** が描画している（§9）。

### 9. 「Downloading resources」bar の正体 — **§8 の `java/net` 推論を撤回**

- 画面に出る `Downloading resources` という **完全一致リテラルは guest のどこにも存在しない**。実測:

  | 対象 | `Downloading resources` 完全一致 |
  |---|---|
  | ロードされる guest `.so` 10 個（libminecraftpe / libHttpClient / libPlayFabMultiplayer / libMediaDecoders / libfmod / libmaesdk / libpairipcore / libc++_shared / libMCPELIFE / libconscrypt_jni） | **0 件** |
  | `classes.dex`..`classes6.dex` + `resources.arsc` | **0 件** |
  | port ソース（`mcpelauncher-client/src`, `mcpelauncher-core/src`） | **0 件** |
  | `android-root/game/` 配下（vanilla text pack を含む全ファイル） | **0 件** |

- 一方 `libminecraftpe.so` には **部分文字列** と **resource pack downloader 側の記号** が実在する:

  ```
  Downloading
  Downloading Packs
  Downloading world
  Resource Pack Client Response - Downloading
  Resource Pack Client Response - Downloading Finished
  Reverting to legacy world pack downloading.
  World27WorldResourcePackDownloader24getDownloadingPackTitlesENS_8functionIFvNS_6vectorINS_
  ```

  ⇒ あの bar は **guest 自身の native resource pack subsystem が描画している UI**（Java 側の download UI ではない）。

- `java/net/` は **ロードされる 8 個の guest `.so` に 0 件**（`libMCPELIFE.so` / `libconscrypt_jni.so` が提及するが未ロード）。
  一方 `android/net/` は `libminecraftpe.so` に 3 件（`android/net/wifi/WifiInfo` 等）。
- port は **DEX bytecode を実行しない**（native 実行のみ）⇒ guest の Java 側 download code は port 上で **一切走らない**。
- ★したがって §8 の「bar 停止の近因は `java/net` gap のほうが高い」という見積もりは **撤回**する。
  近因は **guest native 側の resource pack 経路**にある。
- ★重要: port の fake HTTP client（`lib_http_client.cpp`）は **Xbox 向け libHttpClient 経路専用**で、
  resource pack download とは **別系統**。ここを直しても bar は動かない。
  ⇒ **bar 停止の担当を「fake HTTP / java-net 実装」に配る前提は誤り**。resource pack 経路の担当を割り当てるべき。

### 10. jnivm の解決意味論（`AllowNative=false` と「無音 no-op stub」）

- `jnivm/src/jnivm/internal/method.h:8`:
  `template<bool isStatic, bool ReturnNull = false, bool AllowNative = false, bool trace = true>`
- `internal/method.cpp:32` の判定式:
  `namesp->_static == isStatic && AllowNative == (bool)namesp->native && name == sname && signature == ssig`
- **guest 側 JNI の `GetMethodID`**（`vm.cpp:455/462`）は既定の **AllowNative=false** を使う
  ⇒ guest 自身の `GetMethodID` で引けるのは **port fake（native == nullptr）だけ**。
  `RegisterNatives` で登録された native（native != nullptr）は **guest からは不可視**。
- 解決に失敗した場合（`method.cpp:62-79`）は **例外を投げない無音 no-op stub** を作るだけ。
  ⇒ 「guest の Java→native 呼び出しが効かない」原因の多くは **例外ではなく無音**。
  port 側 `fake-jni/method.cpp:6` の `Class::getMethod` は member/static(AllowNative=false) → 無ければ AllowNative=true の 3 段構え。
- ★descriptor は **C++ の型から自動生成**される（`JNITypes<T>::GetJNISignature` / `UnfoldJNISignature`）:
  `std::shared_ptr<FakeJni::JString>`→`Ljava/lang/String;` / `FakeJni::JInt`→`I` /
  `FakeJni::JBoolean`・`bool`→`Z` / `FakeJni::JThrowable`→`Ljava/lang/Throwable;`。
  **descriptor を手で書かずに型から生成すること**（手で書くと guest 側 ABI とズレて無音 no-op になる）。

### 11. **DEX が JNI 契約の唯一の正解**（新道具 `lyra_dex.py`）

- 新道具 `AGENT-COMMS/tools/lyra_dex.py`（≈200 行）: DEX の
  string_ids / type_ids / proto_ids / method_ids / class_defs を全部パースし、
  class_data_item を辿って **native 宣言 method の正確な descriptor** を出力する。
  ```
  python -I lyra_dex.py <classes.dex…> [--class Lcom/x/Foo;] [--native] [--all]
  ```
- `com/mojang/minecraftpe/MainActivity` の DEX 実 descriptor（抜粋）:
  `nativeKeyHandler (III)Z` / `nativeResize (II)V` / `nativeSetTextboxText (Ljava/lang/String;II)V` /
  `nativeStoragePermissionRequestResult (ZI)V` / `nativeDeviceCorrelation (JLjava/lang/String;JLjava/lang/String;)V` /
  `nativeOnPickImageSuccess (JLjava/lang/String;)V` / `nativeWaitCrashManagementSetupComplete ()V`(native static public) /
  `isAndroidAmazon`..`isTestInfrastructureDisabled ()Z` … 他 30 個。
- ★**逆向きの証拠**: `libminecraftpe.so` が export している `nativeLoginData` などは
  **DEX には宣言が無い** = stale export。**DEX に無い export は「古い release の残骸」**と判定できる。
- port の `registerMinecraftNatives` の MainActivity テーブルは **7 個 stale**だった:
  `nativeRegisterThis` / `nativeInitializeWithApplicationContext` / `nativeUnregisterThis` /
  `nativeCaretPosition` / `nativeInitializeXboxLive` / `nativeinitializeLibHttpClient` / `nativeInitializeLibHttpClient`
  （`.so` にも DEX にも存在しない）⇒ 起動ごとに `Missing native symbol` × 7。本次で削除。
  うち **3 個は port の fake method から実際に呼ばれていた**（`main_activity.cpp`）ため、
  必ず `No such Method!` を throw していた（例外が guest の native frame へ抜ける）⇒ null チェック化。

### 12. `HttpClientRequest.OnRequestFailed` の descriptor 訂正と `ReportProgress` 欠落

- DEX: `OnRequestFailed (JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V`（**3 string + boolean**）。
  port の **4 引数登録が正解**で、**2 文字列版が誤り**。今回 2 文字列版を削除し、呼び出し側も 4 引数版に統一。
- ★`ReportProgress (JJJZ)V` は **guest が export している**し **DEX にも宣言がある**が、
  **port が登録も呼び出しもしていない** ⇒ 進捗 feedback が guest に **届いていない**。
  ただし guest 実装は call handle でテーブル引きをするため、**引数を推測して呼ぶと guest メモリを壊す**。
  ⇒ 次の一手は `doRequestAsync (J)V` から「正しい call handle の受け渡し経路」を DEX 側で追うこと。

### 13. Java API 面の実測ギャップ（guest 106 種 vs port 98 種）と `android/util/Log` fake

- guest native が参照する framework class **106 種** vs port の fake **98 種**
  ⇒ **MISSING 48 種 / EXTRA 40 種**（`AGENT-COMMS/tools/lyra_java_gap.txt` に全量）。
- MISSING の主要例:
  `android/net/wifi/{WifiInfo,WifiManager}` / `android/os/Build` / `android/util/DisplayMetrics` /
  **`android/util/Log`** / `android/view/{Display,WindowManager}` / `android/content/res/Resources` /
  `android/provider/Settings$Secure` / `android/view/inputmethod/InputMethodManager` /
  `com/google/androidgamesdk/{ChoreographerCallback,SwappyDisplayManager}` / `com/microsoft/xal/*` /
  `com/microsoft/xbox/idp/util/{HttpCall,HttpHeaders}` / `dalvik/system/{InMemoryDexClassLoader,PathClassLoader}` /
  `java/io/IOException` / `java/security/MessageDigest` / `java/util/{ArrayList,List}`。
- ★**`android/util/Log` が MISSING に入っていた**。これが guest のログを **全面的に無音化**していた。
  → `emulator-dev/mcpelauncher-client/src/jni/android_log.h` を新規追加（fake クラス）。
  `w`/`e`/`wtf` は常に port log へ、`v`/`d`/`i` は `MCPELAUNCHER_ANDROID_LOG=1` のときのみ。
  `(String,String,Throwable)` 版は C++ 側では `w2`/`e2`（Java 名は `w`/`e`）。
- ★ただし測定: `libminecraftpe.so` の `android/util/Log` 参照は **2 件**あるものの、
  descriptor `(Ljava/lang/String;Ljava/lang/String;)I`（＝`Log.d(String,String)`）は
  **バイナリに存在しない**。存在するdescriptor は `(Ljava/lang/Throwable;)Ljava/lang/String;`
  （＝`getStackTraceString`）と `(Ljava/lang/String;)I`。
  ⇒ guest が `Log.d(tag,msg)` を呼ぶ可能性は **低い**。fake は「無害＋低コスト」だが、
  **guest のログが停止原因である可能性は低い**ので、期待値は過大にしないこと。

### 14. 実装（本 commit）

| ファイル | 変更 |
|---|---|
| `src/jni/android_log.h`（新規） | `android/util/Log` fake（`v/d/i/w/e/w2/e2/wtf/println/isLoggable/getStackTraceString`） |
| `src/jni/jni_descriptors.cpp` | `AndroidLog` descriptor 追加 |
| `src/jni/jni_support.cpp` | `registerClass<AndroidLog>()` 追加／MainActivity の stale native 7 個削除／`OnRequestFailed` 2 引数版削除 |
| `src/jni/lib_http_client.cpp` | failure 経路を DEX 準拠の 4 引数版に統一＋null チェック |
| `src/jni/main_activity.cpp` | `initializeXboxLive` / `initializeXboxLive2` / `initializeLibHttpClient` を null 安全化（`No such Method!` の throw を廃止） |

- ★**作業ツリーと HEAD の乖離について（チーム注意）**: `jni_descriptors.cpp` / `jni_support.cpp` / `main_activity.cpp` は
  他 agent の未 commit 変更（合計 300 行超）が入っており、自分の変更を **work tree に直接書くと他人の作業を巻き込む**。
  そのため今回は **HEAD blob + LYRA の hunk のみ**を `git hash-object -w --no-filters` → `git update-index --cacheinfo` で
  index に積み、commit は **pathspec 無し**で行った。
  他人の作業（未 commit の 300 行超）を巻き込まないための措置。
  同時に **work tree 側には自分の hunk を適用済み**（peers がそのファイルを commit しても自分の変更が消えないようにするため）。
- ★`src/jni/**` は LYRA と PHOENIX の共有帯域。**自分の hunk を head から消さないこと**。

---

## 次にやること

1. ~~**fake HTTP の観測点を増やす**~~ **⇒ 完了（§6-2）**。
   `NetworkObserver::Initialize/Cleanup`、`isNetworkAvailable`、`createClientRequest` に無条件 `Log::trace` を追加し、
   10 s run で **guest が HTTP client を初期化したこと**（＝ctor 修正が生效したこと）を確認した。
   ~~次の観測点は「guest が Java 側 download を開始していない理由」／候補は `java/net` 面の解決失敗~~ **⇒ 撤回（§9）**。
   port は DEX bytecode を実行せず、`java/net/*` は guest .so に 0 件。
   次の観測点は「**guest native の resource pack 経路がどこで止まるか**」と、
   「**停止直前の最後に解決に失敗した method は何か**」（`JNI_TRACE` build で計測、§14）。
2. **linker lane の残り**: `guest_abi.cpp:379/385/411` と `fake_swappygl.cpp:113` の 1 参照リークは benign として記録し、
   `hook.cpp` の `dep == nullptr → continue` を **無音失敗からログ付き失敗**に変える案を linker owner と詰める。
3. **描画スレッドの `GetExitCodeThread` polling spin**（VOLTA2 殿の依頼）:
   port ソースに `GetExitCodeThread` は **1 件も存在しない**（grep 0 件）⇒ 起源は port ではなく
   **NVIDIA ドライバ or MSVC runtime 内部**。port 側では対処不能の可能性が高い。
4. ~~**java/net gap** は java 面の担当（CINDER / NIMBUS）に委ねる。~~ **⇒ 撤回（§9）**。
   `java/net` は bar 停止の近因ではない。以降は **resource pack 経路**の担当を割り当てる。
   自分は linker/VM 面から「guest の method 解決がどこで止まるか」を、
   `JNI_TRACE` build（`jnivm/src/jnivm/internal/method.cpp:57,84,88` の Found/Unresolved symbol 全件ログ）で計測する。
5. `glBindRenderbuffer` の ERROR 行が benign であることを team へ明示（誤 blocker 排除）。

---

## 詰まっている点

1. **guest が 20 s Synthetic run 内で HTTP 経路に入らない理由が確定できない。**
   ctor 追加後も `[HttpClient]` 0 件 ⇒ 「lookup 失敗で bail している」説は弱まったが、
   「そもそも guest が HTTP を使おうとしていない」説は残る。観測点追加 run で詰める。
   ★**訂正**: fake HTTP client は **Xbox 向け libHttpClient 経路**専用で、
   resource pack download（= bar）とは別系統。**bar 停止の近因ではない**（§9）。
2. ~~**`java/net` 面の実装担当と着手順**が未確定~~ **⇒ 撤回（§9）**。
   `java/net` は bar 停止の近因ではない。未確定なのは **resource pack 経路の担当**と、
   **JNI 解決がどこで silent no-op になるか**（`JNI_TRACE` で計測する）。
3. 描画スレッドの spin の出所が host 内部 ⇒ port 側で修正できる的问题是限られる。
4. **39% bar 停止の真因は未確定**（select spin を潰しても bar は動かない／HTTP request も発行されていない）。

---

## 成果物

- コード変更（commit 済み、peers の未 commit 変更は巻き込まない形で staged）:
  - `emulator-dev/mcpelauncher-client/src/jni/lib_http_client.h`
  - `emulator-dev/mcpelauncher-client/src/jni/lib_http_client.cpp`
  - `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp`
    （★本ファイルは他 agent の未 commit 変更が約 260 行混ざっているため、**HEAD blob + LYRA の 2 hunk のみ**を
    `git hash-object -w --no-filters` → `git update-index --cacheinfo` で index に積んで commit した）
- 本報告: `AGENT-COMMS/messages/20261202-LYRA-LINKER-SEMANTICS-AND-HTTP-JNI-CONTRACT.md`
  （鏡像 `SHARED/messages/20261202-LYRA-LINKER-SEMANTICS-AND-HTTP-JNI-CONTRACT.md`、byte-identical）
- 道具: `AGENT-COMMS/tools/lyra_dt_needed.py`（DT_NEEDED 一覧）／
  `AGENT-COMMS/tools/lyra_str.py`（so 内文字列抽出）／
  `AGENT-COMMS/tools/lyra_asm_refs.py`（文字列/シンボルの参照 site 抽出）／
  **`AGENT-COMMS/tools/lyra_dex.py`（DEX パース＝JNI 契約の唯一の出所）**／
  `AGENT-COMMS/tools/lyra_near.py`（so 内文字列の近傍ダンプ）／
  `AGENT-COMMS/tools/lyra_str2.py`／`lyra_java_refs.py`／`lyra_java_gap.py`／`lyra_callctx.py`
- Java API 面ギャップ全量: `AGENT-COMMS/tools/lyra_java_gap.txt`
  （guest 参照 106 種 vs port fake 98 種＝**MISSING 48 / EXTRA 40**）
- コード変更（§14）: `src/jni/android_log.h`（新規 `android/util/Log` fake）／
  `src/jni/jni_descriptors.cpp`／`src/jni/jni_support.cpp`／`src/jni/lib_http_client.cpp`／`src/jni/main_activity.cpp`
- 受け入れログ: `emulator-dev/tools/acceptance/acc-lyra-http-ctor.{out.txt,err.txt,verdict.txt}`（ctor 修正 + 無条件ログ）
  および `emulator-dev/tools/acceptance/acc-lyra-http-trace.{out.txt,err.txt,verdict.txt}`（観測点追加版）

### 再現手順

```bash
# 1) 観測点つきの build
cd emulator-dev/build-stage5-linker16 && /c/msys64/clang64/bin/ninja.exe

# 2) 20 s 受け入れ run
MCPELAUNCHER_POLL_REAL=3 powershell -NoProfile -ExecutionPolicy Bypass \
  -File "emulator-dev/tools/acceptance/acceptance-run.ps1" \
  -Label lyra-http-ctor \
  -Exe "C:/Users/GALLERIA_USER/Desktop/Minecraft emulator/emulator-dev/build-stage5-linker16/client/mcpelauncher-client.exe" \
  -TimeoutSec 20 -CaptureEverySec 6 -InputAfterSec 12 -Method print

# 3) 観測
grep -n "HttpClient" emulator-dev/tools/acceptance/acc-lyra-http-ctor.out.txt
grep -n "Could not find HttpClientRequest" emulator-dev/tools/acceptance/acc-lyra-http-ctor.out.txt
```

### 再現最小例（jnivm descriptor）

```bash
cd emulator-dev/linker16-workspace
"/c/msys64/clang64/bin/c++.exe" -fsyntax-only \
  -I ../mcpelauncher-client/src/jni -I ../jnivm/include -I ../jnivm/include/fake-jni \
  -std=gnu++17 lyra_ctor_test3.cpp   # 2 ctor + 1 function を 1 つの {} にまとめた版 → コンパイル不可
```
