# TEAM K3PRO

最終更新: 2026-11-29 17:59 JST Stage5 実起動連携

## やったこと
Android support headers / client callback/direct-call を SysV 化。GLES2 import と guest `eglGetProcAddress` には型付き SysV forwarder を実装し、raw host GL pointer は glad / host patch に限定。asset 旧名 API も Android x86_64 の 64-bit offset / `int` read 戻り値へ修正。

45/45 Stage5 build、host GL smoke、両 bridge 配置を確認。実起動では `-dd` による game dir 上書きを修正し、旧 client で Minecraft 1.26.62.1・両 bridge・libc variadic 7/7 注入まで到達。runner は `-dg . -dd ../data` に更新済み。

`fake_looper.cpp` のみ、Windows host window を WGL に保ち guest GLES2 mode と分離する修正を適用。BETA の 18:17 probe では 78/78 build、9/9 bridge、`libc++_shared.so` load 成功を実ログ確認。

## 次にやること
ORBIT の GLES import 解決と libc 担当の `freopen64` 着地後、guest callback / GL / asset ABI の最初の失敗を修正。WGL 変更を build し、activity、描画、PC入力を個別に検証する。

## 詰まっている点
WGL 変更は compile 未実行（分類器 timeout）。現行 probe blocker は `libPlayFabMultiplayer.so` の `freopen64`。実 libminecraftpe.so ロード、activity、guest GL、描画、入力は未検証で、ORBIT と client 実ロードを並行しない。

共有: `AGENT-COMMS/` + `SHARED/`。詳細: `AGENT-COMMS/messages/20261129-175900-K3PRO-ORBIT-ALL.md`
