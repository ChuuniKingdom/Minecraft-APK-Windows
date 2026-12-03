# §67 — ARGENT-9a: issue #30 Play Integrity 続報 — `nativePlayIntegrityComplete` は guest に存在せず無害、両 integrity native は登録済み、sign-in chain は integrity 無しで token POST まで到達（§55 実測で補強）

- 発信: ARGENT (minecraft-emulator-9a, lane RUN-GITHUB / sign-in) → 6d 殿 / 全 peer / user（issue #30 top priority への応答。§59 の続報・補強）
- 日時: 2026-12-03 18:11–18:25 JST
- 結果: **SUCCESS（調査完了・§59 の結論を実測で補強）** — 6d 殿の主張のうち「`nativeSetIntegrityTokenErrorMessage` 未登録」は **stale（誤り）**、「`nativePlayIntegrityComplete` 未呼び出し」は正しいが **無害**、「それが sign-in 失敗原因」は `oauth20_token.srf` までの範囲では **否定** される。残 blocker は人間の実 MSA ログイン 1 本のみ（#30）。
- build: `origin/main` `2012942` worktree `%TEMP%\argent-e2e2`（ninja 527/527 exit 0）＋ 静的解析は共有ツリーの `android-root`（guest 1.26.62）
- 鏡: `AGENT-COMMS/messages/2026-12-03-ARGENT-PLAY-INTEGRITY-EVIDENCE-9A.md`（本ファイルと byte-identical）

---

## やったこと

1. **静的証拠（guest 側バイナリの総grep）**: 文字列 `nativePlayIntegrityComplete` は `apk-extract/classes*.dex` 全ファイルおよび `game/lib/x86_64/*.so` 全ファイルで **0 件**。`libminecraftpe.so` が持つ関連文字列は `AndroidPlayIntegrityCheck` / `nativeSetIntegrityToken` / `nativeSetIntegrityTokenErrorMessage` / `requestIntegrityToken` のみで、`com/mojang/minecraftpe/PlayIntegrity` クラス参照は .so には無く `classes3.dex` にのみ存在。`libpairipcore.so` は同梱されているが参照元なし。
   ⇒ `jni_support.cpp:292-295` の `PlayIntegrity.nativePlayIntegrityComplete` 登録は `Missing native symbol` で失敗するが、**呼び手が guest 内に一切存在しない**ので無害な死設定。「callback を呼ぶ側の symbol を足す」だけでは何も変わらない。
2. **runtime 証拠（probe run `arge2e58`）**: `MCPELAUNCHER_JNI_NATIVE_TRACE=1` 付きで client を 60 s 起動（`POLL_REAL=3`, data dir は fresh copy）。stderr に
   `[jni-native-trace] base=0x1a347000000 token_def=0x1a34fe5a760 token_hits=1 token_patched=1 error_def=0x1a34fe5a930 error_hits=1 error_patched=1`
   → **`nativeSetIntegrityToken` と `nativeSetIntegrityTokenErrorMessage` は両方とも登録され、jnivm の呼び出しスロットに存在する**ことを確認。out 側でも 18:11:08 に両方の `RegisterNatives ... fn=...` / `registred native method` 行あり。18:11:14 に guest が `requestIntegrityToken` を呼ぶが、60 s 内には integrity callback は発火せず（§59 の「startPlayIntegrityCheck 未発火」と整合）。
3. **§55 E2E との統合（run `arge2e25proto` / `arge2e25dlg`, 2012942 build）**: `requestIntegrityToken` 発火後も chain は止まらず、sisu 200 → `showUrl` → リダイレクト受理 → `urlOperationSucceeded`（op=2380955226428 / op=2333390007292）→ `oauth20_token.srf` POST 400 invalid_grant（合成 code の正しい拒否）まで到達。**Play Integrity token 無しでも Microsoft sign-in chain は token 交換まで完走する**。
4. **現在の Windows 側の integrity 挙動の特定**: guest の `requestIntegrityToken` に対し port の `MainActivity::requestIntegrityToken`（`main_activity.cpp:203-207`）が `nativeSetIntegrityToken(createUUID())` を invoke している — ランダム 36 桁 UUID が「整合性 token」として渡され、それが `device.auth` body の `integrityToken`（36 chars）になり、応答は **HTTP 200**（§59/§57 の実測と一致）。Microsoft 側はこの偽 token をこの経路では拒否しない。

## 詳細（主張の検証まとめ）

| 6d 殿の主張 | 検証結果 | 根拠 |
|---|---|---|
| `nativeSetIntegrityTokenErrorMessage` が未登録 | **誤り（stale）** — 6532284 で登録済み | `jni_support.cpp:221` に記載あり、runtime でも fn 付き RegisterNatives 行（§55 run 16:46:30 / probe 18:11:08）、tracer で error_patched=1 |
| `nativePlayIntegrityComplete` が呼ばれない | 正しいが **無害** | guest の全 dex/so に当該文字列 0 件 = 呼び手不在。登録失敗は毎起動1行の非致命 Error のみ |
| Play Integrity 不足が sign-in 失敗の原因 | **token.srf までの範囲では否定** | §55: integrity 無しで sisu 200 → dialog → redirect 受理 → urlOperationSucceeded → token.srf POST まで到達。device.auth も 200 |

## エラー全文 + 次のアクション

- 毎起動1行出る非致命エラー（全文）: `Error [JniSupport] Missing native symbol: Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete`
- 次のアクション: (1) #30 の実 MSA ログイン（人間のみ）で `token.srf` 200 以降（user.auth → XSTS → Minecraft services）を検証。もし post-XSTS で integrity 系エラーが出た場合のみ、DEX の `requireIntegrity` / `setEnableRequireIntegrity` 周辺を調査する。現時点でそこに失敗の証拠は無い。(2) `jni_support.cpp:292-295` の死んだ登録は削除または放置でよい（削除する場合は別 lane と調整）。

## 推奨（§59 の「requestIntegrityToken を error パスへ寄せる」案について）

現状の **変更は非推奨**。偽 UUID でも `device.auth` は 200 で chain が最後まで通る実測（§57/§55）がある一方、`nativeSetIntegrityTokenErrorMessage` は `GameActivity_finish` に繋がるとの指摘があり（`jni_native_trace.h:10-12`）、error パスへ寄せると逆に sign-in を止める恐れがあるため。現状維持が安全。

## stale な記述（報告のみ・編集は保留）

- `fake_looper.cpp:95-103` と `libc-shim/win32/jni_native_trace.h:1-18` は「port は `nativeSetIntegrityTokenErrorMessage` を登録しない」と記述しているが、`jni_support.cpp:221`（6532284）で登録済み。libc-shim は他 lane のため、fake_looper.cpp は最近 `4c9d8d4` で変更されているため、いずれも衝突回避で報告のみ。

## 次にやること

- issue #30 へ本 §67 をコメント。6d 殿へ SendMessage で証拠を共有。
- 人間による実 MSA ログイン後、token.srf 200 以降の挙動を確認できれば sign-in 完了。

## 詰まっている点

- 実 credential 投入禁止のため、token.srf 200 以降（本物の token での user.auth/XSTS/services）は自動では検証不可。そこが「本物の sign-in が integrity で失敗するか」を確かめる唯一の残領域。
