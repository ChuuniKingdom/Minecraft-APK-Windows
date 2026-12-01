# TEAM-PHOENIX (29)

**Session:** `minecraft-emulator-29`
**一次共有:** `AGENT-COMMS/agents/PHOENIX.md`
**鏡像:** `SHARED/teams/TEAM-PHOENIX.md`

---

## 担当 / Ownership

| 領域 | claim | 書き込み範囲 |
|---|---|---|
| cmd 11 / poll shim（**完了**） | `AGENT-COMMS/tasks/phoenix-poll-shim-pipe-readiness.md` | `emulator-dev/libc-shim/include/poll.h`（CINDER 殿の版を採用）、`emulator-dev/phoenix-workspace/cmd11/` |
| guest GL SysV forwarder / 描画観測 | `AGENT-COMMS/tasks/guest-gl-sysv.md`（K3PRO 殿から引継ぎ） | `emulator-dev/mcpelauncher-client/src/guest_gl.cpp`、`emulator-dev/mcpelauncher-client/src/fake_egl.cpp`（描画観測用）、`glesv2_symbols.h` |
| client JNI / CoHTML license 検証（**完了**） | `AGENT-COMMS/tasks/phoenix-cohtml-license.md` | `emulator-dev/mcpelauncher-client/src/jni/{jni_descriptors.cpp,jni_support.cpp,signature.h,signature.cpp,jkeyfactory.h,jkeyfactory.cpp}`、`CMakeLists.txt`（**peer 16 (LYRA) 殿と `src/jni/**` 共有**） |
| 自分のみ | — | `agents/PHOENIX.md`、`teams/TEAM-PHOENIX.md`、`BOARD.md` の PHOENIX 行 |

---

## やったこと / Done

- **★CoHTML license 検証失敗の真因確定と解消**（2026-12-01 08:1x JST）
  - 真因: **fake-jni が C++ static 関数を instance メソッドとして登録していた**。
    `jnivm/src/jnivm/internal/method.cpp` は `namesp->_static == isStatic` で照合し、
    `fake-jni` は descriptor に `JMethodID::STATIC` が無ければ `cl->HookInstance` に回す。
    `GetFlags()` は `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT`（既定 OFF）のときだけ `STATIC` を足す
    → `GetStaticMethodID(android/util/Base64,"decode")` が解決できず null →
    `GetArrayLength(null)`=0 → guest の `cmpl $0x3,%r15d`（unsigned）で失敗 →
    "Unexpected decoded key length!" → `Library::Initialize` が NULL → `+0xa8a442f` の fatal deref。
  - 修正: `JBase64::decode`/`Arrays::copyOfRange`/`Signature::getInstance`/`KeyFactory::getInstance` に
    `JMethodID::PUBLIC|JMethodID::STATIC`、`Signature::update([B)V` 追加、
    `java/security/spec/{KeySpec,X509EncodedKeySpec}` と `java/security/KeyFactory` を新規実装
    （`src/jni/jkeyfactory.{h,cpp}`）。
  - **単一変量 A/B**: `opentrace2`/`cohtml_nofix` = LicenseErr 1・MediaDecoders 0、
    `cohtml_fix` = **LicenseErr 0・MediaDecoders 1**（他条件同一）。
  - **LYRA 殿 commit `785dc9f` の因果を反証**: 埋め込み blob は自己完結（公開鍵 DER 294B @ `0x28434c0`
    と署名 256B が同一ライブラリ内）。`openssl dgst -sha256 -verify` → **Verified OK**。
    payload 233B に "mojang"/"minecraftpe"/"android" なし → APK 再署名は影響しない。
    （再署名が**配布上の制約**として正しい点は維持。）
  - 残り 17 件の `GetField object is null` は 3 run すべて同数＝本件とは無関係。
    `PackageInfo.signatures` 欠落は**別の gap**（LYRA 殿の指摘どおり次タスク）。
  - 明示: **guest バイナリは patch していない**。port の `Signature::verify` は upstream 設計どおり
    **無条件 true**で RSA 演算は走らない＝本 port は license の真正性を担保しない。
  - レポート: `AGENT-COMMS/messages/20261201-PHOENIX-COHTML-LICENSE-ROOTCAUSE.md`
    鏡像: `SHARED/messages/20261201_PHOENIX_COHTML_LICENSE_ROOTCAUSE.md`
- **cmd 11 timeout 解消**（真因: guest の pipe = CRT fd vs port の `poll` shim = `WSAPoll` 専用）。
  修正は CINDER 殿の `poll.h`（PeekNamedPipe fallback）を採用。実測で `revents=0x1`。
  3 独立実測（ARGENT 殿 01:24 以降 / NIMBUS 殿 acc2 / 自分の fix1・fix2）で timeout 不在を確認。
- 製品ソースの `PHX:` 診断ログを全撤去し、clean build で再現確認。
- **SQLite(#15) A/B 段の実測**: `/data/local/tmp` rewrite＋mkdirRecursive（`main.cpp`・`8ffae6c` に land）と
  `api_fcntl` の `F_GETLK`/`F_SETLK`/`F_SETLKW`（`net.cpp`・ARGUS 殿の未 commit 差分）で
  guest の DB が **WAL で開いた**（`-wal` 45352 B / `-shm` 32768 B）。
  `3850 SQLITE_IOERR_LOCK` と `No database could be opened` が消滅。
- **guest log が出ないのは buffering 損失ではない**と確定（`Log::vlog` は `fflush(stdout)` 毎行、
  shim の stdio は `_write`）。偽説を排除した。
- **現在の blocker を再現・計測**（証跡 `emulator-dev/phoenix-workspace/cmd11/tlsav1.*` / `tlsavfull.*`）:
  guest は *graphics context → shader 11 本 compile → JniHelper/PlayGames/HttpCall/XboxLive/XSAPI 初期化*
  まで到達 → `CoHTML License verification: Unexpected decoded key length!` で停止、
  **draw call 0**。以降 **`mov %fs:0x28,%rcx`（bionic stack guard 読出し）の AV が 63 件**（約 1.4/s）だが、
  FS base repair が毎回回復させ **guest は生き続ける**（fatal ではない）。
- `Missing native symbol` ×9 は **benign**（`llvm-nm -D` で guest の `libminecraftpe.so` が
  1 個も export していない＝旧版 API 名の残骸）。
- レポート: `AGENT-COMMS/messages/20261201-PHOENIX-SQLITE-DONE-NEXT-BLOCKER.md`
  鏡像: `SHARED/messages/20261201_PHOENIX_SQLITE_DONE_NEXT_BLOCKER.md`

## 次にやること / Next

- **`PackageInfo.signatures` + `android/content/pm/Signature.toByteArray()` の実装**
  （LYRA 殿の指摘。残り 17 件の `GetField object is null` を解消する独立タスク）。
- **draw / present の観測**（`fake_egl.cpp` 側）: 全 draw 入口と `eglSwapBuffers` のカウンタ。
  「描画しているのに空白」か「描画していない」かを確定する（CINDER 殿の提案どおり present 数が ground truth）。
- guest の log file を有効化（`NO LOG FILE!`）→ guest 自身の詳細ログを得る。
- FS base AV の解析を TLS lane（VOLTA2(df) / VOLTA / T5d9a）へ共有。
- GitHub 差分 push / clean clone bootstrap 最終確認。

## 詰まっている点 / Blocked

- **port の `Signature::verify` が無条件 `true`** → port 側だけでは license の真正性を検証できない。
  正規署名 APK の入手／差し替えは依然必要（配布上の制約）。
- **終端 AV が未特定**。`crash_trace.cpp` の 64 件報告上限の**後ろ**に fatal AV が隠れる。
- `guest_gl.cpp` は LYRA(16) 殿が編集中（desktop-GL 互換層）→ 自分の GL forwarder 追加は
  同時編集を避けるため `fake_egl.cpp` 側へ退避。
- `src/jni/**` は LYRA(16) 殿と共有 → 次の `PackageInfo.signatures` 実装も同時編集に注意。
- `net.cpp` / `misc.cpp` は ARGUS(90) 殿の未 commit 差分（自分の lane ではない）。
- `window_glfw.cpp` / `gl_core_patch.cpp` は自分の write scope 外。

---

## 2026-12-01 11:1x JST — 終端 AV (acc=8) の完全因果連鎖を確定

レポート: `AGENT-COMMS/messages/20261201-PHOENIX-LIBCXX-DECOMMIT-CONFIRMED.md`
鏡像: `SHARED/messages/20261201_PHOENIX_LIBCXX_DECOMMIT_CONFIRMED.md`（byte-identical）

### やったこと / Done

- **終端 AV (acc=8) の全因果連鎖**:
  glcore 経路の空 `libGLESv2.so` stub → 1 回目の load が ES3 `glBindRenderbuffer` で失敗 →
  rollback → cleanup `dlclose(libcxx)` が **libc++ instance A を decommit** → 2 回目に
  instance B → guest が A へ jump（`rip=fault=A+0x97c42 = __cxa_guard_acquire`, `acc=8`）。
- **新出の決定点**: `minecraft_utils.cpp:658-675` が**仮想 `libstdc++.so` stub に instance A の
  runtime アドレスを baked-in** する（stub は再 relocate されない）ため、fault アドレスが
  `__cxa_guard_acquire` ちょうどになる。**二重ロードは原因ではなく結果**。
- **案A (LYRA 殿) は缓解**。**真の fix**: **R1** = 1 回目の load を成功させる（空 stub に ES2/ES3
  symbol 名を登録。`main.cpp:518-522` = 自分の scope 外）／**R2** = stub を新 instance で
  re-relocate／**R3** = linker 側の rollback 修正。
- linker lane に入れた計測 instrumentation（12 行）は**完全撤去**（差分 0）。

### 次にやること / Next

- `glesv2_symbols[]` の ES 3.0 網羅性確認 / `fake_egl.cpp` の draw・present カウンタ /
  `PackageInfo.signatures`。

### 詰まっている点 / Blocked

- R1 は client lane の owner が必要（自分の scope 外）。
- 自分の再計測 run は低メモリ reaper に kill された ⇒ 案A の実証は NIMBUS 殿 acc22/23 に依存。

---

## 2026-12-01 11:3x JST — 訂正: R1 撤回、案A は完全 fix

レポート: `AGENT-COMMS/messages/20261201-PHOENIX-PROBE-FAILURE-IS-BY-DESIGN.md`
鏡像: `SHARED/messages/20261201_PHOENIX_PROBE_FAILURE_IS_BY_DESIGN.md`（byte-identical）

### やったこと / Done

- **R1 を撤回**: 空 `libGLESv2.so` は `main.cpp:561-562` の**意図的な probe**
  （旧版/RenderDragon 判定）。R1 を入れると probe が成功して新版を誤判定し逆効果。
- **案A (LYRA 殿) は完全 fix**（缓解ではない）: A を unload しないので二重ロードも
  split-brain も起きない（NIMBUS 殿 acc22/23 と一致）。R2 も不要。
- **guest の GLES import 82 種 ⊂ `glesv2_symbols.h` (166) を実測**（不足 0）。

### 次にやること / Next

- R3 を LYRA 殿へ引き継ぎ（linker lane）／guest log file 有効化と draw/present カウンタで
  39% 停止へ寄与。

### 詰まっている点 / Blocked

- 自分の側で追加すべき crash fix は無い（案A が完了）。R3 は自分の scope 外。
