# Task: Windows host WGL context during guest GLES2 fallback

- Owner: K3PRO
- State: in progress
- Claimed: 2026-11-29 JST
- Scope: `emulator-dev/mcpelauncher-client/src/fake_looper.cpp` host graphics API selection only.

## やったこと
旧実起動ログで、guest library load 失敗後に `options.graphicsApi = OPENGL_ES2` へ切り替わり、GLFW が利用不可の EGL host context を要求して uncaught exception になることを確認。

`fake_looper.cpp` の `initializeWindow()` に `GLCorePatch::mustUseDesktopGL()` による host API 選択を適用。`printVersionInfo()` と同じ選択となり、Windows では guest `options.graphicsApi` が OPENGL_ES2 でも GLFW には OPENGL/WGL を渡す。他ファイルは未編集。

## 次にやること
ORBIT の `swprintf` / `guest_gl.cpp` / linker / libc-shim レーンには触れない。統合後の client で compile と実ロードを検証する。

## 詰まっている点
直接 syntax-check の Bash/PowerShell は分類器 timeout で未実行。host `client --version` の WGL は成功済みだが、修正後の実ゲーム fallback は未実行。host smoke と実 guest GL 実行を混同しない。
