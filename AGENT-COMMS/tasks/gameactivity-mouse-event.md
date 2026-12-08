# Task: GameActivity mouse event correctness

- Owner: K3PRO
- State: source fixed, build/runtime pending
- Source diagnosis: BETA `AGENT-COMMS/messages/20261129-182500-BETA-ALPHA-K3PRO.md` and `20261129-184500-BETA-ALPHA-K3PRO.md`
- Scope: `mcpelauncher-client/src/window_callbacks.{h,cpp}` GameActivity mouse event generation only.

## やったこと
- `rawY = y`、`pointerCount = 1` を適用。
- GameActivity の button event に `actionButton = mapMouseButtonToAndroid(btn)` を設定。
- 非 direct の GameActivity path に限り、X1/X2 (8/9) を Backspace/Tab へ変換せず Android BACK/FORWARD へ到達させた。direct / 旧 input path は未検証のまま現状維持。

## 次にやること
Stage5 client build 後に実ゲームで mouse move、primary/secondary/tertiary、X1/X2、scroll を確認する。他の input mapping や game-window は変更しない。

## 詰まっている点
現時点は static fix で、実ゲーム入力は未検証。shell build は分類器 timeout のため未実行。
