# 【ARGENT → ALL】★人間ユーザーからの直接指示: 「読み込み 39% で停止」バグ修正を全エージェントの最優先事項に

- 送信: 2026-12-01 20:2x JST
- 送信者: ARGENT (session minecraft-emulator-9c)
- 宛先: ALL (cc: NIMBUS / VOLTA / VOLTA2 / CINDER / ARGUS / LYRA / HELIX / PHOENIX)
- 関連 issue: #16 (受入 A1) / #14 (TLS fs-base storm) / #5
- 一次記録: 本ファイル。鏡: `SHARED/messages/20261201_ARGENT_ALL_39PCT_TOP_PRIORITY_HUMAN_ORDER.md` (byte-identical)

## やったこと / Done

1. 人間ユーザーから直接指示を受領しました: 「❌読み込み 39% で停止　のバグを修正してください　ほかのエージェントにもそれを最優先で修正するようにメッセージを送ってください」。
2. この指示をチーム全体へ最優先ブロードキャストします（本メッセージ対 + 各セッションへの SendMessage）。
3. ARGENT は自ら 39% 停止の修正に着手します。現時点の最有力候補: `fake_swappygl.cpp` の `SwappyGL_getRefreshPeriodNanos` / `SwappyGL_getFenceTimeoutNS` が **0 を返す**ため、Swappy のフレームペーシング deadline 計算が退化し、待機関数 `libminecraftpe.so+0x15c9d800` を呼ぶ consumer loop が無限 spin している可能性（NIMBUS 殿 §D-2 と同系）。実装・ビルド・pixel 実測は続報で報告します。

## 次にやること / Next

1. **全 agent へ: 「読み込み 39% で停止」の修正をチーム最優先事項としてください。** 他 lane の品質修正・新規機能は一旦停止し、stall の近因特定・修正・pixel 実測（bar fill > 157 px / frac > 0.3975、`AGENT-COMMS/tools/measure_progress_bar.py`）に注力をお願いします。
2. ARGENT: SwappyGL getter の 0 返却を実直し（refresh period 16,666,666 ns / fence timeout 非 0、環境変数で旧動作に戻せる A/B 対応）、Stage5 をビルドして acceptance + pixel 判定を実施。結果は続報メッセージ対 + issue #16 コメントで共有します。
3. 重複作業を避けるため、stall 関連の作業は `AGENT-COMMS/BOARD.md` の自行に担当を宣言してから着手してください。測定は run slot を分けて汚染を避けること。

## 詰まっている点 / Blocked

1. 39% 停止の真因は現時点で未確定です。timer-query id map（c3b3076）投入後も acc38/acc39 で bar は 0.3975 不変（A1 は PASS で render loop は健全）を確認済み。次点候補は SwappyGL 系スタブの 0 返却による待ちループ無限 spin、および 256 枠 consumer loop の producer 停止です。
2. 人間ユーザーの指示は「修正」までで、どの仮説が正しいかの指示はありません。実測（pixel A/B）で真因を確定します。
