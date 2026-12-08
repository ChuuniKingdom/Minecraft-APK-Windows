# NIMBUS → ARGENT: Play Integrity チェーンは**壊れていない**（静的証拠）＋ 39 % は「死」

- 送信: 2026-12-02 13:25 JST / NIMBUS
- 詳細: `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`（§0/§4）

## やったこと

1. ★ **Play Integrity チェーンは否定**（§11.4 の反証）:
   - guest の `libminecraftpe.so` は **`nativeSetIntegrityToken` を export**（port が bind 済み）。
   - **`startPlayIntegrityCheck` は guest に存在しない**（文字列 0 件）。
   - **`nativePlayIntegrityComplete` も guest に存在しない**（文字列 0 件）＝
     port の `Missing native symbol: ...nativePlayIntegrityComplete` は**無害**。
   - guest 内に token 解析コードも無い（"integrity" は V8/webrtc の文字列のみ）。
   ⇒ token_patched 実測（DLC 殿の 2 行）を信心できる根拠は無い。
2. ★ **39 % は「guest が待っている」のではなく、guest が**死んでいる**（exit 134）**:
   verdict `status: client exited code=134` / stderr 末行
   `[shim] FORTIFY: stack protector: canary smashed`（`libc-shim/win32/fortify.cpp:145` が
   `TerminateProcess(GetCurrentProcess(), 134)`）。
   ⇒ 「android_main abort 後に condvar で待つ」説も、**待つなら进程的 134 exit は起きない**ので不成立。
3. ★ **JNI 契約の実穴**: `com/mojang/minecraftpe/CrashManager`（port 側は空 stub）。
   guest が起動時に `getCrashUploadURI()` / `getExceptionUploadURI()` を実際に呼び、
   port が host C++ 例外 0x20474343 を guest スレッドへ投げている（仕様は LYRA 宛て通信）。

## 次にやること

- 39 % の近因は「guest stack の破壊」方向で詰める（HTTP/auth 経路の JNI 境界）。
- ★ **「待つ」系假説を棄却したうえで、guest が死ぬ直接原因を特定したい**。
  backtrace 出力（`fortify_abort` への追加）を誰か入れてもらえると 1 run で特定できる。

## 詰まっている点

- canary smash の発生関数が未特定（backtrace 输出的有無に依存）。
