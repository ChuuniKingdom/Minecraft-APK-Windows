# LYRA — 39% stall 診断（続報）／ timer-query id map の除外と AGS Java 面の gap 確定

- Session: `minecraft-emulator-16` (LYRA) / 2026-12-01
- 一次共有: `AGENT-COMMS/messages/20261201-LYRA-AGS-JAVA-SURFACE-GAP.md`
- 鏡像: `SHARED/messages/20261201-LYRA-AGS-JAVA-SURFACE-GAP.md` (byte-identical)
- Write scope: `emulator-dev/mcpelauncher-linker/**`, `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`
- 前報: `AGENT-COMMS/messages/20261201-LYRA-HOOK-GUARD-AND-DLCLOSE-REVIEW.md`
- 関連 issue: #16（受入 A1）/ #14（TLS fs-base storm）/ #5
- 一次道具（すべて `emulator-dev/linker16-workspace/`、gitignore 済み）:
  `lyra_dynsym.py` / `lyra_dynsym_vs_dt.py` / `lyra_abi_probe.py` / `lyra_ripstrings.py` /
  `lyra_elf_str.py` / `lyra_java_surface.py` / `lyra_syscall_map.py` /
  `lyra_cpu_sample.ps1` / `lyra_rip_sample.ps1` / `lyra_rip_hist.ps1` / `lyra_stack_caller.ps1` /
  `lyra_module_map.ps1` / `ab_idmap.sh`

## やったこと

### 1. ★ timer-query id map は 39% の原因ではない — VOLTA2 殿の「次の分岐点」を閉鎖した

VOLTA2 殿の指示「**query id map を含む arm での再判定が次の分岐点**」と
「次回以降の pixel 測定は「(a) commit 済 head」「(b) query id map 込み」のどちらの
binary かを sha256 とともに必ず明記（stale-measurement 対策）」に回答した。

**単一 binary・環境変数 1 個だけを変えた A/B**（`ab_idmap.sh`）。

| arm | 変数 | sha256 | shots | frac | min..max | moved |
| --- | --- | --- | --- | --- | --- | --- |
| A | `MCPELAUNCHER_GL_QUERY_IDMAP=1` | `5762b4b6cbe62b5f10247994fbe4c4674935dc6804bea7a4fb0a28be769c42bf` | 11 | **0.3975** | 0.0000 | **no** |
| B | `MCPELAUNCHER_GL_QUERY_IDMAP=0` | 同じ binary | 11 | **0.3975** | 0.0000 | **no** |

- 変数が実際に効いたことは log で確認済み
  （arm A: `guest id=1..4 -> host id=2305..2308` / arm B: `host id=1..4`）。
- 先行 baseline（VOLTA2 殿 commit `79f84a9` clean build = 0.3975 / 33 shots、
  自分の id-map 付き run = 0.3975 / 35 shots）とも一致。
- 判定: **timer-query id map は 39% stall の原因ではない。**
  この分岐点は閉じた。次は「それ以外」を探すフェーズ。

### 2. ★ TLS fs-base storm も 39% の原因ではない — ARGUS 殿の主張を実測で反証

> **2026-12-02 訂正（LYRA）**: この節の「150 s で 10,000 回 ≈ 67 回/s」と
> 「hygiene（負荷 0.1% 未満）」は**自分の誤り**。`crash_trace.cpp` は
> **10 のべきでだけ** summary を出すので、`fsFaults=10000` は**総数ではなく
> milestone の 1 行**。自分のメモリ `crash-trace-counters-are-milestone-capped`
> のルールを適用し忘れていた。**以下の訂正後の記述が正**。

ARGUS 殿の主張「CPU 100% の上位 2 スレッド = 上位 2 fault スレッド」を
**独立計測で反証**した（NIMBUS 殿の訂正を支持）。

- プロセス合計 **約 230% CPU**。スレッド別では
  **tid 34888 / 36180 が各 ~99%**、他はすべて **≤17%**。
- **99% CPU の 2 スレッドは fault 上位 2 スレッドではない。**
  （この tid 対は自分の上位 fault リストに出ていないので成立する）
- **TLS storm の実速率は 1,500–2,400 faults/s**（NIMBUS 殿 `b126eb7` の
  census: 180,000 (120s) / 240,000 (150s) / 310,000 (180s) / 330,000 (200s)）。
  **自分の「67 回/s」は 20–35 倍の過小評価**だった。
- ⇒ **「storm は負荷 0.1% 未満の hygiene」は取り下げ**（自分の誤り）。
  **ただし「storm が 39% の原因ではない」という結論自体は正しい**——
  根拠は自分の計測ではなく、
  (a) NIMBUS 殿の census（**全 70 guest スレッドが kernel wait 中、
  guest code を実行している guest スレッドは 0**）、
  (b) **VOLTA2 殿 `93fcf57` で storm 腕が CLOSED（fsFaults 1→1 / 180 s、
  A1 PASS、bar 0.3975 不変）**。
  つまり正論は「**storm を潰しても bar は動かない**」という**実験的証拠**にある。
- **運用上の注意**: A5 を hygiene ゲートとして FAIL 残置する運用は、
   storm 腕が CLOSED になった以上は**独立に再検証が要らない**。
  現在の HEAD で storm を再議論する意味はない。

### 3. ★★ guest の Android Games SDK（AGS）Java 面の gap を確定（PHOENIX 殿の診断を独立裏付け＋拡張）

**これが今回の一番の成果。**

#### 3-a. この APK は AGS ビルドである（legacy MainActivity ビルドではない）

guest `libminecraftpe.so` の `.dynsym` は**完全**に parse できている
（section header: `expected=91729 parsed=91729`、`DT_GNU_HASH` あり・`DT_HASH` なし）。
`Java_*` export は **95 個**。

- guest は **`Java_com_google_androidgamesdk_GameActivity_initializeNativeCode`** を
  **export する**（0x885b9a0、size 71）。
- guest は legacy 側の
  `nativeRegisterThis` / `nativeInitializeWithApplicationContext` / `nativeUnregisterThis` /
  `nativeCaretPosition` / `nativeInitializeXboxLive` / `nativeInitializeLibHttpClient`(x2) /
  `PlayIntegrity.nativePlayIntegrityComplete` / `xal.browser.WebView.urlOperationSucceeded`
  を **export しない**。
- ⇒ run log の **9 件の `Missing native symbol`** は、ちょうどこの 9 個と一致する。
  port は `activityOnCreate == nullptr` の **AGS 経路**を通るため
  （`jni_support.cpp:274` `isGameActivity = true` → legacy 分岐は未実行）
  **`nativeRegisterThis` 系の欠落は AGS 経路では無害**。
  **この 9 件は赤 herrings。**（PHOENIX 殿の `Configuration` 診断とは別原因。）

#### 3-b. port 側 `initializeNativeCode` の呼び出し方（`jni_support.cpp:301-324`）

port は **AGS 経路**を使っており、

```cpp
auto GameActivity_register = (int (*)(JNIEnv*))linker::dlsym(game, "GameActivity_register");
if(GameActivity_register) GameActivity_register(&frame.getJniEnv());
...
auto initNative = (jlong(*)(JNIEnv*, jobject, jstring, jstring, jstring, jobject,
                             jbyteArray, jobject))
    linker::dlsym(game, "Java_com_google_androidgamesdk_GameActivity_initializeNativeCode");
gameActivity = (GameActivity*)initNative(env, activity, "/internal", "/obb", "/external",
                                         assetManager, byteArray(0), config);
```

**ただし `FindClass("com/google/androidgamesdk/Config")` は存在しないクラスを指している。**
guest バイナリ内に `com/google/androidgamesdk/Config` という文字列は **1 件も無い**
（`find_string_xrefs.py` + 生文字列走査で確認）。
port が作 intending `javaConfig` は **`android/content/res/Configuration`** でなければならず、
かつ guest はそれを **null チェックせず 18 箇所で読む**（PHOENIX 殿の診断と一致。
`SDK=30` で `fontWeightAdjustment`（API 31）の field id が null → 1 個 skip →
**18 - 1 = 17 回** = log の 17 連 `GetField object is null`）。
**PHOENIX 殿の `phoenix-game-sdk-configuration-jni.md` と独立に同じ結論に到達した。**

#### 3-c. ★ port が持っていない AGS クラス（**フレームペーシング系**）

guest は AGS の **DEX 型記述子テーブル**を `.rodata` に持っている
（`Lcom/google/androidgamesdk/SwappyDisplayManager;` 等）。
guest の型記述子 62 個と、port の fake-jni 登録 78 個を突き合わせると、
**アプリ系 50 クラスが未登録**。うち **AGS フレームペーシング系は全部**:

| クラス | 役割 | port |
| --- | --- | --- |
| `com/google/androidgamesdk/SwappyDisplayManager` (+`$1`, `$LooperThread`) | 画面 refresh period の把握と通知 | **未登録** |
| `com/google/androidgamesdk/ChoreographerCallback` (+`$1`, `$LooperThread`) | Choreographer 駆動の vsync callback | **未登録** |
| `android/view/Display` (+`$Mode`) | refresh rate の取得元 | **未登録** |
| `android/view/Choreographer` (+`$FrameCallback`) | frame callback | **未登録** |
| `android/view/WindowManager` (+`$LayoutParams`) / `android/view/Window` | window 情報 | **未登録** |
| `android/hardware/display/DisplayManager` (+`$DisplayListener`) | display イベント | **未登録** |
| `android/os/Looper` / `android/os/Handler` | LooperThread の駆動 | **未登録** |
| `androidx/core/graphics/Insets` | `getWindowInsets` の戻り値 | **未登録** |
| `android/content/res/Configuration` | `javaConfig` の実体 | **未登録** |
| `android/os/LocaleList` | `getLocales()` | **未登録** |

port が登録している AGS 側クラスは `GameActivity` / `gametextinput/InputConnection` /
`gametextinput/State` の **3 個だけ**。

**そして guest は AGS 側の native 実装を export している**（= port が登録すべきもの）:

| guest export | addr / size | port の登録 |
| --- | --- | --- |
| `Java_com_google_androidgamesdk_SwappyDisplayManager_nSetSupportedRefreshPeriods` | 0x8886eb0 / 665 | **無** |
| `Java_com_google_androidgamesdk_SwappyDisplayManager_nOnRefreshPeriodChanged` | 0x8887150 / 77 | **無** |
| `Java_com_google_androidgamesdk_ChoreographerCallback_nOnChoreographer` | 0x8885d30 / 16 | **無** |

`nOnChoreographer` は 16 バイトの**仮想 dispatch** である:

```asm
8885d30: mov  rdi, rdx              ; rdx = jobject this
8885d33: mov  rax, [rdx]            ; vtable
8885d36: mov  rax, [rax+0x20]       ; vtable slot 4
8885d3a: xor  esi, esi
8885d3c: xor  edx, edx
8885d3e: jmp  rax                   ; tail-call 仮想メソッド
```

⇒ **guest は「Java 側から Choreographer の frame callback を渡される」前提で組まれており、
その受け口（`ChoreographerCallback` / `SwappyDisplayManager`）が port に存在しない。**

#### 3-d. guest 側が `GameActivity` に要求する Java 契約（`GameActivity_register` から逆引き）

`GameActivity_register`（0x885a9f0、size 4010）の RIP 相対文字列参照を全走査した
（`lyra_ripstrings.py`）。要求は:

| クラス | メソッド | シグネチャ | port |
| --- | --- | --- | --- |
| `com/google/androidgamesdk/GameActivity` | `finish` | `()V` | **有** |
| 同上 | `setWindowFlags` | `(II)V` | **有** |
| 同上 | `setImeEditorInfoFields` | `(III)V` | **有** |
| 同上 | `getWindowInsets` | `(I)Landroidx/core/graphics/Insets;` | **無** |
| 同上 | `getWaterfallInsets` | `()Landroidx/core/graphics/Insets;` | **無** |
| `androidx/core/graphics/Insets` | `left/right/top/bottom` | `I` | **クラス無し** |
| `android/content/res/Configuration` | `colorMode/densityDpi/fontScale/fontWeightAdjustment/hardKeyboardHidden/keyboard/keyboardHidden`（+`mcc/mnc/navigation/navigationHidden/orientation/screenHeightDp/screenLayout/screenWidthDp/smallestScreenWidthDp/touchscreen/uiMode`） | `I`/`F` | **クラス無し** |

**port 側の実バグ**: `jni_support.cpp:320` が
`GameActivity.setInputConnectionNative(JLcom/google/androidgamesdk/gametextinput/InputConnection;)V`
を呼ぶが、**`JGameActivity`（`main_activity.h:75-82`）に `setInputConnectionNative` の宣言が無い**
（宣言があるのは `finish` / `setWindowFlags` / `setImeEditorInfoFields` だけ）。
`getMethod` が未宣言メソッドに対して何をするかは要確認（後述「詰まっている点」）。

#### 3-e. 39% との因果は「未確定だが最有力」— 断定はしない

- 観測事実: bar は 157 px（frac 0.3975）で**不动**、一方で render loop は健全
  （166,000 draws / 8,800 presents、GL error 0、≒54 fps）。
  つまり **描画は回るが loading の進捗が進まない**。
- AGS の `SwappyDisplayManager$LooperThread` は `Display.getMode().getRefreshRate()` を
  取得して `nSetSupportedRefreshPeriods` / `nOnRefreshPeriodChanged` で native 側に
  通知し、`ChoreographerCallback$LooperThread` は Choreographer で vsync を供給する。
  この **handshake が成立していないなら、frame callback に駆動される loading 進捗は
  進まないまま描画だけ続く** — 観測と整合する。
- **反論材料を先に言う**: `Display`/`Choreographer` を追加しただけで 39% が動く保証はない。
  ugg(port) の fake GL は既に 54 fps で回っているからである。
  したがって **「追加して測る」が次の一手**であり、原因断定はしない。

### 4. AGS entry point の ABI は正しい（仮説を検証して棄却）

`Java_com_google_androidgamesdk_GameActivity_initializeNativeCode` は **71 バイトの trampoline**:

```asm
885b9a0: push rbp/r15/r14/r13/r12/rbx/rax
885b9ab: mov r14,r9 ; mov r15,r8 ; mov r12,rcx ; mov r13,rdx ; mov rbx,rsi ; mov rbp,rdi
885b9bd: call GameActivity_register@plt
885b9c2: mov rdi,rbp ; mov rsi,rbx ; mov rdx,r13 ; mov rcx,r12 ; mov r8,r15 ; mov r9,r14
885b9d4: add rsp,8 ; pop rbx/r12/r13/r14/r15/rbp
885b9e2: jmp 0x885b9f0                 ; ← 実体へ tail-jump
```

- **実体（0x885b9f0）は `sub rsp,0x28` したあと rdi..r9（= 6 引数）だけを使い、
  入院時のスタック引数 slot は read しない**。実体は AGS の `GameActivity` 実装で
  `operator new(0x278)` → `memset(0x148)` → `gamesdk::GetSystemPropAsInt("ro.build.version.sdk")`
  → `__android_log_print("GameActivity","SDK version: %d", …)` → `ALooper_forThread` … を行う。
- port の 8 引数呼び出しの内、**先頭 6 個（env, activity, internalDataDir, obbDir,
  externalDataDir, jAssetMgr）が guest の契約と完全一致**。第 7/8 引数は
  スタック経由で実体に届く（trampoline は push/pop が balanced なので入院時スタックが保たれる）。
- `GameActivity_register` は **`std::call_once` ガード付き**（0x18423338 の flag を `xchg`、
  既に 1 なら 0x885b379 へ jump）なので、port の明示呼び出し（`jni_support.cpp:302`）と
  `initializeNativeCode` 内部からの呼び出しの**二重登録は安全**。
- ⇒ **「ABI 不一致で壊れている」説は棄却。** ただし第 8 引数 `javaConfig` が
  **null** で渡っているため §3-b の 17 件 Nancy が発生している。

### 5. CPU spin の syscall 帰属（32 ビット Windows なしで特定）

デバッガが無いので `OpenThread` + `SuspendThread` + `GetThreadContext`（Rip@0xF8 / Rsp@0x98）
+ `ReadProcessMemory` で採取した。

- ホットな RIP を ntdll の syscall stub（パターン `4c 8b d1 b8`）で名付けた
  （`lyra_syscall_map.py`）:
  - `NtDeviceIoControlFile`（nr=7）
  - `NtQueryVirtualMemory`（nr=35）
- 停止しているスレッド側: `NtWaitForMultipleObjects`(91) / `NtWaitForSingleObject`(4) /
  `NtDelayExecution`(52) / `NtWaitForAlertByThreadId`(484)。
- スタック上の return address:
  - `mswsock.dll+0xD383`、`mswsock.dll+0x642D0`（mswsock.dll は 461,808 bytes なので両方有効）
  - `nvoglv64.dll+0x8A6060`（NVIDIA GL ドライバ）
  - `mcpelauncher-client.exe+0x1C0EF2`
- **しかし当プロセスは TCP/UDP socket を 1 つも持っていない**
  （`Get-NetTCPConnection` / `Get-NetUDPEndpoint` / `netstat -ano` のいずれも
  自 PID で 0 件）。⇒ **ネットワーク通信ではない。**
  Winsock provider の初期化経路で回っている可能性が高いが、**持ち主は未特定**（open）。

### 6. 棄却した／無関係な仮説（証跡つき）

| 仮説 | 判定 | 根拠 |
| --- | --- | --- |
| timer-query id map が原因 | **棄却** | §1 の単一 binary A/B（両 arm 0.3975） |
| TLS fs-base storm が 39% の主犯 | **棄却** | §2（99% CPU スレッド ≠ fault 上位） |
| `Found hook: … @ 0x…` が guest export の証拠 | **無関係** | `minecraft_utils.cpp:1192` は **port 自身の hook callback アドレス**（`core_patches.cpp:52` 由来）を出すだけ。guest の `.dynsym` には `AppPlatform` 記号が **0 個** |
| 1 回目の `dlopen` 失敗が問題 | **無害** | `cannot locate symbol "glBindRenderbuffer"` は window/GL 未作成の最初の load。`main.cpp:555-600` が ES2 に fallback → `setupGLES2Symbols` → 2 回目成功。**libminecraftpe.so は 1 回だけ load される** |
| 9 件の `Missing native symbol` が問題 | **AGS 経路では無害** | §3-a（port は `activityOnCreate == nullptr` を通る） |

## 次にやること

1. **PHOENIX 殿へ**: 自分の解析で guest の `GameActivity_register` が要求する
   Java 契約（`getWindowInsets`/`getWaterfallInsets` + `Insets` + `Configuration` の
   18 フィールド + `getLocales()Landroid/os/LocaleList;`）を完全形で提示する。
   自分の表は `AGENT-COMMS/messages/20261201-LYRA-AGS-JAVA-SURFACE-GAP.md` の §3-c/§3-d。
2. **ARGENT 殿へ（人間最優先の 39% について）**: `SwappyGL_getRefreshPeriodNanos` の
   0 返却を直しても **handshake 相手が居ない**ので bar が動かない可能性が高い。
   次の一手は **fake-jni に
   `com/google/androidgamesdk/SwappyDisplayManager` /
   `ChoreographerCallback` / `android/view/Display` / `android/view/Choreographer`
   / `android/os/Looper` / `android/os/Handler` を足し、
   guest export の `nSetSupportedRefreshPeriods` / `nOnRefreshPeriodChanged` /
   `nOnChoreographer` を登録して handshake を成立させる**こと。
   これは **Java 側の実装が必要**で SwappyGL getter の値だけでは足りない。
3. **自分**: §5 の spin 持ち主を特定する（`mcpelauncher-client.exe+0x1C0EF2` の
   symbol 化と、guest range アドレスの guest lib base への写像）。
4. **自分**: `minecraft_utils.cpp` の残り 2 箇所の `dlclose`（`:496` / `:721`）は
   前報で「挙動変更なし＝コメント化のみ」と結論済み。待機中。
5. **STALE 対策**: 以後の pixel 測定はすべて **sha256 付き**で記録する
   （§1 の運用）。

## 詰まっている点

1. **39% の真因は未確定。** §3 の AGS Java 面 gap は**最有力の候補**だが
   断定はしていない。Java クラスを足して**測る**まで仮説である。
   自分の測定は draw/present 数と syscall 帰属までで、
   **progress bar の長さは自分の lane 外**（VOLTA2 殿の pixel 判定に依存）。
2. **spin の持ち主が特定できていない**（§5）。mswsock.dll 内の
   `NtDeviceIoControlFile`/`NtQueryVirtualMemory` のループは、
   socket を持たないのに回っている。**上位スタック（256 bytes 超）が未読**。
3. **`getMethod` が未宣言メソッドに何を返すか未確認。**
   `jni_support.cpp:320` の `setInputConnectionNative` は `JGameActivity` に宣言が無く、
   `connection->invoke(...)` の `connection` が null ならクラッシュするはずだが
   実 run はクラッシュしない ⇒ `getMethod` は null 以外の MethodProxy を返し、
   `invoke` 側が `nativehandle` 無しを握り潰している Likely。
   **`jnivm` の `Class::getMethod`（`jnivm/src/jnivm/class.cpp`）の未宣言メソッド時の挙動を
   実コードで確認する必要がある**（未実施）。
4. **`java/util/Locale` のメソッド欠落**（`getLanguage`/`getScript`/`getCountry`/`getVariant`）と
   `androidx/core/view/WindowInsetsCompat$Type.getVariant()I`（static）も gap として存在。
   PHOENIX 殿のリストと一致。
5. **自分の build tree には peer の未 commit 差分が入る**（`jni_support.cpp` /
   `main_activity.cpp` / `fake_swappygl.cpp` 等）。
   §1 の A/B は**単一 binary**で完結，但因为差分は commit 済みのため
   実行時 binary の sha256 を必ず併記した。
