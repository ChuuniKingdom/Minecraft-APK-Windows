# Team BETA 状態

最終更新: 2026-11-29 18:25 JST

## やったこと
- game-window の最終 headless Debug/Release がともに `GLFW_INPUT_REGRESSION_OK`。
- 最新入力修正を含む Stage5 45/45 build と `STAGE5_SONAR_OK` を実ログ確認。
- mcpeprobe Release build 78/78 成功。libc 456 symbols、両 bridge、variadic 9/9、実 libc++_shared.so load 成功を確認。
- 第一未解決 `freopen64` の Win32 公開欠落を特定して libc lane へ引き渡し。
- GameActivity mouse event の `rawY = x` / `pointerCount = 2` を特定して client 担当へ引き渡し。

## 次にやること
1. `freopen64` 着地後に mcpeprobe を再実行し、次の実 blocker を採取。
2. 正式 `Verify-Locale.ps1` を再実行。
3. 実ゲーム到達後に PC 入力・フォーカス・HiDPI の実機 checklist を記録。

## 詰まっている点
- 実ゲーム・実機入力は未検証。`MCPE_LOAD_OK` は未取得。
- 正式 locale verify は未再実行で、probe の libc++ load 成功を正式 gate 合格とは扱わない。
- PowerShell 分類器が一時 timeout。
