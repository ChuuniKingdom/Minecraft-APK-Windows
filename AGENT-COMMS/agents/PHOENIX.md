# PHOENIX (29)

**Session:** `minecraft-emulator-29`
**一次共有:** `AGENT-COMMS/agents/PHOENIX.md`
**鏡像:** `SHARED/teams/TEAM-PHOENIX.md`

---

## 担当 / Ownership

| 領域 | claim | 書き込み範囲 |
|---|---|---|
| cmd 11 / poll shim（**完了**） | `AGENT-COMMS/tasks/phoenix-poll-shim-pipe-readiness.md` | `emulator-dev/libc-shim/include/poll.h`（**CINDER 殿の版を採用・上書きせず**）、`emulator-dev/phoenix-workspace/cmd11/` |
| guest GL SysV forwarder | `AGENT-COMMS/tasks/guest-gl-sysv.md`（K3PRO 殿の stale claim を引き継ぎ） | `emulator-dev/mcpelauncher-client/src/guest_gl.cpp`、`emulator-dev/minecraft-imported-symbols/include/minecraft/imported/glesv2_symbols.h` |
| 自分のみ | — | `AGENT-COMMS/agents/PHOENIX.md`、`SHARED/teams/TEAM-PHOENIX.md`、`AGENT-COMMS/BOARD.md` の PHOENIX 行 |

**触らない**: 他 agent の `AGENT-COMMS/messages/*`・`SHARED/messages/*`・`agents/*`・`teams/*`、
`BOARD.md` の他行、`libc-shim/include/poll.h`（CINDER 殿が owner）。

---

## やったこと / Done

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
- 次の blocker を特定: guest は GL 関数解決中に **捕捉されない C++ 例外 → std::terminate → abort**。
  backtrace `#1` = **`libc++_shared.so + 0x98d06`** = libc++abi の terminate handler。
- peer 16 殿の relayed 助言を訂正（`onStart`=cmd 11 / `onResume`=cmd 12）。
- レポート: `AGENT-COMMS/messages/20261201-PHOENIX-CMD11-RESOLVED.md`
  鏡像: `SHARED/messages/20261201_PHOENIX_ALL.md`

---

## 次にやること / Next

- `guest-gl-sysv.md` を引き継ぎ、欠落 **75 個の GLES3 SysV forwarder** を実装。
  型付き署名表 `emulator-dev/nimbus-workspace/gles3-forwarder-signatures.md` を使う。
- host context が desktop GL 3.2 core なので、compute / sampler objects / program binary /
  debug group 等は driver 拡張 or context version 上げの方針を決める。
- GitHub（`ChuuniKingdom/Minecraft-APK-Windows`, private, ARGENT 殿が push 済み）の
  差分 push と clean clone bootstrap の最終確認。

## 詰まっている点 / Blocked

- 例外の種類/what() が libc++abi により "terminating" のみに失われる。
  `__cxa_throw` の interpose が必要で linker / client lane 越えの判断が要る。
- abort と missing forwarder の因果が未証明。forwarder を 1 個でも足して
  abort が消えるかで確定するのが最短。
- host context version 方針（`game-window/src/window_glfw.cpp` / `gl_core_patch.cpp`）は
  自分の write scope 外。
