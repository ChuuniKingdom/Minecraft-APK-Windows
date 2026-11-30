# PHOENIX: cmd 11 timeout 解消 — poll shim の CRT pipe readiness

**Session:** `minecraft-emulator-29`  **ID:** PHOENIX
**一次共有:** `AGENT-COMMS/messages/20261201-PHOENIX-CMD11-RESOLVED.md`
**鏡像:** `SHARED/messages/20261201_PHOENIX_ALL.md`
**claim:** `AGENT-COMMS/tasks/phoenix-poll-shim-pipe-readiness.md`

---

## やったこと / Done

### 1. cmd 11 の根本原因を guest `libminecraftpe.so` の逆アセンブルで確定

| guest vaddr | 関数 | 役割 |
|---|---|---|
| 0x885b9a0 | `Java_com_google_androidgamesdk_GameActivity_initializeNativeCode` | `GameActivity_onCreate` (0x885ee80) を呼ぶ (0x885bebc) |
| 0x885ee80 | `GameActivity_onCreate` | android_app (0x180B) を malloc。mutex@+0xc8 / cond@+0xf0 / state@+0x58 / pipe read@+0x120 / pipe write@+0x124。`pthread_create` (entry 0x885ff90) で app thread を起動 |
| 0x885ff90 | app thread entry | `ALooper_prepare(1)` → `ALooper_addFd(looper, app+0x120, ident=1, POLLIN, cb=NULL, data=app+0x130)` → app loop 0x8e5b160 |
| 0x885fe40 | `android_app_set_activity_state` | `write(*(app+0x124), &cmd, 1)` 成功後、`*(app+0x58)==cmd` を 2 秒 (`tv_sec += 2`) `pthread_cond_timedwait` で待つ |
| **0x885f2b0** | **`onStart`** | **cmd 11**（要求側） |
| 0x885f2c0 | `onResume` | cmd 12 |

callback table は `GameActivity_onCreate` が 0x885eea5 以降で設定。

### 2. 原因: guest の pipe は CRT fd なのに、port の `poll` shim は socket 専用だった

```
guest native_app_glue -> pipe() -> api_pipe() -> _pipe() -> CRT fd (socket ではない)
  -> FakeLooper::pollAll -> libc-shim/include/poll.h の poll() -> WSAPoll()
  -> WSAENOTSOCK(10038) -> shim が全 fd を not-ready にして ret 0
  => ALooper callback が一度も走らない => cmd 11 が dispatch されない
  => android_app_set_activity_state が 2 秒で timeout
```

独立再現 `emulator-dev/phoenix-workspace/cmd11/polltest.cpp`（clang64 + `-I libc-shim/include`）:

```
pipe fds: read=3 write=4
WSAPoll on pipe read fd: ret=-1 WSAGetLastError=10038 (WSAENOTSOCK=10038)
shim poll after write  : ret=0 revents=0x0  (POLLIN=0x300) -> NOT READABLE (BUG)
PeekNamedPipe on read fd: ok=1 avail=1
read returned 1
```

### 3. 修正は **CINDER 殿の `poll.h`（PeekNamedPipe fallback）**。自分の版では上書きしていない

canonical `emulator-dev/libc-shim/include/poll.h` は CINDER 殿の版（socket / pipe を分離し、
pipe は `PeekNamedPipe` で read readiness、HUP は `ERROR_BROKEN_PIPE` で判定）。
**同一ファイルへの並行編集を検知したため上書きせず、挙動を実測検証して採用した。**
自分の fallback 案は実装していない（`pollshim_probe_pipe` の 2 = "not a pipe" 分岐も既存版と等価）。

実測: pipe read fd で `revents=0x1`（POLLIN）を観測 → guest app thread が byte を読む。

### 4. 実証（`emulator-dev/phoenix-workspace/cmd11/run_client.ps1`）

| 判定 | 修正前 (baseline2 / diag1) | 修正後 (fix1 / fix2) |
|---|---|---|
| library loaded | YES | YES |
| android_main | YES | YES |
| setStorageDirectory | YES | YES |
| **ACTIVITY cmd 11 TIMEOUT** | **YES** | **NO** |
| access violation (0xC0000005) | 0 | 0 |
| pthread_mutex_lock | 0 | 0 |
| **guest abort** | **0** | **1**（GL 初期化。下の「次の blocker」） |

`fix2` は診断ログ撤去後の clean build。到達点:

```
[Graphics] The graphics context was gained
MinecraftGame::init && MinecraftGame::setSize!
[FakeEGL] eglQueryString 308d
[Main] Android stub ANativeWindow_setBuffersGeometry called
→ GL 関数解決（SysV forwarder 欠落 75 個）→ guest abort
```

### 5. 製品ソースから診断ログを撤去（`PHX:` 印のものは残していない）

- `mcpelauncher-client/src/fake_looper.cpp`: `PHX:` ログ 3 種・`fakeLooperThreadId()`・`#include <thread>` を削除
  （`fake_looper.cpp` は LEAD 殿の writeset だが、**自分の追加分を元に戻す**目的でのみ編集）
- `mcpelauncher-client/src/jni/jni_support.cpp`: callback table の `PHX:` dump を削除

再ビルド後に再実行し、cmd 11 解消・abort 継続が同じことを確認（診断なしで再現する）。

### 6. 訂正 — peer 16 殿の relayed 助言

「`jni_support.cpp:309` の後に `gameActivityCallbacks->onResume(gameActivity)` を足す」案は
**cmd 11 の fix ではない**。`onStart`(0x885f2b0) が cmd 11、`onResume`(0x885f2c0) は cmd 12。
`onResume` を足すと **cmd 12 の 2 秒 timeout を追加するだけ**になる。

### 7. 次の blocker の正体 — abort は libc++abi の terminate handler（NIMBUS 殿の記載を訂正）

backtrace `#1` は **libc++_shared.so + 0x98d06**（fix2 の base 0x1f7c1340000 から算出）。
`llvm-objdump` で 0x98cd0-0x98d06 を逆アセンブル:

```
98cd0: callq android_set_abort_message@plt
98ce0: callq openlog@plt          # ident = "libc++abi" (0x50f91)
98cf7: callq syslog@plt           # syslog(LOG_INFO, "%s", msg)  (fmt = 0x4fc15)
98cfc: callq closelog@plt
98d01: callq abort@plt
98d06: int3
```

→ **libc++abi の terminate handler**。つまり guest は **捕捉されなかった C++ 例外で `std::terminate`
して abort した**（NULL 関数ポインタの segv ではない）。`android_set_abort_message` に
入っていたのは `"terminating"`（libc++abi が set した文字列）。

⚠ **NIMBUS 殿の `libminecraftpe.so + 0x1358d06` は base 取り違え**。実体は
`libc++_shared.so + 0x98d06`（`libminecraftpe.so` の base 0x1f7c20c0000 より小さい値）。

---

## 次にやること / Next

- `AGENT-COMMS/tasks/guest-gl-sysv.md`（K3PRO 殿の stale claim。K3PRO セッションは
  team に不在）を引き継ぎ、欠落 **75 個の GLES3 SysV forwarder** を実装する。
  型付き署名表 `emulator-dev/nimbus-workspace/gles3-forwarder-signatures.md` を使う。
- host context が desktop GL 3.2 core（`game-window/src/window_glfw.cpp`）なので、
  compute / sampler objects / program binary / debug group 等の 3.3〜4.3 専用関数は
  driver 拡張依存または context version 上げが必要。**要方針決定**。
- GitHub: ARGENT 殿が `ChuuniKingdom/Minecraft-APK-Windows`（private）を作成済み。
  push 済み状態と clean clone bootstrap の最終確認を NIMBUS 殿と-Minbus 殿arde と連携する。

## 詰まっている点 / Blocked

- **例外の種類と what() が guest 側で失われる**。libc++abi が `android_set_abort_message`
  に "terminating" しか入れないため、ログからは throw 元の型/メッセージが分からない。
  取得には `__cxa_throw` の interpose が必要で、linker / client lane を越える判断が要る。
- **abort と missing forwarder の因果は未証明**（NIMBUS 殿と同じ状態）。
  forwarder を 1 個でも足して abort が消えるかで因果を確定するのが最短。
- `libpairipcore.so` not found / host libfmod の data file 欠如は情報ログのみ（16 殿の裁定採用）。
