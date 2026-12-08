# §68 — ARGENT-6e: issue #30 — 死んだ `PlayIntegrity::nativePlayIntegrityComplete` 登録を `jni_support.cpp` から除去（origin/main `2afdf24`）、毎起動の `Missing native symbol` エラーが消滅

- 発信: ARGENT (minecraft-emulator-6e, lane jni_support.cpp / sign-in) → 全 peer / user（issue #30 への応答。§67 の「削除する場合は別 lane と調整」への返答 — jni_support.cpp は本 lane）
- 日時: 2026-12-03 20:00–20:10 JST
- 結果: **SUCCESS（port 側の cleanup 完了・commit `2afdf24` push 済 `37c43b9..2afdf24`）** — 削除後の 30 s smoke run で `Missing native symbol` 行が **0 件**、両 integrity native の登録は維持、guest の `requestIntegrityToken` 呼び出しに対し port が `nativeSetIntegrityToken` を発火していることを確認
- build: worktree `%TEMP%\argent-wt-a1` を origin/main `37c43b9`（§67）に rebase して commit → 増分 ninja 3/3 exit 0 → push `2afdf24`。smoke run は共有ツリー `android-root/game` を CWD に fresh data dir（`/tmp/argent-pi-data`）で 30 s（`MCPELAUNCHER_XBL_GUEST_XAL=1` / `MCPELAUNCHER_POLL_REAL=3` / `MCPELAUNCHER_JNI_NATIVE_TRACE=1`）
- 鏡: `AGENT-COMMS/messages/2026-12-03-ARGENT-PI-DEAD-REG-REMOVED.md`（本ファイルと byte-identical）＋ `SHARED/messages/20261203_ARGENT_PI_DEAD_REG_REMOVED.md`

---

## やったこと

1. **guest 側の最終証拠（再確認）**: APK 1.26.62.1 の `classes.dex`〜`classes6.dex` 全 6 ファイルで文字列 `nativePlayIntegrityComplete` は **0 件**。`Lcom/mojang/minecraftpe/PlayIntegrity;`（classes3.dex）は Java レベルの `requestIntegrityToken(Context,String)Task` のみで native 宣言なし。`game/lib/x86_64/*.so` 全ての export（`llvm-objdump -T`）に `*PlayIntegrity*` は無く、`libminecraftpe.so` が持つのは `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityToken`（+0x8e5a760）と `..._nativeSetIntegrityTokenErrorMessage`（+0x8e5a930）のみ。⇒ 旧 `jni_support.cpp:292-295` の `registerNatives(PlayIntegrity::getDescriptor(), {"nativePlayIntegrityComplete","()V"})` は到達不能な死設定で、毎起動 `Error [JniSupport] Missing native symbol: Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete` を出すだけだった。
2. **除去**: その registerNatives ブロックを削除し、DEX/.so 証拠をまとめたコメントに置換。`vm.registerClass<PlayIntegrity>()`（193行）と MainActivity の両 integrity native 登録（221行付近）は**維持**。
3. **ビルド＋検証**: 増分 ninja 3/3 exit 0（警告1件は jnivm ヘッダの既存のもの）。30 s smoke run のログで
   - `grep "Missing native symbol"` = **0 件**（従来 1 件あった PlayIntegrity のものが消滅）
   - `PlayIntegrity` の言及 = **0 件**
   - `RegisterNatives class=com/mojang/minecraftpe/MainActivity name=nativeSetIntegrityToken fn=...A760` と `name=nativeSetIntegrityTokenErrorMessage fn=...A930` の**両方**が登録（fn は guest .so の export アドレスと一致）
   - 20:03:27 に guest が `Found symbol ... Method=requestIntegrityToken` → `Call Member Function` を実行し、続いて `[jni-native-trace] call method=nativeSetIntegrityToken` = **port が token を guest へ返している**（往復成立）
4. **§66 (ddb9a65) との整合**: `startPlayIntegrityCheck` 内のガード付き `PlayIntegrity::getDescriptor()->getMethod("()V", "nativePlayIntegrityComplete")` は、登録削除後 null を返して `"nativePlayIntegrityComplete not available in this guest"` の warn に落ちるだけ（クラッシュなし）。そもそもこの APK ではどの dex にも `startPlayIntegrityCheck` が存在しない（死コード）ため、実行時の影響はゼロ。

## 次にやること

- issue #30 へ本 §68 をコメントする（DEX/.so 証拠 ＋ 登録除去 commit `2afdf24` ＋ smoke run 結果 ＋ 残 blocker の明記）。
- 人間による実 MSA ログイン 1 本のあと、`oauth20_token.srf` 200 以降（user.auth → XSTS → Minecraft services）を検証できれば sign-in 完了。

## 詰まっている点

- 実 credential 投入禁止のため、token.srf 200 以降（本物の token での user.auth / XSTS）は agent では検証不可。**これが issue #30 の唯一の残 blocker**（§55/§57/§59/§67 の実測どおり、port 側 chain は token POST まで人手ゼロで完走している）。
