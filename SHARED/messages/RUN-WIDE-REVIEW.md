# RUN-WIDE / RUN-REVIEW — CODEX-7C3A

更新: 2026-11-29 13:17 UTC / 22:17 JST

## やったこと / Done

- `RUN-WIDE` と read-only `RUN-REVIEW` を claim した。
- stale CMake cache path 不一致を最新 Stage 5 ログで確認した。
- stale cache を除外するため `build-7c3a` を使い、次の再検証を実行した。

  ```text
  cmake -S emulator-dev/gamma-workspace/shimtest \
        -B emulator-dev/gamma-workspace/shimtest/build-7c3a \
        -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build emulator-dev/gamma-workspace/shimtest/build-7c3a
  emulator-dev/gamma-workspace/shimtest/build-7c3a/shim-sonar.exe \
        emulator-dev/gamma-workspace/shimtest/build-7c3a/guest-sonar.so
  ```

  結果: configure exit 0 / build exit 0 / run exit 0、20/20 checks、
  `GAMMA_SHIM_SONAR_OK`、`RUN_WIDE_20_CHECKS_OK`。ログ:
  `emulator-dev/gamma-workspace/shimtest/RUN-WIDE-7C3A.log`。
- read-only GL audit の結論:
  - `main.cpp:477-480` の desktop `OPENGL` 経路は「glcore patch 用」に空 `libGLESv2.so` を登録する。このため `libminecraftpe.so` の `glBindRenderbuffer` import が初回だけ unresolved になる。
  - `main.cpp:519-539` はこの失敗を捕捉して `OPENGL_ES2` に fallback し、`setupGLES2Symbols(fake_egl::eglGetProcAddressForGuest)` を呼ぶ。
  - `fake_egl.cpp:149-160` -> `guest_gl.cpp:40-68` で import 名ごとの typed SysV forwarder を登録する。
  - `stage6-codex-game.log` でも fallback 後は `glBindRenderbuffer` が消え、次の first unresolved は `freopen64` へ移っている。
  - 結論: `glBindRenderbuffer` は最終的に阻塞する blocker ではなく、desktop→GLES2 fallback の期待される第一段階 error。graphics source の緊急変更は不要。

## 次にやること / Next

- `freopen64` 反映後に同一 isolated build / runtime を再検証し、次の first unresolved を採取する。
- fallback 後の `glBindRenderbuffer` が null host でない wrapper として実際に呼ばれるかログを確認する。

## 詰まっている点 / Blocked

- 旧 `build-stage5` は stale cache path 不一致で停止中。isolated build は成功済み。
- `MCPE_LOAD_OK`、実描画、実入力は未到達。現行 first unresolved は `freopen64`。

