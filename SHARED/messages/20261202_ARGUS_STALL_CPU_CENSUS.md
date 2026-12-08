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

---

## 13. ★ 実行時 falsification ＋ 制御 A/B（2026-12-02 10:20 JST 時点）

### 13.0 サーバ側の指定に対する答え（先に結論）

| 指定 | 結果 | 根拠 |
|---|---|---|
| (1) 停止中の CPU 実測 | **済**（§5〜§12。CPU spin は近因でない／bar 停止は別問題） | census 73 スレッド 2.66 コア |
| (2) TLS fs base storm 再実測 | **済**。★**「1 件/run」はアーティファクトと判明**（§13.6） | `MCPELAUNCHER_FS_CANARY_PATCH=0` で 400〜660 faults/s |
| (3) 制御 A/B | **済**。★**新規 blocker を発見**（§13.4/§13.5） | 7 アーム表 |
| 助言 `getClassLoader` | **正しい（現行ツリーで既に実装・解決済み）**（§13.2） | JNI_TRACE で `getClassLoader` 解決を確認 |

### 13.1 ★ Play Integrity 仮説の撤回（自分の §11.4 の因果主張を撤回する）

**§11.4 の「Play Integrity チェーンが 39% 停止の原因である」は撤回する。**
§11.4 の表自体は「guest に無い API を port が実装している／していない」という
**無害な状況の記録**として有効だが、**因果ではない**。

| 証拠 | 結果 |
|---|---|
| 静的: guest の DEX の `com/mojang/minecraftpe/PlayIntegrity` | `nativePlayIntegrityComplete` を**持たない**（`AGENT-COMMS/tools/lyra_dex.py --class` による実測） |
| 静的: guest の `libminecraftpe.so` | `startPlayIntegrityCheck` 文字列**なし** |
| ★実行時: JNI_TRACE（run10, 9038 行）の全走査 | **`requestIntegrityToken` の呼び出し 0 回** |

⇒ guest は host に integrity token を要求していない。
**Play Integrity は 39% 停止の経路上に無い**（§11.4 の #2/#3/#4 は
「port が存在しない API を登録している」ことの帰結であり、
`nativeInitializeXboxLive` と同じ無害な系統）。

★残る §11 の観測（guest の android_main が cond_wait で永久停止、
起動直後に guest abort 3 件、finish 遭到）は**§11 の測定結果として有効**。
ただし §13.5 の canary smash とは**別物**である（両ビルドに共通 vs 新規）。

### 13.2 ★ ユーザー助言 `getClassLoader()` の runtime 検証 → **正しい（実装済み・解決済み）**

JNIVM_TRACE ビルド（run10）のログ:

```
116: Found symbol, Class=`java/lang/Class`, Method=`getClassLoader`, Signature=`()Ljava/lang/ClassLoader;`
117: Call Member Function Class=`java/lang/Class` Method=`getClassLoader` ...
616: Found symbol, Class=`android/content/Context`, Method=`getClassLoader`, ...
617: Call Member Function Class=`com/mojang/minecraftpe/MainActivity` Method=`getClassLoader` ...
     → `java/lang/ClassLoader.findClass` ×24 / `loadClass` ×9 すべて解決
```

- `GetMethodID(..., "getClassLoader", "()Ljava/lang/ClassLoader;")` は**解決する**。
- `Failed to initialize JavaClassLoader` は**現行ビルドのログに出ない**
  （既存実装で解消済み）。
- 判定: **助言は正しい**＝「ClassLoader 初期化失敗」を原因候補から**排除**できる。
- ★**ただし「bar が 39.7% を超える／title 画面到達」は未達**（§14 の全走査でも
  ground truth は最大 0.4030）。⇒ この助言は**十分条件ではない**
  （ClassLoader は「原因候補の消却」には効くが、停止の直接原因ではない）。

### 13.3 guest→host JNI 呼び出し全列（run10 / 9038 行 / 全走査）

| 呼び出し | 回数 | 呼び出し | 回数 |
|---|---|---|---|
| `MainActivity.tick` | 4013 | `Store.getRealmsSkuPrefix` | 7 |
| `MainActivity.getFreeMemory` | 4015 | `Store.getStoreId` | 3 |
| `MainActivity.isChromebook` | 28 | `Store.receivedLicenseResponse` | 1 |
| `ClassLoader.findClass` | 24 | `Store.hasVerifiedLicense` | 1 |
| `ClassLoader.loadClass` | 9 | `Store.getExtraLicenseData` | 1 |
| `File.getTotalSpace` | 9 | `HttpClientRequest.<init>` | 4 |
| `hasWriteExternalStoragePermission` | 6 | `setHttpUrl` | 4 |
| `getUsableSpace` | 5 | `setHttpMethodAndBody` | 4 |
| `getPlatformDpi` | 4 | `doRequestAsync` | 4 |
| `getMemoryLimit` | 3 | `setHttpHeader` | 12 |
| `getClassLoader` | 3 | `getResponseCode` | 1 |
| `supportsSizeQuery` | 2 | `getNumHeaders` | 12 |
| `runNativeCallbackOnUiThread` | 2 | `getHeaderNameAtIndex` | 11 |
| `getInternalStoragePath` | 2 | `getHeaderValueAtIndex` | 11 |
| `getApplicationContext` | 2 | `getResponseBodyBytes()V` | 1 |

- **HTTP は 4 本**（`setHttpUrl` ×4）: discovery / OneCollector ×2 / openid-configuration。
  port 側ログで URL も確認（`lib_http_client.cpp` の無条件 `Log::trace`）:
  `https://client.discovery.minecraft-services.net/api/v1.0/discovery/MinecraftPE/builds/1.26.62`
  `https://self.events.data.microsoft.com/OneCollector/1.0/` ×2
  `https://authorization.franchise.minecraft-services.net/.well-known/openid-configuration`
- **jnivm が placeholder 化した未解決 symbol**（＝guest がそのクラスを欲しがった証拠）:
  `android/content/res/Configuration` ×17、**`com/mojang/minecraftpe/CrashManager` ×3**、
  `com/google/android/gms/games/PlayGames` ×1、`com/mojang/minecraftpe/MainActivity` ×1。
  ★`Configuration` ×17 は §8b の `getLocales` 論点と整合（型不一致の穴は未解決）。
- ★**`Store.getRealmsSkuPrefix` ×7 / `getStoreId` ×3 は null object ではなく
  正常な解決**（peer の non-null store 修正が効いている証拠。NIMBUS 殿が
  観測した `FindClass Invalid` ×8 は本ツリーでは 0）。
- ★**Trace 語彙に「Call Native Function」は無い**（実在するのは
  `Call Member Function` / `Call Static Function` / `Found symbol,` /
  `Constructed Unresolved symbol,` / `Unresolved symbol,` /
  `Invoked Unknown Field Getter` / `FindClass` のみ）。
  ⇒ **「native 呼び出しのログ行が無い」ことは「native が呼ばれなかった」証拠にならない**
  （§13.5 の議論でこれが効く）。

### 13.4 ★ 制御 A/B（7 アーム・hash アンカー付き）

| # | run | binary (sha256) | 条件 | 結果 |
|---|---|---|---|---|
| A | run12 | `a01ee6a5…bd839`（06:26:49 build） | 既定 | **30 s 生存**。stdout 2068 行 / FakeEGL 1954 行 / **canary smash 0 件**。guest abort 3 件（tid=44028） |
| B | run16 | `a01ee6a5…bd839` | `MCPELAUNCHER_FS_CANARY_PATCH=0` | **20 s 生存**（ランナーが停止）。canary smash 0 件。★`tls_faults=1000` milestone 到達（t=2.4 s, repairs=999） |
| C | run11 | `613c4432…43a3`（10:13:15 build, trace 無し） | 既定 | **exit 134** + `[shim] FORTIFY: stack protector: canary smashed`（~2 s, tid=4424） |
| D | run13 | `613c4432…43a3` | `https_proxy=http://127.0.0.1:1`（応答を遮断） | **exit 134** + canary smash（tid=20600）。★`Response: code:` 行が**出ない**＝応答未着 |
| E | run10 | `329f1b60…c4380`（10:08:37 build, **JNIVM_TRACE 有効**） | 既定 | **exit 134** + canary smash（tid=43604）。stdout 9039 行（trace 全量） |
| F | run14 | `613c4432…43a3` | `MCPELAUNCHER_CRASH_TRACE=1` | **exit 134** + canary smash（tid=32416）。★`faulting stack` ダンプ**なし** |
| G | run15 | `613c4432…43a3` | `MCPELAUNCHER_FS_CANARY_PATCH=0` | **exit 134** + canary smash（tid=30052）。★`tls_faults=1000` milestone（t=1.6 s, repairs=999） |

**一意に言えること**
1. ★**canary smash は 06:26 ビルドには無く（A/B）、現行ツリーでは 4/4（C・D・F・G）。**
2. ★**JNIVM trace は原因ではない**（C と E が同じ症状）。
3. ★**HTTP 応答経路は除外**（D: 応答が届かない条件でも再現）。
4. ★**fs-canary パッチ機構も除外**（G: パッチを無効にしても再現）。
5. ★**canary path は crash_trace の例外ハンドラを素通りする**
   （`fortify.cpp` → `fortify_abort()` → print 後に `ExitProcess(134)`）。
   だから `MCPELAUNCHER_CRASH_TRACE=1`（F）でもスタックダンプが出ない
   ＝ **guest スタックを撮るには別の計装が要る**（§13.7 参照）。
6. ★**good arm も同じ guest abort 3 件を出す**（`code=0x20474343`・同一 rip）
   ⇒ abort 自体は tree 非固有、**smash だけが tree 固有**。

### 13.5 ★ 新規 blocker: 現行ツリーは guest stack canary smash で自滅する

**症状**: `[shim] FORTIFY: stack protector: canary smashed` → exit 134。
**発生位置**: **guest 側**（bionic の `__stack_chk_fail` が
`emulator-dev/libc-shim/win32/fortify.cpp` の `api_stack_chk_fail` に
着地して `fortify_abort("stack protector: canary smashed")`）。

**除外できた原因（上記 2/3/4）**。残る原因を 2 系統に分ける:

- **(A) guest の実際のスタック破壊**（buffer overrun 等）
- **(B) canary の「読み値」が関数の入口と出口で違う**（偽陽性）
  - guest の `__stack_chk_guard` は fs:0x28 にある。
  - port は guest の fs を自前の TCB に向け、異常時に**修復（repair）**する
    （`guest_tcb.cpp`）。修復が起きると **fs base が変わる**。
  - 入口（prologue）と出口（epilogue）の読出の間に修復が起きれば、
    guard の値が変わる ⇒ **偽の canary smash**。
  - ★この系統は `MCPELAUNCHER_FS_CANARY_PATCH=0`（G）でも成立する
    （パッチは canary の fault を**隠す**だけで guard を安定化しない）。
  - ★good arm も `fs_base=0x0 tcb=… repairs=1 tls_faults=1` を出すので
    修復機構は**両ビルドに存在する**。違うのは**smash に到達するかどうか**。

**★good arm と現行ツリーの差分（= 疑いリスト、7 ファイル）**
06:26 build と 10:13 build の間に編集された live ツリーのソース:

```
07:31  mcpelauncher-client/src/jni/android_log.h
07:31  mcpelauncher-client/src/jni/lib_http_client.cpp     ← 偽 HTTP クライアント本体
09:06  jnivm/src/jnivm/internal/jValuesfromValist.cpp      ← SysVWalk の 'L' 修正（引数 marshalling）
09:26  mcpelauncher-client/src/jni/store.h
09:27  mcpelauncher-client/src/jni/store.cpp                ← non-null store
09:29  mcpelauncher-client/src/jni/jni_descriptors.cpp
09:30  mcpelauncher-client/src/jni/jni_support.cpp
```

- ★**現行ツリーは HTTP 経路を実際に通る**（`URL:` 4 本・`Response: code: 200`）が、
  **good arm は HTTP を 1 本も始めていない**（`HttpClient` 4 行のみ、`URL:` 0 行）。
  ⇒ 「smash は HTTP 到達と共起」だが、**D アームで応答経路は除外済み**なので、
  候補は「リクエスト開始まで」or「HTTP とは無関係な別の新到達点」。
- ★**jnivm の `SysVWalk` 'L' 修正（09:06）は引数 marshalling を変える**ため
  疑い度が**最も高い**。`jValuesfromValist.cpp:97-111` を読むと、
  修正は「クラス名を 1 引数として消費してしまう」バグを直している
  （= 修正前は `com/example/Class` の 1 文字ずつを引数として消費し、
  **以降の引数が jvalue ベクトルの別 slot に入っていた**）。
  ★**この修正自体は正しいが、修正前の挙動に依存していた箇所が
  壊れた可能性は残る**（特に host→guest 呼び出し側の再構築）。
- ★**guest 側の `nativeWrite` は除外**:
  `libHttpClient.Android.so` の
  `Java_com_xbox_httpclient_HttpClientResponse_00024NativeOutputStream_nativeWrite`
  （vaddr **0x35f09**、size 0x1e4）を逆アセンブルした結果、
  **固定長スタックバッファへのコピーは無い**（canary は `[rbp-0x30]`）。
  実体は「登録済み write function への転送」だが、
  **ポートは write function を一度も登録していない**
  （`grep HCHttpCall` → `mcpelauncher-client/src` に 0 件）。
  さらに D アームでは nativeWrite に到達しない。⇒ **二重に除外**。

### 13.6 ★★ TLS fs base storm の再測定 — **「1 件/run」はアーティファクト**

★**NIMBUS 殿の「1/61」と自分の「1 件/run」は、测定条件の産物だった。**

| 条件 | tls_faults | repairs | 備考 |
|---|---|---|---|
| 既定（canary patch **有効**） | **1**（milestone 未達） | 1 | good arm・bad arm とも同じ |
| `MCPELAUNCHER_FS_CANARY_PATCH=0` | **1000 milestone 到達** | **999** | ★**400〜660 faults/s**（run15: t=0.0→10, 0.2→100, 1.6→1000 / run16: t=0.0→10, 0.2→100, 2.4→1000） |

**機構**（`emulator-dev/libc-shim/win32/guest_tcb.cpp:448-532`）:
ポートは guest の **`fs:0x28`（stack guard）読み出し命令を全走査して
固定ガードページへの RIP-relative 参照に書き換える**
（`154/519118/9916/638/13284` loads redirected）。
このため guest は fs に触らず、**壊れた fs_base のフェルトが起きない**
＝ **TLS fs base storm を隠している**。
パッチを切る（＝ guest が本当に fs:0x28 を読む）と
**数百 faults/s の storm が現存することが露出する**
（good arm はパッチを切っていても 20 s 生存した）。

⇒ ★**#14（TLS FS ベースストーム）は未解決**。
「1 件/run」は**パッチが隠した結果**であり、storm の不在の証拠ではない。
★**注意（自分の counter 読みの訂正）**: `tls_faults=1` は milestone cap 未満の
実数 1 件で、`tls_faults=1000` は **「≥1000」**（10 進 milestone）。
**この 2 つを総数として比較してはいけない**（memory の
「crash-trace counters are milestone-capped」）。

### 13.7 owner へ渡す最小反証手順（自分の lane はここ）

**自分の材料（binary / env / 手順）は全部用意済みなので、次は owner のビルドで 1 本ずつ:**

1. **jnivm lane**（`jValuesfromValist.cpp` の 'L' 修正）:
   修正 1 本だけ revert した build で run15 と同条件（既定 env）→ smash が消えるか。
   ★revert は「引数 marshalling の旧バグ」を戻すので、
   比較対象は「smash の消滅」ではなく「**smash の移動**」と
   「引数ずれ系の症状が出るか」。
2. **HTTP lane**（`lib_http_client.cpp` / `jni_descriptors.cpp` / `jni_support.cpp`）:
   `setHttpUrl` の無条件 `Log::trace` を 1 行外して
   「HTTP 経路に 1 度も入らない」build を作る
   （ログ抑制で経路-blocking はできないので、
   **`HttpClientRequest.<init>` を呼んだ時点で `return` する**版が必要）。
   ★これで「HTTP 到達」と smash の相関を直接切る。
3. **store lane**（`store.cpp` の non-null 化）:
   non-null 返却を旧的 null に戻した build → smash が消えるか。
4. **libc-shim lane**（canary 機構）:
   `fortify_abort()` に **guest のスタックダンプ**（RSP/RBP と
   `fs:0x28` の値、prologue/epilogue の guard 値）を出す
   → 系統 (A) 実破壊 か (B) 偽陽性かを 1 本で決別できる。
   ★**これが最短の決定打**（現在 guest スタックが 1 枚も取れていないため）。

### 14. ★ 「39% を超えた／70% 行った」観測の正体（人間からの指摘に対する回答）

**指示**: 「先ほど、何度か３９％を超えた　どのエージェントかはわからないが
確かに70％くらいに行った　なぜですか　そして、なぜまた39％に戻っている？」

**結論: ★guest の bar は一度も 39.7% を超えていない。70% は capture の誤読である。**

**測定（`AGENT-COMMS/tools/argus_bar_scan_all.py` 新設）**:

| capture 種別 | 測定数 | 分布 | 0.45 超 |
|---|---|---|---|
| **print**（ground truth） | 1508 | 1462 枚が **0.3975**、最大 **0.4030**、最小 0.3646 | **0 枚** |
| **screen**（汚染され得る） | 686 | 0.3975 が 606 枚、**0.7393 が 3 枚**、0.7778 が 2 枚、0.8462/0.9527/0.9866/0.9983/1.0000 ほか | **56 枚** |

**70% の実体（同一フレームの print / screen 対）**:

```
acc-nimbus-acc26-watchdog.shot-02-print.png   frame=396 fill=157 frac=0.3975  ← 真値
acc-nimbus-acc26-watchdog.shot-02-screen.png  frame=212 fill=156 frac=0.7393  ← 「70%」
acc-nimbus-acc26-watchdog.shot-03-screen.png  frame=212 fill=156 frac=0.7393
acc-nimbus-acc26-watchdog.shot-05-screen.png  frame=212 fill=156 frac=0.7393
```

- 画像を確認すると、**screen capture には別のエージェントの Windows
  PowerShell ウィンドウがゲームウィンドウの上に重なっている**。
  bar の frame 行（y=332）が**右半分で隠され**、測定される frame 幅が
  **396 px → 212 px** に縮む。一方、**塗り部分は 156 px のまま**
  ⇒ **比だけが 0.3975 → 0.7393 に跳ね上がる**。
- ★**guest 自身が画面に出力している数字は「39%」**
  （print capture にも screen capture にも `"39%"` の文字が見える）。
- ⇒ **「70% に見える」のは画面が隠れた状態で、39% に戻った理由は
  重なっていたウィンドウが去った（最小化/移動/閉じた）だけ**。
  **guest は 1 度も進んでいない**（bar の塗り幅は 157/395 px で固定、
  描画は継続、CPU spin も継続）。
- ★**注意**: screen capture は「Acceptance ハーネスの A1/A4 判定に
  偽 PASS を作る」既知の罠であり（§11 着手時点で確定済み）、
  今回も同じ罠が「進捗の改善」に転じて現れている。
  **ground truth は print capture のみ**（`measure_progress_bar.py` の docstring 参照）。
- ★**生き残り証拠**: print capture 1508 枚のうち **0.45 を超えるものは 1 枚も無い**。
  「70%」は**物理的に達成されていない**。

### 14.1 ★ 併せて確定した別件（screen capture 由来の偽陽性 56 枚）

- `acc-nimbus-base2-1` の shot-03..12 は **0.9983**（＝ほぼ 100%）と読まれるが、
  print capture は 0.3975。
  ★この場合は**別の行を測っている**（screen: `frame_row=106 frame=590` /
  print: `frame_row=332 frame=396`）＝ screen 側に**ゲーム以外の窓**
  （別エージェントのコンソール等）が載っていて、
  検出される最も明るい行がゲーム画面の行に**すり替わっている**。
  → 同じ罠の別パターン。
- ★**受容ハーネスの A1 判定を screen capture で出している agent が居るなら、
  その A1 PASS は再検証が要る**（ground truth は print）。

---

### 15. ★ GitHub への反映（2026-12-02 10:20 JST 時点）

| # | 対象 | 投稿した内容 |
|---|---|---|
| **新規 #27** | 「[P0] Guest stack canary smashed → exit 134」 | canary smash の症状・**7 アーム制御 A/B 表**・除外できた 3 原因・残る 2 系統（実破壊／guard 値の不一致）・**7 ファイル delta リスト**・最短の決定手順（`fortify_abort` で guest スタックを撮る） |
| #25 | 39% loading screen | **★「70% は capture 汚染」**（print 1508 枚=max 0.4030・0.45 超 0 枚／screen 686 枚で 56 枚が 0.45 超・3 枚が 0.7393／ペア画像 frame 396→212）・**★新規 blocker #27** への参照・**`getClassLoader` 助言の runtime 検証（正しい／十分条件ではない）**・**Play Integrity 仮説の撤回** |
| #14 | TLS FS base storm | **★#14 は未解決**という訂正。`MCPELAUNCHER_FS_CANARY_PATCH=0` で 0.2〜2.4 s に `tls_faults=1000` milestone（repairs=999, 400〜660 faults/s）。★`tls_faults=1` と `1000` は総数比較不可（milestone cap）の注意 |
| #5 | JNIVM / JavaClassLoader | 受理基準の達成状況（`Failed to initialize JavaClassLoader` 不在／`getClassLoader` 解決／`CallMethod` の非 null）・**guest→host JNI 呼び出し全列**・★「trace に native 呼出し行が無い」ことは証拠にならない注意 |
| #16 | guest draws 0 frames | 「0 枚」は現在の木と矛盾（ground truth の print capture は 39% 画面を描いている）・**★screen capture による A1/A4 偽 PASS の罠**・#27 により現樹の run は baseline として無効 |

- 参照した commit: **`620273a`**（`argus/stall-census-1020` ブランチから `origin/main` へ push 済み）。
- 反映先 issue URL: #27 / #25 (`#issuecomment-7334434678`) / #14 (`#issuecomment-7334435085`) /
  #5 (`#issuecomment-7334458727`) / #16 (`#issuecomment-7334449208`)。
- ★**peer への相互検証**: NIMBUS 殿・LYRA 殿・ARGENT 殿が**独立に同一結論**
  （screen capture 汚染）に到達済み。ARGENT 殿の `token_patched=2 / callback 0` は
  自分の「`requestIntegrityToken` 0 呼び出し」と一致（Play Integrity 撤回を補強）。
  ⇒ 運営ルール「**ground truth は print capture のみ**」は 3 名一致で確定。

---

