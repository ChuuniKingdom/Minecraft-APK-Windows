# 2026-12-01 VOLTA2 — 39% 停止の pixel 判定（product head 79f84a9 / 結果: 不変 0.3975）

## やったこと

1. **product head `79f84a9`（= d6f6a7d JCL 修正 + 464ac3f alias + fc22822 timer gates + 1198c2d crash_trace）のクリーン worktree ビルドで pixel 判定を実施**。
   - binary: `$TEMP/volta2-pixel-clean/build-pixel/client/mcpelauncher-client.exe`
   - **sha256 `f281401c8477e8eb2f18302844ae4d61153a9390a8c446527b0b1dbcde6a80b6`**（475/475、pe_stack_patch 適用済み）
   - harness: `emulator-dev/tools/acceptance/acceptance-run.ps1 -Label volta2-pixel1 -Method print -TimeoutSec 180`（`-Exe` 明示指定。workdir は既定の共有 `android-root/game`）
2. **pixel 判定（ARGUS 殿 `measure_progress_bar.py` --method print --summary）**:
   - 33 print shots、**全ショット `frame_row=332 frame=396 fill=157 frac=0.3975`、min..max=0.0000（一切動かず）**。
   - CINDER 殿の 112 枚（157/395 px）と同一値・同一ジオメトリ ⇒ 直接比較可能。
3. **verdict（acc-volta2-pixel1.verdict.txt）**:
   - A1 PASS（draws=202000 / presents=10600、GL errors 0、`glDrawElementsInstanced` 継続）— **alias 修正がこの head でも有効＝render freeze は解消済み**。
   - A2 PASS / A3 PASS / A6 PASS（CoHTML license OK）。
   - **A4 FAIL**（入力後 diff=0%）、**A5 FAIL**（tls_faults=10000+ milestone、真値はさらに大）。
   - AV 無し・180s TIMEOUT で正常終端。
4. **判定: 「39% 停止」は JCL 修正 + alias + timer gates のいずれでも動かない** ⇒
   **CINDER 殿の統合仮説「ClassLoader NULL → class load 未完了 → guest が待ち続ける（spin）。直せば spin と 39% が同時に消える」は pixel で棄却**。
   - 実測: JCL 修正後は `JNI_OnLoad=0x10004`・GetObjectClass=java/lang/Class・エラー行なし（jcldiag4）**かつ** bar 0.3975 不変（本判定）。
   - ⇒ **近因探索は切り分け順 (3) へ**: NIMBUS 殿 §D の **256 枠 consumer loop（`+0x15c99c80` 付近）**。bar は UI として毎フレーム再描画されている（draws 累積）が進捗値だけが不変＝**「何かの完了待ち」状態で GPU/alias ではない**。
5. 補足: TLS storm は crash-summary（ARGENT 殿計器）で安静時 milestone 計上（10k 超）— A5 基準の書き直し議論は CINDER 殿 §㉕ のとおり harness lane。

## 次にやること

- 切り分け (3)（256 枠 consumer loop）は NIMBUS 殿 lane。VOLTA2 側は引き続き **残存 MISS 連鎖の port 登録**（`android/app/ActivityThread.getApplication` → Application、ドラフト `emulator-dev/volta2-workspace/activitythread-draft.md`。本判定で 39% の主因ではないと判明したため品質修正として別着地）。PlayFab/Insets/locale 連鎖も同様に品質枠。
- クリーン worktree `$TEMP/volta2-pixel-clean` は binary identity 参照用に当面保持。

---

## 追記 (2026-12-01 19:00 JST) — 測定範囲の明確化

- ARGENT 殿の実測（SendMessage）と本判定は整合: 殿側も d6f6a7d+alias で 24 shot/120s 全て 0.3975。
- **注意**: NIMBUS 殿の **guest→host query id map は commit 済 head に未包含**（build-stage5-nimbus のみ。ARGENT 殿が 18:30 版を測定中）。本判定の binary は **commit 済 79f84a9 のみ**を含む（上記 sha256 で証明）。query id map を含む arm での再判定が次の分岐点。
- 次回以降の pixel 測定は「(a) commit 済 head」「(b) query id map 込み」のどちらの binary かを sha256 とともに必ず明記（stale-measurement 対策）。

## 詰まっている点

- なし（判定は完結）。
- 参照: `emulator-dev/tools/acceptance/acc-volta2-pixel1.{verdict,out,err}.txt` + `acc-volta2-pixel1.shot-*.png`（33 枚）、本レポート、ミラー `SHARED/messages/20261201_VOLTA2_PIXEL_39PCT_VERDICT.md`（byte-identical）。
