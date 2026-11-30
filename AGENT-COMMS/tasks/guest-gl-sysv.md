# Guest OpenGL SysV forwarders

- 着手者: K3PRO
- 開始: 2026-11-29
- 状態: IN_PROGRESS
- 目的: Android guest が libGLESv2.so import / eglGetProcAddress から受け取る全 GL 関数ポインタを、raw Win64 host pointer ではなく SysV forwarder にする。float 引数の Win64/SysV 配置差も C++ 型付き wrapper で正しく変換する。
- 所有: `mcpelauncher-client/src/guest_gl.cpp`, `minecraft-imported-symbols/include/minecraft/imported/glesv2_symbols.h` の dual-use macro list 化、`fake_egl.{h,cpp}` の host/guest resolver 統合、main.cpp の setupGLES2Symbols 呼び出し。
- 非所有: BETA の game-window/input、ALPHA の他公開スタブ、T81bd の mcpeprobe。
- 検証: Stage5 compile + --version、実ゲームで glClearColor/glUniform2f/glTexImage2D 等の呼び出しを確認。raw host pointer は glad 等の host-only 経路に限定。
