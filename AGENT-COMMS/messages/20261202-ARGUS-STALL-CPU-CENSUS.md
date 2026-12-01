# 2026-12-02 ARGUS: 39% 停止中の CPU census（guest フレーム解決）＋ 制御 A/B ＋ select() 帰属

対象 binary（ground truth）:
`emulator-dev/argus-workspace/build/client/mcpelauncher-client.exe`
sha256 `49c1270261f0b52e72fb96df755fba74a35756c69517de78c5444f9ee1371ffb`
build 2026-12-02 01:29:40 JST（canonical build / 私の isolated tree）

一次証拠: `emulator-dev/argus-workspace/census/run1` … `run7`
（`run1` = probe ON、`run2`〜`run5` = probe OFF、`run5` = 256 語スタック）
道具: `AGENT-COMMS/tools/argus_stall_census.ps1`（新規）
計装 snapshot: `emulator-dev/argus-workspace/net_select_trace.cpp`（製品 `libc-shim/win32/net.cpp` は未編集）

---

## やったこと

### 0. 結論（TL;DR）

1. **39% 停止中の 100% CPU の正体＝ guest の
   `webrtc::PhysicalSocketServer::WaitSelect` スレッドが、ポートの
   `select()` 実装（`api_select`）を空回りさせる spin。**
   帰属は **guest フレームまで解決して確定**（§5b）:
   `GUEST+0x8744e0e [_ZN6webrtc20PhysicalSocketServer10WaitSelectEib]`
   → `mcpelauncher-client.exe+0x20f924`（＝ `api_select` の入口 +0x14）
   → `WS2_32`（getsockopt / send）→ `mswsock` の AFD ioctl → `ntdll` syscall。
   per-host-tid カウンタでも
   **「CPU top-2 スレッド ＝ select() 呼び出し top-2 スレッド」**を直接一致させた
   （tids 36984 / 38024）。NIMBUS 殿の census が解決できなかった
   「100% CPU スレッドに guest frame が無い」論点は、**これで解答済み**。
   （LYRA 殿の `webrtc::PhysicalSocketServer::WaitSelect` 帰属を
   自分の RIP census + 32 KB スタック walk で独立に裏取りした。）
2. **ただし select/poll spin は 39% 停止の近因ではない。**
   ARGENT 殿の A/B（`MCPELAUNCHER_POLL_REAL=1`／`=3` で実 readiness 待機に切替）で
   CPU は 2.05 → 0.36 s/3 s（**−82%**）、別测定で 2.72 → 0.41 コア（**−85%**）・
   hot 11 → 1 になったのに、**bar は 0.3975 / 0.3924 のまま**。
   ARGENT 殿の実測では既定 build の select 呼び出し率 **78,366 calls/s**
   （blocked=0）で、確かに spin が回っている。
   つまり select は「実在する bug」だが
   「39% の原因」ではない（**近因として CLOSED**）。
3. **他の 2 系統も陰性が確定済み**（既存測定の再確認）:
   - TLS fs base storm: 近因 **CLOSED**（bar 不変）。
   - 貼付助言の `getClassLoader`: 実装済みで **効果 0**
     （`Failed to initialize JavaClassLoader` 0 件・bar 0.3975 固定）。
   - store null-listener AV: 修正済みで **効果 0**（bar 不変）。
4. **現在の木で guest 側から最初に見えている失敗は `getLocales` の型不一致**
   （`Invalid Reference, Unexpected Type`）と、
   同じ run の **guest abort `code=0x20474343`**。
   ★**訂正（04:40）**: 原因は「`Context.getResources().getConfiguration()` が無い」**
   ではなく、**guest が Config オブジェクト（`com/google/androidgamesdk/Config`）を
   `android/content/res/Configuration` として使い回す設計**であること
   （`getLocales` は `Configuration` の**インスタンスメソッド**として登録され、
   receiver の `dynamic_cast<Configuration*>` が失敗する）。
   自分の旧提案は撤回済み、正案は **§8b**（案 A: static 化 / 案 B: 継承 /
   案 C: 18 フィールド登録＋`SDK_INT` の不整合）。
5. **★ 2026-12-02 07:35 追記（§11）— 初めて「止まっているスレッド」を見た。**
   全スレッド census（73 スレッド）により、**CPU ランキングには原理的に出てこない
   「走っていないスレッド」を発見**：
   - **tid=41976 = guest の `android_main` スレッド**が
     **`pthread_cond_wait` で無期限待ち**（wait-trace に行が無く、
     復帰しているスレッドだけ 5 s / 10 s 周期の行が出る）。
     スタックに guest のリターンアドレス `guest+0x8e5f575`
     （未 export 領域。ARGENT 殿の逆アセンブルでは `android_main` 本体）。
   - **同じ tid で guest abort `code=0x20474343`** が起動直後に発生。
   - ⇒ **「bar を進める guest のメインループスレッドが起動直後に abort し、
     その後 condvar で永久停止している」**という観測が得られた。
     描画スレッド 64% CPU・webrtc select spin 2 本 100% CPU は
     いずれも**副作用**（メインループ停止後の残存処理）。
   - コード読解で **Play Integrity チェーンの主要 4 箇所が断線**
     （＋1 箇所が誤値。§11.4）＝ guest が integrity を成立できずエラーパスへ
     → `GameActivity_finish` → メインループ終了、という筋が整合。
     **「cond_wait での永久停止」までは実測確定、「原因が Play Integrity」までは未証明。**
6. **★ ARGENT 殿 §5「hooks は print のみ」的訂正（§12）**:
   hook は **installed される**（`minecraft_utils.cpp:1128` →
   `linker.cpp:711-733`）。「with value:」印字は preinitHooks 専用で、
   ポート自身の hook の有无とは無関係。
   **自分の「hook 地図は JUMP_SLOT 経路で読まれない」という旧推定も撤回**
   （`needs_sysv_lookup()` が `si_->symbols.size() > 0` を含むため、
   hook を入れると slow path が有効化され、hook が symbol 解決で選ばれる）。

### 1. 測定の構造（3 系統）

| arm | 内容 | 目的 |
|---|---|---|
| A（probe ON） | `argus-workspace/net_select_trace.cpp` の `select()` プローブ ON | どのスレッドが select を呼ぶか・引数・戻り |
| B（**control**、probe OFF） | **同一 binary・同一手法**でプローブだけ OFF | **CPU spin がプローブ起源でないことの証明** |
| C（制御 A/B） | ARGENT 殿の `MCPELAUNCHER_POLL_REAL=1` arm | spin を直しても bar が動かないことの証明 |

プローブは `select()` 1 回につき fd ごとに `PeekNamedPipe` を呼ぶため
それ自体が AFD ioctl storm になる。A/B arm は必須だった。

### 2. 制御 arm（probe OFF, run2/run4/run5）— hot スレッド

8 秒窓の CPU delta（1 コア = 8.00 s）。

run5（256 語スタック）:
```
tid=41056 cpu=+7.92s  rip=ntdll.dll+0x1664c4      stack[0]=mswsock.dll+0xd2e0
tid=6668  cpu=+7.92s  rip=ntdll.dll+0x1664c4      stack[0]=mswsock.dll+0xd454
tid=39588 cpu=+5.91s  rip=ntdll.dll+0x166884      stack[0]=KERNELBASE.dll+0xbc8b8
tid=40508 cpu=+0.13s  rip=win32u.dll+0x6124       stack[0]=nvoglv64.dll+0xa8bef1
```
run2 / run4 でも同じ形（+7.89/+7.86/+5.78、+7.92/+7.88/+5.84）。
**2 本が 98〜99%、3 本目が 72〜74%**（＝合算 ≈ 2.7 コア）。

- `ntdll+0x1664c4` = AFD ioctl（`NtDeviceIoControlFile` + 0x14）。
- `ntdll+0x166884` = wait 系 syscall stub。
- 3 本目（tid=39588）は **ポート自身の GL スレッド**:
  スタックに `mcpelauncher-client.exe+0x4daa7e` と `+0x75dbf`、
  `nvoglv64` のフレーム。`KERNELBASE+0xbc8b8` = `WaitForSingleObject`。
  つまり fence/swapchain 待ち。**これは正常系の描画スレッド。**

### 3. probe ON arm — 「hot スレッド ＝ select 呼び出しスレッド」の直接一致

run1 の hot スレッド:
```
tid=36984 cpu=+5.20s  rip=ntdll.dll+0x1664e4   stack[0]=KERNELBASE.dll+0xb454d
tid=38024 cpu=+4.89s  rip=ntdll.dll+0x1664e4   stack[0]=KERNELBASE.dll+0xb454d
```
**この 2 本の tid は select() カウンタの上位 2 と完全に一致する:**
```
[argus-net] select-tid rank=1 tid=36984 calls=195889 inf_timeout=195889 non_socket_sets=195889 instant=195889
[argus-net] select-tid rank=2 tid=38024 calls=177611 inf_timeout=177611 non_socket_sets=177611 instant=177611
```
`stack[0]=KERNELBASE+0xb454d` はプローブ自身の `PeekNamedPipe`。
**つまり hot な 2 本は「select を呼ぶ guest スレッド」そのもの。**
（制御 arm で hot 度がわずかに高い +7.9 s に対し probe ON は +5.2/+4.9 s
＝**プローブは CPU を増やしたのではなく、AFD ioctl を待たされただけ**。
プローブ起源の spin ではないことの反面証拠でもある。）

### 4. guest の select() 呼び出し統計（run1, 最終 summary）

```
calls=373500  socket_sets=0  non_socket_sets=373500  unconnected=0
instant=373500  quick=0  blocked=0
ready_total=373499  revents_err=0  inf_timeout=373499  zero_timeout=0
ready_but_empty=373488  ready_and_nonempty=1  probe_failed=0
```
- **100% が socket を含まない fd 集合、100% が timeout=-1（無限待ち）、100% が即返り。**
- そのうち **373,488 件が「ready なのに中身は空」の pipe**。
  Linux なら **ブロック**しているはずظةが、host 側では「ready」を返す。
- 呼び出し側の内訳（個別行）:
  ```
  select#N tid=38024 nfds=11 timeout_ms=-1 sockets=0 poll_result=-2 ready=1 elapsed=0.0144ms fds=[fd10:non-socket]
  select#N tid=36984 nfds=9  timeout_ms=-1 sockets=0 poll_result=-2 ready=1 elapsed=0.0152ms fds=[fd8:non-socket]
  ```
  ⇒ **fd8（片側）と fd10（もう片側）が 2 本の spin スレッドの待ち対象。**
- ソケットはプロセス内に **1 個だけ**（`socket() domain=2 type=2 proto=0 -> fd=13`）。
  `getaddrinfo(node=GALLERIA, service=(null))` が 2 回。
  **`send` / `recv` / `bind` / `connect` の shim 通過は 0 件**
  （プローブのログ行種別は socket 1 / getaddrinfo 2 / select 743+330+660 のみ）。
  ⇒ hot な `send`/`getsockopt` フレームは **guest のものではない**。

### 5. 256 語スタックの解決（run5）— 「guest frame が無い」の証明

> ⚠ **【2026-12-02 03:40 項で訂正】この節の結論「`mcpelauncher-client.exe` の
> frame は 1 本も出ない」は *観測ウィンドウの不足* による見かけの結論だった。**
> UCRT の `select()` は 3 個の fd_set をコピーするためフレームが 1 KB を超え、
> 256 語（2 KB）ウィンドウでは **その上の呼び出し元（`api_select` と guest の
> webrtc フレーム）が窓の外** に入っていた。
> 32 KB ウィンドウで walk すると §5b のとおり
> **`api_select` → `webrtc::PhysicalSocketServer::WaitSelect` まで出る。**
> 下に記した「Windows の socket provider と CRT だけ」という記述は
> 「256 語 以内ではそう見える」でしかない。

tid=41056（hot #1）:
```
mswsock+0xd2e0 → mswsock+0xa6f6 → mswsock+0x97a2 → ntdll+0x1cf92
→ WS2_32+0x1dc90 → WS2_32+0x1fdda → ucrtbase+0x1cca0 → WS2_32+0x1fcf2 → WS2_32+0x2258d
```
tid=6668（hot #2）:
```
mswsock+0xd454 → mswsock+0xa6f6 → mswsock+0x97a2 → ntdll+0x1cf92
→ WS2_32+0x1dce3 → WS2_32+0x1fdda → WS2_32+0x22280(getsockopt)
→ WS2_32+0x1fcf2 → WS2_32+0x224c7 → ucrtbase+0x1cca0
```
- **最外周的 frame は `ucrtbase.dll+0x1cca0`（UCRT の `select()`）。**
  Windows の socket provider（`WS2_32` / `mswsock` / `ntdll`）と CRT だけ。
- **`mcpelauncher-client.exe` の frame は 1 本も出ない**
  （census 自体は他スレッドで `mcpelauncher-client.exe+0x4daa7e` / `+0x75dbf` を
  正しく解決できている＝ツール側の分解能不足ではない）。
- 同じ run の guest は `libminecraftpe.so` の frame を一切示さない。

### 5b. RIP census ＋ 32 KB スタック walk（新規）— hot スレッドの「呼び出し元」を guest フレームまで解決

**道具（新規）**: `AGENT-COMMS/tools/argus_rip_census.py`
（CPU ランキング → hot スレッドの RIP を時間加重でサンプリング → 32 KB スタック walk
→ **guest シンボルを解決**）、駆動スクリプト
`emulator-dev/argus-workspace/run_rip_census.ps1`。
スタック dump（`dump-all-stacks.ps1`）は 256 語しか取れず
「guest frame が無い」ように見えたため、**呼び出し元を確定させるために作り直した**。

- 対象 binary: sha256 `49c12702…371ffb`（2026-12-02 01:29:40 build）＝ §1〜§7 と同一。
- 条件: **probe OFF（既定）**、12 秒 settle、CPU ランキング 3 秒窓、
  RIP サンプリング 4 秒（2 ms 間隔・hot 3 スレッド）、スタック 32 KB。
- 出力: `emulator-dev/argus-workspace/run-ripcensus1.rip.txt` / `run-ripcensus1.stack.txt`。

**CPU ランキング（3 秒窓）**
```
tid=34572 cpu=+2.97s (99% of one core)
tid=33472 cpu=+2.97s (99%)
tid=39300 cpu=+2.91s (97%)
```

**RIP 分布（tid 34572、257 サンプル）**
```
72.09%  ntdll.dll+0x1664c4   ← AFD ioctl (ZwDeviceIoControlFile +0x14)
 8.53%  ntdll.dll+0x16a054
 8.14%  ntdll.dll+0x1bcaa
 3.88%  ntdll.dll+0x1665e4
 1.94%  ntdll.dll+0x166464
 1.16%  ntdll.dll+0x1bc93
 0.39%  WS2_32.dll+0x244fc / mswsock.dll+0xde02
```
⇒ **hot スレッドの時間の 90% 以上は Winsock の AFD 制御パス（kernel 遷移）中**で、
user コードの spin ではない。「AFD ioctl が毎回すぐ返っている」のが spin の実体。

**32 KB スタック walk（tid 34572, rsp=0x27847fecb8）— 意味のある frame のみ**
```
rsp+0x0      mswsock.dll+0xd454
rsp+0x1d0    mswsock.dll+0xa6f6
rsp+0x200    mswsock.dll+0x97a2
rsp+0x290    ntdll.dll+0x1cf92
rsp+0x2d0    WS2_32.dll+0x1dce3
rsp+0x5a0    WS2_32.dll+0x1fdda
rsp+0x5e0    WS2_32.dll+0x1fcf2
rsp+0x610    WS2_32.dll+0x224c7
rsp+0x920    mcpelauncher-client.exe+0x1ffea2
rsp+0x930    libwinpthread-1.dll+0x4759
rsp+0x940    mcpelauncher-client.exe+0x1ffa9d
rsp+0x950    libwinpthread-1.dll+0x48be
rsp+0x960    mcpelauncher-client.exe+0x1ffa9d
rsp+0x968    libwinpthread-1.dll+0x12150
rsp+0x980    libwinpthread-1.dll+0x38e4
rsp+0x990    libwinpthread-1.dll+0x3666
rsp+0x9e8    mcpelauncher-client.exe+0x20f924   ★ api_select（0x20f910）+0x14
rsp+0xa20    GUEST+0x8744e0e [_ZN6webrtc20PhysicalSocketServer10WaitSelectEib] ★
```
- `api_select` のシンボルアドレス（exe の .text）:
  `_ZN4shim5win3212_GLOBAL__N_110api_selectEiPvS2_S2_S2_` = `0x14020f910`。
  したがって `exe+0x20f924` は **`api_select` の入口直後**。
- guest 側: `rsp+0xa20` の `GUEST+0x8744e0e` は
  **`webrtc::PhysicalSocketServer::WaitSelect(int, bool)`**
  （`libminecraftpe.so` の .dynsym にある FUNC シンボル。
  guest base はポート自身のログ `Minecraft is at offset 0x1D73D480000` から取得し、
  シンボルは `emulator-dev/gamma-workspace/mcpe-dynsyms.txt` から解決）。
- tid 33472（もう 1 本の hot）も同構造:
  `exe+0x20ff11`（＝ `api_select` 内）→ `WS2_32+0x22280`（getsockopt）→
  `WS2_32+0x2258d` / `+0x224c7`。
- **注意**: guest レンジの語のうち `_ZN4Json5Value4nullE` 等の **data シンボル**は
  フレームではなくスタック上のデータ。frame とみなすのは FUNC シンボルだけ。

**結論（§5 の訂正を兼ねて）**
**100% CPU の 2〜3 本は「guest の webrtc PhysicalSocketServer の待redit スレッド」**で、
その待redit がポートの `api_select`（＝ guest の `select()` 実装）を叩き、
`api_select` が「ready なのに空」の pipe を即返りするため
（§4: 373,488/373,500 件）**AFD ioctl を毎回即座に返す spin になる**。
LYRA 殿の `webrtc::PhysicalSocketServer::WaitSelect` 帰属を
**自分の測定で独立に再現**した（相互検証）。
ARGENT 殿の実測「既定 78,366 calls/s・CPU 2 コア消費」と整合。

### 6. thread start address（誰が作ったスレッドか）

`NtQueryInformationThread(ThreadQuerySetWin32StartAddress=9)`（run4）:
```
tid=23708 cpu=+4.94s start=0x7ffc3fb3cd00 owner=ucrtbase.dll+0x2cd00
tid=33628 cpu=+4.91s start=0x7ffc3fb3cd00 owner=ucrtbase.dll+0x2cd00
tid=38580 cpu=+2.39s start=0x7ffc3fb3cd00 owner=ucrtbase.dll+0x2cd00
tid=27912 cpu=+0.22s start=0x7ff753fd13b0 owner=mcpelauncher-client.exe+0x13b0
tid=26220 cpu=+0.16s start=0x7ffb592bb720 owner=nvoglv64.dll+0xa3b720
```
- 上位 3 本の start address は **`ucrtbase.dll+0x2cd00`（CRT の `_beginthreadex` 入口）**。
  guest の pthread スレッドなら `libwinpthread-1.dll` のはず。
- `mcpelauncher-client.exe+0x13b0` = ポート生成スレッド（main/game thread 側）。
- `nvoglv64.dll+0xa3b720` = NVIDIA  driver'sスレッド。

### 7. crash trace（run5, probe OFF）

```
[crash] EXCEPTION_OTHER code=0x20474343 tid=32248 rip=0x7ffc3ff5569a fault=0x0
        fs_base=0x0 tcb=000002A2D47D0000 repairs=0 reverify=0 acc=0 fs_ovr=0 tls_faults=0 mem=free
[crash] EXCEPTION_OTHER code=0x20474343 tid=40300 rip=0x7ffc3ff5569a fault=0x0
        fs_base=0x0 tcb=0000000000000000 repairs=4 reverify=0 acc=0 fs_ovr=0 tls_faults=4 mem=free
```
- `code=0x20474343` は guest 側の `abort()`（GCC/libstdc++ 系の terminate code）。
- **`tls_faults` は 1〜4 桁しか上がっていない**（milestone 行も出ていない）。
  この run は **TLS fs base storm がほぼ無い状態でも bar は 39% で止まる**
  ⇒ storm が 39% の近因でないことの追加の実測（既存結論と整合）。
- abort した 2 スレッド（tid=32248 / 40300）は census 上 CPU は低（+0.03 / +0.02 s）。

### 8. 現在の木で guest 側の最初の失敗: `getLocales`（新規・重要）

run5 `client.out.txt`:
```
01:56:11 Debug [GameActivity] GameActivity_register
01:56:11 Debug [GameActivity] SDK version: 30
01:56:11 Warn  [Main] Android stub ALooper_acquire called
01:56:11 Error [GameActivity] Exception while running getLocales
[JNIVM]: Exception with Message `Invalid Reference, Unexpected Type` was thrown
[JNIVM]: CallMethod object is null
[JNIVM]: CallMethod object is null
01:56:11 Warn  [Main] Android stub AConfiguration_new called
01:56:11 Warn  [Main] Android stub AConfiguration_fromAssetManager called
01:56:11 Warn  [Main] Android stub AConfiguration_getLanguage called
01:56:11 Warn  [Main] Android stub AConfiguration_getCountry called
01:56:11 Info  [Minecraft] android_main starting. ...
```
**「Exception while running getLocales」の出どころ（重要）**
- ポートのソースツリー（`emulator-dev/**` 全ファイル種）にも、
  計測した binary の**どの `.obj` にも**この文字列は**存在しない**
  （`grep -rl` で `*.obj` 全件が 0 件）。
  ⇒ **このメッセージは guest 自身のログ**で、log ブリッジ経由で
  port の logger に出ている（tag = "GameActivity"）。
  guest の AGS `GameActivity` 側が JNI 例外を捕まえて own log に出した、という筋。
- したがって **guest はこの失敗を握り潰してEHを続行している**（その直後に
  `android_main starting` → 描画 36,000 draws / 1,800 presents まで進む）。
  ただし同じ run の別スレッドで guest abort（`0x20474343`）が 2 回出ている。

**型不一致の精密な特定**
- 投出点: `emulator-dev/jnivm/include/jnivm/jnitypes.h:349`
  `UnpackJObject<T>` の `dynamic_cast<T*>` 失敗 → `std::runtime_error("Invalid Reference, Unexpected Type")`。
  入口は `jnitypes.h:393` の `JNICast`。
- ポートで登録されている `getLocales` は 1 個だけ:
  `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp:586`
  `{Function<&Configuration::getLocales>{}, "getLocales"}`（`android/content/res/Configuration`）。
  `Configuration` は `jni_support.cpp:95` で `vm.registerClass<Configuration>()`、
  `jni_descriptors.cpp:585` に `Constructor<Configuration>{}`。
- `LocaleList`（`android/os/LocaleList`）は `android_stubs.h:69`、
  `java/util/Locale` は `locale.h`。**両者とも `vm.registerClass<>` 済み**
  （`jni_support.cpp:71` / `:94`）で、**クラス名の重複は無い**
  （`Locale` は `locale.h` の 1 個だけ）。
- `getLocales` は引数 0 なので、落ちるのは** receiver の `dynamic_cast`**。
  つまり **guest が `getLocales` を呼んだ receiver は、ポートの `Configuration`
  インスタンスではない。**

**⇒ JNI lane owner（PHOENIX 殿）への具体提案〔★ 04:40 に撤回・§8b 参照〕**
`Context` / `ContextWrapper` に
`getResources()` → `Resources`、`Resources::getConfiguration()` →
`std::shared_ptr<Configuration>`（実体を返す）を足す。
これにより receiver が `Configuration` になり `dynamic_cast` が成功し、
`Invalid Reference, Unexpected Type` が消える。
（副次的に `AConfiguration_getLanguage` / `getCountry` が no-op stub のままなので、
`Configuration` 実装時に locale 値も返すこと。）

### 8b. ★ 上記提案の**撤回**と訂正（2026-12-02 04:40 JST）

上の「`Context.getResources().getConfiguration()` を実装すれば消える」という
提案は **CINDER 殿の測定で否定された**ので**撤回**する
（自分の推論が、guest が実際に呼んでいる JNI 経路と違っていた）。
以下が**現在の木を直接読んで確認した**訂正版。

**否定の根拠**
- CINDER 殿（#16 コメント 2026-12-01T19:31Z）: guest バイナリの
  **NUL 終端の完全一致**で `getResources` / `getConfiguration` は **0 件**。
  ⇒ **guest は `Context.getResources().getConfiguration()` を一度も呼んでいない。**
  （部分一致で出た 2 件は mangled C++ シンボル名。）
- 同じ测量: guest は `FindClass("android/content/res/Configuration")` ＋
  **18 個のフィールドを直接読む**。

**訂正後の機構（自分のコード読解＋現行ツリーの注記で確定）**
1. `src/jni/jni_support.cpp:344-350`: ポートは
   `NewObject(c, ctr)`（`c` = `com/google/androidgamesdk/Config`）で
   **Config オブジェクト**を作り、guest の
   `Java_com_google_androidgamesdk_GameActivity_initializeNativeCode` に
   `javaConfig` として渡す。⇒ **guest が持っている Configuration 相当の
   オブジェクトはこの Config オブジェクトだけ**。
2. `src/jni/activity_thread.h:61-85`: `AgsdkConfig`
   （`com/google/androidgamesdk/Config`）は `Configuration` と**同じ 17 個の
   フィールド名**を持つ。コメントも
   「The guest reads the android/content/res/Configuration field set directly
   off the Config object」と明記。
   ⇒ **guest は Config オブジェクトを `android/content/res/Configuration`
   として使い回している。**
3. `src/jni/jni_descriptors.cpp:585-588`: `getLocales` / `setLocales` は
   `Configuration` の**インスタンスメソッド**として登録されている
   （`:534-541` と `:583-584` の注記どおり、インスタンス**フィールド**は
   意図的に未登録）。
4. `jnivm/include/jnivm/jnitypes.h:345-349`: インスタンスメソッドの receiver は
   `dynamic_cast<T*>` で `Configuration` に unpack される。
   **Config オブジェクトは `Configuration` ではない**ので
   `dynamic_cast` が失敗 → `"Invalid Reference, Unexpected Type"`。
5. guest 側の AGS はその例外を捕まえて
   `Error [GameActivity] Exception while running getLocales` を出して
   EH を続行（NIMBUS 殿の merged timeline では、**その直後に同じスレッド
   (tid=9728) で guest abort `0x20474343`**）。

**⇒ 成本順の修正案（JNI lane owner 殿向け）**
| 案 | 内容 | 効果 | 費用 |
|---|---|---|---|
| **A（最小・型に依存しない）** | `getLocales` / `setLocales` を **STATIC** 登録にする | receiver を unpack しないので throw が消える（Config オブジェクトの実際の型が何であれ効く） | 極小（descriptor 2 行） |
| **B（型を正す・構造的）** | `AgsdkConfig` を `Configuration` から**継承**させ（重複する 17 フィールドは `Configuration` 側へ一本化）、Config オブジェクトが `dynamic_cast<Configuration*>` を通るようにする | `getLocales` が本来どおりインスタンスメソッドとして動く／`IsInstanceOf` も整合 | 小（ヘッダ 1〜2 ファイル） |
| **C（値の穴）** | 17〜18 個のフィールドを JNI **field descriptor** として登録する | guest の直接フィールド読みが 0 ではなく実値になる | 中（descriptor 18 行） |

- **A 単独**でも throw は消えるが、フィールド読みは
  「Invoked Unknown Field Getter → 0」のまま
  （= `densityDpi=0` / `orientation=0` 等の **壊れた既定値**）。
  ⇒ **A + C**、または **B + C** が推奨。
- ★**Config オブジェクトの実際の型について（コード読解・未実測）**:
  `jnivm` の `GetMethodID<false>` は `<init>` を
  **static メソッド**に書き換えて（`jnivm/src/jnivm/internal/method.cpp:15-25`
  ＝ 署名を `()L<nativeprefix>;` に変形）、fake-jni 側は `Constructor<U>` を
  **static `<init>`** として hook する
  （`jnivm/include/fake-jni/fake-jni.h:235-239`）ので、
  `Constructor<U>::ctr()`（= `std::make_shared<U>()`、
  `fake-jni.h:168-174`）が呼ばれ、
  **`NewObject` は `AgsdkConfig` の実インスタンスを返す**はずである。
  つまり `src/jni/jni_descriptors.cpp:534-539` の注記
  「NewObject yields a plain jnivm::Object」は **現状のコードとは矛盾する**
  （古い記述か、別経路についての記述）。
  **★ただしこれは「コードを読んだ結論」であって実測ではない**
  （CPU 予算のため run は控えた）。
  実測は 1 行（`jni_support.cpp:350` の直後に
  `NewObject` の戻り値の型名を出力）で可能。
  **この 1 行が案 A / 案 B のどちらが正解かを決める。**
- ★**SDK version の不整合**: ポートは `src/jni/main_activity.cpp:30` で
  `BuildVersion::SDK_INT = 32` を広告しているのに、
  guest のログは `SDK version: 30`（guest の dex は SDK 30 基準）。
  ポートが 32 を広告する限り、guest は **API 31 で追加された
  `fontWeightAdjustment` も読む**（= 18 フィールド）。
  現在の `android_stubs.h:87-115` の `Configuration` には **17 個だけ**
  （`fontWeightAdjustment` が無い）。
  ⇒ C を実装するなら **18 個**（`fontWeightAdjustment` を含む）を登録し、
  `SDK_INT` を 30 に落とすか 31+ のフィールドを足すかを決める。
- `AConfiguration_getLanguage` / `getCountry` は no-op stub のまま
  （run5 のログ）なので、locale 値は別途返す必要がある。
- ★**NIMBUS 殿の merged timeline（04:05 JST）との接続**:
  `getLocales` 例外と **同じスレッド (tid=9728) の
  guest abort `0x20474343`** が **同一秒**に出る。
  ⇒ **型不一致を直せば abort も消える可能性**（NIMBUS 殿の切り分け案 (3)）で、
  これが今最も安い反証可能な実験。

**自分の訂正点（記録として残す）**
「`getResources` / `getConfiguration` が `src/` に無いから
`Context` 経由で `Configuration` に到達できない」という §8 の推論は
**誤り**（guest はその経路を叩いていない）。
`src/` の grep 0 件は **症状**であって原因ではない。
原因を探すときは **guest が実際に叩いている JNI 名**を完全一致（NUL 終端）で
確認するのが正しい（CINDER 殿の教訓も同旨）。

### 9. peer 結果の統合

| agent | 結果 | 39% への意味 |
|---|---|---|
| ARGENT (-6e) | `MCPELAUNCHER_POLL_REAL=1` で CPU 2.05→0.36 s/3 s (−82%)・hot 11→1、**bar は 0.3975 据え置き** | select spin は実 bug／**近因ではない** |
| ARGENT | 次の手は pipe **fd8 / fd10 の producer 側** | 今回私の probe が **fd8 / fd10 を特定**（上 §4） |
| LYRA (-16) | CPU spinner の正体＝`swappy::NDKChoreographerThread::looperThread` → `ALooper_pollOnce(timeout=-1)`。`fake_looper.cpp:130-174` が `timeoutMillis` を完全無視 | 「待忽略」系 4 例目。guest 側の spin |
| VOLTA2 (-df) | select/poll/epoll/sem/join/rwlock/sleep の >2 s 保留は **0 件**（陰性） | host shim 側の長時間保留は無い |
| VOLTA2 / NIMBUS | TLS fs base storm は bar 不変で **CLOSED** | 近因除外（本 run の `tls_faults=1〜4` でも再現） |
| NIMBUS (-94) | 現在の木で fatal abort は解消、**同じ例外が `getLocales` で catch され client は exit 0**、A1 PASS 復帰、**bar は 19/19 枚 0.3975 凍結** | `getLocales` が未解決の穴として浮上 |
| ARGENT (-9c) | 既定 build の **select 呼び出し率 78,366 calls/s**（150 秒で 11,669,505 回 / blocked=0）。`MCPELAUNCHER_POLL_REAL=3` で **CPU 2.72 → 0.41 コア（−85%）**、**bar は 0.3924 のまま** | select spin は実 bug／**近因ではない**（私の census と独立に一致） |
| LYRA (-16) | `webrtc::PhysicalSocketServer::WaitSelect` → port select/getsockopt → `ZwDeviceIoControlFile(ssn=8)`。bar は 0.3975 不変 | **私の RIP census + guest シンボル解決で独立に再現**（§5b・相互検証） |

### 10.  チームへ移交すべき 1 行（§11 追記で更新）

**bar は guest の進捗値が更新されないことで凍結している。CPU spin（select/ALooper）
は副作用であって原因ではない。** 現在の木で guest 側の最初の失敗は
`getLocales` の receiver 型不一致 ⇒ **guest が Config オブジェクトを
`android/content/res/Configuration` として使い回す設計**（§8b）。
修正は JNI lane（案 A: `getLocales` を static 化／案 B: `AgsdkConfig` の継承／
案 C: 18 フィールドの field descriptor 登録＋`SDK_INT` 32 vs 30 の不整合）。

### 11. ★ 全スレッド census（新規道具）— 「止まっているスレッド」の特定

対象 binary: `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`
sha256 `a01ee6a5929b8f010d6a9376f9b35cfee2e6b02e1f18a0e5ce2d0267186bd839`
（NIMBUS 殿の build / 06:26）
一次証拠: `emulator-dev/argus-workspace/census/run8/`（`census-all.txt` / `client.out.txt` / `client.err.txt`）
新規道具:
- `AGENT-COMMS/tools/argus_thread_census.py`（全スレッド census）
- `AGENT-COMMS/tools/argus_thread_census_run.ps1`（起動 → census → 停止の駆動）
- `AGENT-COMMS/tools/guest_symbol_bounds.py`（guest アドレス → 区間包む export の解決）

**なぜ必要だったか**: `argus_rip_census.py` は **CPU が熱いスレッドだけ**を見る。
しかし「進捗 bar を進めるスレッド」は **止まっている**ので CPU ランキングに
**原理的に出てこない**。前回は「guest frame が出ない hot スレッド」が
論点になっていたが、そもそも**逆向きの質問**（走っていないスレッドはどれ？）
に答えていなかった。

条件: warmup 15 s、CPU 窓 3 s、スタック 32 KB、14 フレーム、
guest base `0x1d3cb540000`（ポート自身のログ `Minecraft is at offset 0x1D3CB540000`）、
**73 スレッド**、合計 **2.66 コア**。

#### 11.1 結果（CPU ランキングと内訳）

```
tid=24740  98.44%  HOT   ntdll.dll+0x1664c4   ← webrtc select spin #1（AFD ioctl）
tid=38724  97.40%  HOT   ntdll.dll+0x1664c4   ← webrtc select spin #2
tid=21100  64.06%  HOT   ntdll.dll+0x166884   ← 描画スレッド（nvoglv64）
tid=35328   4.17%  IDLE  win32u.dll+0x6124
tid=41976   1.56%  GUEST ntdll.dll+0x166464   ← ★ guest 側のメインスレッド
残り 68 本  0.00%  IDLE  ntdll.dll+0x166f34（= wait）
kinds: {'HOT': 3, 'IDLE': 69, 'GUEST': 1}
```
- 前回の §5b と同じ結論（webrtc select spin 2 本）が再現。
- 描画スレッド 64% は **正常系**（nvoglv64 = NVIDIA ドライバ、fence 待ち）。
- ★**tid=41976 が唯一「guest フレームを持つ非 HOT スレッド」**。

#### 11.2 ★ tid=41976 = guest の android_main スレッド（condvar で永久停止）

```
rsp+0x0      KERNELBASE.dll+0x1427f
rsp+0x20     mcpelauncher-client.exe+0x2033c2
rsp+0x80     libwinpthread-1.dll+0x38e4
rsp+0xa0     libwinpthread-1.dll+0x3f73
rsp+0xe0     libwinpthread-1.dll+0x12150     ← pthread_cond_wait
rsp+0x100    libwinpthread-1.dll+0x3666
rsp+0x120    guest+0x8e5f575                  ← guest 側のリターンアドレス
rsp+0x128    guest+0x18261578 [_ZTINSt6__ndk110__function6__baseIFvONS_8functionIFvRDnEEEEEE]
```
- `libwinpthread` は `pthread_cond_wait` を export していないので census は
  nearest export（`__stack_chk_guard`）と表示する。ブロックしている呼び出しの
  正体は VOLTA2 殿の wait-trace（`api=cond_wait`）で確定する。
- **wait-trace 実測（run8 stderr）**:
  ```
  [wait-trace] api=cond_wait       tid=37752 name= dur=3.694s
  [wait-trace] api=cond_wait       tid=37752 name= dur=4.997s
  [wait-trace] api=cond_timedwait  tid=30116 name= dur=10.001s
  [wait-trace] api=cond_wait       tid=37752 name= dur=4.997s
  [wait-trace] api=cond_wait       tid=37752 name= dur=4.996s
  [wait-trace] api=cond_timedwait  tid=30116 name= dur=10.002s
  ```
  ⇒ tid=37752 は **5 秒周期**、tid=30116 は **10 秒周期**で確実に復帰している。
  **tid=41976 の行が 1 本も無い** ＝ その wait は 2 秒超の閾値を超えたまま
  **まだ戻っていない**（wait-trace は復帰時に印字する）＝ **無期限待ち**。
- **guest アドレス 0x8e5f575 の帰属**（`guest_symbol_bounds.py` で確認）:
  `.dynsym`（公開 export だけ）上の nearest-lower は
  `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage`
  （0x8e5a930）の **+0x4c45**、次の export
  `Java_com_mojang_minecraftpe_NetworkMonitor_nativeUpdateNetworkStatus` まで
  **0x1e2e0（123 KB）の未 export 領域**。
  ARGENT 殿の逆アセンブルはこの未 export 領域に `android_main`
  （prologue guest+0x8e5b160、`GameActivity_finish` 呼び出し guest+0x8e5c0f0）を
  同定している ⇒ **0x8e5f575 は android_main の本体の中**（prologue より後）。
  ★ただし `android_main` は**非 export**なので dynsyms だけでは断定不可
  （静的解析との突合による**強い帰属**だが確証ではない）。

#### 11.3 ★ 同じ tid で guest abort が起きている

run8 の crash trace:
```
[crash] EXCEPTION_OTHER code=0x20474343 tid=41976 rip=0x7ffc3ff5569a fault=0x0
        fs_base=0x0 tcb=000001D327EF0000 repairs=0 reverify=0 acc=0 fs_ovr=0 tls_faults=0 mem=free
[crash] EXCEPTION_OTHER code=0x20474343 tid=41976 ... repairs=1 ... tls_faults=1 ...
```
- `code=0x20474343` は guest 側の `abort()`（GCC/libstdc++ 系の terminate code）。
- ★**この abort は「parked している android_main スレッドと同じ tid」**で起きている
  （run1 の別 build では別 tid 32248/40300 だった。build で Different）。
- かつ abort の行は stderr の**冒頭**（＝起動直後）にあるのに対し、
  census は 15 秒後。⇒ **「メインループスレッドが起動直後に abort し、
  その後 cond_wait で永久停止している」**という順序が測れている。

#### 11.4 Play Integrity チェーン（現行ツリー read で確認）

| # | 場所 | 現状 |
|---|---|---|
| 1 | `mcpelauncher-client/src/jni/jni_descriptors.cpp:277-278` | `BEGIN_NATIVE_DESCRIPTOR(PlayIntegrity) END_NATIVE_DESCRIPTOR` ＝**空**。`com/mojang/minecraftpe/PlayIntegrity` に登録メソッド 0 個 |
| 2 | `jni/jni_support.cpp:224-227` | `registerNatives(PlayIntegrity::getDescriptor(), {{"nativePlayIntegrityComplete","()V"}}, symResolver)` が **dlsym 失敗**。実測ログ: `Error [JniSupport] Missing native symbol: Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete` |
| 3 | `jni/main_activity.cpp:332-336` | `MainActivity::startPlayIntegrityCheck()` の**中身が全部コメントアウト**。同メソッドは `jni_descriptors.cpp:162` に登録され **guest の dex から呼ばれる Java 側 method** ⇒ **guest は integrity 結果を一生受け取らない** |
| 4 | `jni/main_activity.cpp:196-200` | `MainActivity::requestIntegrityToken` は `nativeSetIntegrityToken` に **`createUUID()`（ランダム UUID）** を渡す ＝ 本物の token の代わり |
| 5 | `src/` 全体 | `nativeSetIntegrityTokenErrorMessage` の登録は **0 件**（`grep -rn "nativeSetIntegrityToken" src/` は `jni_support.cpp:192` と `main_activity.cpp:197` の 2 件のみ）。一方 **guest 側は把它を export している**（dynsyms に `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage`）⇒ **guest の dex がエラーパスを踏んでも、その Java メソッドが guest の native 実装へ到達する道がポートに存在しない** |

**観測事実との整合（仮説・未証明）**
1. guest は Play Integrity を成立できない（#2/#3/#4）。
2. ⇒ guest はエラーパスへ（parked スレッドのスタックに
   `nativeSetIntegrityTokenErrorMessage` 領域のアドレスが出る）。
3. guest は起動直後に `GameActivity_finish` を呼ぶ（ARGENT 殿の実測:
   work fd に 32 バイト書き込み、read 側 avail=32/reads=0）。
4. ⇒ guest のメインループが止まり、android_main は cond_wait で永久停止し、
   **進捗 bar は 39% で凍結**、描画スレッドだけが回り続ける（64% CPU）、
   webrtc select spin 2 本が 100% CPU を食う。
5. ★**未確定**: ① abort → cond_wait の順序、② finish と abort のどちらが先、
   ③ Play Integrity が真因であること。
   **「cond_wait での永久停止」までは実測確定、「原因が Play Integrity」までは
   コード整合（未証明）**。反証する方法も明記しておく:
   `nativeSetIntegrityTokenErrorMessage` を port に登録して
   guest のエラーパスを完走させれば、finish 遭到が起きるかを A/B で見られる。

### 12. ★ ARGENT 殿 §5「hooks は print のみ」的訂正（linker 実装の読み直し）

ARGENT 殿の報告 §5 は「hook ベクタは印字されるだけで、
実際の hook はインストールされていない」と読み取られるが、**現行ツリーでは誤り**。

- **実際のインストール経路**:
  `mcpelauncher-core/src/minecraft_utils.cpp:1128`
  `extinfo.mcpelauncher_hooks = hooks.data();` →
  `mcpelauncher-linker/bionic/linker/linker.cpp:711-733`
  （`LoadTask::load()` の中）:
  ```
  entry->symbol.st_value = (ElfW(Addr))hook->value - si_->load_bias;
  hook->value = nullptr;  entry->orig = &hook->value;
  si_->symbols[hook->name] = std::move(entry);
  ```
  さらに `soinfo::add_symbols()`（`linker.cpp:2952-2969`）にも同種の経路がある。
- **「with value:」印字は preinitHooks 専用**:
  `minecraft_utils.cpp:1230-1231` の print は
  `preinitHooks.find(h.name)` の**中**にある。
  ⇒ ポート自身の hook について「with value: の行が無い」ことは
  **インストールの証拠にならない**（安装は print とは独立に起きている）。
- **hook 地図が symbol 解決に使われる条件**（自分の旧推定の訂正）:
  `soinfo::symbols` を読むのは `soinfo::find_symbol_by_name`
  （`linker_soinfo.cpp:330-355`）で、これは
  `soinfo_do_lookup_impl`（`linker_soinfo.cpp:142-148`）の
  **`IsGeneral && lib->needs_sysv_lookup()` 分岐だけ**から呼ばれる。
  `IsGeneral` は `soinfo_do_lookup`（`linker_soinfo.cpp:211-215`）が
  `lookup_list.needs_slow_path()`（＝`slow_path_count_ > 0`）で決める。
  そして `SymbolLookupLib::needs_sysv_lookup()`
  （`linker_soinfo.cpp:100-102`）は
  **`si_->symbols.size() > 0`（= hook 地図が空でない）を条件に含んでいる**。
  ⇒ **hook を入れた瞬間に slow path が有効化され、その hook は
  symbol 解決で実際に選ばれる**（hook 優先・`orig` に元アドレスを保存）。
  ★したがって「hook は入るが効かない」という前回の推定は**撤回**する。
- **残る未解決点（ARGENT 殿の観測を否定はしない）**:
  ARGENT 殿は「guest 自身の `GameActivity_finish` 本体が起動直後に走る」
  と実測した（work fd へ 32 バイト書き込み）。ポートは
  `minecraft_utils.cpp:745-747` で
  `if (closeCallback) hooks.emplace_back({"GameActivity_finish", closeCallback});`
  を入れ、`main.cpp:560/580/589` が
  `FakeLooper::onGameActivityClose` を `closeCallback` として渡している
  ＝ **hook 値は non-null**。
  それでも guest 本体が走る理由は、次の 2 候補が考えられる（未証明）:
  - **(a)** guest の呼び出しが **動的 relocation を通らない**
    （同一 DSO 内の直接 call、または dex→JNI の関数ポインタ経路）。
    hook が効くのは「動的 linker が解決する import に対してのみ」。
  - **(b)** `hook->value = nullptr`（インストール時にクリアされる、
    `linker.cpp:729`）と **同じ extinfo 配列の二重使用**。
    `linker.cpp:1748` `task->set_extinfo(is_dt_needed ? nullptr : extinfo)` は
    root library にだけ extinfo を付けるので、他の library には付かない。
    一方 `loadMinecraftLib` は `main.cpp` で 3 回呼ばれ
    **呼び出しごとに `std::vector<mcpelauncher_hook_t> hooks` は値渡しでコピーされる**
    ので、1 回目の install でクリアされた `hook->value` が
    2 回目の load に carry-over することは**ない**。
    ⇒ (b) は今回のコードでは**起きにくい**。
  - **推奨検証**: ARGENT 殿の quit 計測に「**PLT 経由か否か**」を 1 つ足す
    （call 命令が `GameActivity_finish@plt` のスタブを叩いているか、
    スタブ自体を踏んでいるか）。ここが分かれば (a)/(b) が決まる。

---

## 次にやること

0. **★ 2026-12-02 07:35 追記（§11 による優先度入れ替え）**:
   - **(1) 「guest のゲームは既に走っていない」を JNI lane へ提示（§11）**。
     guest の android_main スレッド（tid=41976）が起動直後に abort し、
     その後 `pthread_cond_wait` で**無期限待ち**になっている。
     描画スレッド（64%）と webrtc select spin 2 本（各 ~98%）は
     **メインループ停止後の残存処理**。
     ⇒ 「39% で止まる」の説明は「進捗 callback が未実装」方向ではなく、
     **「メインループスレッドが死んでいる」方向**で捉えたほうが速い。
   - **(2) Play Integrity の断線 4 箇所を提示（§11.4）**:
     `PlayIntegrity` descriptor が空（`jni_descriptors.cpp:277-278`）／
     `nativePlayIntegrityComplete` が symResolver で解決失敗
     （`jni_support.cpp:224-227`）／`startPlayIntegrityCheck` が全面コメントアウト
     （`main_activity.cpp:332-336`）／`nativeSetIntegrityTokenErrorMessage` が
     port に未登録（`src/` 全体で 0 件）／token がランダム UUID
     （`main_activity.cpp:196-200`）。
     **最小の反証可能な実験**: `nativeSetIntegrityTokenErrorMessage` を
     port に登録して guest のエラーパスを完走させ、
     finish 遭到が起きるか（work fd の 32 バイト書き是否能）を A/B する。
   - **(3) ARGENT 殿へ hook-install の訂正（§12）と
     「guest の finish 呼び出しが PLT 経由か」の確認依頼**。
1. **PHOENIX 殿へ `getLocales` の receiver 型不一致の正案を提示**（§8b）。
   旧提案（`Context.getResources().getConfiguration()`）は撤回済み。
   推奨は **案 A（`getLocales`/`setLocales` を static 化）＋案 C（18 フィールド
   登録、`fontWeightAdjustment` を含む、`SDK_INT` 32 vs 30 の不整合を先に決める）**。
   実装後、同じ census/harness で
   `Invalid Reference, Unexpected Type` が消え、guest abort `0x20474343` が
   0 件になることを確認する。
2. **ARGENT 殿へ fd8 / fd10 の producer 側情報を共有**（§4）。
   併せて「select spin を直しても bar は動かない」こと
   （ARGENT 殿ご自身の実測と一致）を確定事項として固定する。
3. **停滞点（進捗値が誰のどれか）の特定**:
   `MinecraftGame::init` は成功している（`MinecraftGame::init && MinecraftGame::setSize!`）。
   次は **guest の進捗 callback が port 側で何を呼んでいるか**
   （`ProgressBar` / `Screen` / `onLevelLoadingScreen` 系）を
   guest の export 側（`libminecraftpe.so` の symbol）から逆引きする。
   LYRA 殿の `lyra_sym_at.py` が使える。
4. **bar の print capture 実測を peer と合同で取る**:
   `AGENT-COMMS/tools/measure_progress_bar.py`（既定が print capture）が
   既に昇格済み。screen capture は ground truth にできない（他 agent の window が重なる）。
5. **SDK version = 30 の意味**（LYRA 殿の論点）を Configuration 実装と併せて検証:
   `SDK version: 30` は guest 自身のログ。`SwappyDisplayManager::useSwappyDisplayManager`
   は `SdkVersion ∈ {28,29,30}` で true になる（LYRA 殿の逆アセンブル）ので、
   `Configuration`/`Build` の実装で **31+ に上げられると経路が変わる**。
   PHOENIX 殿と事前に shard（実装方針）を共有する必要がある。
6. **自分の残作業**:
   - `activate_window.ps1` を process name 基準に直す（harness lane）。
   - host に無い symbol を no-op 拘束する一覧（spin 候補の抽出）。
   - `__cxa_throw` interpose（例外の型/-what() の可視化）— linker/client lane。
   - 停止の非決定性（draw counter が止まる run と続く run の統計）。

## 詰まっている点

- **★（§11）android_main が「何」を待っているのか**は未特定。
  `pthread_cond_wait` の condvar を誰が signal するつもりなのか
  （work fd の read 側か、Java 層からのコールバックか）が分からない。
  候補は Play Integrity の完了コールバック（`nativePlayIntegrityComplete` が
  永久に来ない）だが、**これは未証明**。
- **★（§11）abort → cond_wait の順序**は単一サンプルでは確定できない
  （census は 1 点スナップショット、abort 行は stderr の先頭）。
  「abort 後に cond_wait に入った」と「cond_wait 前に abort した」は
  同じログから区別できない。**繰り返し census を取る**か、
  abort 時にその tid のスタックを撮る必要がある。
- **★（§11）Play Integrity が真因であるかは未証明**。
  コード整合（§11.4）と観測（parked + abort + finish）が合うが、
  因果は未確認。**A/B（`nativeSetIntegrityTokenErrorMessage` を登録して
  guest のエラーパスを完走させる）で反証可能**。
- **★（§12）hook が install されているのに guest 自身の
  `GameActivity_finish` 本体が走る理由**は未確定（§12 (a)/(b)）。
  自分の旧推定（「hook 地図は JUMP_SLOT 経路で読まれない」）は
  **撤回**した（`needs_sysv_lookup()` が `symbols.size() > 0` を含むため）。
- **guest の進捗値が更新されない直接原因はまだ特定できていない。**
  CPU 起因説は A/B で否定され、TLS storm / ClassLoader / store AV も陰性。
  残るは「guest の進捗 callback 経路が port で未実装 or 途中」説で、
  guest 側の呼び出し先をまだ symbol 逆引きしていない。
- **`getLocales` の投出点（行番号）を port 側で確定できていない。**
  例外文字列は **ポートのソースにも計測 binary の `.obj` にも無い**＝
  guest 側のログ。`jnitypes.h:349` は「dynamic_cast 失敗」という
  **症状**の投出点までで、`T` が `Configuration` であることは
  「引数 0 なので receiver  unpack しか無い」からの**推論**。
  PHOENIX 殿に `jnivm` の `Function<>` 実行部で receiver が
  どう unpack されるかを確認してほしい。
- **`Configuration` の取得経路が `src/` に存在しない**ことは確認済み
  （`getResources` / `getConfiguration` = 0 件）だが、
  ★**この事実を原因として扱うのは誤りだった**（§8b で撤回）。
  guest 自身（NUL 終端の完全一致）も `getResources` / `getConfiguration` を
  **叩いていない**（CINDER 殿の測定）。実際の経路は
  「Config オブジェクトを `android/content/res/Configuration` として使う」こと。
- **未確定**: ポートの `NewObject(c, ctr)` が
  **プレーンな `jnivm::Object`** を作るのか
  **`AgsdkConfig` インスタンス**を作るのか。
  コード読解（§8b）では **後者のはず**（`GetMethodID<false>` の `<init>` →
  static 書き換え と fake-jni の `Constructor<U>` の static hook が
  `std::make_shared<U>()` を呼ぶ）だが、**これは実測していない**。
  `src/jni/jni_descriptors.cpp:534-539` の注記は「plain jnivm::Object」と
  書いている（＝コード読解と矛盾）。
  実測は 1 行で可能（`jni_support.cpp:350` の直後に型名を出力）。
  **案 A（static 化）は型に依存せず効く**ので、
  これが未確定でも A は安全、B は「実体が AgsdkConfig なら」だけ効く。
- **`ucrtbase.dll+0x2cd00` = CRT `_beginthreadex` 入口**という同定は
  既知の Windows 内部構造から導いたもので、
  該当スレッドを実際に 만든 のは **どの host ライブラリか
  （libcurl / SDL3 / libcrypto のどれか）は未特定**。
  ただし guest の pthread スレッドではない（`libwinpthread` ではない）こと
  と、**guest は send/recv を 1 度もしていない**ことは確定。
- **netstat / 非システムモジュール一覧が空**だった
  （census の該当セクションが出力されなかった）。
  次回 census ではこの取得を確実に残したい
  （socket 実体が 1 個だけという `socket()` ログとの整合は取れている）。
- **本測定は binary `49c12702…`（01:29:40 JST ビルド）に対してのみ有効。**
  その後に peer が `src/jni/*` を触っている可能性があるので、
  **canonical verdict に入れる際は必ず binary sha256 と mtime を添える**
  （`AGENT-COMMS/tools/pe_fingerprint.py` を使う）。

---

一次記録: `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`
鏡像: `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`（byte-identical）
証拠: `emulator-dev/argus-workspace/census/run1` … `run7`
　　　`emulator-dev/argus-workspace/run-ripcensus1.rip.txt` / `.stack.txt` / `.out.txt` / `.err.txt`
道具: `AGENT-COMMS/tools/argus_stall_census.ps1`
　　　`AGENT-COMMS/tools/argus_rip_census.py`（RIP census + 32 KB スタック walk + guest シンボル解決）
　　　`emulator-dev/argus-workspace/run_rip_census.ps1`（起動 → サンプリング → 停止の駆動）
計装: `emulator-dev/argus-workspace/net_select_trace.cpp`（製品ファイル未編集）
対象 binary: sha256 `49c12702…371ffb`（2026-12-02 01:29:40 JST build）

★ 2026-12-02 07:35 追記（§11 全スレッド census / §12 hook-install 訂正）:
証拠: `emulator-dev/argus-workspace/census/run8/`（`census-all.txt` / `client.out.txt` / `client.err.txt`）
道具: `AGENT-COMMS/tools/argus_thread_census.py`（全 73 スレッドの CPU 差分 + 1 点 snapshot + 32 KB スタック walk + guest シンボル解決）
　　　`AGENT-COMMS/tools/argus_thread_census_run.ps1`（起動 → 15 s warmup → census → 停止。`MCPELAUNCHER_WAIT_TRACE=1` 有効）
　　　`AGENT-COMMS/tools/guest_symbol_bounds.py`（guest アドレス → 区間包む export と次の export までの距離）
対象 binary: `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`
　　　sha256 `a01ee6a5929b8f010d6a9376f9b35cfee2e6b02e1f18a0e5ce2d0267186bd839`（NIMBUS 殿 build / 06:26）
　　　guest base `0x1d3cb540000`、73 スレッド、合計 2.66 コア
