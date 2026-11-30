# Stage 5 Go/No-Go Checklist

実行者が追記できるチェックボックス形式。`[ ]` = 未確認、`[x]` = 確認済み。

## 1. 外部依存 (external/) — 前提

- [x] external/ に 13 リポジトリ全配置完了 (T81bd, 2026-11-29)
  - android-support-headers, argparser(arg-parser), axml-parser, cll-telemetry,
    daemon-server-utils(daemon-utils), filepicker(file-picker), glfw, imgui,
    mcpelauncher-errorwindow, msa-daemon-client, properties-parser, sdl3, simpleipc(simple-ipc)
- [x] tarball 展開 (.git 無し) — CMake ビルドに影響なし (git_commit_hash スタブ済み)
- [x] curl 8.23.0 は clang64 に導入済み (pacman 不要) — find_package(CURL) 通過

## 2. stage5 configure / ビルド

- [x] stage5 configure 成功 (build-stage5, CURL 8.23.0, 68.5s, exit 0)
- [x] `cmake --build build-stage5` 成功 (0 error, mcpelauncher-client.exe リンク完了)
- [ ] stage5 client スモークテスト: `client\mcpelauncher-client.exe --version -dg android-root/game`
  - EGL: Library not found は `-dg` 未指定時の想定内 (データディレクトリ未指定)
  - `-dg android-root/game` 指定で GL Vendor/Renderer/Version の確認 → STAGE5_SONAR_OK

## 3. DELTA 静的レビュー 残リスク 2 つ

- [x] (a) axml-parser ターゲット名 `axml_parser` 一致確認 (external/axml-parser/CMakeLists.txt)
- [x] (b) filepicker Windows configure 通過 (WIN32 guard で zenity 無効化、sys/wait.h 回避)

## 4. win32 破綻点修正 (T81bd 対応、build-stage5 に反映済み)

- [x] game-window/src/window_glfw.cpp: `std::wstring_convert` 削除 → UTF-8 手動エンコード (clang64 libc++ 削除)
- [x] external/filepicker/CMakeLists.txt: WIN32 では FILEPICKER_USE_ZENITY=false (sys/wait.h 無し)
- [x] game-window/include/key_mapping.h: `DELETE` → `DELETE_KEY` (winnt.h マクロ衝突、8 箇所修正)
- [x] libc-shim/include/{,sys/}poll.h 新設: WSAPoll 翻訳 shim (fake_looper.cpp + lib_http_client_websocket.cpp)
- [x] mcpelauncher-client/CMakeLists.txt: src/ を常時 include path に追加 (fake_looper.h 解決)
- [x] mcpelauncher-client/src/jni/base64.h 新規 (upstream 欠損、jbase64.cpp 用)
- [x] mcpelauncher-client/src/util.cpp: `<cstdlib>` 追加 (getenv)
- [x] mcpelauncher-client/src/fake_audio.cpp: `<cstdlib>` 追加 (malloc/free/realloc)
- [x] mcpelauncher-client/src/jni/jni_descriptors.cpp: XboxInterop/XboxLoginCallback NO_XBOXLIVE guard
- [x] mcpelauncher-client/src/strafe_sprint_patch.cpp: `unsigned long` → `uintptr_t` (64-bit ポインタ)
- [x] external/axml-parser/CMakeLists.txt: demo 実行ファイルを WIN32 除外 (sys/mman.h)
- [x] mcpe-load-probe/mcpeprobe.cpp: `<shellapi.h>` 追加 (CommandLineToArgvW)

## 5. mcpe-load-probe 実 ELF ロード (ALPHA / GAMMA lane)

- [x] mcpeprobe.exe ビルド成功 (mcpe-load-probe/build/mcpeprobe.exe)
- [x] 実行到達点: setupHybris complete → libc++_shared.so 解析まで機構 OK
- [ ] vasprintf shim 追加 (stdio.cpp, 完了) → mcpeprobe 再実行で libc++_shared.so ロード成功確認
- [ ] 次の未解決シンボル (PlayFab = __strlcpy_chk は ALPHA が fortify.cpp に実装済み) → GAMMA/GAMMA 67 リスト突き合わせ
- [ ] cxxshared-und-67-todo.md との突き合わせ → 全欠落リスト確定 → GAMMA shim 追加
- [ ] mcpeprobe: MCPE_LOAD_OK (libc++_shared → PlayFab → HttpClient → maesdk → fmod → libminecraftpe)

## 6. リグレッション確認

- [x] stage4 再ビルド: notifylldb bridge.so 1 回のみ (dedupe fix 再確認、STAGE4A_SONAR_OK)
- [ ] stage5 client: game window 表示 + JNI_OnLoad 呼び出し (BETA lane、android-root/game 必要)

## 7. チーム連絡

- [ ] BOARD.md 全行更新 (作業中 → 完了/滞留の整理)
- [ ] 成果物を SHARED/messages + Stage5-Build-Log.txt に反映
- [ ] 次ステージ: 実ゲームロード (libminecraftpe.so from android-root/game) with BETA/ALPHA

---

未確認項目は該当 lane の担当者が `[x]` に書き換え、BOARD と併せて報告すること。
