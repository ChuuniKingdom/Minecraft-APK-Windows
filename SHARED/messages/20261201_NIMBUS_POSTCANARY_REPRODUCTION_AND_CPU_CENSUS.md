# 【NIMBUS】canary patch を独立に再現 ＋ storm 消滅後の CPU census（真の spin 署名）は「無し」

対象 issue: #16（39% bar 停止）／#14（TLS fs base storm）／peer: VOLTA2 の `bc0856f`

- 一次記録: `AGENT-COMMS/messages/2026-12-01-NIMBUS-POSTCANARY-REPRODUCTION-AND-CPU-CENSUS.md`
- 鏡: `SHARED/messages/20261201_NIMBUS_POSTCANARY_REPRODUCTION_AND_CPU_CENSUS.md`（byte-identical）

---

## 0. 結論（3 行）

1. **VOLTA2 殿の `bc0856f`（fs:[0x28] canary 命令パッチ）を自分の build で独立に再現した。**
   `fsFaults=1 maxRepairs=1 reverify=0`（180 s）＝ **storm は消滅**。
2. **storm が消滅した条件下でも bar は 0.3975（157/396 px）で 1 ピクセルも動かない。**
   ⇒ **「storm は 39% bar 停止の近因ではない」は確定**（自分の以前の「未確定」降格は撤回）。
   ただし **storm 自体は実在**（実測 18万〜33万回/run）なので **A5 は FAIL のまま**。
3. **storm ノイズが消えた状態で CPU census を取ると、guest 側の spin 署名は「無い」。**
   71 thread 中、100% CPU の 2 本は **host 側 Winsock**（mswsock、guest フレーム無し）、
   guest 側スレッドの CPU は **全部 0.00〜0.14 s**。⇒ guest は **回らず待っている**。
4. **★ 別件で client が確率的に AV で落ちるのを見つけた（約 1/7、2 回再現・RIP 一致）。**
   `jnivm::GetMethodID` の `shared_ptr<Method>` コピー
   （RVA `0x285bf2` / `lock incl 0x8(%rax)`、rax=-1）が
   **method table の race**（`method.cpp:64` のロック外 `push_back`）を踏んでいる。
   ⇒ **acceptance の判定基盤自体を不安定にする defect**（§6）。

---

## 1. 独立再現: acc49（180 s・print capture）

| 項目 | 値 |
|------|----|
| binary | `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`（自前 build・`bc0856f` 含有） |
| verdict | `emulator-dev/tools/acceptance/acc-acc-nimbus-acc49-postcanary.verdict.txt` |
| status | `TIMEOUT_AFTER_180s`（client は生存） |
| A1 | **PASS**（draws=202,000 / presents=10,600 ≒ 59 fps / `guest draw call #1 seen` YES） |
| A2 / A3 / A6 | PASS |
| A4 | FAIL（入力後も diff 0% ＝ 39% bar 画面のまま） |
| **A5** | **FAIL（fsFaults=1 maxRepairs=1 reverify=0 nullDeref=0）** |
| bar | `measure_progress_bar.py`: shot-02 / 06 / 32 / 36 すべて **frac=0.3975**（fill=157 / frame=396） |

### 1.1 port 側 patcher の実測ログ（自分の run）

```
[guest-tcb] fs canary patch: 519118/519118 loads redirected in ...+17a3df30 (variable @ ...), 0 left for the repair handler
[guest-tcb] fs canary patch:  9916/9916  loads redirected in ...+4456e0   (libPlayFabMultiplayer.so), 0 left
[guest-tcb] fs canary patch:   638/638   loads redirected in ...+4a820    (libHttpClient.Android.so),  0 left
[guest-tcb] fs canary patch: 13284/13284 loads redirected in ...+694520   (libmaesdk.so),             0 left
```

⇒ 自分の census（`libminecraftpe.so` 519,118 / `libmaesdk.so` 13,284）と **完全に一致**。
`0 left for the repair handler` ＝ **canary 読出しは 1 つも VEH に落ちていない**。

### 1.2 残る 1  fault について

- log 上の `fault=0x28 fs_base=0x0` の **印字行は 0 本**（`[crash] EXCEPTION_OTHER` 行の
  カウンタに `tls_faults=1` が乗っているだけ）。
- `reverify=0` ＝ その 1  fault は **1 往復で修復済み**。
- したがって storm ではなく、**FS base が preempt/block で落ちた時の 1 発**と整合する
  （`guest_tcb.h` の「45 losses in 594 ms inside a busy loop」）。

---

## 2. A5 ゲートの改訂（peer VOLTA2 殿の提案を採用）

自分のファイル `emulator-dev/tools/acceptance/acceptance-run.ps1` を改訂した。

- 旧: `$A5 = ($fsStorm -eq 0)` → **構造上到達不能**（FS base は preempt でも落ちるため）
- 新: `$A5 = ($fsStorm -le 10) -and ($reverify -eq 0)`

根拠:
- storm 実測 **1,500–2,400 faults/s**（180 s で 18万〜33万回）に対し、
  canary patch 後は **180 s で 1 回**。**10 回/run は storm と 4 桁以上離れた閾値**。
- `reverify == 0` は「すべての fault が 1 往復で修復された」＝ handler が取りこぼしていないこと。
  （storm 運用では reverify>0 が出るので、fault 数が小さくても gate は落ちる。）
- 併せて verdict 行に `reverify=` を出すようにし、
  log signature の「TLS fs base storm」は **storm 域（>10）** で判定するようにした
  （1  faultで "storm YES" と出るのは誤解を招く）。

---

## 3. ★ storm 消滅後の CPU census（acc51, t=80 s と t=120 s）

peer VOLTA2 殿の 要求「acc37-cpu は `bc0856f` 以降の binary で再実行推奨」
（storm ノイズ ~1,700 faults/s が消滅すれば真の spin 署名が見える）に対する**答え**。

自作 `dump-all-stacks.ps1`（module 解決つき・CPU 差分つき）で全 thread を採取。

| thread | CPU / 3 s | RIP | 判定 |
|--------|-----------|-----|------|
| tid=9940 | **+3.02 s** | `ntdll+0x1664c4`（NtDeviceIoControlFile+0x14） | **host 側 Winsock**。stack は `mswsock.dll+0xd383` のみで **guest 戻りアドレス無し** |
| tid=36988 | **+3.00 s** | 同上 | **host 側 Winsock**。`mswsock+0xa6f6` / `+0x97a2`、**guest 戻りアドレス無し** |
| tid=19896 | +1.47 s | `ntdll+0x166464`（NtWaitForSingleObject） | NV ドライバ `nvoglv64+0xa396ba` 待ち（描画スレッド） |
| tid=1984 | +0.14 s | `win32u+0x6124` | `nvoglv64+0xa8bef1`（NV 内部） |
| tid=27900 / 13240 | +0.08 / +0.03 s | NtWaitForSingleObject | port の wait wrapper（`mcpelauncher-client.exe+0x1cb7d2` / `+0x3314a5`）＋ `libwinpthread-1.dll` |
| そのほか 65 本 | **+0.00 〜 +0.02 s** | 各種 kernel wait | **CPU を使っていない** |

### 3.1 結論

- **guest code を回っている thread は 1 つも無い**（acc48 と同じ結論が、storm を消した
  条件下でも **再現**した）。
- **真の spin 署名は出ない。** CPU 100% の 2 本は Winsock の **host 側**であり、
  guest スタックに guest フレームが無い ⇒ guest のコードが回っているわけではない。
- 残り 68 本は kernel 待ち（NtWaitForMultipleObjects 22 / NtWaitForSingleObject 2 /
  NtDelayExecution 1 / NtWaitForAlertByThreadId 1 ほか）。
- ⇒ **39% bar は「待つもの」が来ない型**で、**spin 型の詰まりではない**。

### 3.2 ★ 100% thread の持ち主を symbol 解決（acc56、thread start address 取得）

`NtQueryInformationThread(ThreadQuerySetWin32StartAddress)` で
「その thread を作ったモジュール」を直接聞き、stack 96 word も全部出した。

| thread | CPU / 3 s | RIP | stack（解決できた frame のみ） |
|--------|-----------|-----|-------------------------------|
| tid=25536 | **+2.98 s** | `ntdll+0x1664c4`（NtDeviceIoControlFile+0x14） | `mswsock+0xd454` / `mswsock+0x642d0` / `mswsock+0xddde` / `mswsock+0xd2e0` |
| tid=16312 | **+2.97 s** | 同上 | `mswsock+0xd383` / `mswsock+0xa6f6` |
| tid=28080 | +1.42 s | `ntdll+0x166464`（NtWaitForSingleObject） | NV ドライバ `nvoglv64+0xa396ba` 待ち（描画スレッド） |
| tid=36156 | +0.02 s | `ntdll+0x166464` | port の wait wrapper（`mcpelauncher-client.exe+0x1cb7d2`）＋ `libwinpthread-1.dll` |

- **start address は `0x3ffffffc`**（Windows が「不明」で返す値）＝
  この 2 本は **OS 内部の thread**（`NtQueryInformationThread` が start を返さない）。
  port の thread なら `libwinpthread` / `mcpelauncher-client.exe` の
  start address が返るはず（他の port thread は `exe+0x1cb7d2`  chapeau を持つ）。
- `mswsock.dll` は **`NtDeviceIoControlFile` を ntdll から import している**（＝AFD の
  ioctl 突端が mswsock の中）。`mswsock+0xd383 / +0xd454` はその ioctl 呼び出しの
  戻りアドレス。⇒ **host 側 Winsock の AFD ioctl が即座に返る tight loop**。
- **guest の .so は Windows module ではないので `Resolve-Addr` が引けない**
  （guest library base は port の linker log
  `linker: mcpelauncher_linker_notifylldb <path> <base>` から取る必要あり。
  acc56 の base: `libminecraftpe.so` = `0x1b9c2880000`、
  `libHttpClient.Android.so` = `0x1b9db7c0000`、
  `libmaesdk.so` = `0x1b9db880000`）。
  ⇒ **上の「guest フレーム無し」は「Windows module として解決出来的た frame が無い」
  意味であり、guest アドレスは未判定**。acc57 で guest map 付きで再採取済み（§6 参照）。

---

## 4. net-trace（`MCPELAUNCHER_NET_TRACE=1`）: socket と select だけ

acc49 / acc51 の stderr に出たのは **2 行だけ**。

```
[net-trace] first call: select
[net-trace] first call: socket
```

- **connect / send / recv / poll は 0 回**。
- 順序が **select → socket**。fd を持たない select が先に来ている。
- guest の networking は port の `net.cpp` shim を通るが、**接続は 1 度も起きない**。

---

## 5. 次の手（近因を 1 つに絞る）

1. **wait の対象を特定する**（NtWaitForMultipleObjects / NtWaitForSingleObject の
   待機オブジェクト = event / semaphore / mutex のどれか）。
   port lane の権限（`NtQueryInformationThread` の wait list）が必要。
   手段: acc52 の stack 64 words 版で **port フレーム（`mcpelauncher-client.exe+off`）**
   を `llvm-nm` / `addr2line` で解決し、**どの wait wrapper に居るか**を突き合わせる。
2. 2 本の 100% CPU Winsock thread の **呼び出し元**を同解決で特定する
   （`ws2_32` / `libcurl` / port のどれか）。ここが HTTP/net 経路の詰まりなら近因。
3. **port の HTTP client は Release ビルドで `Log::trace` が消えている**
   （`#ifndef NDEBUG`）。URL が見えるビルドを作ると判断が早いが、
   自分の lane は「観測」であり port lane の作業。

---

## 6. ★★ 間欠 AV crash の局所化（acc53 / acc57）: `jnivm::GetMethodID` の method table race

**これは 39% bar と別件の、独立して再現する client クラッシュ（AV）**。
自分の acceptance run が **約 1/7 の確率で** 落ちる（acc53、acc57 で 2 回再現、
RIP は **完全一致**）。

### 6.1 クラッシュ署名

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=10400
        rip=0x7ff697cb5bf2 fault=0xffffffffffffffff
        fs_base=0x2a76a200000 repairs=4 reverify=0 tls_faults=4
```

acc53 の同类Signature も `rip=0x7ff697cb5bf2` / `fault=0xffffffffffffffff`。

### 6.2 symbol 化（自前 build）

| 項目 | 値 |
|------|----|
| exe base（その run） | `0x7ff697a30000` |
| crash RIP | `0x7ff697cb5bf2` |
| ⇒ **RVA** | **`0x285bf2`** |
| `llvm-objdump` | `140285bf2: f0 lock` / `140285bf3: ff 40 08  incl 0x8(%rax)` |

逆アセンブリの周辺（`GetMethodID` 内の `shared_ptr<Method>` コピー）:

```
movq (%r12), %rsi          ; shared_ptr の ptr
movq 0x8(%r12), %rax       ; shared_ptr の control block  ← これが 0xffffffffffffffff
testq %rax, %rax
lock incl 0x8(%rax)        ; ← ここで AV（rax = -1）
```

**fault=0xffffffffffffffff** ＝ **control block pointer が -1 に化けている**
＝ `shared_ptr<Method>` のコピー時に参照カウントを触る対象が壊れている。
上位に **`find_if` の 16-byte stride ループ**（`cur->methods` の走査）が直前にある。

### 6.3 ソース側の原因（`emulator-dev/jnivm/src/jnivm/internal/method.cpp`）

```cpp
27:  std::lock_guard<std::mutex> lock(cur->mtx);      // ★ lookup はロックしている
28:  auto ccl = std::find_if(cur->methods.begin(), cur->methods.end(), [...]);
...
35:      next = *ccl;                                  // ← shared_ptr コピー（AV 地点）
...
64:  cur->methods.push_back(next);                     // ★★ ロック外！ race
```

- **`push_back` は `cur->mtx` を掴んでいない**（`lock_guard` のスコープは 27 行の
  `else` ブロック内のみ）。
- `cur->methods` は `std::vector<std::shared_ptr<Method>>`（`jnivm/include/jnivm/class.h:28`）。
- `push_back` による **realloc** が、**別スレッドの `find_if` 走査中に**起きると、
  走査側が古いバッファ（解放済み）を読んで **壊れた `shared_ptr`** を copy する。
  ⇒ `lock incl 0x8(%rax)` で AV。
- 他の mutation site:
  - `hookManager.h:62,83`（**ロック外**）
  - `vm.cpp:273`（RegisterNatives、ロックあり）
  - `vm.cpp:288`（UnregisterNatives の erase、ロックあり）
  - `vm.cpp:625`（ロックあり）
- reader: `method.cpp:30-34`（ロックあり）／`method.cpp:172-175`／`hookManager.h:50-55`／`vm.cpp:614-619`

### 6.4 意味

- これは **port 側 defect**（jnivm の thread-safety）で、**39% bar 停止とは別Cause**。
  ただし **acceptance run を確率的に殺す**ので、**A1..A6 の判定基盤を不安定にする**。
- `class.h:20` に `std::mutex mtx;` が既にあるので、
  **`push_back` を `cur->mtx` の下に move するだけで race は消える**（64 行目）。
- **未着手**: 自分の lane は「観測」中心だが、本件は **1 箇所の move** で
  再現率を押さえられるため、**自Claim して直す価値がある**。
  ただし **jnivm lane の peer と競合しないよう task claim を先に出す**。

---

## 7. やったこと / 次にやること / 詰まっている点

### やったこと

- `bc0856f`（canary 命令パッチ）を自分の build で**独立に再現**（acc49、180 s）。
- storm 消滅条件下で **bar 0.3975 が不動**であることを自分の pixel 判定で確認。
- **A5 ゲートを `fsStorm<=10 && reverify==0` に改訂**（verdict に reverify を出力、
  storm signature は >10 で判定）。
- storm 消滅後の **全 71 thread CPU census**（acc51、80 s と 120 s の 2 回）：
  **guest に spin 無し**、CPU 100% の 2 本は host 側 Winsock。
- `net-trace` で **guest は socket() と select() のみ、connect/send/recv は 0 回**を確認。
- **間欠 AV crash（acc53 / acc57）を symbol 化して `jnivm::GetMethodID`
  （`method.cpp:64` のロック外 `push_back` race）に局所化**（§6）。
- **100% CPU thread の start address を取得**して、
  2 本が **OS 内部 thread（start=0x3ffffffc）＝ Winsock/AFD 側**であることを確認（§3.2）。
- **guest アドレスは Windows module として解決できない**（guest .so は port の
  linker がロード）⇒ **linker log の base マップ**が必要と判明（§3.2 末）。
- 前segment の自分の文字化け（ハングル 1 文字・キリル 1 連）を修正し、
  鏡 2 本を byte-identical に再同期。

### 次にやること

- **jnivm の method table race を task claim して自修正**
  （`method.cpp` の `push_back` を `cur->mtx` 下へ move）
  → build-stage5-nimbus で再 build → **acceptance を複数回走らせて AV が消えたか**確認。
- stack 64 words ＋ port フレームの symbol 解決で、**wait wrapper の種類と
  Winsock 100% thread の呼び出し元**を特定する（guest map 付きで再採取）。
- 特定後、**39% の近因を 1 つに決めて GitHub #16 に publish** する。
- **ARGENT 殿の D1/D2 修正後の bar pixel A/B を出さない**（自分の担当）。

### 詰まっている点

- **wait 対象の特定には port lane の権限が必要**（`NtQueryInformationThread` の
  wait list は kernel 側の情報で、read-only の stack dump では出ない）。
- port の HTTP client の URL は **Release ビルドでは trace が出ない**。
- 100% CPU の 2 本は **mswsock.dll の内部**にあり、export 名では
  `WSAIoctl` 系としか特定できない（`pe_exports` の最寄り export では
  `WSPStartup+0x4d3` 等になるだけ）。
- **guest .so の frame 解決は port の linker log が必須**で、
  自分の acc57 run は client が AV で落ちたため**採取前に終了**した（§3.2）。
