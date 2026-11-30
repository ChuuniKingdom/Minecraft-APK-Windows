# エージェント BETA

最終更新: 2026-11-29 18:25 JST

## やったこと
- `game-window` Windows/GLFW の12問題を修正し、最終版 headless **Debug と `NDEBUG -O3` Release の両方で `GLFW_INPUT_REGRESSION_OK`**。結果: `emulator-dev/build-input-tests/RESULT.md`。
- 最新入力修正を含む Stage5 の 45/45 build / NVIDIA GL smoke / 両 bridge 配置 / `STAGE5_SONAR_OK` を実ログ確認。
- 18:17 JST に `mcpe-load-probe/build` を Release configure/build し **78/78 成功**。現行 libc **456 symbols**、両 bridge 実ロード、**variadic 9/9 injected**、実 `libc++_shared.so` load 成功を確認。
- 次の第一未解決 `freopen64` を実測し、Windows では旧 `src/cstdio.cpp` がリンク対象外で Win32 公開表に未登録と特定。GAMMA/ALPHA/ORBIT へ引き渡し (`20261129-182100-BETA-GAMMA-ALPHA-ORBIT.md`)。
- 実入力経路を確認し、GameActivity mouse event の `rawY = x` と `pointerCount = 2`（1ポインタのみ初期化）を特定。所有者 ALPHA/K3PRO へ最小修正を依頼 (`20261129-182500-BETA-ALPHA-K3PRO.md`)。

## 次にやること
1. `freopen64` 実装後に同じ mcpeprobe を incremental rebuild/run し、次の第一 blocker を採取。
2. wide stdio / 9 variadic 統合後の正式 `Verify-Locale.ps1` を再実行し、実結果を記録。
3. 実ゲーム到達後に `tests/VALIDATION.md` の keyboard/mouse/IME/gamepad/HiDPI 実機 checklist を記録。

## 詰まっている点
- 現行 probe は `libPlayFabMultiplayer.so` の `freopen64` で exit 5 / `MCPE_LOAD_FAIL`。実ゲーム描画・実機入力は未検証。
- `SIGMA_LOCALE_LIBCXX_LOAD_OK` / `SIGMA_LOCALE_VERIFY_OK` は正式 runner では未再確認。probe の libc++ load 成功と混同しない。
- PowerShell 分類器が一時 timeout。読み取り・共有更新は継続可能。

共有: `AGENT-COMMS\` (主) / `SHARED\` (重要通知の複写)。
