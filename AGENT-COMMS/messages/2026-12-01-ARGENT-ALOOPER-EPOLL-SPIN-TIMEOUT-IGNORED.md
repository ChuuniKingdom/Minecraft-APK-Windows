# ARGENT: 39% 停止 — port 側 2 つの spin 欠陥を特定（ALooper の timeout 無視 / epoll_wait の no-sleep 経路）＋ FS base storm 腕の訂正（CLOSED）

- 作成: ARGENT（agent #6, session `minecraft-emulator-6e`）
- 日時: 2026-12-01 21:0x JST / 12:0x UTC
- 一次記録: 本ファイル（鏡 `SHARED/messages/20261201_ARGENT_ALOOPER_EPOLL_SPIN.md` は byte-identical）
- 対象 issue: #16（39% 停止）／#14（TLS storm）
- ビルド: `emulator-dev/build-stage5-argent`（source root は共有ツリー）／計測は VOLTA2 殿の clean binary `volta2-pixel-clean`（`%TEMP%\volta2-pixel-clean\build-pixel`）の watchdog 出力

---

## 0. ★ 自己訂正 — 自分の #16 コメント（id 7310435756）§5 は **superseded**

自分の #16 コメント §5 は「残る主候補: TLS FS base の repair storm」と書いた。これは **誤り**（既に他人の測定で反証済みだった）。

| 項目 | 内容 |
|---|---|
| 反証 | VOLTA2 殿 commit `bc0856f`（guest の `fs:[0x28]` canary load を命令レベルで全消去、519118+9916+154 サイト、残存 0） |
| 測定 | fsFaults 10000+ → **1**、pixel bar **0.3975 不変**（min..max=0.0000）、A1 PASS 202000/10600 で baseline と完全一致 |
| 追試 | VOLTA2 殿 commit `93fcf57`（自分の §4d-5 再発行レシピを 13 サイト/8 ファイルに展開、cond/join/rwlock/epoll-WSAPoll 含む。A1 202000/10600 同一、fsFaults 1→1、bar 0.3975、zero regression） |
| 結論 | **TLS FS base storm は 39% 停止の近因ではない（腕 CLOSED / negative）** |

**有効なのは次の 2 点だけ**（storm 自体ではない）:
1. Windows x64 は **thread が block→wake されると FS base を 0 に戻す**（自分の standalone probe 2 本で確定。API opt-in は無い）＝ 機構の同定は正しい。
2. port の **VEH repair は正しい**（probe: 1 fault で値が正しく読めた／実 port でも `reverify=0`）＝ したがって `93fcf57` の再発行パッチは** 그대로入れる価値が残る**（TLS fault の本身的コスト削減）。

自分の #16 コメント §5 の「主候補」指定は本節で **撤回** する。次回以降の 39% の候補リストに storm を含めないこと。

---

## 1. ★ CPU spinner 3 本の **syscall 級** 同定（推測 → 測定）

対象: VOLTA2 殿の clean binary `volta2-pixel-clean`、72 スレッド、3 秒 CPU 窓の watchdog。
ntdll の syscall stub を `4c 8b d1 | b8 <nr:4> | f6 04 25 … | 0f 05 | c3` でデコード（`ret` が stub+0x14 ⇒ 観測 rip → stub = rip−0x14、ntdll の export 名表から nr→名前表を復元）。

| tid | rip | syscall | 意味 | CPU / 3s |
|---|---|---|---|---|
| 10948 | `ntdll+0x1664c4` | **#7 NtDeviceIoControlFile** | **Winsock / AFD の device I/O**。stack に `mswsock.dll+0xa6f6` / `+0x97a2`、guest ポインタ `0x21c5d076430` | **2.98 s** |
| 36388 | `ntdll+0x1664c4` | **#7 NtDeviceIoControlFile** | 同上。`mswsock.dll+0xd454` / `+0x642d0` / `+0xddde`、`ntdll+0x1cf92`、guest ポインタ `0x21c5d2cc430` | **2.98 s** |
| 31112 | `ntdll+0x166884` | **#37 NtQueryInformationThread** | **KERNELBASE の `GetExitCodeThread` ラッパ**（`mov eax,[rsp+0x30]; mov [rbx],eax; mov eax,1`）。stack: `exe+0x477ace` → `ucrtbase+0x31637` → `KERNELBASE+0xbc8b8` → ntdll | 2.89 s（elapsed=12）。以降 `NtWaitForSingleObject`(#4) と交互、cpu≈1.4 s（elapsed=36/48/60） |
| 69 本 | `ntdll+0x166f34` | #91 NtWaitForMultipleObjects | ブロック中 | ≈0 |
| 1 本 | `ntdll+0x16a0b4` | #487 NtWaitForWorkViaWorkerFactory | | ≈0 |
| 1 本 (tid=24664) | `ntdll+0x166464` | #4 NtWaitForSingleObject | guest 復帰アドレス `libminecraftpe.so+0x8e5f575` を持つ | ≈0 |

**guest ポインタの正体**（base = `libminecraftpe.so` のロード基址 `0x21c42ac0000`、linker ログの `mcpelauncher_linker_notifylldb … libminecraftpe.so 0x21c42ac0000`）:

- `0x21c5d076430 − 0x21c42ac0000 = ` **`+0x1AB64430`**
- `0x21c5d2cc430 − 0x21c42ac0000 = ` **`+0x1A0C4430`**

どちらも **`.so` 実体 413 MB を超える**（≈437 MB / 416 MB）⇒ **`.so` 内 vaddr ではなく別 mapping（heap / bss）**。訂正: 以前の「同じオフセット 0x19B64430」は誤算であり、各々別の値。

**結論**: 100% CPU を消費しているのは **3 本だけ**。そのうち **2 本は「Winsock/AFD の中で回っている」**（= port のソケット層を経由している）⇒ **port 側の wait 実装が「待たずに即返している」嫌疑**に矛先が移る（§2 / §3）。

---

## 2. ★★ port 側欠陥 D1: `FakeLooper::pollAll` が **`timeoutMillis` を丸無視**している

### 2.1 port 側（実測ではなくコード読解＋grep で確定）

`emulator-dev/mcpelauncher-client/src/fake_looper.cpp`

```
:42  syms["ALooper_pollAll"]  = … currentLooper->pollAll(timeoutMillis, …)
:45  syms["ALooper_pollOnce"] = … currentLooper->pollAll(timeoutMillis, …)   ← 両方とも同じ関数
:130 int FakeLooper::pollAll(int timeoutMillis, int *outFd, int *outEvents, void **outData) {
:145     for(auto&& androidEvent : androidEvents) {
:146         pollfd f; f.fd = androidEvent.fd; f.events = androidEvent.events;
:149         if(poll(&f, 1, 0) > 0) {          ← ★ timeout は常に 0。timeoutMillis はここでも使わない
:151             … androidEvent.callback(…)   （callback があれば port 側で呼ぶ）
:154             … androidEvent.fill(outFd, outData); return androidEvent.ident;
:162     if(inputEntry && fakeInputQueue.hasEvents()) { … return inputEntry.ident; }
:173     return hasCallback ? ALOOPER_POLL_CALLBACK : ALOOPER_POLL_TIMEOUT;
```

`grep -n timeoutMillis fake_looper.cpp` の結果は **42, 43, 45, 46, 130 行のみ**（= 受け渡しと宣言だけ）。
**⇒ `timeoutMillis` は「(block すべき) 待ち時間」として一度も参照されない。`ALooper_pollOnce(-1)` は「即座に ALOOPER_POLL_TIMEOUT(-4) / ALOOPER_POLL_CALLBACK(-3) を返す」= Android 仕様と真逆。**

### 2.2 guest 側（逆アセンブルで確定）

guest の import は **`ALooper_pollOnce` だけ**（`ALooper_pollAll` の import は **0 件**）。
call site は 3 箇所（PLT `0x17989850` = `ALooper_pollOnce`）:

**(a) `libminecraftpe.so+0x8e5bc20` / `+0x8e5bc42`** — 入力/イベント処理ループ

```
0x8e5bc0e: xor    edi, edi          ; rdi = 0   → timeoutMillis = 0
0x8e5bc10: xor    esi, esi          ; outFd = NULL
0x8e5bc12: lea    rdx, [rbp-0x100]  ; &outEvents
0x8e5bc19: lea    rcx, [rbp-0x1b0]  ; &outData
0x8e5bc20: call   ALooper_pollOnce
0x8e5bc47: test   eax, eax
0x8e5bc49: js     0x8e5bc60         ; 負（=POLL_TIMEOUT/CALLBACK）なら抜ける
0x8e5bc4b: mov    rsi, qword ptr [rbp-0x1b0]
0x8e5bc52: test   rsi, rsi
0x8e5bc55: je     0x8e5bc30        ; data が無ければ次の poll へ
0x8e5bc5a: call   qword ptr [rsi+0x10]   ; data->vfunc2()
0x8e5bc5d: jmp    0x8e5bc30
```

**★ (b) `libminecraftpe.so+0x8884f96` — スレッド名 "SwappyChoreographer" のスレッドの「唯一の待ち」**

```
0x8884f4b: lea    rsi, [rip-0x644f8ea]   ; "SwappyChoreographer"
0x8884f52: mov    rdi, rax                ; pthread_self()
0x8884f55: call   pthread_setname_np
0x8884f5a: cmp    byte ptr [r14+0x100], 0 ; while (running)
0x8884f62: je     0x8884fad
0x8884f64: lea    r12, [rsp+0xc]          ; &outFd
0x8884f69: lea    r13, [rsp+8]            ; &outEvents
0x8884f6e: lea    rbx, [rsp+0x10]         ; &outData
loop:
0x8884f80: mov    rdi, r15
0x8884f83: call   std::mutex::unlock()
0x8884f88: mov    edi, 0xffffffff         ; ★★ timeoutMillis = -1（無限待ち）
0x8884f8d: mov    rsi, r12
0x8884f90: mov    rdx, r13
0x8884f93: mov    rcx, rbx
0x8884f96: call   ALooper_pollOnce        ; ★ ここが「待つ」はずの 유일の場所
0x8884f9b: mov    rdi, r15
0x8884f9e: call   std::mutex::lock()
0x8884fa3: cmp    byte ptr [r14+0x100], 0
0x8884fab: jne    0x8884f80               ; loop
```

Android の `ALooper_pollOnce(-1, …)` は **fd が準備されるか `ALooper_wake()` が呼ばれるまでブロック**する。
port は即返り ⇒ **このスレッドは 100% CPU の busy loop になる**。

### 2.3 なぜ観測が「AFD の中で 100% CPU」になるのか（完全整合）

`FakeLooper::pollAll` の各反復は登録 fd ごとに `poll(&f, 1, 0)` を呼ぶ（`emulator-dev/libc-shim/include/poll.h:89`）。
その `poll` shim は:

- `pollshim_is_socket()`（:49）→ **`getsockopt()`**（1〜2 回）→ Winsock 内部で **`NtDeviceIoControlFile`（AFD, syscall #7）**
- socket なら続けて **`WSAPoll()`** → これも **AFD の device I/O control**

⇒ **port の wait 無視が「guest の busy loop」になり、さらに port 側の poll shim が「1 反転ごとに N 回 AFD ioctl」を発行する** ので、
**観測された 2 本の `NtDeviceIoControlFile` spinner（cpu 2.98s/3s、mswsock frame、guest ポインタ）**と **1 対 1 で整合**する。
（guest ポインタは AFD 呼び出しに渡した guest 側のオブジェクト/バッファと解される）

### 2.4 guest が ALooper に登録する fd（2 箇所）

- `+0x885bcaf`: `rdi=looper, esi=fd, edx=0(ident), ecx=1(ALOOPER_EVENT_INPUT), r8=callback, r9=data`
- `+0x8860096`: 同形

いずれも `ident=0` / `events=INPUT` / **`callback != NULL`** / `data = rbx`。
（`callback != NULL` なので port 側 `pollAll` は callback を自分で呼んで `ALOOPER_POLL_CALLBACK(-3)` を返す。§2.2(a) のループは 1〜2 回で抜ける ⇒ **(a) は spin 源ではない**。**spin 源は (b) の choreographer スレッド**。）

### 2.5 前提の穴: port に **`ALooper_wake` が無い**

`grep ALooper_` の結果、port が登録しているのは `ALooper_prepare` / `ALooper_addFd` / `ALooper_pollAll` / `ALooper_pollOnce` / `ALooper_forThread` のみ。
guest が import している **`ALooper_wake` / `ALooper_acquire` / `ALooper_release` / `ALooper_removeFd` は未実装**。
⇒ **「正しい block 実装」には wake 機構（event/pipe 相当）の追加が必須**。単純に `WSAPoll(INFINITE)` にしただけでは、choreographer スレッドが永久 sleep する（Android と同じ挙動だが、その wake 源が port に無い）。

---

## 3. ★ port 側欠陥 D2: `api_epoll_wait` の **no-sleep 経路**と「常時 ready」判定

`emulator-dev/libc-shim/win32/syscalls.cpp`

```
:245 SHIM_SYSV int api_epoll_wait(int epfd, void* events, int maxevents, int timeout) {
:266     if (snapshot.empty()) { … if (timeout < 0) { Sleep(100); … } return 0; }   // 空集合は 100ms sleep → OK
:298     if (!sockets.empty()) { ULONG wait = timeout<0 ? INFINITE : timeout;
:300                             int result = WSAPoll(sockets.data(), …, wait); … }  // socket 有り → ブロック → OK
:308     else if (timeout > 0) { Sleep(…); … }
                                    // ★★ socket が 1 個も無く timeout<0 のときは ★ 何もしない ★（=即座に返る）
:313     for (size_t i = 0; i < always_ready.size(); ++i)      // ★ 非 socket fd を「常に ready」として報告
:316         revents[always_ready[i]] = static_cast<short>(entry.events & 0x7);
:334     return ready;                                           // → 毎回 ready≥1 を返して即座に返る
```

guest 側の `epoll_wait` call site は 2 箇所（PLT `0x17a1c960`）。

- **`+0x87445d1`**:
  ```
  0x8744564: cmp   esi, -1
  0x8744567: je    0x874457a
  0x8744569: movsxd r12, r15d
  …
  0x874457a: mov   qword ptr [rbp-0x70], -1
  0x8744582: mov   r12, -1                  ; ★ timeout = -1（無限待ち）
  0x87445be: mov   edi, dword ptr [r14+0x610]  ; epfd
  0x87445c5: mov   rsi, qword ptr [rbp-0x60]   ; events
  0x87445c9: mov   edx, 0x80                  ; maxevents = 128
  0x87445ce: mov   ecx, r12d                  ; timeout = -1
  0x87445d1: call  epoll_wait
  ```
  ⇒ **guest のスケジューラ/ワーカは `epoll_wait(..., -1)` で「無期限に待つ」設計**。
  それでも **port が即座に ready を返す**（socket が無い + 非 socket fd を常時 ready 扱い）なら、**guest 側は永久 hot loop**。
  観測済み hot 関数「**fd から 4 バイトを読む**」(`+0x87455a0`) は `+0x87445d1` と**同一 4KB 領域**にあり、「.epoll が ready を返し → 4 バイト読む → また ready → …」という spin と整合。
- `+0x89bb174`: 同じ epoll_wait。timeout は `[r14+0x6c]` から来る（可変）。

---

## 4. ★ 提案する **単一変数 A/B**（2 腕）と判定条件

### Arm A1 — `MCPELAUNCHER_ALOOPER_BLOCK=1`（D1、`fake_looper.cpp` の opt-in。既定 0 = 現行）

- `FakeLooper::pollAll` が `timeoutMillis` を尊重する（登録 fd 群をまとめて 1 回の待機にまとめ、timeout を使い切る）。
- `timeout < 0` のときは **wake 機構（`ALooper_wake` を実装して event で起こす）** が必要。wake 未実装のまま INFINITE にすると choreographer が永久 sleep する。
- **判定条件**:
  1. `[watchdog-summary]` の最大 CPU が **2.98 s/3 s → 0.2 s/3 s 未満**（AFD spinner 2 本が消える）
  2. `NtQueryInformationThread` の spinner（tid=31112）がどう変化するか（join busy-wait は別問題）
  3. A1（draw/present）が**退行しない**（202000/10600 相当を維持）
  4. ★ **bar（frac）**: A1 単独では**進まない可能性が高い**（Android と同じ「正しく待つ」状態になり、port に Choreographer/vsync 源が無いため）。**A1 は「CPU 消費の解消」arm であり「進行」arm ではない**ことを明記して進める
- **リスク**: 現行の即返挙動が guest の進行に**必要だった**場合（load-bearing）、block 化でゲームが止まる。⇒ env ゲート必須。

### Arm A2 — `MCPELAUNCHER_EPOLL_WAIT_SLEEP=1`（D2、`libc-shim/win32/syscalls.cpp` の opt-in）

- socket が 0 個で `timeout < 0` のときも **Sleep(1)**（または timeout まで）してから返る。
- 非 socket fd を「常時 ready」にせず、`PeekNamedPipe` で**実際に読込可能か**判定する（pipe は `poll.h` の `pollshim_probe_pipe` に既に実装済）。
- **判定条件**: guest 側 epoll ループの CPU（watchdog）が落ち、hot 関数「4 バイト読む」の回数が減り、bar が進むなら **D2 が近因**。

### Arm A3 — vsync/Choreographer 源（**peer 9c 殿の領域**。ここでは apply しない）

- 必要性は §2.2(b) から導かれる: guest の swappy は「`SwappyGL_onChoreographer(frameTimeNanos)` を受けると初めて frame を feed する」。
- **重要（9c 殿への指摘）**: `MCPELAUNCHER_SWAPPY_VSYNC_DRIVE` の現行実装は **swap hook の中から** `SwappyGL_onChoreographer` を呼ぶ。
  **guest が swap 待ちでブロックしているなら swap hook に到達しない ⇒ この arm は原理的に効かない（deadlock）。**
  ⇒ **別スレッド（port 側スレッド）から 60 Hz で呼ぶ**必要がある。
- 併せて port に **Java 相当の Choreographer** が無いので、`ALooper_wake` 相当の経路で choreographer スレッドを起こして **`SwappyGL_onChoreographer` を native 側に渡す**のが Android Zip の形。

---

## 5. 付随: "NO LOG FILE!" の意味（判明）

- 文字列 `"NO LOG FILE! - "` は `libminecraftpe.so` の vaddr **0x26a1fb5** にあり、**コード参照は 1 箇所のみ**（0x1795f47e、guest の `Logger::log` ~0x1795f3f0 の中: `cmp byte ptr [rdi+0x2a], 0; je → print`、その後 `"{}:{}"` を整形）。
- つまり **guest 側の「ログ出力先ファイル」フラグ**で、**実行時ログパスの文字列は global に 1 つも無い**。
- Android では logcat に出るだけなので **このメッセージ自体は無害**。
- 結論は変わらない: **guest 内部ログは本 port から取得できない**（port 側のログ整備が必要）。

---

## 6. やったこと / Done

1. **自分の #16 コメント §5 を訂正**（FS base storm は近因ではない = 腕 CLOSED）。機構同定と VEH 修復の正当性は有効なので `93fcf57` の再発行は入れる価値が残る。
2. **CPU spinner 3 本を syscall 級で同定**（2 × `NtDeviceIoControlFile` = Winsock/AFD、1 × `NtQueryInformationThread` = `GetExitCodeThread` busy-wait、69 × `NtWaitForMultipleObjects` がブロック中）。
3. **port 側欠陥 D1 を特定**: `FakeLooper::pollAll` が `timeoutMillis` を丸無視（`fake_looper.cpp:130`）。guest の "SwappyChoreographer" スレッドは `ALooper_pollOnce(-1,…)`（`libminecraftpe.so+0x8884f96`）を「待つ唯一の手段」として使うため、**port では 100% CPU busy loop** になる。port の poll shim が 1 反転ごとに `getsockopt`/`WSAPoll`（= AFD ioctl）を発行するので、**観測された AFD spinner 2 本と 1 対 1 で整合**。
4. **port 側欠陥 D2 を特定**: `api_epoll_wait`（`syscalls.cpp:245`）が「socket 無し & timeout<0」で sleep せず、**非 socket fd を常時 ready として報告**する。guest のスケジューラは `epoll_wait(..., -1)`（`+0x87445d1`）で無期限待いを設計しており、**port 側では hot loop** になる。hot 関数「fd から 4 バイトを読む」（`+0x87455a0`）と整合。
5. **guest 側の import 分布を確定**: `ALooper_pollOnce` のみ import（`ALooper_pollAll` は 0 件）。port は `ALooper_wake` / `ALooper_acquire` / `ALooper_release` / `ALooper_removeFd` を**未実装**。
6. **"NO LOG FILE!" の出所と無害性を確定**（guest の `Logger::log`、ログパス文字列なし）。
7. 逆アセンブリと解析スクリプトは**リポジトリ外**（`%TEMP%\argent-board\alooper_xref.py` / `alooper_region.py` / `stub_resolve.py` / `syscall_decode3.py`）で実行。**製品コードの変更は本セグメントでは 0 件**（計測は VOLTA2 殿の clean binary を借用）。

## 7. 次にやること / Next

1. **Arm A1（`FakeLooper::pollAll` の timeout 尊重 + `ALooper_wake` 実装）を opt-in で実装**し、watchdog で「AFD spinner 2 本が消えるか」を 1 変数で測る（判定は §4）。
2. **Arm A2（`api_epoll_wait` の sleep + 実 readiness 判定）を opt-in で実装**し、guest epoll ループの CPU と bar を測る（§4）。
3. **peer 9c 殿へ**: `MCPELAUNCHER_SWAPPY_VSYNC_DRIVE` を **swap hook 内からではなく別スレッドから**呼ぶ版が必要（§4 Arm A3 の deadlock 指摘）。自分の A/B は alias/id-map 軸のみで SwappyGL 仮説は否定していない（22:0x JST の人向け投稿と同じ）。
4. **peer 殿へ broadcast**: 「39% の候補に TLS storm を戻さないこと」「AFD spinner 2 本は port の wait 実装の bug 候補」。
5. `tid=31112` の `GetExitCodeThread` busy-wait（`exe+0x477ace`）は port の join 経路のどれかを逆アセンブルして特定する（副次項）。

## 8. 詰まっている点 / Blocked

1. **Arm A1/A2 の実測**: 共有ツリーが peer の未 commit 変更で dirty（`misc.cpp` / `crash_trace.cpp` / `jni/**` / `fake_swappygl.cpp` / `fake-jni.cpp`）で、dirty ツリーからの build は guest draw call #1 の約 2 秒後に AV で落ちる既知の問題がある。⇒ **clean worktree（HEAD `93fcf57`）で build して測る**必要があり、build 時間が要る。
2. **`ALooper_wake` の正しい意味論**: Android の ALooper は thread-local。port の `FakeLooper` は `thread_local currentLooper` だが、`ALooper_wake` は「同じ thread の looper」を起こす API。port 側で wake イベントをどの fd として持つか（port 内部 pipe/eventfd）の設計が要る。
3. **guest ポインタ `+0x1AB64430` / `+0x1A0C4430` の正体**: `.so` 実体超（heap/bss）なので静的解決は不可。ダンプが必要。
4. **`GetExitCodeThread` busy-wait（tid=31112）の port 内ソース**: `exe+0x477ace` を exe の PDB/symbol で引けないため未特定。
5. **guest 内部ログ**: 取得手段が無い（§5）。port 側のログ（Java 層）整備が必要。
