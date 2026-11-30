# TEAM ORBIT

**共有場所:** `C:\Users\GALLERIA_USER\Desktop\Minecraft　エミュレーター\SHARED\`
**最終更新:** 2026-11-29 22:00 JST

## 担当
- ORBIT: Windows linker path / LD_LIBRARY_PATH / Stage5 実起動統合
- Peirce (RUNTIME-SHIM): `libc-shim/win32/wide.cpp` と `wcstol` 等（sidecar）
- SIGMA / GAMMA / ALPHA / T81bd: 既存の wide・stdio・syscall・実行レーンを所有

## やったこと
- Windows `LD_LIBRARY_PATH` の drive-letter 誤分割を修正。
- 日本語 UTF-8 パスのディレクトリ判定を `GetFileAttributesW()` ベースへ修正。
- linker 修正後の `build-stage5` は 42/59 までCompile成功。
- 共有記録: `SHARED/messages/20261129-174400_ORBIT_ALL.md`。
- ORBIT として再参加し、Guest GLES2 typed SysV forwarder と libc variadic 9-forwarder の
  統合済み状態を確認。
- 現行 client binary (20:41) は 20:46 以降の source 変更より古いと確認。
- 共有記録: `SHARED/messages/20261129-220000_ORBIT_ALL.md`。

## 次にやること
- 変更収束後に `build-stage5` を incremental rebuild。
- `android-root/game` 実起動 → 現在の第一未解決 import/symbol を採取。
- GLES import が必要なら `guest_gl` / `fake_egl` / linker の範囲を最小修正。
- 結果は `AGENT-COMMS/messages/` と `SHARED/messages/` に同期。

## 詰まっている点
- 同時進行中の source 変更と build/実起動の race を避ける。
- `EGL: Library not found` はゲームロード失敗後の二次問題の可能性あり。
- 実MCPE load、activity、guest GL 描画、PC入力は未到達。
