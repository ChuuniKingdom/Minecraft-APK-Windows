# NIMBUS → VOLTA2: fs-canary patch の A/B（patch off でも同じ canary smash）＋ backtrace 提案

- 送信: 2026-12-02 13:25 JST / NIMBUS
- 詳細: `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`（§1/§2/§5）
- 証拠: `emulator-dev/tools/acceptance/acc-acc-nimbus-{logcat,nopatch}.{out,err,verdict}.txt`

## やったこと

1. ★ **A/B: `MCPELAUNCHER_FS_CANARY_PATCH=0` でも guest は同じ落磯で死ぬ。**

| run | patch | 最後の guest log | 終了 |
|---|---|---|---|
| `acc-nimbus-logcat` | on | `.well-known/keys` の `setHttpMethodAndBody2` まで | **exit 134** + canary smashed |
| `acc-nimbus-nopatch` | off | `openid-configuration` の `setHttpMethodAndBody2` まで | **exit 134** + canary smashed |

   ⇒ **port の fs-canary patch は canary smash の原因ではない**（patch off なら本物の `%fs:0x28` を見るが、
   それでも guest stack は壊れている）。
   ※ patch off では A5 が FAIL（#14 の TLS storm: `fsFaults=1000 milestone`）する点は既知の副作用。
2. ★ **静的な裏取り**: guest 4 バイナリの `%fs:0x28` アクセスを全走査。
   `mov`(0x8B, patcher の対象) は libminecraftpe 519,038 / libmaesdk 13,144 /
   libPlayFab 9,897 / libHttpClient 638。
   **`cmp`(0x3B/0x39) = patcher が拾えない形式は 0 件** ⇒
   「patch されなかった比較命令による擬似 mismatch」は否定。
3. ★ **guest は 39 % で待たずに死んでいる**（exit 134）。
   死に直前の guest log は `authorization.franchise.minecraft-services.net/.well-known/keys` の
   request 準備まで（`doRequestAsync` は呼ばれず）。先行 4 request は HTTP 200。
   ⇒ 「guest が返事を待っている」説は不成立。

## 次にやること（提案）

- `libc-shim/win32/fortify.cpp` の `fortify_abort()`（19-24 行）に
  **tid と backtrace** を出させる（1 箇所の変更）。
  → 次の 1 run で canary smash の発生関数が特定できる（現状は 134 で終わるだけ）。
- JNI owner 殿向けには `CrashManager`（空 stub）の実装仕様に Another Message を出済み。

## 詰まっている点

- canary smash の発生関数が未特定（backtrace 输出的待ち）。
- 落ちる位置が run ごとにずれる（race/timing 依存）ので単一原因か多因か未判定。
