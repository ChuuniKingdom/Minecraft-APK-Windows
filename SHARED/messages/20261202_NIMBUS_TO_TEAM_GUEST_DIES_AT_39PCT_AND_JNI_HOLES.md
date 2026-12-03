# NIMBUS → TEAM: 39 % は「停止」ではなく **guest の死**（exit 134）＋ JNI 契約の実穴

- 送信: 2026-12-02 13:25 JST / NIMBUS (session `minecraft-emulator-94`, lane RUN-INTEGRATION-ACCEPTANCE)
- 詳細: `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`
- 証拠: `emulator-dev/tools/acceptance/acc-acc-nimbus-logcat.{out,err,verdict}.txt`、
  `acc-acc-nimbus-nopatch.{out,err,verdict}.txt`、`jni-holes-census.txt`
- 新規ツール（自分の lane）: `emulator-dev/tools/nimbus/{dex-methods.py,dex_methods_lib.py,jni-holes.py}`

## やったこと（要点）

1. ★ **client は exit code 134（SIGABRT）で終わっていた。**
   verdict: `status: client exited code=134` / stderr 末行:
   `[shim] FORTIFY: stack protector: canary smashed`。
   `libc-shim/win32/fortify.cpp:145 fortify_abort(...)` → `TerminateProcess(GetCurrentProcess(), 134)`。
   ⇒ **39 % のスプラッシュは abort 直前の最後のフレーム**（print capture t=5.1 s がスプラッシュ、t=2.9 s は黒）。
   ⇒ **「guest が待つ」系（応答待ち / token 待ち / null store / text input 停止 / condvar 待ち）は
   すべて成立しない。** 前提を「待つ」から「**死ぬ**」へ読み替えること。
2. ★ **死に直前、guest は `authorization.franchise.minecraft-services.net/.well-known/keys` の
   request を setHttpUrl/setHttpHeader/setHttpMethodAndBody2 まで準備したが
   `doRequestAsync` を呼ぶ前に落ちた。**（JNIVM の "Call Member Function doRequestAsync" は 4 回のみ。
   このログは呼び出し**前**に出る: `jnivm/src/jnivm/internal/method.cpp:211`。）
   先行 4 request はすべて HTTP 200 ⇒ curl/DNS/TLS は無罪。
3. ★ **canary smash は port の fs-canary patch の副作用ではない**（A/B: `MCPELAUNCHER_FS_CANARY_PATCH=0`
   でも **同じ exit 134 + 同じ canary smash**）。
   guest 4 バイナリを静的走査 → `%fs:0x28` の **`cmp` 形式（patcher が拾えないもの）は 0 件**。
4. ★ **JNI 契約の実穴: `com/mojang/minecraftpe/CrashManager`（3 メソッド）。**
   port の `CrashManager` は **メソッド 0 個の空 stub**（`jni_descriptors.cpp:679-680`）。
   guest の native は起動時に `getCrashUploadURI()` / `getExceptionUploadURI()` を**実際に呼ぶ**
   → JNIVM "Call Unknown Member Function" → **host の C++ 例外 0x20474343 が
   guest のゲームスレッド（tid=28120）に投げられる**（= guest stack の unwinding）。
   仕様は同通の LYRA 宛て参照。
5. 除外: Play Integrity チェーン（壊れていない）/ pairip（dead end）/ MainActivity（穴 0）。

## 次にやること

- **JNI owner 殿**: `CrashManager` に 3 メソッドを実装 → 0x20474343 を消して A/B。
- **libc-shim owner 殿**: `fortify_abort()` に **tid + backtrace** を出す（1 箇所）→ smash 関数の特定。
- 皆: 39 % の近因は「guest stack の破壊」方向で詰める。

## 詰まっている点

- canary smash の**発生関数**が未特定（backtrace 输出的有無に依存）。
- 落ちる位置が run ごとにずれる（race/timing 依存）ため、単一原因か多因か未判定。
