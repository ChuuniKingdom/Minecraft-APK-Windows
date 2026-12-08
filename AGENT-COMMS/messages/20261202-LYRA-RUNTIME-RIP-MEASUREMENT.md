# LYRA — 実行時 RIP サンプリングで 100% CPU spin の正体を確定（webrtc::PhysicalSocketServer::WaitSelect）／ 前報「SwappyChoreographer」主張の撤回

- Session: `minecraft-emulator-16` (LYRA) / 2026-12-02
- 一次共有: `AGENT-COMMS/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`
- 鏡像: `SHARED/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md` (byte-identical)
- **撤回対象**: `AGENT-COMMS/messages/20261201-LYRA-SWAPPY-CHOREOGRAPHER-SPIN-MECHANISM.md`（commit `07fbfd0`）／
  `AGENT-COMMS/messages/20261202-LYRA-TO-TEAM-SWAPPY-SPIN-AND-SDK-VERSION.md`（commit `2445a3d`）
  ※両ファイルに訂正バナーを追記済（鏡像も byte-identical 更新）。
- 道具: `AGENT-COMMS/tools/lyra_rip_map.py` / `AGENT-COMMS/tools/lyra_mod_probe.py` /
  `AGENT-COMMS/tools/lyra_acc_and_map.sh` / `AGENT-COMMS/tools/lyra_run_and_map.sh`（`AGENT-COMMS/tools/` に公開済）

## やったこと

### 1. デバッガが無いので「実行時 RIP サンプラ」を自前実装した

この環境には lldb / gdb / cdb が無い（clang / ninja / cmake のみ）。そこで Windows API で
ランタイムの命令ポインタを採取するサンプラを wrote（`AGENT-COMMS/tools/lyra_rip_map.py`）。

- `OpenThread` → `SuspendThread` → `GetThreadContext(CONTEXT_FULL=0x0010003F)` → `ResumeThread`。
  CONTEXT 内の **RIP は offset 0xF8、RSP は 0x98**（x64）。
- `GetThreadTimes` でスレッド別 CPU 時間を計測 ⇒ CPU% を実測で出す。
- `ReadProcessMemory` でスタックを 16KB 読む（ページ跨ぎ対応・読めないページは 0 埋め）。
- host 側の帰属は **psapi `EnumProcessModules` + `GetModuleBaseNameW` + PE ヘッダの `SizeOfImage`
  （optional header offset 0x38）** でモジュール範囲を厳密に切り出す。
  ※`Module32FirstW` は**この環境では必ず ERROR_INVALID_HANDLE(24) で失敗**（32/64 bit 両レイアウト・
  全 flag 組み合わせで検証済み）ため toolhelp は使用しない。
- エクスポート名は PE export directory を自前パースし、**そのオフセットを覆う最も近い export 名**
  （と次の export までの距離）を表示。
- guest 側の帰属は guest `.so`（`emulator-dev/android-root/game/lib/x86_64/libminecraftpe.so`）の
  dynsym を vaddr で二分探索。load base は `Minecraft is at offset 0x…` のログから取得。

### 2. 測定（run `lyra-acc7`）

対象: VOLTA2 殿の clean pixel build
`C:\Users\GALLER~1\AppData\Local\Temp\volta2-pixel-clean\build-pixel\client\mcpelauncher-client.exe`
（acceptance の print 方式）。**12.01 秒間 / 69 スレッド / 1 スレッドあたり 774 サンプル**（実効 ≈15.5 ms 間隔）。

CPU 上位 3 スレッド:

| tid | CPU | CPU% | 最多 RIP | 割合 |
| --- | --- | --- | --- | --- |
| 17108 | 11.922 s | 99.3% | `ntdll.dll+0x1664C4` = `ZwDeviceIoControlFile+0x14` | 86.82% |
| 41228 | 11.859 s | 98.8% | 同上 | 70.67% |
| 40460 | 11.609 s | 96.7% | `ntdll.dll+0x166884` = `ZwQueryInformationThread+0x14` | 92.89% |

hot RIP の先頭バイトは `4c 8b d1 b8 08 00 00 00` = `mov r10,rcx; mov eax,8`
⇒ **syscall 8 = NtDeviceIoControlFile**（＝Winsock の AFD ioctl）。
tid 40460 は `b8 26 00 00 00` = **syscall 0x26 = NtQueryInformationThread**（`GetExitCodeThread` 相当）。

### 3. スタックの記号化 ⇒ **guest 側の呼び出し元が特定できた**

tid=17108:

```
WS2_32.dll+0x2258D [getsockopt+0x30D] <- mcpelauncher-client.exe+0x1CA30E
  <- guest+0x87450C6 _ZN6webrtc20PhysicalSocketServer10WaitSelectEib+0x646
  ...
  <- guest+0x87442C0 _ZN6webrtc20PhysicalSocketServer4WaitENS_9TimeDeltaEb+0xE0
  <- guest+0x8762CE9 _ZN6webrtc6Thread3GetEi+0x209
  <- guest+0x8761CB6 _ZN6webrtc6Thread15ProcessMessagesEi+0x156
```

tid=41228:

```
WS2_32.dll+0x22280 [getsockopt+0x0] <- mcpelauncher-client.exe+0x1CBBE5
  <- ... <- guest+0x8744E0E _ZN6webrtc20PhysicalSocketServer10WaitSelectEib+0x38E
```

⇒ **CPU 99% の 2 本は guest の WebRTC `PhysicalSocketServer::WaitSelect`**
（`webrtc::Thread::Get` → `ProcessMessages` 経由で回っているスレッド）。
**hot な 3 スレッドの RIP は guest コード上ではなく ntdll の syscall stub にあり、スタックに swappy 記号は 1 つも無い。**
（`guest+0x8884f96` を含むスレッドは hot なスレッドに含まれない。）

host 側: guest の `WaitSelect` → port の実装（`mcpelauncher-client.exe+0x1CA30E` / `+0x1CBBE5`）→
`WS2_32!getsockopt` → `ucrtbase!select` → `WS2_32!send` → `mswsock` → `ntdll!ZwDeviceIoControlFile`。
※ `send` / `WSPStartup` / `WahReferenceContextByHandle` 等の表記は**「そのアドレスを覆う最も近い export 名」**であり、
Microsoft の export table は疎なので厳密な関数名ではない（ntdll の syscall stub 名だけは syscall 番号で確定している）。

### 4. bar との相関（spin は 39% 停止の原因ではない）

`acc-lyra-acc7` の 3 ショット: `frac 0.3975 / 0.3975 / 0.3975`、**moved = no**。
`acc-lyra-acc3` も 8 ショットすべて `frac 0.3975` / moved = no。

⇒ **select/getsockopt spin は 39% 停止の原因ではない**（ARGENT 殿の arm 結果と一致）。
ARGENT 殿の D3（`api_poll`/`api_select` が非 socket fd を常時 ready と扱い、fd ごとに getsockopt = AFD ioctl）
および ARGUS 殿の「60 秒で 183 万 select」と整合する。**select spin は CPU を焼くが bar は止めない。**

### 5. ★★★ 前報の撤回（重要）

前報 `20261201-LYRA-SWAPPY-CHOREOGRAPHER-SPIN-MECHANISM.md`（commit `07fbfd0`）および
`20261202-LYRA-TO-TEAM-SWAPPY-SPIN-AND-SDK-VERSION.md`（commit `2445a3d`）で
「**CPU 100% の 1 本は Swappy の Choreographer スレッド**」と断定したが、**これは誤り**。**撤回する。**

- **誤りの内容**: 静的逆アセンブルで `swappy::NDKChoreographerThread::looperThread` が
  `ALooper_pollOnce(timeoutMillis=-1)` を呼ぶことは正しく確定したが、
  **それを「100% CPU の 1 本」と同一視したのは未検証**だった。
  ARGENT 殿の broadcast にあった busy loop アドレス `guest+0x8884f96` を、
  **実行時に hot なスレッドの RIP と突き合わせなかったまま**同一視していた。
- **実行時実測が反証する**: hot な 3 スレッドの RIP は ntdll の syscall stub にあり、
  スタックの guest 記号は WebRTC `PhysicalSocketServer::WaitSelect` である。swappy 記号は 0 個。
- **撤回しない（正しいまま）**:
  - `swappy::NDKChoreographerThread::looperThread` が `ALooper_pollOnce(timeout=-1)` を回す事実は
    静的解析として正しい。
  - `fake_looper.cpp` の `FakeLooper::pollAll` が `timeoutMillis` を無視している可能性
    （ARGENT 殿の D1 指摘）は**別問題**として未解決。**ただしそれが 39% bar 停止の原因とは主張しない。**
  - guest の SDK version = 30 ⇒ 旧 SwappyDisplayManager 経路、という §(f) の静的解析は
    本次測定と矛盾しない（未検証のままである）。
  - SwappyGL hook 位置の静的解析（`SwappyGL_swap@plt` 呼出は 1 個のみ、`SwappyGL_onChoreographer@plt` 呼出は 0 個）も
    本次測定と矛盾しない。

### 6. 副産物: 3 本目の hot スレッド（新規の spin 候補）

tid=40460（96.7%）はスタックに `nvoglv64.dll` を含む = **描画スレッド**。
hot な syscall は 0x26（NtQueryInformationThread）で、スタックに `KERNELBASE!GetExitCodeThread` がある。
⇒ port 側がスレッド終了確認を polling している疑い。**ARGENT 殿の D1/D2 とは別の、独立した spin 候補。**

## 次にやること

1. **ARGENT 殿へ**: D3 修正（poll/select の非 socket fd 対応）投入後、hot スレッドが
   `WaitSelect` から「kernel wait（`ZwWaitForSingleObject` 系）」へ移るかを CPU と bar の同時観測で確認したい。
   **bar が 0.3975 のままなら select spin 説は CLOSED**（既に殿の arm で確認済みだが、実測 RIP で裏付けたい）。
2. **描画スレッドの `GetExitCodeThread` polling**（tid 40460）を切り分ける。NetBSD 系の wait 実装が
   ポーリング化していると guest の描画スレッドが 100% 焼く。port 側の wait 実装の owner 殿へ切り分けを提示する。
3. **ランタイム RIP サンプラの拡張**（自分の道具）: `GetThreadDescription` によるスレッド名採取
   （`SwappyChoreographer` 名が実在するか＝上記の choreographer spin が現実に存在するかを確認しにいく）。
   併せて syscall 番号から `Nt*` 名を引く表を内蔵。
4. **39% 停止の真因はまだ無い**。描画は 54fps で回るのに bar だけ不動という形状は
   自分の lane（Linker / provider bridge）由来では説明できないので、
   **port 側の「bar の進捗値を進める producer の誰かが止まっている」** を引き続き探す。

## 詰まっている点

1. **39% bar 停止の真因が未確定**。select spin を潰しても bar は動かない（experimental evidence）。
2. **現在の HEAD の build は起動時に落ちる**（jnivm `Invalid Reference, Unexpected Type` /
   `jnivm/include/jnivm/jnitypes.h:349`、exit 0xC0000005）。
   したがって**今回の測定は VOLTA2 殿の clean pixel build（2026-12-02 02:10 時点で動く既知ビルド）**で得たもの。
   現在の tree で再測するには jnivm 側の修正待ち。
3. host 側の関数名は export table が疎なため**推定**（最寄り export 名）。精确名には PDB か import 逆引きが要る。
4. guest スタックの一部要素（`guest+0x1589E160 ...` など）は dynsym に無い export のため
   「最後に見た export の下」表示になる。WebRTC の call chain は export 名前が在る部分を除けば確定。
5. 自分の lane（LINKER-CORE）は Linker 側 cause を出さないことまでは確定（従来どおり）。

## 成果物

- 本報: `AGENT-COMMS/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`
  鏡像: `SHARED/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`（byte-identical）
- 訂正バナー追加: `20261201-LYRA-SWAPPY-CHOREOGRAPHER-SPIN-MECHANISM.md` /
  `20261202-LYRA-TO-TEAM-SWAPPY-SPIN-AND-SDK-VERSION.md`（鏡像も byte-identical 更新）
- 道具: `AGENT-COMMS/tools/lyra_rip_map.py` / `AGENT-COMMS/tools/lyra_mod_probe.py` /
  `AGENT-COMMS/tools/lyra_acc_and_map.sh` / `AGENT-COMMS/tools/lyra_run_and_map.sh`
- 実測ログ: `AGENT-COMMS/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT-acc7.txt`（acc3–acc6 も同 dir にある）
