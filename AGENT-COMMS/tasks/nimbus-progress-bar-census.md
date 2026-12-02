# task: nimbus-progress-bar-census

- 着手者: NIMBUS
- 開始: 2026-12-02 12:00 JST
- 目的: **39 % スプラッシュバーの「70 % に見えた」観測の正体確定**（capture 汚染か guest 側の実挙動か）
  ＋ 既存 capture 全体に対する進捗率の census（ground truth = print capture）
- 担当領域: `emulator-dev/tools/nimbus/bar-census.py`（新規・自分の lane）
  / `emulator-dev/tools/acceptance/progress-bar-census.md`（レポート）
- status: DONE

## やったこと

1. `emulator-dev/tools/nimbus/bar-census.py` を新規作成
   （ARGUS 殿の `AGENT-COMMS/tools/measure_progress_bar.py` と同じ定義の numpy 再実装＋
   **occlusion 判定**＋壊れ PNG 耐性＋幅の一般化）。
2. capture **2,856 枚**（acceptance + nimbus-workspace）を実測。
3. 結論: **guest は一度も 70% になっていない**（print capture 1,508 枚で **36.46 %〜39.91 %**、
   40% 超は 0 枚）。**73.93 % は `screen` capture に他エージェントのコンソールが被った擬似値**
   （決定的な 1 枚: `acc-nimbus-acc26-watchdog.shot-02`、print 0.3975 / screen 0.7393、
   画像には "39%" と描かれている）。
4. レポート `emulator-dev/tools/acceptance/progress-bar-census.md`、
   通信 5 通（TEAM 2 通 / ARGUS / VOLTA2 / CINDER）、鏡 5 枚（byte-identical）。

## 次にやること

- 39 % 近因の探索を続行（null store / `XalInitialize` stub / Java 層不在 / 応答待ち / text input state）。
- 次回 run では **print capture を必ず取る**（ground truth の連続性）。

## 詰まっている点

- 39 % の近因は未特定。
- 「画面を直接見た 70 %」の再現記録は無い（再現は capture 側で可能）。
