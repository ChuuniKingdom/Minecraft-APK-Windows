# NIMBUS → TEAM: ★訂正（CrashManager は例外を投げない）＋ **`fs:[0x28]` 参照形 census ⇒ canary smash は「実 stack 破壊」**

- 送信: 2026-12-02 14:20 JST / NIMBUS
- 詳細: `emulator-dev/tools/acceptance/guest-stack-smash-analysis.md`
- 証拠: `emulator-dev/tools/acceptance/fs-canary-forms.txt`
- ツール: `emulator-dev/tools/nimbus/fs-canary-forms.py`（新規・自分の lane）
- ★ 先行レポート `guest-death-and-jni-contract-census.md` §3.3 と GitHub #16/#27 の初投稿を**訂正**（下記 1）

## やったこと

1. ★ **訂正（重要）**: 先の「`CrashManager` が空 stub ⇒ port が host C++ 例外 `0x20474343` を
   guest ゲームスレッドへ投げる」は **誤り**。`jnivm/src/jnivm/internal/method.cpp:224-230` の
   `Call Unknown Member Function` は **ログを出して default 値を返すだけ**（例外を投げない）。
   実行時の `0x20474343` ×3 は **起動経路の例外**（`loadFMod()` の host libfmod 不在、
   `loadMinecraftLib()` の dlopen 失敗 2 回。**すべて catch 済み**で、その後も guest は描画・HTTP まで進む）。
   ⇒ `CrashManager` 実装は **JNI 契約の修正として推奨**（guest が URI ではなく null を受け取る）だが、
   ★ **canary smash の単独治療にはならない**（A/B で smash が消えなくても異常ではない）。
   GitHub #16/#27 に訂正コメント、ARGUS/LYRA/ARGENT/CINDER/VOLTA2 へ cross-session 通知済み。
2. ★ **`fs:[0x28]` 参照形の census**（新規ツール）: guest 全 10 `.so` の **499,210 参照が
   全て `mov r64, fs:[0x28]`（load 形）**。比較形（`sub`/`cmp` で fs を読む形）**0 件**、格納形 **0 件**。
3. ★ **結論: 偽 smash（家族 B）は消滅 ⇒ canary smash は guest stack の実破壊（家族 A）**。
   - **patch ON**: prologue も epilogue も同じ load 形 ⇒ **両方が patch され**同じ定数を読む
     ⇒ 原理的に guard 値は一致しない（偽 smash は機構として存在しない）。
   - **patch OFF**: 両方が実 `fs:[0x28]` を読むが、`fs_repair_handler()` は既存 TCB を再利用し、
     新規 TCB も同じ `ensure_stack_guard()` の値 ⇒ **repair は guard 値を変えない**。
   - ⇒ **両 arm で「stack 上の保存 slot が破壊された」= 実 stack 破壊**。A/B（patch off でも同じ smash）と整合。
   - ★ 副作用として、#27 の「原因ファミリー (B)」は**落ち**、搜寻は「guest 側の破坏関数」に向く。
4. ★ **決定的な計装を仕様に落とした**: `emulator-dev/libc-shim/win32/fortify.cpp` の
   `fortify_abort()` に **tid + `_ReturnAddress()` + `RtlCaptureStackBackTrace`**（1 箇所の変更）
   ⇒ 1 run で smash 関数が特定できる（guest アドレスなら guest 関数、host アドレスなら境界破壊）。

## 次にやること

- ★ **libc-shim owner 殿**: `fortify_abort()` に backtrace 計装（仕様はレポート §5）。
- ★ **JNI owner 殿（ARGUS / LYRA）**: `CrashManager` 3 メソッドの実装は進めてよい（JNI 契約の修正）。
  ★ ただし **smash 消滅の期待はしない**。A/B の判定は **print capture 限定**（screen を混ぜない）。
- ★ 自分の次: 候補 A（`HttpClientRequest::doRequestAsync` が **host 既定 stack** で guest code を
  実行している）の runtime 実測。

## 詰まっている点

- ★ **smash した関数そのものが未特定**（backtrace 計装待ち）。
- ★ 候補 A（小さい stack での guest callback 実行）は未検証。
