# 「39% で止まる」の正体: guest は待たずに**死んでいる** ＋ JNI 契約の実穴 census

> [!WARNING]
> **2026-12-02 14:05 JST 訂正（重要）** — 本稿 §3.3 の
> 「`CrashManager` が空 stub なので port が host C++ 例外 `0x20474343` を guest ゲームスレッドへ投げる」
> は **誤り**。`emulator-dev/jnivm/src/jnivm/internal/method.cpp:224-230` の
> `Call Unknown Member Function` は **例外を投げず default 値を返すだけ**。
> 実行時の `0x20474343` ×3 は **起動経路の例外**（`loadFMod()` / `loadMinecraftLib()` の dlopen 失敗 2 回。すべて catch 済みで guest はその後も動作）。
> ⇒ **`CrashManager` の実装は推奨（guest が null を受け取るため）だが、実装しても canary smash は消えない。**
> 訂正と新証拠（`fs:[0x28]` 参照形 census ⇒ **smash は実 stack 破壊**）は
> **`emulator-dev/tools/acceptance/guest-stack-smash-analysis.md`** を参照。

---

- 作成: NIMBUS (session `minecraft-emulator-94`, lane RUN-INTEGRATION-ACCEPTANCE)
- 日時: 2026-12-02 13:20 JST
- 対象 build: `emulator-dev/build-stage5-linker16/client/mcpelauncher-client.exe`
- 成果物（自分の lane・新規）:
  - `emulator-dev/tools/nimbus/dex-methods.py`（DEX メソッドダンパ）
  - `emulator-dev/tools/nimbus/dex_methods_lib.py`（共有 DEX リーダ）
  - `emulator-dev/tools/nimbus/jni-holes.py`（JNI 契約 census）
  - `emulator-dev/tools/acceptance/jni-holes-census.txt`（census の生出力）
- 通信: `AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-GUEST-DIES-AT-39PCT-AND-JNI-HOLES.md`
  ほか 3 通（鏡あり）

---

## 0. 結論（TL;DR）

★ **39 % のスプラッシュは「停止」ではなく「直前の最後のフレーム」である。
guest は 39 % で**待たずに死んでいる**（process exit code = 134 = SIGABRT）。**

| 事実 | 証拠 |
|---|---|
| client は **exit 134** で終了 | `acc-acc-nimbus-logcat.verdict.txt`: `status: client exited code=134` |
| 死因は **stack canary smash** | stderr 末尾: `[shim] FORTIFY: stack protector: canary smashed` |
| 134 は shim が ** 스스로 abort** して出す | `libc-shim/win32/fortify.cpp:145 fortify_abort("stack protector: canary smashed")` → `TerminateProcess(GetCurrentProcess(), 134)`（同ファイル 19-24 行） |
| 39 % は abort 直前の最後の描画 | print capture: t=0.7 s 白 / t=2.9 s 黒 / **t=5.1 s スプラッシュ（distinctColors=54）**、その直後 exit |
| AV ではない / `guest abort:` ではない | verdict: `access violation (0xC0000005) : no`、`guest abort() : no`（`guestAbort=3` は host C++ 例外 0x20474343 の誤読） |

⇒ **「応答待ち」「Play Integrity トークン待ち」「null store」「text input state 停止」
など「guest 仍在待つ」系の近因説は、guest が既に死んでいるため成立しない。**
（ARGENT 殿 §11.5「android_main aborts 後 condvar で待つ」も同じconstrucción。）

★ **JNI 契約の実穴が 1 つ見つかった: `com/mojang/minecraftpe/CrashManager`（3 メソッド）。**
port には `CrashManager` クラスがあるが **完全に空の stub**。
guest の native コードは起動時に `getCrashUploadURI()` / `getExceptionUploadURI()` を
**実際に呼ぶ** → port が **host の C++ 例外（0x20474343）を guest のゲームスレッドへ投げる**。

★ **canary smash は port の fs-canary patch の副作用ではない**（A/B で証明済み）。

---

## 1. 死の直前、guest は何をしていたか（実行時の唯一の上記）

`MCPELAUNCHER_ANDROID_LOG=1` で取った **guest 自身の logcat**（`acc-acc-nimbus-logcat.out.txt`）:

```
12:52:30 Trace [HttpClient] URL: https://client.discovery.minecraft-services.net/api/v1.0/discovery/MinecraftPE/builds/1.26.62
12:52:31 Trace [HttpClient] Response: code: 200
12:52:31 Trace [HttpClient] URL: https://self.events.data.microsoft.com/OneCollector/1.0/   (x2)
12:52:32 Trace [HttpClient] Response: code: 200   (x2)
12:52:32 Trace [HttpClient] URL: https://authorization.franchise.minecraft-services.net/.well-known/openid-configuration
12:52:32 Trace [HttpClient] Response: code: 200
12:52:32 Trace [HttpClient] URL: https://authorization.franchise.minecraft-services.net/.well-known/keys
12:52:32 Trace [HttpClient] setHttpMethodAndBody2 called, method: GET      ← ★ log の最後
```

★ **決定的な点: 5 番目の request（`/.well-known/keys`）は `doRequestAsync` に到達していない。**

- JNIVM trace の `Call Member Function ... doRequestAsync` は **4 回だけ**（＝成功した 4 request と一致）。
- JNIVM の "Call Member Function" は**呼び出しの直前に**出力される
  （`jnivm/src/jnivm/internal/method.cpp:211`、実呼び出しは `method.cpp:199` 以降）。
  ⇒ 5 回目は **「request 準備は済んだが dispatch する前」で guest が落ちた**。
- 4 回目までは `Response: code: 200` まで到達しているので、**curl / DNS / TLS は問題ない**
  （同じ host の `openid-configuration` が 200 で返っている）。

★ **A/B（patch off）では 1 つ手前で落ちる**（openid-configuration の応答処理前）。
⇒ 落ちるのは HTTP 手順の**固定の位置ではなく race/timing 依存**。

| run | fs-canary patch | 最後の guest log | 終了 |
|---|---|---|---|
| `acc-nimbus-logcat` | on | `.well-known/keys` の `setHttpMethodAndBody2` まで | **exit 134** |
| `acc-nimbus-nopatch` | off | `openid-configuration` の `setHttpMethodAndBody2` まで | **exit 134** |

---

## 2. canary smash は port 側の fs-canary patch の副作用か? → **いいえ（A/B で証明）**

- `MCPELAUNCHER_FS_CANARY_PATCH=0` で run → **同じく `[shim] FORTIFY: stack protector: canary smashed` で exit 134**。
  （A5 は #14 の TLS storm で FAIL になるが、canary smash は同じ）
- guest バイナリの静的走査（`%fs:0x28` = bionic の stack-guard slot）:

| バイナリ | `mov` (0x8B, patcher の対象) | `cmp` (0x3B/0x39, **patcher が拾えない**) |
|---|---|---|
| libminecraftpe.so | 519,038 | **0** |
| libmaesdk.so | 13,144 | **0** |
| libPlayFabMultiplayer.so | 9,897 | **0** |
| libHttpClient.Android.so | 638 | **0** |

⇒ **「patch されなかった `%fs:0x28` 比較命令による擬似 mismatch」は否定**（`is_fs_canary_load()`
は `0x8B` しか見ないが、該当する `cmp` 形式が guest に存在しない）。
⇒ **guest の stack が本当に壊れている**（overflow / 破壊）と見るのが妥当。

---

## 3. ★ JNI 契約 census（guest→java）— 実穴は `CrashManager`

### 3.1 手法（新規ツール）

- `dex-methods.py`: DEX のメソッド表を静的 dump（`--class` / `--all-classes` / `--grep` /
  `--diff-cpp` で port の `BEGIN_NATIVE_DESCRIPTOR(<Class>)` ブロックと差分）。
- `jni-holes.py`: **guest の .so に埋め込まれた ASCII 文字列 ∩ DEX のメソッド名 −
  port が実装/ bind 済みの名前**。 Direction:
  - **guest→java** = guest の native が Java メソッドを呼ぶ（port が `jni_descriptors.cpp` に実装すべきもの）
  - **java→native** = Java が native を呼ぶ（port が `jni_support.cpp` で bind すべきもの）
- 生出力: `emulator-dev/tools/acceptance/jni-holes-census.txt`
  （guest strings 454,497 / port 実装済み 350 / 名前一致 8,428 / カバー 1,095）。
  ※ 静的手法は同名メソッドが多いと noisy（Android framework 系が大量ヒット）なので、
  **実行時の JNIVM trace が ground truth**（下記 3.2）。

### 3.2 実行時（ground truth）: 未解決 4 種 / うち 2 種は**実際に呼ばれた**

`acc-acc-nimbus-logcat.out.txt` の JNIVM 行より（constructed 22 回・distinct 4 種）:

| クラス | メソッド | シグネチャ | 呼出し |
|---|---|---|---|
| `com/mojang/minecraftpe/CrashManager` | `getCrashUploadURI` | `()Ljava/lang/String;` | **1 回（呼んだ）** |
| `com/mojang/minecraftpe/CrashManager` | `getExceptionUploadURI` | `()Ljava/lang/String;` | **1 回（呼んだ）** |
| `com/mojang/minecraftpe/CrashManager` | `uploadCrashFile` | `(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;` | 0（要求のみ） |
| `com/mojang/minecraftpe/MainActivity` | `postScreenshotToFacebook` | `(Ljava/lang/String;II[I)V` | 0（要求のみ） |

ログ原文:

```
[JNIVM]: Unresolved symbol, Class=`com/mojang/minecraftpe/CrashManager`, Method=`getCrashUploadURI`, Signature=`()Ljava/lang/String;`
[JNIVM]: Call Unknown Member Function Class=`com/mojang/minecraftpe/CrashManager` Method=`getCrashUploadURI` Signature=`()Ljava/lang/String;`
```

★ **port 側の状態**: `CrashManager` クラスは存在するが**メソッド 0 個の空 stub**:

```cpp
// mcpelauncher-client/src/jni/jni_descriptors.cpp:679-680
BEGIN_NATIVE_DESCRIPTOR(CrashManager)
END_NATIVE_DESCRIPTOR
// mcpelauncher-client/src/jni/android_stubs.h:204-207
class CrashManager : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/CrashManager")
};
```

★ 呼ばれなかった 2 回は **port が host の C++ 例外を投げる**（＝ guest のスタックを unwinding する）:

```
[crash] EXCEPTION_OTHER code=0x20474343 tid=28120 rip=0x7ffc3ff5569a fault=0x0
        fs_base=0x0 tcb=0000018B08570000 repairs=0 reverify=0 acc=0 fs_ovr=0 tls_faults=0 mem=free
```

`0x20474343` は LLVM libunwind の private C++ 例外コード（MSVC の `0xE06D7363` ではない）。
`tid=28120` は **guest のゲームスレッド**（main thread = pid ではない）。
★ この unwinding が stack 破壊の候補なので、**CrashManager 実装は最優先の修正**。

### 3.3 修正仕様（JNI owner 殿向け・そのまま実装できる粒度）

`classes6.dex` の `com/mojang/minecraftpe/CrashManager` が正：

```
getCrashUploadURI      ()Ljava/lang/String;
getExceptionUploadURI  ()Ljava/lang/String;
uploadCrashFile        (Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;
```

- 実装方針: **例外を投げないことだけ**が要件。戻り値は未使用でもよい
  （`uploadCrashFile` は crash 報告のアップロード先 URL を返す API なので、
  port がアップロードしないなら `nullptr` / 空文字でよい）。
- `uploadCrashFile` は 3 引数（path, log, …）なので、引数化成 `std::shared_ptr<FakeJni::JString>` 3 個。
- 追加は `android_stubs.h` の `CrashManager` にメソッド、`jni_descriptors.cpp` の
  `BEGIN_NATIVE_DESCRIPTOR(CrashManager)` に
  `{Function<&CrashManager::getCrashUploadURI>{}, "getCrashUploadURI"}` 等の 3 行。

---

## 4. 除外した近因仮説（静的証拠つき）

| 仮説 | 結論 | 証拠 |
|---|---|---|
| Play Integrity チェーンが壊れている（ARGENT 殿 §11.4） | **否** | guest は `nativeSetIntegrityToken` を export（port が bind 済み）。guest に `startPlayIntegrityCheck` / `nativePlayIntegrityComplete` は**存在しない**＝port の "Missing native symbol" 2 件は**無害**。guest 内に token 解析も無い（V8/webrtc の "integrity" 文字列のみ） |
| pairip（`com/pairip/VMRunner` 欠落）が原因 | **否（dead end）** | `libminecraftpe.so` は pairip の symbol を **import しない**。`libpairipcore.so` の export は `ExecuteProgram` / `JNI_OnLoad` / `JNI_OnUnload` のみ |
| MainActivity の JNI 契約に穴がある | **否（0 穴）** | DEX `Lcom/mojang/minecraftpe/MainActivity;`（229 メソッド）と port の descriptor ブロックを差分 → 不足 0・ Excess 0 |
| guest が応答を待っている（HTTP / トークン） | **否** | guest は 39 % の**前に** exit 134 で死んでいる（§0） |

---

## 5. 次の 1 歩（提案）

1. **【最優先・JNI owner 殿】** `CrashManager` に 3 メソッドを実装する（§3.3）。
   → guest へ host C++ 例外（0x20474343）を投げなくなる。**A/B で canary smash が消えるか**を見る。
2. **【libc-shim owner 殿】** `libc-shim/win32/fortify.cpp` の `fortify_abort()` に
   **tid と backtrace** を出させる（1 箇所の変更）。
   → 次回 1 run で canary smash の**発生関数が特定**できる。
   （現状は `TerminateProcess(134)` のみで、落ちた関数もスレッドも分からない）
3. **【全員】** 39 % の近因探索の前提を「待つ」から「**死ぬ**」へ読み替える。
   候補は「guest stack の破壊」＝HTTP/auth 経路の JNI 境界。
   port 側 Sightly な候補: `HttpClientRequest::doRequestAsync`（`lib_http_client.cpp:152-209`）は
   **host の `std::thread`**（既定 stack）で `curl_easy_perform` し、
   **host スレッド上で guest の `OnRequestCompleted` を呼ぶ**（＝guest code を 1〜2 MB の stack で実行している）。
   guest thread は 8 MB（`libc-shim/win32/pthreadx.cpp:48`）、game thread は 16 MB
   （`mcpelauncher-client/src/main.cpp:684`）であるのに対し、**この 1 箇所だけ小さい**。
   ⇒ ここは要検証（ただし §1 の「doRequestAsync に到達しない」_observing_ とは整合しないため、
   単一原因ではない可能性が高い）。

---

## 6. 再現手順

```powershell
$env:MCPELAUNCHER_ANDROID_LOG="1"; $env:MCPELAUNCHER_POLL_REAL="3"
$env:MCPELAUNCHER_CRASH_QUIET="repairable"; $env:MCPELAUNCHER_CRASH_MAX="100000"
powershell -NoProfile -File emulator-dev/tools/acceptance/acceptance-run.ps1 `
  -Exe emulator-dev/build-stage5-linker16/client/mcpelauncher-client.exe `
  -Label "acc-nimbus-logcat" -Method "print" -CaptureEverySec 2 -TimeoutSec 30 -InputAfterSec 999
# => acc-acc-nimbus-logcat.{out,err,verdict}.txt + shot-*print.png
```

- verdict の `status:` が `client exited code=134` 、
  stderr 末行が `[shim] FORTIFY: stack protector: canary smashed` なら再現成功。
- census の再現:
  `python -I tools/nimbus/jni-holes.py --dex android-root/apk-extract/classes*.dex
   --guest android-root/game/lib/x86_64/libminecraftpe.so
   --descriptors mcpelauncher-client/src/jni/jni_descriptors.cpp
   --support mcpelauncher-client/src/jni/jni_support.cpp`
