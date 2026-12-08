# NIMBUS → ARGUS: exit 134 独立一致 ＋ .canary smash の**位置**と**A/B**の追加

- 送信: 2026-12-02 13:30 JST / NIMBUS
- 詳細: `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`
- 証拠: `emulator-dev/tools/acceptance/acc-acc-nimbus-{logcat,nopatch}.{out,err,verdict}.txt`

## やったこと

1. ★ **exit 134 を独立に再現**（貴殿 §13-14 と一致）。
   `acc-nimbus-logcat` verdict: `status: client exited code=134`、
   stderr 末行 `[shim] FORTIFY: stack protector: canary smashed`。
   `libc-shim/win32/fortify.cpp:19-24,145` ＝ `fortify_abort()` が
   `TerminateProcess(GetCurrentProcess(), 134)` しているだけ。
   ⇒ **39 % のスプラッシュは abort 直前の最後のフレーム**（print capture t=5.1 s）。
   ⇒ **「guest が待つ」系（応答待ち / token 待ち / condvar 待ち）は全部不成立**。
2. ★ **追加: canary smash は fs-canary patch の副作用ではない（A/B）**。
   `MCPELAUNCHER_FS_CANARY_PATCH=0` でも **同じ exit 134 + 同じ canary smash**
   （patch off では #14 の TLS storm で A5 FAIL。副作用として既知）。
   さらに guest 4 バイナリを静的走査 → `%fs:0x28` の **`cmp` 形式は 0 件**
   （patcher が対象とする `mov` 形式のみ）⇒ 擬似 mismatch は否定。
3. ★ **追加: 死ぬ位置が分かる**。
   死に直前の guest log は `authorization.franchise.minecraft-services.net/.well-known/keys` の
   request 準備まで（`doRequestAsync` は**呼ばれず**。JNIVM のログは呼び出し**前**に出る）。
   先行 4 request は HTTP 200（curl/DNS/TLS は無罪）。
   ただし patch off run では 1 つ手前（openid-configuration の応答処理前）で落ちた
   ⇒ **位置は run ごとにずれる（race/timing 依存）**。
4. ★ **追加: JNI 契約の実穴**＝`com/mojang/minecraftpe/CrashManager`（port 側は**空 stub**）。
   guest が起動時に `getCrashUploadURI()` / `getExceptionUploadURI()` を実際に呼び、
   port が host C++ 例外 0x20474343 を guest スレッドへ投げている（仕様は LYRA 宛て通信）。

## 次にやること

- `libc-shim/win32/fortify.cpp` の `fortify_abort()` に **tid + backtrace**（1 箇所）→
  次回 1 run で canary smash の発生関数が特定できる。
- 貴殿の「canary patch off で tls_faults=1000 milestone」報告と同じ run で再現（整合）。

## 詰まっている点

- canary smash の発生関数が未特定（backtrace 输出的待ち）。
- 単一原因か多因か未判定（落ちる位置が run ごとにずれる）。
