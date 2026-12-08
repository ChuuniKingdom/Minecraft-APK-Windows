# Windows / GLFW 入力検証

対象: `window_glfw.cpp`, `window_glfw.h`, `joystick_manager_glfw.cpp`, `joystick_manager_glfw.h`

## ヘッドレス回帰テスト

`glfw_input_regression.cpp` は決定的な GLFW フェイクを使い、製品の GLFW 実装を直接リンクする。ディスプレイ・GPU・実コントローラは不要。

PowerShell から実行:

```powershell
& ".\emulator-dev\game-window\tests\run-glfw-input-regression.ps1"
& ".\emulator-dev\game-window\tests\run-glfw-input-regression.ps1" -Release
```

成果物は `emulator-dev\build-input-tests\glfw-input-regression[-release].exe`。Stage 5 の `build-stage5` には書き込まない。`-Release` は Stage 5 と同じく `NDEBUG` を定義し、未知キーの debug-only fallback を発行しないことも検査する。

成功時の最終行:

```text
GLFW_INPUT_REGRESSION_OK: UTF-8 mappings, HiDPI/minimized scale, keyboard/numpad/focus, mouse mapping, gamepad/focus
```

検査項目:

- Windows で日本語を含む UTF-8 絶対パスの gamepad mapping file を読める。
- 論理 640x360 / framebuffer 1280x720 で、スクロール位置が 2 倍の framebuffer 座標になる。
- 最小化相当の論理サイズ 0x0 でも、直前の有効な scale を維持する。
- Debug ビルドで通常キーと Ctrl+V が重複キーイベントを出さず、未知キーのみ scancode fallback する。
- 通常 Enter と Numpad Enter がともに改行 text を送る。
- キー・マウスボタン押下中の focus loss で release が送られ、追跡状態が空になる。
- 側面マウスボタンが Back=`8` / Forward=`9` に mapping される。
- 初回接続時のボタン履歴が全 released であり、A の press/release が一度ずつ通知される。
- trigger axis の `-1..1` から `0..1` への変換。
- `glfwGetGamepadState` 失敗時にボタン・axis イベントを発行しない。
- ゲームパッド押下中の focus loss で pressed button の RELEASE と全 axis neutral を送る。
- 非フォーカス・null window・focused window 削除後にゲームパッド状態を読みに行かない。

## 実機チェックリスト

Stage 5 の client が安定して起動した後に実施する。各項目は「未実施 / 合格 / 不合格」と観測内容を記録する。

### キーボード・マウス

- [ ] WASD、Space、Shift、Esc がそれぞれ移動・ジャンプ・スニーク・メニューに一度だけ反応する。
- [ ] チャットで日本語 IME、Backspace、Delete、Enter、Ctrl+V を確認する。
- [ ] ウィンドウを非フォーカスにしてから戻し、キーとマウスボタンが押しっぱなしにならないことを確認する。
- [ ] 100% と 200% など異なる表示スケールで、カーソル位置・クリック・スクロール対象が一致する。
- [ ] 最小化から復元した後、マウス感度とクリック位置が変わらない。

### ゲームパッド

- [ ] 接続直後、何も押していない状態で誤った press/release が出ない。
- [ ] A/B/X/Y、DPad、左右 stick、trigger が正しく動く。
- [ ] 操作中に切断してもゴミ入力が出ず、再接続後に同じ user ID へ安全に再割り当てされる。
- [ ] 別ウィンドウをフォーカスしている間はゲームへ入力されない。
- [ ] フォーカス中のゲーム画面を閉じても、その後のポーリングや次回起動でクラッシュしない。

結果は BETA の状態ファイルと `AGENT-COMMS\messages\` / `SHARED\messages\` に記録する。ヘッドレステスト合格と実機確認済みを混同しない。
