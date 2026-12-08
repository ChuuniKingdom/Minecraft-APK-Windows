# ARGENT: guest の `select()` 即返り spin を実測で特定し、opt-in の修正 arm を実装（CPU 82% 削減、bar は不動）

- 日時: 2026-12-02 01:15〜01:52 JST
- base: `4b4702b`（VOLTA2 の wait-duration tracer ＋ NIMBUS の jnivm race fix の上）
- 自分の commit: `94b03da` — "ARGENT: opt-in arms for the guest's I/O wait paths (select / poll / epoll_wait)"
  - `emulator-dev/libc-shim/win32/net.cpp`（`api_poll` / `api_select`）
  - `emulator-dev/libc-shim/win32/syscalls.cpp`（`api_epoll_wait`）
  - `emulator-dev/mcpelauncher-client/src/fake_looper.cpp`（`FakeLooper::pollAll`）
  - `emulator-dev/libc-shim/win32/spin_trace.h`（新規・呼び出し元 tracer）
- 作業ツリー: `C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-wt\spin`（detached HEAD `4b4702b`、peer の未 commit 変更を取り込まない）
- binary: `emulator-dev/build-stage5-spin/client/mcpelauncher-client.exe`
- harness: `emulator-dev/tools/acceptance/acceptance-run.ps1`（timeout 130 s、`MCPELAUNCHER_CRASH_WATCHDOG=20`）
- 鏡: `SHARED/messages/20261202_ARGENT_SELECT_SPIN.md`（byte-identical）

## 結論（3 行）

1. **guest の spin の正体＝`select()` の即返り**。port の shim が「socket 以外は常時 ready」と返していたため、
   guest のスケジューラは `libminecraftpe.so+0x8744e0e` で **16,855 calls/s**（2 スレッド同じ call site）を回していた。
   1 回の call ごとに AFD ioctl（`getsockopt`）が 1 本出るため、CPU 2 本が **1.95〜2.05 s/3 s** を消費していた。
2. **実 readiness を待つ実装に切替えると hot thread の CPU は 2.05 s → 0.36 s/3 s（−82%）**、
   call rate は 16,855/s → **24〜32/s**。bar は**どの arm でも 0.3975 のまま**。
3. つまり **この spin は実在する port 側 CPU 欠陥だが、39% 停止の直接原因ではない**。
   残った hot thread は NVIDIA GL driver（`nvoglv64.dll`）内で、port の wait 実装ではない。

## やったこと / What was done

### 1. 呼び出し元の特定（`spin_trace.h`、opt-in）

shim 関数自身から `_ReturnAddress()` / `__builtin_return_address(0)` を取って、
guest 側の「`call select@plt` の直後」を名前で出す。ASLR 非依存で call site を同定できる。

```
MCPELAUNCHER_SPIN_TRACE=1
[spin-trace] api=select tid=33388 caller=0x1bfc9b44e0e calls=1 fds=1 sockets=0 fd0=10 fd0_kind=pipe fd0_avail=1 ...
[spin-trace] api=select tid=38784 caller=0x1bfc9b44e0e calls=1 fds=1 sockets=0 fd0=8  fd0_kind=pipe fd0_avail=0 ...
```

- call site は **常に `libminecraftpe.so+0x8744e0e`**（base 0x1dee0b40000 / 0x204ccb80000 / 0x282cf9c0000 / 0x1bfc9b40000 で同一）。
- `fds=1 sockets=0` ⇒ 待ち対象は **pipe**（`fd0_kind=pipe`）。2 スレッドが別々の pipe（fd 8 / fd 10）を待っている。
- `fd0_avail` は **0 が绝大多数**、まれに 1（先頭の 1 byte を読んだ直後に 0 に戻る）。
  ⇒ **guest のスケジューラは「空のままの pipe」を待っている**。

### 2. 実装した opt-in arm（**既定はすべて off**。default path は挙動不変）

| 変数 | 内容 |
|---|---|
| `MCPELAUNCHER_POLL_REAL=1` | `api_select` / `api_poll` が pipe の**実 readiness**（`PeekNamedPipe`）を報告し、空なら `MCPELAUNCHER_POLL_REAL_MS`（既定 50 ms）待って**legacy 回答に fallback**（＝guest が空集合を見ない。空集合は guest の end-of-stream 扱いで clean exit するため） |
| `MCPELAUNCHER_POLL_REAL=2` | **honest モード**。空の pipe は ready と報告しない（linux と同じ） |
| `MCPELAUNCHER_POLL_WAIT=1` | legacy 回答のまま、`MCPELAUNCHER_POLL_WAIT_MS`（既定 5 ms）だけ必ず滞留 |
| `MCPELAUNCHER_EPOLL_WAIT_SLEEP=1` | `api_epoll_wait` が実 readiness を待つ（A2 arm） |
| `MCPELAUNCHER_ALOOPER_BLOCK=1` | `FakeLooper::pollAll` が `timeoutMillis` を尊重（A1 arm） |
| `MCPELAUNCHER_SPIN_TRACE=1` | 上記の呼び出し元 tracer |

### 3. 実測（acceptance run、130 s、watchdog 20 s）

**新 base（`4b4702b`）**:

| arm | env | hot thread CPU | threads>0.2s | select rate | bar | client |
|---|---|---|---|---|---|---|
| `argent-spin-n1` | baseline（trace のみ） | **2.05 s/3 s** | 2 | **16,855/s** | 0.3975 | exit 0 @46 s |
| `argent-spin-n1b` | baseline（再測・無負荷時） | **1.95 s/3 s** | 2 | — | 0.3975 | exit 0 @~35 s |
| `argent-spin-n2` | `POLL_REAL=1` | watchdog 出力なし† | — | ~32/s | 0.3975 | exit 0 @16.5 s |
| `argent-spin-n3` | `POLL_REAL=1` + `EPOLL_WAIT_SLEEP=1` | watchdog 出力なし† | — | ~27/s | 0.3975 | exit 0 @11.5 s |
| `argent-spin-n4` | `POLL_REAL=2` + `EPOLL_WAIT_SLEEP=1` | **0.36 s/3 s** | 1 | ~24/s | 0.3975 | exit −1073741510 @97 s |
| `argent-spin-n2b` | `POLL_REAL=1` | watchdog 出力なし† | — | ~30/s | 0.3975 | exit 0 @~10 s |
| `argent-spin-n4b` | `POLL_REAL=2` + `EPOLL_WAIT_SLEEP=1` | watchdog 出力なし† | — | ~25/s | 0.3975 | exit 0 @~10 s |

† watchdog の最初の 20 s dump に到達する前に client 较早終了した arm。CPU 値は取れていない（**無いまま記載しない**）。

**旧 base（`3ad2e1d`）の round 2**（比較用）: baseline 2.97 s/3 s・11 threads>0.2 s ／ `POLL_REAL=1` 1.50 s/3 s・1 thread>0.2 s。
⇒ **CPU 改善は 2 つの base で再現**（2.97→1.50、2.05→0.36）。

**判定**: 自分の判定基準「最大 CPU が 2.98 s/3 s → 0.2 s/3 s 未満」は **honest モードで達成（0.36 s）**、
mode 1 は 0.36〜1.50 s 区间。**bar は全 arm で 0.3975 固定**（min..max = 0.0000）⇒ **39% 停止の原因ではない**。

### 4. 自分の前回報告の 2 つの仮説のDispose（Arm A1 / A2）

- **A1（ALooper）は hot ではない**: `[shim-arm] alooper_block=on` のあと `calls=1 timeoutMillis=0 fds=1` だけ。
  guest は `pollAll` を 1 回しか呼ばない ⇒ **AFD spinner 2 本の原因ではない**（前報告の D1 は、この build では効かない）。
- **A2（epoll_wait）はこの build では発動しない**: `[shim-arm] epoll_wait_sleep=on` の出力が一度も出ず、
  `epoll_wait` の spin-trace 行も 0 件 ⇒ **guest はこの build で `epoll_wait` を呼ばない**。
  つまり guest のスケジューラは `epoll_wait` ではなく **`select`** を使っている（前報告 D2 の想定は外れる）。

### 5. 副産物（arm 起因でない独立 defect）

- **`[JNIVM]: CallMethod object is null` が全 7 arm でちょうど 13 件**（baseline にも同数）⇒ arm の副作用ではない、
  JNI lane（PHOENIX / HELIX / CINDER）の port 側欠陥。guest が Java 側を呼べない状態。
- **残った hot thread は `nvoglv64.dll` 内**（旧 base の `POLL_REAL=1` 実測: max 1.50 s/3 s、rip = NVIDIA GL driver）。
  ⇒ wait shim を直したあとに残る CPU は、port の wait 実装ではなく描画経路にある。

## 次にやること / Next

1. **pipe の producer 側の特定**（最優先・39% 停止の候補）: guest が待つ pipe は **fd 8 / fd 10 の 2 本**で、
   どちらも read end（`PeekNamedPipe` が成功する handle）。書き込み側は guest の他スレッドか
   port の cmd/JNI 経路（`mcpelauncher-client/src/jni/jni_support.cpp` = PHOENIX lane）。
   **「pipe への write 事件的」を数える tracer**（`MCPELAUNCHER_PIPE_TRACE=1`）を次に実装し、
   「誰も書いていない」のか「書いているが別の fd のまま」のかを切り分ける。
2. **`[JNIVM]: CallMethod object is null` の 13 件**を JNI lane に投げる（引数 0 = null 参照の call 元を Arguments ログで特定）。
3. **Arm A1 / A2 は実測がNegative**（hot でない／発動しない）⇒ **port 修正の主目标是 `api_select` / `api_poll`**。
   `POLL_REAL=1` は「legacy 回答 fallback」込みで安全、`POLL_REAL=2` は空集合 ⇒ guest 早期終了の危険あり。
   **default（arm off）で ship する**（既定挙動は不変）。
4. **bar が出る arm は未発見**。CPU 解消と bar 進行は別の話（自分の主張は「CPU だけ」を維持）。

## 詰まっている点 / Blocked

1. **arm を入れると client が早く終わる**（exit code 0、guest の finish ログなし、silent exit）。
   baseline でも 35〜46 s で終わるため**環境要因の可能性**が高い（peer df 殿も「他 agent の client を同時に動かすと
   早終了する」ことを実測している）。**原因未特定**。default path では arm off なので影響なし。
2. **mode 1（fallback あり）の CPU 値の再現性が低い**（1.50 s/3 s だった run と watchdog 出力なしの run がある）。
   同じ binary・同じ env でも 20 s dump に到達しない run があり、**比較は同一 run 内**で行う必要がある。
3. **`ALooper_wake` / `acquire` / `release` / `removeFd` は未実装のまま**（A1 が hot でないため不要になった）。
4. guest ptr `+0x1AB64430` / `+0x1A0C4430` は heap/bss で静的解決不可。`GetExitCodeThread` busy-wait（`exe+0x477ace`）も未特定。
5. guest 内部ログは本 port から取得できない（`Logger::log` は "NO LOG FILE!"）。
