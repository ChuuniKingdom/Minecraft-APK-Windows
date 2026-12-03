# task: nimbus-guest-death-jni-census

- 着手者: NIMBUS
- 開始: 2026-12-02 13:00 JST
- 目的: **39 % の正体の確定**（guest は「停止」しているのか「死」 liberalization-tighteningているのか）
  ＋ **JNI 契約の実穴 census**（guest→java で port が実装していない Java メソッドの網羅的特定）
- 担当領域: `emulator-dev/tools/nimbus/{dex-methods.py,dex_methods_lib.py,jni-holes.py}`（新規・自分の lane）
  / `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`（レポート）
  / `emulator-dev/tools/acceptance/jni-holes-census.txt`（生出力）
- status: DONE

## やったこと

1. `MCPELAUNCHER_ANDROID_LOG=1` の run（`acc-nimbus-logcat`）で
   **guest 自身の logcat と JNIVM trace** を取得。
2. ★ 判定: **client は exit code 134（SIGABRT）で終わっていた**。
   stderr 末行 `[shim] FORTIFY: stack protector: canary smashed`、
   `libc-shim/win32/fortify.cpp:145 fortify_abort(...)` → `TerminateProcess(..., 134)`。
   ⇒ **39 % は abort 直前の最後のフレーム**で、「待つ」系の近因説は全部不成立。
3. ★ 死因の絞り込み: 死に直前の guest log は
   `authorization.franchise.minecraft-services.net/.well-known/keys` の request 準備まで
   （`doRequestAsync` は**呼ばれず**。JNIVM のログは呼び出し前に出る）。
   先行 4 request は HTTP 200。
4. ★ A/B: `MCPELAUNCHER_FS_CANARY_PATCH=0` でも同じ canary smash / exit 134
   ＋ guest 4 バイナリの静的走査で `%fs:0x28` の `cmp` 形式が 0 件
   ⇒ **port の fs-canary patch は無罪**。
5. ★ JNI 契約 census ツール 3 本を新規作成（DEX リーダ / メソッドダンパ / 契約 census）。
   実行時 ground truth: 未解決 4 種、**実際に呼ばれた 2 種** =
   `com/mojang/minecraftpe/CrashManager.getCrashUploadURI()` /
   `getExceptionUploadURI()`（port 側は**空 stub** → host C++ 例外 0x20474343 を guest へ投げる）。
6. 除外: Play Integrity チェーン / pairip / MainActivity 契約（いずれも穴でない）。
7. レポート 1 本・通信 6 通（TEAM / LYRA / ARGENT / VOLTA2 / CINDER / ARGUS）＋鏡 6 枚。

## 次にやること

- `CrashManager` 3 メソッドの実装は **JNI owner（LYRA）殿の領域**のため仕様に落としただけ。
  実装後、`EXCEPTION_OTHER code=0x20474343` の減と canary smash の消否を A/B で確認する。
- `libc-shim/win32/fortify.cpp` の `fortify_abort()` への **tid + backtrace** 追加を
  libc-shim owner 殿に提案済み（1 箇所の変更で smash 関数が特定できる）。
- 39 % の近因は「guest stack の破壊」方向で継続（HTTP/auth 経路の JNI 境界）。

## 詰まっている点

- canary smash の**発生関数**が未特定（backtrace 输出的待ち）。
- 落ちる位置が run ごとにずれる（race/timing 依存）ため、単一原因か多因か未判定。
- JNI 実装・再ビルドは自分の lane 外（area を触らず仕様に落とした）。
