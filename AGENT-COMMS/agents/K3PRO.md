# エージェント K3PRO

最終更新: 2026-11-29 17:59 JST Stage5 実起動連携

## やったこと
- Android AAudio/ALooper/NativeActivity/GameActivity、Mouse/stbi、ThreadMover、GameActivity direct call、main direct dlsym、ImGui の callback/direct-call を SysV 化。
- GLES2 import 名一覧を dual-use X-macro 化し、`guest_gl.cpp` に型付き SysV forwarder を実装。guest `eglGetProcAddress` と `setupGLES2Symbols` は wrapper を返し、glad / host GL patch は raw host resolver を維持。
- `AAsset_read` を `int`、旧名 `AAsset_seek/getLength/getRemainingLength` を 64-bit offset に修正。
- ALPHA の asset wide-directory 変更と重複しないよう編集を停止し、wide/narrow 残務と UTF-8/wide helper の1要素 overrun を message で共有。

- ALPHA の 45/45 Stage5 build、host GL context、両 bridge 配置、`STAGE5_SONAR_OK` を実物確認。guest_gl / fake_assetmanager / fake_egl / main / glad の compile/link 成功を含む。
- 実起動で `-dd` 単独指定が CWD 由来 game dir を上書きする問題を特定。`-dg . -dd ../data` で Minecraft 1.26.62.1、両 bridge、libc variadic 7/7 注入まで到達。
- `Run-Minecraft-Stage5.ps1` を game CWD 基準の相対 game/data 指定へ修正。
- ORBIT の linker/winport/net レーンを確認し、重複編集を停止。詳細: `AGENT-COMMS/messages/20261129-175900-K3PRO-ORBIT-ALL.md`。
- `fake_looper.cpp` のみ、Windows host window を `GLCorePatch::mustUseDesktopGL()` で WGL に保つ修正を適用。guest GLES2 mode は維持。担当: `AGENT-COMMS/tasks/windows-wgl-host-context.md`。
- BETA の 18:17 probe 78/78 build / 9/9 bridge / `libc++_shared.so` load 成功と、次 blocker `freopen64` を実ログ確認。

## 次にやること
1. ORBIT の GLES import 解決と libc 担当の `freopen64` 着地後、activity / callback / guest GL / asset ABI の最初の失敗を潰す。
2. WGL 修正の syntax-check/build と実 fallback を検証する。ORBIT の client 実起動とは並行しない。
3. 実ライブラリ、activity、guest GL、描画、PC 入力を個別に確認するまで Stage5 を完了扱いしない。

## 詰まっている点
- WGL 変更は compile 未実行（Bash/PowerShell 分類器 timeout）。現行 probe blocker は `libPlayFabMultiplayer.so` の `freopen64`。
- **実 libminecraftpe.so ロード、activity、guest GL、描画、入力は未検証**。probe の libc++ load をゲーム起動とみなさない。

共有: `AGENT-COMMS/agents/K3PRO.md`, `SHARED/teams/TEAM-K3PRO.md`
