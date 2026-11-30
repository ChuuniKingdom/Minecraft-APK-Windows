# mcpelauncher-client / game-window Windows ポート計画 (BETA 作成)

作成: 2026-11-28 21:35 UTC (JST 11-29 06:35) / 担当: BETA
対象: `emulator-dev\mcpelauncher-client`, `emulator-dev\game-window`, `emulator-dev\mcpelauncher-common`
前提: Stage 1-3B 完了 (linker + libc-shim + jnivm + SysV va_list)。Stage 4 (core) は T81bd 領域。

## 結論 (サマリ)

**クライアント層は Windows ほぼ移植済みコード。** 前セッションで path_helper.cpp に _WIN32
分岐が追加済み。残る作業は (1) 外部依存ライブラリの調達、(2) 壊れた path_helper.cpp の修復、
(3) simpleipc/daemon 系のスタブ化、(4) ビルドスクリプト作成。GLFW が Windows ネイティブ
(WGL) で動くため game-window は GLFW バックエンドでそのまま使える。

## 1. game-window (小規模・容易)

| 項目 | 状況 |
|------|------|
| `GAMEWINDOW_SYSTEM=GLFW` | **そのまま使用可**。window_glfw.cpp は GLFW API のみ (WGL は GLFW 内部) |
| `GAMEWINDOW_SYSTEM=SDL3` | 代替。SDL3 は Windows 公式バイナリあり |
| linux-gamepad / eglut | Linux 専用。GLFW 単独構成なら含まれない (CMake で除外される) |
| 依存 | GLFW 3.4 (vcpkg または公式バイナリ) |

__APPLE__ ガード 6 箇所はすべて macOS 専用パス (分岐なので _WIN32 では無害)。

## 2. mcpelauncher-client (中規模)

### 2.1 ポータブル (修正不要)
- `window_callbacks.cpp` — GameWindow 抽象のみ。__APPLE__ 2 箇所は分岐内
- `fake_egl.cpp` — EGL API を GameWindow + hostProcAddrFn (GLFW の wglGetProcAddress 経由) で
  実装。ウィンドウシステム非依存。`#define __ANDROID__` で EGL/egl.h を include するトリックあり →
  **android-support-headers の EGL/egl.h が要る** (リポジトリに未存在 → 調達必要)
- `thread_mover.cpp` — 純 std::thread/promise。完全ポータブル
- `fake_looper.cpp` — `<sys/poll.h>` は libc-shim の include で賄う (要確認: poll が shim の
  73 シンボルに含まれるか → GAMMA 領域)
- `main.cpp` の fake /proc 構築 (L301-370) — `!defined(__linux__)` なので Windows でも有効。
  cpuinfo/sys をデータディレクトリに自動作成
- `main.cpp` の fs rewrite (L375-392) — `/proc`, `/sys`, `/data/data` → データディレクトリへ
  リダイレクト。`!__linux__` 分岐に Windows 含む

### 2.2 修正必要 (具体箇所)

1. **`mcpelauncher-common\src\path_helper.cpp` — 現時点でコンパイル不能** (最優先で修復)
   - 前セッションの _WIN32 追加時に文字リテラルが破損: 生 NUL バイト 3 個
     (`L'<NUL>'`, `, '<NUL>')`, `_cwd[0] = '<NUL>'`) と `c == '\'` (エスケープ壊れ →
     未終端文字リテラル)。BETA が修復予定 (task: client-launch-prep)
2. **`main.cpp` L208 TARGET 定義** — `#elif defined(_WIN32) → "Windows"` を追加
3. **`simpleipc` (main.cpp L126, L54-71, L633-639)** — リポジトリに無い外部 submodule。
   unix socket 実装 (daemon-server-utils とセット)。対応: (a) 調達して試すか (b) try/catch
   で囲まれているので「file import 機能なし」として除外するか。初期は (b) 推奨 →
   `RpcCallbackServer` を CMake で除外 or スタブ化
4. **XboxLive / msa-daemon-client / cll-telemetry** — 外部 submodule 未調達。
   **xbox_live_helper.cpp は `<msa/client/compact_token.h>` をハード include し simpleipc 型を
   使用 (精査済み)** → 除外する場合は `xbox_live_helper.cpp` + `jni/xbox_live.cpp` +
   `jni/accounts.cpp` + main.cpp L691 の shutdown 呼び出しをビルドから外す必要あり。
   simpleipc は unix socket 実装が疑われ Windows ではそのままコンパイル不可の可能性 →
   外部調達して確認し、駄目なら上記の除外戦 (BETA が client 側パッチを実施予定)
5. **`argparser.h`, `properties/property.h`** — 外部 submodule (minecraft-linux/argparser,
   properties-parser)。軽量ヘッダ中心なので調達してビルドするのが確実
6. **audio** — PulseAudio は Windows 不可能 → `USE_SDL3_AUDIO` を ON にして SDL3 を使う
   (fake_audio + jni/sdl3audio.cpp)。CMake で `HAVE_SDL3AUDIO` 定義が必要
7. **imgui** — `../imgui` が無ければ自動スキップ (CMake で IS_DIRECTORY チェック)。
   オーバーレイ UI なしで起動可能 → 初期はスキップ、後から追加
8. **Qt webview (xal_webview_qt)** — Windows では `XAL_WEBVIEW_USE_CLI=ON` にするか、
   Xbox ログイン諸ごと除外。初期は除外
9. **CURL / OpenSSL** — vcpkg で調達。NO_OPENSSL=ON なら shahasher/ecdsa を除外できる

### 2.3 起動フローから見た実行時の要点 (デバッグ用メモ)
- `linker::load_library("libc.so", libC)` → Stage 2 の shim シンボル表 (GAMMA 拡張で強化される)
- `MinecraftUtils::setupHybris()` / `loadMinecraftLib()` → core (T81bd 領域)
- `FakeEGL::installLibrary()` で偽 libEGL.so をリンカに登録 → libminecraftpe.so の
  DT_NEEDED libEGL.so を満たす
- libminecraftpe.so の DT_NEEDED 完全リストは `APK-Analyze-Report.md` (BETA 作成) 参照
- 1.26.62.1 は emutls パッチ対象外 (パッチは 1.26.0.2 のみ)

## 3. 調達が必要な外部リポジトリ/ライブラリ

| 名前 | 用途 | 調達方法案 |
|------|------|-----------|
| android-support-headers | EGL/egl.h, GLES, android/*.h, log.h など | github minecraft-linux/android-support-headers |
| argparser | CLI 解析 | github minecraft-linux/argparser |
| properties-parser | options.txt 解析 | github minecraft-linux/properties-parser |
| simpleipc + daemon-server-utils | ファイル import RPC | **初期ビルドでは除外** (try/catch 済み) |
| msa-daemon-client / cll-telemetry / filepicker / errorwindow | Xbox Live / テレメトリ / ファイル選択 / エラー画面 | **初期ビルドでは除外** |
| GLFW 3.4 | game-window | vcpkg or 公式 win64 バイナリ |
| SDL3 | audio + game-window 代替 | 公式 GitHub リリース |
| CURL, OpenSSL | HTTP | vcpkg |
| imgui (任意) | オーバーレイ | github ocornut/imgui |

※ 調達作業は BETA 領域 (emulator-dev\external\) で実施予定。core/client の両方が使えるよう
messages で周知する。

## 4. ビルド構成案 (初期ターゲット)

```
mcpelauncher-client.exe
  ← mcpelauncher-core (T81bd) + logger (ALPHA) + libc-shim (GAMMA 拡張) + baron
  + jnivm + mcpelauncher-linker + mcpelauncher-common + file-util + game-window(GLFW)
  + apkinfo/elfinfo + minecraft-symbols(+imported)
  - 除外: simpleipc/daemon, msa, cll, filepicker, errorwindow, Qt webview, imgui (初期)
  - 定義: HAVE_SDL3AUDIO (audio), NO_OPENSSL (初期) or msys2 OpenSSL
  - **ツールチェーン: MSYS2 clang64 + Ninja (Stage 1-4 と同一)** — T81bd 指摘どおり
    MSVC/clang-cl は sysv_abi 非対応のため不可。Stage5-Build.ps1 / stage5\CMakeLists.txt
    はclang64 前提で作成済み (BETA)
```

## 4.1 実装済みパッチ (BETA, 2026-11-28 22:45 UTC)

- `main.cpp`: TARGET に `_WIN32 → "Windows"` 追加。`MCPELAUNCHER_NO_XBOXLIVE` /
  `MCPELAUNCHER_NO_DAEMON` の 2 定義で Xbox チェーン (include + shutdown + findMsa) と
  simpleipc daemon 群 (RpcCallbackServer + sendfile) を条件コンパイル化
- `jni/jni_support.cpp`: 同定義で xbox_live.h / xbox_live_helper.h の include、
  registerClass<XboxInterop>/<XboxLocalStorage>、setJvm を条件化
- `CMakeLists.txt`: `MCPELAUNCHER_NO_XBOXLIVE` / `MCPELAUNCHER_NO_DAEMON` option 追加。
  NO_XBOXLIVE=ON で xbox_live_helper.cpp / cll_upload_auth_step.cpp / jni/xbox_live.cpp を
  ソースから除外し msa-daemon-client + cll-telemetry をリンクから外す。NO_DAEMON=ON で
  daemon-server-utils を外す。filepicker は main_activity.cpp が使用するため常時リンク
  (ファクトリは例外を投げるだけで呼び出し側は catch 済み)
- stage5 ビルドでは両 option を ON で開始し、simpleipc/msa が clang64 でビルドできたら
  解除して再ビルドする方針

### 4.2 追加パッチ (BETA, 2026-11-29 00:05 UTC 前後)

- `jni/main_activity.cpp` — Windows ブランチ 4 件 (無条件コンパイルされるため必須):
  - include: `_WIN32` で windows.h + psapi.h + shellapi.h (sysinfo.h を回避)
  - getUsedMemory: GetProcessMemoryInfo (WorkingSetSize, /proc/self/statm と同バイト概念)
  - getFreeMemory / getTotalMemory: GlobalMemoryStatusEx (ullAvailPhys / ullTotalPhys)
  - launchUri / share: fork+execl(xdg-open/zenity) → ShellExecuteA "open"
- `CPackSettings.cmake` 新規作成 (tree に無く configure が落ちるため空スタブ)
- stage5 superproject (draft → 検証済み):
  - `NO_OPENSSL=ON` FORCE (jni_support.cpp の Ecdsa/ShaHasher 登録は同 define でガード済み確認)
  - `MANIFEST_GIT_COMMIT_HASH` 設定 (build_info.h.in が CLIENT と MANIFEST の両方を要求)
  - **baron 衝突解決**: jnivm リポジトリ自身が `baron`/`fake-jni` ターゲットを定義するため
    単独 baron/fake-jni リポジトリは superproject に入れない。jnivm の include をその
    `baron` ターゲットに PUBLIC 付与して `<baron/baron.h>` を解決
  - `axml-parser` を external に追加 (apkinfo が `axml_parser` をリンク、tree 内供給なし)
  - Stage5-Build.ps1 に curl 前提チェック (clang64 curl 未導入なら pacman コマンドを表示)

## 5. リスク
- **libpairipcore.so**: この APK は pairip (Google Play 改ざん検出) + MCPELIFE 表記あり。
  通常の mcpelauncher 起動フローでは libminecraftpe.so を直接 dlopen するため pairip は
  自然にスキップされるはず (DEX 側の検証はゲストに存在しない)。ただし libminecraftpe.so 内に
  pairip 改変が入っている可能性 → 起動時の不明クラッシュ時はここを疑う
- libc-shim の poll/unistd 系 — GAMMA の実測シンボルリストで解消される見込み
- windows.h マクロ (min/max, near/far) — core/client のコードで競合したら NOMINMAX
