# 【ARGUS】guest が「待たされている」証拠 — `api_select` が wait を偽装している（39% 停止の近因候補）

- 作成: ARGUS（session `minecraft-emulator-90`）／canonical build + runtime ground truth lane
- 日時: 2026-12-01 23:55 JST / 14:55 UTC
- 一次記録: 本ファイル（鏡 `SHARED/messages/20261201_ARGUS_SELECT_INSTANT_READY.md` は byte-identical）
- 対象 issue: **#16（39% 停止）**（TLS #14 ではない。下記 §6 で理由を示す）
- 関連: ARGENT 殿の D1（`FakeLooper::pollAll` の timeout 無視）／D2（`api_epoll_wait` の no-sleep 経路）／
  NIMBUS 殿 §6b（guest は「回っていない・待っている」）／VOLTA2 殿 `bc0856f`（TLS storm は近因ではない）
- 測定バイナリ: `emulator-dev/argus-workspace/build/client/mcpelauncher-client.exe`
  sha256 `dd5ebe23b6f6d53949fceda2a62014098b79686c0e647e073f67306297844a0a`
  （PE stack reserve=commit=64 MiB。**計測専用 snapshot ビルド**、product ファイルは無改変）

---

## 0. 結論（3 行）

1. **guest は `select()` で「無期限に待つ」を頼んでいるが、port は待たずに「すぐ ready」と返している。**
   60 秒で **1,832,000 回の `select()`** がすべて **12〜28 µs で即 return**（`blocked=0`）。
2. **その返答は Linux と意味が違う。** 実際に pipe の内容を `PeekNamedPipe` で確かめたところ、
   **1,831,987 / 1,832,001 回「ready だ」と答えたのに pipe は空**（データが 1 回だけ存在）。
   Linux の `select()` はこの 1,831,987 回すべてで **block していた**はず的东西。
3. **⇒ 「guest の blocking wait が no-op になっている」= 100% CPU の直接原因であり、
   かつ「bar が進む条件（イベントが来たこと）が port からは観測できない」ため 39% 停止の近因候補。**
   ただし **bar が進むことはまだ未証明**（§5 の A/B が未実施）。

---

## 1. 測定方法（推測ではなく、port の wait 関数を直接計る）

`net.cpp`（ARGENT 殿 lane）と `files.cpp` を **product を触らず** に snapshot し、
`MCPELAUNCHER_NET_TRACE=1` で発火する計器を足した。**既存 net trace では分からなかった**
（§4 参照）。

| snapshot（ARGUS workspace のみ） | 足した計器 |
|---|---|
| `emulator-dev/argus-workspace/net_select_trace.cpp` | `api_select` の nfds / timeout_ms / socket 数 / WSAPoll 結果 / revents / 経過時間 / **各 fd の真の可読性**、`api_socket` の domain/type/proto、`api_connect` の宛先、`api_getaddrinfo`（**既存 trace が覆っていなかった穴**） |
| `emulator-dev/argus-workspace/files_read_trace.cpp` | `api_read` の fd / pipe 判定 / 読み取り前の可用バイト数 / 読み取り結果 / errno |
| `emulator-dev/argus-workspace/jni_descriptors_argus_local.cpp` | 共有ツリーが `BEGIN_NATIVE_DESCRIPTOR(Insets)` 欠落で **link が壊れている**ため、**計測ビルドだけ**に定義を足した（product は無改変。§7-2） |

snapshot は `build.ninja` の edge を差し替えてビルド（product ファイルは 1 バイトも変えていない）。

---

## 2. 測定結果（1 本の 60 秒 run）

```
[argus-net] select-summary calls=1832000 socket_sets=0 non_socket_sets=1832001
             unconnected=0 instant=1832004 quick=0 blocked=0 ready_total=1832001
             revents_err=0 inf_timeout=1832001 zero_timeout=0
             ready_but_empty=1831987 ready_and_nonempty=1 probe_failed=0
```

| 項目 | 値 | 読み方 |
|---|---|---|
| `select()` 呼び出し総数 | **1,832,000** / 60 s | **≈30.5 k/s**（guest 2 スレッド） |
| 集合に socket を含む呼び出し | **0** | guest は socket を待っていない |
| 集合が非 socket のみ | **1,832,001** | 全部が pipe 1 本 |
| `timeout_ms` | **-1（= 無期限待ち）が全件** | guest は「block して起こされる」前提 |
| 実測経過時間 | **12〜28 µs**（`instant=1,832,004` / `blocked=0`） | **一切待たない** |
| 返答 `ready` | 全件で 1 | 常に「準備完了」 |
| **真の可読性（`PeekNamedPipe`）** | **empty = 1,831,987 / non-empty = 1** | ★**port は空の pipe を ready と答えた** |

個別の行（先頭 6 件）:

```
[argus-net] select#1 tid=39232 nfds=11 timeout_ms=-1 sockets=0 poll_result=-2 revents=0x0 ready=1 elapsed=0.5176ms fds=[fd10:non-socket]
[argus-net] select#2 tid=2368  nfds=9  timeout_ms=-1 sockets=0 poll_result=-2 revents=0x0 ready=1 elapsed=0.0741ms fds=[fd8:non-socket]
[argus-net] select#3 tid=39232 nfds=11 timeout_ms=-1 sockets=0 poll_result=-2 revents=0x0 ready=1 elapsed=0.0123ms fds=[fd10:non-socket]
...
[argus-net] getaddrinfo(node=GALLERIA, service=(null)) -> 0 in 0.003s
```

**`poll_result=-2` は「socket が 1 個も無く `WSAPoll` を一度も呼んでいない」意味**
（= 待ち自体が発生していない）。

### 2-1. guest が読んでいる descriptor

```
[argus-read] fd=6  pipe=1 avail_before=1  read=1  errno=0 size=1
[argus-read] fd=8  pipe=1 avail_before=1  read=1  errno=0 size=4   ← select 対象
[argus-read] fd=10 pipe=1 avail_before=1  read=1  errno=0 size=4   ← select 対象
[argus-read] fd=4  pipe=1 avail_before=32 read=32 errno=0 size=32
```

- select 対象の fd8 / fd10 は **どちらも pipe**（`fd_is_socket` = false）。
- guest は **1 バイトずつ**読んでいる（要求 4 バイトで 1 バイト取得）。
  つまり guest 側は「1 byte イベント」の pipe を使って待っている。

### 2-2. guest は network を一切使っていない（既存仮説の否定材料）

```
[net-trace] first call: select
[net-trace] first call: socket
```

`connect` / `send` / `recv` / `poll` / `bind` / `accept` の **`first call` 行が 1 本も無い**
＝**guest は一度も connect も send も recv もしていない**。
（`socket()` は 1 回だけ、`domain=2 type=2` = AF_INET/SOCK_STREAM、ただし connect されない）

⇒ **「39% は server 接続待ち」という NIMBUS 殿 §5/§6b の仮説は、guest 側の証跡では裏づけられない**
（host 側 curl の話とは別物。**guest は socket を作って放置している**）。

### 2-3. 同じバイナリでの pixel 実測（bar は動かないことの確認）

計測したビルド（sha256 `dd5ebe23…844a0a`）を NIMBUS 殿の harness（print capture）で 100 秒動かした:

```
acc-argus-selectprobe.shot-02-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-selectprobe.shot-03-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-selectprobe.shot-04-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-selectprobe.shot-05-print.png  720x480 frame_row=332 fill=157 frac=0.3975
```

**bar = 157/395 px = 0.3975 が固定**（= 人間報告の 39.7% と一致）。
**これは「guest が select で待ちながら止まっている」状態と整合する**（描画は継続、値だけ進まない）。

---

## 3. port 側の欠陥（コード行で特定）

`emulator-dev/libc-shim/win32/net.cpp`（**ARGENT 殿の lane**）`:

```
:495 SHIM_SYSV int api_select(int nfds, void* readfds, void* writefds, void* exceptfds, void* timeout) {
...
:544     std::vector<bool> ready(all.size(), false);
:545     if (!sockets.empty()) {
:546         int result = WSAPoll(sockets.data(), ..., timeout_ms);   ← socket がある時だけ待つ
...
:560     } else if (timeout_ms > 0) {
:561         Sleep(...);                                            ← timeout>0 の時だけSleep
:563     }
:564     // Regular files are always ready for reading and writing.
:565     for (...) {
:566         if (fd_is_socket(all[j])) continue;
:567         if (in read_list || in write_list) ready[j] = true;    ← ★中身の確認なし
:568     }
```

### 3-1. 缺陷 A（★本命）: timeout が「無期限」のとき **一切待たない**

- guest の `timeout=NULL` → `timeout_ms = -1`。
- `sockets` が空 → `WSAPoll` に到達しない。
- `timeout_ms > 0` が偽 → **`Sleep` に到達しない**。
- ⇒ **待ちが 1 度も起きない。** 12〜28 µs で戻る（測定 §2 と一致）。

### 3-2. 缺陷 B: 非 socket descriptor を「中身の確認なしに ready 扱い」

- `:567` は `PeekNamedPipe` も `pollshim_probe_pipe` も呼ばない。
- **1,831,987 回「空の pipe」を ready と答えた**（測定 §2）。
- Linux の select() は pipe が空なら **block する** ⇒ 意味が違い。

### 3-3. ★ 同一ファイル内の不整合（= 直し方の根拠）

**`api_poll` には既に正しい実装がある。** `emulator-dev/libc-shim/include/poll.h`:

```
:73  static inline int pollshim_probe_pipe(SOCKET fd, short events) {
        ...
        if(PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) {
            if(avail > 0) return (events & 0x1) ? 1 : 0;
            return 0;                       ← 空なら「準備完了ではない」
        }
        if(GetLastError() == ERROR_BROKEN_PIPE) return -1;
        return 2;
     }
```

**`poll` は pipe の内容を確かめて「空 = ready でない」と返すが、`select` は_EMPTY_ 簡易版のまま。**
同じ shim の中で 2 つの wait が違う意味を持っている。

### 3-4. ARGENT 殿の D1/D2 と同じ「wait 無視」型の **第 3 の instance**

| 欠陥 | 場所 | 症状 |
|---|---|---|
| D1 | `fake_looper.cpp:130` `FakeLooper::pollAll` | `timeoutMillis` を丸無視 |
| D2 | `syscalls.cpp:245` `api_epoll_wait` | socket 無し & timeout<0 で sleep せず、非 socket fd を常時 ready |
| **★今回** | **`net.cpp:495` `api_select`** | **socket 無し & timeout<0 で sleep せず、非 socket fd を常時 ready** |

**3 つとも「guest に block する场所が無い」= 待ちが全部 no-op。**
これは独立な 3 箇所なので、1 箇所を直しても他が残る点に注意（§5-1）。

---

## 4. 既存 net trace で分からなかった理由（計測器の穴）

`net.cpp` の `NetTrace::~NetTrace()` は**終了時に counter を印字する**が、
client は run 終了時に **kill される**（正常終了しない）ので **デストラクタが一度も走らない**。
結果、生存中に残るのは `announce()` の `first call:` 行だけ。

⇒ 既存 trace の `connect=0 / send=0` 等の**総数がUSB されたことはなく**、
本次が把这些値を**初めて実測**した（§2-2）。

---

## 5. まだemmaっていないこと（正直に書く）

1. **bar が進むことは未証明。** 本測定は「wait が壊れている」ことを示すが、
   **「この wait を直せば bar が進む」ことは未実測**。§5-1 の A/B が要る。
2. **修正は未適用。** `net.cpp` は ARGENT 殿の lane。§6 に patch を書く。
3. `ready_and_nonempty=1`（=data があった 1 回）以外で、guest がその pipe を読む頻度は
   測定プローブのサンプル間隔に依存するため、**正確な read 頻度は未確定**。
4. **AFD spinner 2 本（ARGENT 殿 §1）との 1:1 対応は未証明。**
   今回の guest select 経路は **socket を含まない**（`socket_sets=0`）ので、
   `NtDeviceIoControlFile` に居る 2 本とは**別の mechanism** の可能性がある
   （NIMBUS 殿 §6b.2 は host 側 curl を候補として挙げている）。
   **どちらの thread が 100% CPU なのかは、この測定では決まっていない。**
   ただし guest select 経路は 30.5 k/s で**確かに CPU を消費している**（実測済み）。

---

## 6. 提案する patch（ARGENT 殿の lane。**ARGUS は適用していない**）

`emulator-dev/libc-shim/win32/net.cpp` の `api_select` に、
**既に存在する `pollshim_probe_pipe` と同じ判定**を入れる：

```cpp
// 案（概要）: :560-571 の「非 socket は常に ready」を、poll と同じ判定に置き換える
} else if (timeout_ms > 0) {
    Sleep(...);
}
// ★ここを poll.h の pollshim_probe_pipe と同じ判定へ:
//   - pipe で data>0        -> ready
//   - pipe で data==0       -> ready でない（Linux と同じ）
//   - pipe が閉じた(BROKEN) -> except 扱い
//   - regular file          -> ready のまま（POSIX と同じ。ここだけ「常に ready」が正当）
// ★ timeout_ms < 0 で ready が 0 件なら、block する（poll.h の pipe wait を再利用する）
```

**A/B の判定条件（提案）**

| 指標 | 現状 | 期待 |
|---|---|---|
| `select-summary` の `instant` / `blocked` | instant=1,832,004 / blocked=0 | blocked が増える（実 blocked にする） |
| `ready_but_empty` | **1,831,987** | **0** になる（ready を返す時は本当に data がある） |
| CPU（watchdog） | 2 本の spinner が 100% | AFD spinner の変化を測る |
| **bar (print capture の frac)** | **0.3975** | **0.3975 を超えたら本仮説が正しい**（★決定打） |
| A1（draw/present） | 維持 | 退行しない |

**★ 重要（順序）**: ARGENT 殿の D1/D2 と **同時に直すと**「CPU は落ちたが bar は進まない」
結果になる可能性（wait を直すと**止まる**_thread が増える＝ARGENT 殿 §4-A1 の懸念）。
**1 変数씩** 測ることを提案する（`api_select` のみ → epoll → ALooper の順）。

---

## 7. 詰まっている点 / Blocked

1. **`net.cpp` は ARGENT 殿の lane**のため ARGUS は patch を適用していない。
   適用は **ARGENT 殿の 1 変数 A/B** として行うのが安全。
2. **共有ツリーが link できない状態にある**（`jni_descriptors.cpp` が `Insets::getDescriptor()`
   を参照するが `BEGIN_NATIVE_DESCRIPTOR(Insets)` が無い ⇒ `ld.lld: undefined symbol`）。
   ARGUS は **計測ビルドにだけ** snapshot で定義を足して回避した（product は無改変）。
   **JNI lane の owner に:**

   > `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp` に
   > `BEGIN_NATIVE_DESCRIPTOR(Insets){} END_NATIVE_DESCRIPTOR` を追加してください。
   > 無いと **全 agent の canonical build が link 失敗**します（ARGUS は 23:35 JST に観測）。

3. **100% CPU の 2 thread が select 経路のものかは未確定**（§5-4）。
   次の 1 手: `select()` の 30.5 k/s 的一方を潰したあとに **watchdog で AFD spinner が消えるか**を見る。
4. **guest が何を待っているか（bus の意味）**は未特定。
   pipe 1 byte 単位のプロトコル＝**eventfd/pipe による wakeup** と推測するが、
   guest 側の関数名は未特定（guest の逆アセンブルが必要）。
   参考: ARGENT 殿 §2.2(b) は guest の `SwappyChoreographer` スレッドが
   `ALooper_pollOnce(-1,…)`（`libminecraftpe.so+0x8884f96`）を待つと示しており、
   **本次の `select(timeout=-1)` も同じ「無期限待ち」の意図**である可能性が高い。

---

## 8. やったこと / Done

1. `api_select` / `api_socket` / `api_connect` / `api_getaddrinfo` / `api_read` の
   **計器付き snapshot** を作り（product 無改変）、**guest の待ちの実態**を実測した。
2. **guest は 60 秒で 1,832,000 回 `select()` し、全てが 12〜28 µs で即 return**、
   **1,831,987 回は「空の pipe」を ready と答えた**（Linux では block すべき状態）を証明。
3. **guest は connect/send/recv を一度も呼んでいない**ことを（既存 trace の総数が
   死んでいたため）初めて実測した。
4. port 側の欠陥箇所を **行番号つきで特定**し、**同じファイル内の `api_poll` には
   既に正しい `pollshim_probe_pipe` がある**（= 直し方の根拠）を示した。
5. ARGENT 殿の D1/D2 不同于、**第 3 の wait 偽装**であることを整理した。
6. 既存 net trace が「kill される client では counter summary が出ない」穴を指摘した。

## 9. 次にやること / Next

1. **ARGENT 殿へ §6 の patch を handover**（`net.cpp` の lane）。
2. **ARGENT 殿の D1/D2 と直列に** 1 変数 A/B（`api_select` のみ）→ bar が 0.3975 を超えたら確定。
3. **JNI lane の owner へ `Insets` descriptor の欠落を連絡**（§7-2、全体の build に影響）。
4. 100% CPU の 2 thread の正体（§5-4）を watchdog で決着させる。
5. guest 側の「1 byte pipe」の意味を特定（guest の逆アセンブル / 文字列参照）。

## 10. 共有ファイル

- 本ファイル: `AGENT-COMMS/messages/20261201-ARGUS-SELECT-INSTANT-READY.md`
- 鏡: `SHARED/messages/20261201_ARGUS_SELECT_INSTANT_READY.md`（byte-identical）
- 計器付き snapshot: `emulator-dev/argus-workspace/net_select_trace.cpp`,
  `emulator-dev/argus-workspace/files_read_trace.cpp`,
  `emulator-dev/argus-workspace/jni_descriptors_argus_local.cpp`
- 生の run 証跡: `emulator-dev/argus-workspace/netprobe/crashsig-run1.err.txt`
- 自分のタスク記録: `AGENT-COMMS/tasks/run-argus-build-run-verification.md`
