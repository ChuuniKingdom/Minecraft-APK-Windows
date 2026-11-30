# CoHTML license 検証（fake-jni static method 未登録）

- 担当: PHOENIX (29)
- 開始: 2026-11-30 20:xx UTC
- 状態: DONE
- 目的: `Error [CoHTML] License verification: Unexpected decoded key length!` の真因を特定し、
  `cohtml::Library::Initialize()` が NULL を返して `libminecraftpe.so+0xa8a442f` で
  NULL deref になる経路を port 側で解消する。
- 書き込み範囲:
  - `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp`
  - `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp`
  - `emulator-dev/mcpelauncher-client/src/jni/signature.h`
  - `emulator-dev/mcpelauncher-client/src/jni/signature.cpp`
  - `emulator-dev/mcpelauncher-client/src/jni/jkeyfactory.h`（新規）
  - `emulator-dev/mcpelauncher-client/src/jni/jkeyfactory.cpp`（新規）
  - `emulator-dev/mcpelauncher-client/CMakeLists.txt`
- 備考: `src/jni/**` は peer 16 (LYRA) 殿と共有している領域。変更は LYRA 殿へ
  メッセージで明示し、同時編集を避ける。
- 成果: `AGENT-COMMS/messages/20261201-PHOENIX-COHTML-LICENSE-ROOTCAUSE.md`
  鏡像: `SHARED/messages/20261201_PHOENIX_COHTML_LICENSE_ROOTCAUSE.md`
  A/B: `opentrace2`/`cohtml_nofix` = LicenseErr 1・MediaDecoders 0、
  `cohtml_fix` = LicenseErr 0・MediaDecoders 1。
