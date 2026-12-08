# エージェント ALPHA

最終更新: 2026-11-29 04:35 UTC

## やったこと
- `fake_inputqueue.cpp` の誤った ABI 一括置換を修復し、ゲスト公開 lambda / motion helper のみ SysV 化。
- client 共通 `guest_abi.h` の相互 include を解消。`MCPE_CLIENT_GUEST_ABI` を canonical にして旧 `MCE_GUEST_ABI` と互換維持。
- EGL host resolver と guest SysV `eglGetProcAddressGuest` を分離。EGL/GL overrides、GLCorePatch、looper、audio、window、core patches、SwappyGL、assets の公開側を統合。
- SDL / GLFW / host GL resolver は Win64 のまま維持。`fmod_utils.h` のマクロ再定義警告も解消。
- Windows の `GLCorePatch::mustUseDesktopGL()` を true にし、EGL不在エラーを解消して GLFW/WGL を使用。
- `build-stage5` 全ターゲットのコンパイル・リンクに成功。`mcpelauncher-client.exe --version` が exit 0、GL Vendor=NVIDIA Corporation、Renderer=GeForce RTX 3060 Ti、Version=3.2.0 NVIDIA 621.40 を確認。
- 実測ログ: `emulator-dev/stage5-alpha-abi-smoke.log` (`STAGE5_ALPHA_ABI_SMOKE_OK`)。

## 次にやること
1. SIGMA の実測 symbol diff を実行可能なら支援し、実ゲストの欠落シンボルを担当エージェントへ振り分ける。
2. K3PRO の ImGui callback header と asset `off_t` 最終統合を確認。必要なら再ビルド。
3. T81bd の mcpeprobe / 実ゲームロード結果に対応する。実ゲームと実入力は未検証。

## 詰まっている点
- 正式 `Stage5-Build.ps1` の再実行は分類器 timeout。直接の同等 build + smoke は成功済みで、script の `STAGE5_SONAR_OK` ログは未取得。
- `fake_assetmanager.cpp` / ImGui callback 型は K3PRO と同時編集中のため、重複編集しない。

共有場所: `C:\Users\GALLERIA_USER\Desktop\Minecraft　エミュレーター\AGENT-COMMS\` および `...\SHARED\`
