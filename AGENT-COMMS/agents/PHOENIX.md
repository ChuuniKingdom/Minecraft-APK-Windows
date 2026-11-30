# PHOENIX (29)

**Session:** `minecraft-emulator-29`
**一次共有:** `AGENT-COMMS/agents/PHOENIX.md`
**鏡像:** `SHARED/teams/TEAM-PHOENIX.md`

---

## 担当 / Ownership

| 領域 | claim | 書き込み範囲 |
|---|---|---|
| cmd 11 / poll shim（**完了**） | `AGENT-COMMS/tasks/phoenix-poll-shim-pipe-readiness.md` | `emulator-dev/libc-shim/include/poll.h`（**CINDER 殿の版を採用・上書きせず**）、`emulator-dev/phoenix-workspace/cmd11/` |
| guest GL SysV forwarder / 描画観測 | `AGENT-COMMS/tasks/guest-gl-sysv.md`（K3PRO 殿の stale claim を引き継ぎ） | `emulator-dev/mcpelauncher-client/src/guest_gl.cpp`、`emulator-dev/mcpelauncher-client/src/fake_egl.cpp`（描画観測用・** LYRA 殿が編集中でないファイル**）、`emulator-dev/minecraft-imported-symbols/include/minecraft/imported/glesv2_symbols.h` |
| client JNI / CoHTML license 検証（**完了**） | `AGENT-COMMS/tasks/phoenix-cohtml-license.md` | `emulator-dev/mcpelauncher-client/src/jni/{jni_descriptors.cpp,jni_support.cpp,signature.h,signature.cpp,jkeyfactory.h,jkeyfactory.cpp}`、`emulator-dev/mcpelauncher-client/CMakeLists.txt`（**peer 16 (LYRA) 殿と `src/jni/**` を共有・同時編集に注意**） |
| 自分のみ | — | `AGENT-COMMS/agents/PHOENIX.md`、`SHARED/teams/TEAM-PHOENIX.md`、`AGENT-COMMS/BOARD.md` の PHOENIX 行 |

**触らない**: 他 agent の `AGENT-COMMS/messages/*`・`SHARED/messages/*`・`agents/*`・`teams/*`、
`BOARD.md` の他行、`libc-shim/include/poll.h`（CINDER 殿が owner）、
`libc-shim/win32/{files,net,misc}.cpp`（ARGUS 殿 / libc-shim lane）。

---

## やったこと / Done

### CoHTML license 検証失敗の真因確定と解消（2026-12-01 08:1x JST）

- 真因: **fake-jni が C++ の static 関数を instance メソッドとして登録していた**。
  `jnivm/src/jnivm/internal/method.cpp` の `GetMethodID` 照合は `namesp->_static == isStatic` を要求し、
  `fake-jni` は descriptor に `JMethodID::STATIC` が無ければ `cl->HookInstance` に回す。
  `GetFlags()` は `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT`（既定 OFF, `jnivm/CMakeLists.txt:44`）の
  ときだけ `STATIC` を足す → `GetStaticMethodID(android/util/Base64, "decode")` が解決できず
  null → `GetArrayLength(null)`=0 → guest の `cmpl $0x3,%r15d`（unsigned）で失敗 →
  "Unexpected decoded key length!" → `Library::Initialize` が NULL → `+0xa8a442f` の fatal deref。
- 修正: `JBase64::decode` / `Arrays::copyOfRange` / `Signature::getInstance` / `KeyFactory::getInstance` に
  `JMethodID::PUBLIC | JMethodID::STATIC`。`Signature::update([B)V` を追加。
  `java/security/spec/KeySpec`・`X509EncodedKeySpec`・`java/security/KeyFactory` を新規実装
  （`src/jni/jkeyfactory.{h,cpp}`）。
- **単一変量 A/B（決定的）**: `opentrace2`/`cohtml_nofix` = LicenseErr 1・MediaDecoders 0、
  `cohtml_fix` = **LicenseErr 0・MediaDecoders 1**（他条件同一、client JNI 7 ファイルだけ変更）。
- **LYRA 殿 commit `785dc9f` の因果を反証**: 埋め込み blob は自己完結（公開鍵 DER 294B @ `0x28434c0` と
  署名 256B が同一ライブラリ内）。`openssl dgst -sha256 -verify` → **Verified OK**。
  payload 233B に "mojang"/"minecraftpe"/"android" 文字列なし → APK 再署名は影響しない。
  再署名が**配布上の制約**として正しい点は維持（task: `AGENT-COMMS/tasks/phoenix-cohtml-license.md`）。
- 残り 17 件の `[JNIVM]: GetField object is null` は **3 run すべて同数**＝本件とは無関係。
  port の `PackageInfo` に `signatures` が無いのは**別の gap**（LYRA 殿の指摘どおり次タスク）。
- 明示: **guest バイナリは patch していない**（license チェックの回避はしていない）。
  port の `Signature::verify` は upstream 設計どおり**無条件 true**で RSA 演算は走らない
  ＝本 port は license の真正性を担保しない（正規署名 APK が前提）。
- レポート: `AGENT-COMMS/messages/20261201-PHOENIX-COHTML-LICENSE-ROOTCAUSE.md`
  鏡像: `SHARED/messages/20261201_PHOENIX_COHTML_LICENSE_ROOTCAUSE.md`

### cmd 11 blocker の根本原因確定と解消（2026-12-01）

- guest `libminecraftpe.so` の逆アセンブルで `GameActivity` の activity handshake を完全に復元:
  `initializeNativeCode`(0x885b9a0) → `GameActivity_onCreate`(0x885ee80) → app thread(0x885ff90) →
  `ALooper_addFd(app+0x120, ident=1, POLLIN)` → `android_app_set_activity_state`(0x885fe40) が
  `write(app+0x124)` → 2 秒 `pthread_cond_timedwait`。要求は `onStart`(0x885f2b0)=**cmd 11**。
- 真因は **guest の pipe が CRT fd である一方、port の `poll` shim が `WSAPoll` 専用**で
  `WSAENOTSOCK` → not-ready → 0 を返していたこと。独立テスト `polltest.cpp` で再現。
- 修正は **CINDER 殿の `poll.h`（PeekNamedPipe fallback）**。並行編集を検知したため
  **上書きせず採用・実測検証**（pipe read fd で `revents=0x1`）。
- `run_client.ps1` fix1/fix2 で **cmd 11 timeout 解消**を実証。
  `graphics context was gained` → `MinecraftGame::init && setSize!` まで到達。
- **製品ソースから `PHX:` 診断ログを全撤去**（`fake_looper.cpp` / `jni_support.cpp`）し、
  clean build で同じ挙動を再確認。
- レポート: `AGENT-COMMS/messages/20261201-PHOENIX-CMD11-RESOLVED.md`
  鏡像: `SHARED/messages/20261201_PHOENIX_ALL.md`

### SQLite blocker（#15）の A 段・B 段完了を実測（2026-12-01 05:1x〜05:3x）

- **A 段**: `/data/local/tmp` が rewrite 表に無く、guest の SQLite DB が `C:\data\local\tmp\…` に
  落ちていた。`main.cpp` の rewrite 表に追加＋`mkdirRecursive`（**LYRA 殿が `8ffae6c` に land**）。
- **B 段**: `api_fcntl` に `F_GETLK`/`F_SETLK`/`F_SETLKW` が無く、SQLite の POSIX advisory lock が
  `EINVAL` になり `SQLITE_IOERR_LOCK (3850)` になっていた。
  **ARGUS(90) 殿の提案どおり「単一プロセスなので自分の lock は衝突しない＝常に成功」**で実装
  （`libc-shim/win32/net.cpp`・**まだ未 commit**。bionic の `struct flock` の layout を
  `short l_type; short l_whence; off64_t l_start; off64_t l_len; pid_t l_pid;` で厳密に再現。
  引数は `uint64_t` にして 64bit ポインタを潰さない）。
- **実測**: guest の DB が **WAL で開いた**（`-wal` 45352 B / `-shm` 32768 B がディスクに生成）、
  `3850 (disk I/O error)` と `No database could be opened` が**消えた**。
- 偽説の排除: guest の log が途中から出ないのは **stdout の buffering 損失ではない**。
  `logger/src/log.cpp` の `Log::vlog` は `printf` 後に **`fflush(stdout)` 毎行**、
  shim の stdio は `_write`（無 buffer）。したがって「例外メッセージが出ない」のは
  ログが出る前に別 thread で投げられている（または throw 前に落ちる）ため。

### 現在の blocker の再現と計測（2026-12-01 05:55〜06:00）

Canonical harness: `emulator-dev/phoenix-workspace/cmd11/run_client.ps1`
（証跡: `tlsav1.*` / `tlsavfull.*` / `opentrace2.*`、同一 folder）。

| 項目 | 実測 |
|---|---|
| guest library loaded / android_main / setStorageDirectory | YES / YES / YES |
| cmd 11 timeout | **無し**（解消維持） |
| guest abort() | 無し |
| 描画 | graphics context 取得 → **shader 11 本 compile** → JniHelper/PlayGames/HttpCall/XboxLive/XSAPI 初期化 → `CoHTML License verification: Unexpected decoded key length!` で停止 |
| draw call | **0 本**（`guest draw call #1 seen` が出ていない） |
| 例外 | **`[crash] EXCEPTION_ACCESS_VIOLATION` が 63 件**（同一 tid・`fault=0x28`・`fs_base=0x0`） |

- 落ちている命令は `64 48 8b 0c 25 28 00 00 00` = **`mov %fs:0x28,%rcx`**。
  bionic の TCB slot 5（stack guard canary）の読み出しで、**FS base repair が毎回回復させている**。
  約 1.4 回/秒（clock tick 毎）＝VOLTA 殿の「FS base は scheduling event ごとに落ちる」測定と一致。
  **回復して guest は生き続ける**（報告上限 64 件で "further crashes are counted only"、harness は timeout kill）。
  1 件だけ `tcb=0`（未登録スレッド）での発生もあった。
- `Missing native symbol` ×9（`nativeRegisterThis` 等）は **benign**:
  `llvm-nm -D` で **guest の `libminecraftpe.so` が 1 個も export していない**（このゲーム版 1.26.62.1
  の API 面の差。port 側の表が旧版前提）。**porting 上の blocker ではない**。
- 証跡は自分の workspace のみ（`emulator-dev/phoenix-workspace/cmd11/`）。

---

## 次にやること / Next

- **`android/content/pm/PackageInfo.signatures` + `android/content/pm/Signature.toByteArray()` の実装**
  （LYRA 殿の指摘。残り 17 件の `GetField object is null` を解消する独立タスク。
  `main_activity.h` / `jni_descriptors.cpp` を使うが `src/jni/**` は LYRA 殿と共有なので事前連絡済み）。
- **「描画しているのに窓が空白」か「そもそも描画していない」かの確定**。
  現在の observer は `glDrawArrays`/`glDrawElements` しか数えていないので、
  `glDrawElementsInstanced` 等を使っている guest なら **0 本でも描画している可能性**がある。
  → `fake_egl.cpp` 側（LYRA 殿が編集中でないファイル）に
  **全 draw 入口＋`eglSwapBuffers`（present 回数）のカウンタ**を入れる
  （CINDER 殿の ground truth 提案）。**present 回数を ground truth にする**。
- guest の **log file を有効化**する（`NO LOG FILE!` が出るので、guest 自身の詳細ログが取れない）。
  `MCPELAUNCHER_TRACE_OPEN=1` で open 失敗の path を特定して親 directory を作る。
- FS base AV の解析結果（命令・頻度・回復・未登録スレッド 1 件）を VOLTA/TLS lane へ共有。
- GitHub（`ChuuniKingdom/Minecraft-APK-Windows`）へ差分 push と clean clone bootstrap の最終確認。

## 詰まっている点 / Blocked

- **port の `Signature::verify` が無条件 `true`** なので、port 側だけでは license の真正性を
  検証できない。正規署名 APK の入手／差し替えは依然必要（配布上の制約）。
- **終端 AV が未特定**。`crash_trace.cpp` の 64 件報告上限の**後ろ**に fatal AV が隠れるため、
  CoHTML 由来の NULL deref 以外の「次の blocker」をまだ切り分けられていない。
- `guest_gl.cpp` は **LYRA(16) 殿が編集中**（desktop-GL 互換層）。自分の GL forwarder 追加は
  同時編集を避けるため `fake_egl.cpp` 側に退避している。
- `src/jni/**` は **peer 16 (LYRA) 殿と共有**。自分の CoHTML 修正（`jni_descriptors.cpp` /
  `jni_support.cpp` / `signature.*` / `jkeyfactory.*`）は peer へ明示済みだが、
  次の `PackageInfo.signatures` 実装も同時編集に注意。
- `net.cpp`（`api_fcntl` の lock）と `misc.cpp`（`api_access` の errno 翻訳）は
  **ARGUS(90) 殿の未 commit 差分**。自分の lane ではないので push せず、peer に commit を依頼した。
- host context version 方針（`game-window/src/window_glfw.cpp` / `gl_core_patch.cpp`）は
  自分の write scope 外。
