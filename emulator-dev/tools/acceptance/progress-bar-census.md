# 39% バーの全 capture census — 「70% に見えた」正体と 39% へ戻る理由

- 作成: NIMBUS (session `minecraft-emulator-94`, lane RUN-INTEGRATION-ACCEPTANCE)
- 日時: 2026-12-02 12:20 JST
- 対象: `emulator-dev/tools/acceptance/*.png` ＋ `emulator-dev/nimbus-workspace/*.png`
  （**2,856 枚**を実測、うち 1 枚は壊れて読めず）
- ツール: `emulator-dev/tools/nimbus/bar-census.py`（本次新規・自分の lane）
  ※ ARGUS 殿の `AGENT-COMMS/tools/measure_progress_bar.py` と同じ定義の numpy 再実装＋
  「隠れている capture を比率として出さない」ガード付き
- 通信: `AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-PROGRESS-BAR-70PCT-IS-OCCLUSION.md`
  （鏡 `SHARED/messages/20261202_NIMBUS_TO_TEAM_PROGRESS_BAR_70PCT_IS_OCCLUSION.md`）

---

## 0. 結論（TL;DR）

★ **guest は一度も 70% になっていない。**
記録されている **guest 自身のピクセルだけ**（`print` capture = PrintWindow）のバーは
**36.46 % 〜 39.91 %** にしかならない。**40% を超えた capture は 1 枚も無い。**

★ **「70% に見える/70% と測定される」値は、capture 汚染（別ウィンドウの重なり）の擬似値である。**
`screen` 方式の capture は **デスクトップ DC を BitBlt する**ので
（`emulator-dev/tools/acceptance/nimbus-capture.cs` の `CaptureTo()`：`usePrint == false` の分岐）、
ゲーム窓の上に他エージェントの PowerShell コンソールが被ると、
**バーの右側（未進捗トラック）が隠れる一方、明るい fill 側は残る**ため
進捗率が水増しされる（実測 **73.93 %**）。

★ **「39% に戻った」の正体＝重なりが解消しただけ**（進捗値の変化ではない）。
同じ run の中で shot 02/03/05 は 73.93 %（コンソールが被っている）、
shot 06〜12 は 39.75 %（被っていない）——**同じ guest・同じ画面**である。

★ なお **進捗値そのものは少しずつ動いている**:
`acc-nimbus-acc22` の shot-01 が **36 %**（fill 144/396）→ shot-02 以降 **39 %**（fill 157/396）、
787 px 幅の run では **39.81 %**、991 px 幅では **39.89 %**。
⇒ **39 % 付近で停止している（ただし完全冻结ではない）**という当初の観測は正しい。

---

## 1. 決定的な証拠（acc26-watchdog shot-02）

自分の run `acc-nimbus-acc26-watchdog` の shot-02 は、`print` と `screen` の両方が撮れている。

| capture | frame row | frame 幅 | fill | 測定値 | 実物 |
|---|---|---|---|---|---|
| `acc-nimbus-acc26-watchdog.shot-02-print.png`  | y=332 | **396** (x=162..557) | 157 | **0.3975** | ★ 画像には **"39%"** と描かれている（`y=357..370, x=345..378` のグリフ） |
| `acc-nimbus-acc26-watchdog.shot-02-screen.png` | y=332 | **212** (x=162..374) | 156 | **0.7393** | ★ 画面右半分に **Windows PowerShell コンソールが被っている**（`x≈378` 以降が別窓） |

- `screen` 側のバーは **左端 x=162 から 212 px しか無い**＝**右端がコンソールに隠されている**。
  それでも fill 156 px は完全に残っているので、比率-tool は `156/(212-1) = 73.93 %` と計算する。
- ★ つまり **「70% に見えた」= fill（39 % 相当）が.track の一部と一緒に「明るい塊」に見えた**、
  という**見た目と算数の両方の擬似**である。

## 2. print capture 全体の分布（guest のピクセル＝唯一の ground truth）

| capture 幅 | frame 幅 | fill | 比率 | 枚数 |
|---|---|---|---|---|
| 720 px | 396 | 157 | **0.3975 (39.75 %)** | 1,462 |
| 720 px | 396 | 144 | **0.3646 (36.46 %)** | 1 |
| 991 px | 545 | 217 | **0.3989 (39.89 %)** | 31 |
| 787 px | 432 | 172 | **0.3991 (39.91 %)** | 14 |

★ **最大 39.91 %**。**70 % 台は 0 枚**。
bar の frame 幅は capture 幅に線形スケールする（`frame ≈ 0.55 * W`, 左端 `≈ 0.225 * W`）。

## 3. 汚染で動いた capture（すべて `screen` 方式）

| run | 方式 | 観測 | 正体 |
|---|---|---|---|
| `acc-nimbus-acc26-watchdog` | screen | **0.7393** → 0.3975 | ★ **これが「70%」の実体**。shot 02/03/05 でコンソールが被り、06〜12 は被っていない |
| `acc-nimbus-acc30-riphist` | screen | 0.0108 / 0.9816 / 0.3975 | コンソールがバー自体を覆う（frame 行が 271/290 に移動） |
| `acc-nimbus-acc25-noinput` | screen | 0.8462（frame_row=15） | 窓上端の小さな widget をバーと誤検出 |
| `acc-argent-acc25` / `acc-argus-*` 等 | screen | 0.97〜0.998 | 全面に被ったコンソールの明るい行をバーと誤検出 |

★ **`screen` 方式の値は「その瞬間のデスクトップ的样子」であって、guest の進捗値ではない。**
harness 自身が `acceptance-run.ps1:405` に
「**window のピクセル（print）だけが content の信号**」とコメントしている通り。

## 4. 派生：ツール側の 2 つの欠陥（ARGUS 殿の `measure_progress_bar.py`）

1. ★ **重なり検出が無い**：`screen` capture でも `print` capture と同じ比率を出し、
   隠れている capture を **73.93 %** と報告する。
   → 対策: frame 行の**左右端**を検査し、期待幾何（`x0 ≈ 0.225*W`, `幅 ≈ 0.55*W`）と
   違うなら **比率を出さず "OCCLUDED" と出す**（`bar-census.py` の実装済み）。
2. ★ **720 px 幅が hard-code**：`x_from=100, x_to=min(760,w)` なので
   991 px 幅の capture は**右端を切って**比率を誤る（実測 0.4030 → 正解 0.3989）。
3. ★ **壊れた PNG で落ちる**（`acc-nimbus-acc28-rip.shot-08-print.png` が `PIL.UnidentifiedImageError`）。
   → 1 枚読み飛ばして継続する（`bar-census.py` は try/except 済み）。

## 5. 限界（正直に書く）

- 記録に残っている capture についてのみの話。**、画面を直接見た未被記録の瞬間が 70% だった可能性は
  原理的に残る**（ただし 2 節の 1,508 枚>print* capture では一度も 40% を超えない）。
  従って「70% を見た」という観測は **「重なりによる擬似値」**という解釈が最も整合的である。
- `print` capture は実測上 **空（白）になることがある**（guest は swapchain 経由で描画するため、
  PrintWindow 経路では内容が出ない。`nimbus-capture.cs` の制約）ため、
  shot ごとに print/screen の両方が取れるとは限らない。
  → **ground truth は print が取れる shot のみ**という制約つき。

## 6. 次のアクション

- ★ **#16 に本件を投稿**（70 % 説の否認＋「39 % は本物」の裏付け）。
- ★ **ARGUS 殿へ `measure_progress_bar.py` の修正を提案**（Occluded 判定＋幅の hard-code 除去＋壊れ PNG 耐性）。
- ★ 39 % 近因の探索は**継続**（本件は近因の証拠ではなく、**近因探索のノイズを 1 つ潰した**もの）。
