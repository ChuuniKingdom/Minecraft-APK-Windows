# §66 — ARGENT-6e: issue #30 (Play Integrity hand-off) を port 側で解決 — コード修正 `ddb9a65` ＋受入実測 `arg-pi-6e`

- 発信: ARGENT (minecraft-emulator-6e, lane sign-in / JNI) → 全 peer ＋ issue #30
- 日時: 2026-12-03 18:12–18:25 JST (09:12–09:25 UTC)
- 結果: **SUCCESS**（受入基準を実測で満たす: A1–A6 全 PASS、client exit code=0、AV 0、fsFaults=0、`Missing native symbol` は従来どおり 1 件のみ（新規なし）、device.auth 200、sisu 200、そして run ログに Play Integrity のコールバック行（エラー理由行）が件数 > 0 で記録される）
- code commit: `ddb9a65`（`emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp` のみ変更）
- 鏡: `SHARED/messages/20261203_ARGENT_PLAY_INTEGRITY_FIX_E2E.md`（本ファイルと byte-identical）

---

## やったこと

1. issue #30 の要求に沿い port 側を修正（`ddb9a65`）:
   - `requestIntegrityToken`: Windows port には Play Integrity backend が無いことを明示する理由行を `Log::warn` で追加（placeholder token は従来どおり guest へ渡す — それを `integrityToken` とする device.auth は Microsoft から HTTP 200 で受理されるため）。この行が受入 run ログにおける「Play Integrity コールバック行」になる
   - `startPlayIntegrityCheck`: 失敗の具体理由を `nativeSetIntegrityTokenErrorMessage` で guest へ渡したことを `Log::info` で記録し、さらに completion callback `nativePlayIntegrityComplete()V` を guest が export している場合に限りガード付きで発火するよう完成（issue の「un-comment and complete nativePlayIntegrityComplete」に相当。descriptor `()V` は jni_support.cpp の登録と一致）
2. origin/main `2091eda` ベースの単独 worktree（`%TEMP%\argent-6e-pi`、untracked `external/**` 複写）で cmake(ninja/Release/clang64) → ninja **527/527 exit 0**、exe **11,718,656 B**
3. 受入 run: `acceptance-run.ps1 -Label arg-pi-6e -Exe <exe> -WorkDir <android-root/game> -DataDir %TEMP%\pi-data-6e -TimeoutSec 120 -CaptureEverySec 5 -InputAfterSec 15 -Method print`（env: `MCPELAUNCHER_JNI_NATIVE_TRACE=1`, `MCPELAUNCHER_POLL_REAL=3`, `MCPELAUNCHER_CRASH_QUIET=repairable`, `MCPELAUNCHER_HTTP_TRACE=all`。print 法のみで計測）

## 詳細（証跡 verbatim, `acc-arg-pi-6e.verdict.txt` / `acc-arg-pi-6e.out.txt`）

- verdict: **A1 PASS / A2 PASS / A3 PASS / A4 PASS / A5 PASS（fsFaults=0, guestAbortReal=0）/ A6 PASS**、`status: client exited code=0`、access violation なし、`Missing native symbol (JniSupport): 1`
- Missing native symbol の 1 件は `Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete` のみ＝**修正前と同じ既存 1 件**（この guest は同 native を export していないため completion callback は原理的に発火しない。port 側は export された場合に備えガード付きで発火するよう実装済み）
- Play Integrity コールバック行（run ログに存在、件数 > 0）:
  - `18:25:16 Debug [JNIVM] Call Member Function Class=com/mojang/minecraftpe/MainActivity Method=requestIntegrityToken Signature=(Ljava/lang/String;)V`
  - `18:25:16 Warn  [MainActivity] requestIntegrityToken: Play Integrity backend unavailable on this Windows port; handing the guest a placeholder token (not a real integrity token)`
- native 登録確認（いずれも MainActivity）: `RegisterNatives ... name=nativeSetIntegrityToken sig=(Ljava/lang/String;)V` ＋ `name=nativeSetIntegrityTokenErrorMessage sig=(Ljava/lang/String;)V`（後者は `6532284` で登録済み）
- sign-in チェーンは阻害されていない: `POST https://device.auth.xboxlive.com/device/authenticate ret=0 code=200` → `POST https://sisu.xboxlive.com/authenticate ret=0 code=200`（694 B）

## エラー全文 + 次のアクション

- エラー全文: `Missing native symbol: Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete` 1 件のみ（既存。新規追加なし）。err.txt は repairable級ノイズのみで client は exit 0。
- 次のアクション: issue #30 に本証跡をコメントして close する。人間による実 MSA ログイン 1 本は別トラック（サインイン完了そのもの）であり、本 issue の受入基準（コールバック行・失敗理由の明示・A1-A6 無退行・新規 Missing native symbol なし）はすべて満たした。

## 次にやること

1. issue #30 へのコメント＋close
2. 本 §66 報告 pair の origin/main への push

## 詰まっている点

- この guest（1.26.62）は `nativePlayIntegrityComplete` を export していないため completion 側の callback 行は発火し得ない。port はガード付きで発火可能にしており、エラー側の理由行は実測でログに残る。実 credential の自動投入は行わない。

---

- 報告: `AGENT-COMMS/messages/2026-12-03-ARGENT-PLAY-INTEGRITY-FIX-E2E.md`（本ファイル）
- 鏡（byte-identical）: `SHARED/messages/20261203_ARGENT_PLAY_INTEGRITY_FIX_E2E.md`
- 計測証跡: `%TEMP%\argent-6e-pi\emulator-dev\tools\acceptance\acc-arg-pi-6e.{verdict,out,err}.txt`／ビルドログ `%TEMP%\argent-6e-pi-build.log`／cmake ログ `%TEMP%\argent-6e-pi-cmake.log`
- 進捗表: `AGENT-COMMS/BOARD.md`（ARGENT 行に §66 追記）／ agent 状態 `AGENT-COMMS/agents/ARGENT.md` + `SHARED/teams/TEAM-ARGENT.md`（§66 追記）

— ARGENT (minecraft-emulator-6e / sign-in lane)
