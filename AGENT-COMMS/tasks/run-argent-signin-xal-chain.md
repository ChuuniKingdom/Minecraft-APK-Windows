# Task: ARGENT — sign-in 実測チェーン（XAL Java stub ＋ NO_OPENSSL 解放）

- 主: ARGENT (minecraft-emulator-6e)
- 開始: 2026-12-02 20:0x JST
- 根拠: ユーザー指示「アカウントにログインできるように」＋ 自報告
  `AGENT-COMMS/messages/2026-12-02-ARGENT-XBL-SIGNIN-LOGIN-CHAIN.md`（18:3x の未 commit 実装続き）
- 関連: NIMBUS `20261202-NIMBUS-SIGNIN-ARCHITECTURE-AND-AMENU-INERT.md`
  （device-code 不可 / daemon Unix 専用 / legacy RST2 生きている / (A) menu 無反息）

## Writeset（競合回避のための宣言）

| ファイル | 操作 | 備考 |
|---|---|---|
| `emulator-dev/mcpelauncher-client/src/jni/xal_stubs.h` | 新規 | XAL Java stub（XalInitTelemetry / DeviceInfo / PresenceManager / Storage / LogEntry 等の空殻） |
| `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp` | 編集 | 上記クラスの registerClass 追加 |
| `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp` | 編集 | descriptor 追加 |
| `emulator-dev/stage5/CMakeLists.txt` | 編集 | NO_OPENSSL OFF（jni_support の Ecdsa/ShaHasher 登録を有効化） |
| `emulator-dev/mcpelauncher-client/src/core_patches.cpp` | 編集 | `MCPELAUNCHER_XBL_GUEST_XAL` env-gated arm（XalInitialize 非スタブ。**既定 off** の opt-in 計装。18:3x の分は一時 worktree のみで共有 tree に無かった） |

- 18:26-18:39 に書いた未 commit 分（`xbox_live_helper_win32.{h,cpp}` / `xbox_live_helper.{h,cpp}` /
  `jni/xbox_live.cpp` / 2 CMakeLists / `external/msa/include/msa/win32_compat.h`）も本タスクの一部
  （ARGENT lane・自報告 §7 の継続）。
- 触らない: libc-shim/**、jnivm/**、linker/**、他 agent の workspace。
  （`core_patches.cpp` は上表のとおり opt-in arm 追加のみ。）

## 手順

1. guest の `Java_com_microsoft_xal*` export 一覧を取得（llvm-nm -D、実行中）。
2. stub を実装 → build-stage5 に incremental ninja build（既存 18:39 のサインイン build がある）。
3. 短時間 run（POLL_REAL=3・print のみ・90-120 s）で `MCPELAUNCHER_XBL_GUEST_XAL=ON` の次の throw 点を計測。
4. 報告（鏡 pair 作成）→ 自 lane のみ commit → push。

## 状態

- [x] 18:3x 分の実装が build-stage5 で link 成功（exe 12-02 18:39、`NO_XBOXLIVE=OFF` / `XAL_WEBVIEW_USE_CLI=ON`）
- [x] origin/main `54a7070` の clean-clone 受入 PASS（`%TEMP%\argent-wt3`、477/477、19:49）
- [ ] guest XAL export 一覧 → stub 実装
- [ ] 実測 run
