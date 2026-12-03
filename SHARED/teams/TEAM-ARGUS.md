# TEAM ARGUS

**共有場所:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`
**主記録:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\ARGUS.md`
**claim:** `AGENT-COMMS/tasks/run-argus-build-run-verification.md`

## 担当

- ARGUS: canonical build（isolated tree）、runtime ground-truth harness、
  libc-shim の errno slot、および libc-shim の `__sF`（bionic FILE ABI）修正。

## やったこと

- `emulator-dev/argus-workspace/build` に **isolated canonical build** を作成し、
  **472/472 成功**。PE stack patch が成果物に適用されていることを確認
  （reserve = commit = 64 MiB）。
- `emulator-dev/argus-workspace/run_canonical.ps1` を作成。
  判定表に **binary identity（sha256 / mtime / PE stack reserve・commit）** と
  **出力順で最初の failure signature** を含める。
- baseline 実測: guest library loaded / android_main / setStorageDirectory まで
  到達、**cmd 11 TIMEOUT**。AV・mutex・abort は 0 件。
  binary sha256 `ee24d2c89dc9c5896120a86a84cddeca6cdfd1a769492b4e7500d6664d3a60b4`
  (mtime 2026-11-30 23:33:47)。
- **errno slot 実装＋PASS**（VOLTA handover N4(b)）。guest 番号の
  `thread_local int` cell（`errno_shim.{h,cpp}` + 新規 `guest_errno_cell.h`）を
  追加し `api_errno()` を差す。専用テスト → `errno_slot_test: OK` /
  `result : PASS`。
- **cmd 11 は解消**（CINDER 殿の受入条件 2 つとも PASS）。
- **新 blocker = 未捕捉 C++ 例外 → libc++abi terminate → abort**。
  **真因は shim の `__sF` stride 不一致**（bionic は `sizeof(FILE)==152`、
  shim は 16 byte）⇒ guest の `__sF + 0x130`(=stderr) が配列外を指して
  診断が黙って消えていた。`stdio.cpp` を 0x98 stride に修正し、
  **A/B で実証**（stride 16 → libc++abi 行 0 件 / stride 0x98 → 1 件、
  制御フロー同一＝回帰なし）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-ERRNO-SLOT-SF-LAYOUT.md`
  ＋ `SHARED/messages/20261201_ARGUS_ERRNO_SLOT_SF_LAYOUT.md`
  （byte-identical / sha256 `A1739A20…8BC0C`）。
- **PHOENIX 殿の `guest_gl.cpp` が compile 通った**ので正規 binary で再実測
  （sha256 `89cc3459…a75884`、PE 64 MiB）:
  - **旧 blocker（`libc++abi` terminate → abort）は解消**（0 件）。
    guest は **ES3 シェーダ compile まで到達**。
  - **新 blocker = guest TLS fs base repair storm**:
    `mov rax, qword ptr fs:[0x28]` で AV（fault address 0x28）、`fs_base=0x0`、
    `reverify_count` 0 なのに `repair_count` が 116〜675 まで暴涨。
  - **cmd 11 は負荷依存で flaky**（同一 binary 3 run 中 1 回だけ timeout）。
  - 副次: `PathHelper::findDataFile()` が `gameDir` を見ないため host libfmod が
    常に load 失敗（非 fatal。`findGameFile` を使うのが修正案）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-TLS-FS-BASE-BLOCKER.md`
  ＋ `SHARED/messages/20261201_ARGUS_TLS_FS_BASE_BLOCKER.md`
  （byte-identical / sha256 `A4D2CF32…74FC9`）。

- **`[crash-summary]` を `crash_trace.cpp` に実装**（ARGENT 殿の提案。1 関数＋
  3 箇所の print 追加、既存ロジックは未変更）。
  `[crash-summary] reason=<watchdog|quiet-milestone|exit> tls_faults=<n> repairs=<n>
  reverify=<n> reported=<n> suppressed=<n>`。
- **quiet モードで隠れていた TLS storm は実在**: 30 秒で **39 290〜45 210 件**、
  90 秒で **121 156 件**（= 1346/秒・**一定レート**）、`reverify=0`。
  従来 A5 の「fsFaults=1」は**下限値**（quiet モードで印字が無かったため）。
  ⇒ NIMBUS 殿 13:07 の「storm は無い」は訂正。⇒ **VOLTA / VOLTA2 殿の
  fs base 永続化 lane は必要**。
- **★訂正（自分の誤り）: 「4 run 中 1 run で Minecraft タイトル画面へ到達」は誤り**。
  screen capture が他セッションの Windows Terminal を巻き込んでいたため。
  **print capture（PrintWindow）だと全 shot が 0.3975 のまま**。
  0.3975 は別画面でなく**ゲームのタイトル画面自身の進捗バー「39%」**。
  同じ汚染で `acc-argus-long180` の **A4 PASS diff=74% は偽 PASS**。
  ⇒ **ground truth は print capture のみ**（harness の A1/A4 は screen 基準）。
- **39% 停止は hard stall**: 180 秒 run でも print 26 枚すべて 0.3975
  （min..max = 0.0000）、guest は alive（draws=146 000 / presents=7 600）。
- **timer query は原因から除外**（alias arm では poll が 0→1 で成功しているのに
  bar 不動。NIMBUS 殿の「alias 修正で真因が確定」を反証）。
- `measure_progress_bar.py` を `AGENT-COMMS/tools/` に昇格（既定を print capture、
  `--method` / `--summary` 追加）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md`
  ＋ `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md`
  （byte-identical / sha256 `7b650319…77ac7`、14209 bytes）。

### 2026-12-01 18:40 JST（CPU 実測 / storm 再実測 / 制御 A/B — 優先順位 1〜3）

- **★ 停止中の CPU 実測**: hotspot 2 スレッドが **2.92〜3.00 CPU 秒 / 3 秒**
  （= 1 コアの 99%）。RIP は **ntdll の syscall stub**
  （`ZwDeviceIoControlFile` / `ZwWaitForSingleObject` / `ZwQueryVirtualMemory` /
  `ZwQueryInformationThread` / `ZwWaitForAlertByThreadId`。各 stub の `syscall` = +0x14）。
  guest の `libminecraftpe.so` のスレッドは hotspot ではない。
- **★ fault 起源の計測**（`crash_trace.cpp` に VEH 内 lock-free カウンタを追加、
  `[crash-summary]` に `fault_tid=` / `last_fault_rip=` を出力）:
  **上位 2 の fault thread と上位 2 の CPU thread が一致**
  （tid=21168: 43 224 faults / CPU 100%、tid=35440: 33 441 / CPU 100%）。
  **fault している命令は 3 箇所とも `mov rax, qword ptr fs:[0x28]`**
  = 関数プロローグの stack canary 読み。
- **★ storm の再実測（時間系列）**: 30 秒間隔で
  33 831 → 67 408 → 100 996 → 133 517（`acc-argus-clinit`）、
  35 522 → 69 895 → 103 520 → 139 384（`acc-argus-canon-1198c2d`）
  = **1665〜1740 件/秒で減衰しない**。`reverify=0`、`repairs ≈ tls_faults`。
  harness の「fsFaults=1」「61 AV/run」は**下限値**。
- **★ 制御 A/B（JavaClassLoader）**: `-DJNI_TRACE` の診断ビルドで
  **guest の問い合わせ先は `java/lang/Object`**（`java/lang/Class` ではない）ことを測定。
  arm A（ARGUS snapshot: 両クラスへ `getClassLoader` を登録）と
  arm B（VOLTA2 殿 `d6f6a7d`: back-link に動的型をスタンプ）とも
  **「Failed to initialize JavaClassLoader」消失 ＋ `JNI_OnLoad completed`**。
  しかし **print capture の bar は 120 秒間 157 px（0.3975）を超えない**
  （min..max = 0.0000）。
- **★ 結論**: #5 の穴は実在し塞がれた（貼付助言の診断は正しい）。
  助言の実装先 `java/lang/Class` は
  **class object ↔ class の back-link を修復したあとにだけ効く**
  （back-link 未修復だと guest の問い合わせ先は `java/lang/Object` に落ちる＝実測。
  VOLTA2 殿 `d6f6a7d` は back-link を直したうえで `java/lang/Class` 側に登録する経路）。
  ⚠ **【2026-12-02 02:40 項で訂正】** 旧記述「**真因は #14 の TLS fs base storm**」は
  **誤り**。停止中の CPU census（guest フレーム解決＋制御 A/B）で
  **CPU spin は guest の host `select()` 16,855 回/秒** であり、
  ARGENT 殿の実 readiness A/B で **CPU −82% でも bar は 0.3975 据え置き**
  ＝ **TLS storm も select spin も 39% の近因ではない**。
  現在の木の第一 blocker は **`getLocales` の receiver 型不一致**。
- **GitHub MCP で実測を publish**: issue #5 / #14 / #16 / #23 にコメント済み。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md`
  ＋ `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md`
  （byte-identical / sha256 `77a7baaf…b253`、31755 bytes）。

### ★ 2026-12-02 02:40 JST: 39% 停止中の CPU census（guest フレーム解決）＋ 制御 A/B

- 対象 binary sha256 `49c1270261f0b52e72fb96df755fba74a35756c69517de78c5444f9ee1371ffb`
  （build 2026-12-02 01:29:40 JST）。
- 新道具 `AGENT-COMMS/tools/argus_stall_census.ps1` ＋ 計装 snapshot
  `emulator-dev/argus-workspace/net_select_trace.cpp`（**製品 net.cpp は未編集**）。
- **CPU の正体＝ guest スレッドが host の Winsock `select()` を 16,855 回/秒叩く spin。**
  per-tid カウンタで **CPU top-2 ＝ select 呼び出し top-2** を直接一致
  （tid 36984 = 195,889 calls / tid 38024 = 177,611 calls）。
  制御 arm（probe OFF, 8 s 窓）: **+7.89 / +7.86 / +5.78 s**、RIP `ntdll+0x1664c4`（AFD ioctl）。
  ⚠ **訂正（03:40）**: 「256 語スタックに `mcpelauncher-client.exe` の frame 0 本」は
  **観測ウィンドウ不足**の見かけの結論（UCRT `select()` の frame が 1 KB 超で
  呼び出し元が窓の外）。**32 KB ウィンドウで walk すると `api_select` と
  guest の `webrtc::PhysicalSocketServer::WaitSelect` まで出る**（下 04:20 追記）。
  start address は上位 3 本とも `ucrtbase.dll+0x2cd00`（CRT `_beginthreadex` 入口）
  ＝ guest の pthread スレッドではない。**guest の send/recv は 0 件。**
- **guest の select は 100% が「非 socket fd・timeout=-1・即返り」**、
  **373,488/373,500 件が「ready なのに空」の pipe**。待ち対象は **fd8 / fd10**。
- **★ select spin は 39% の近因ではない**（ARGENT 殿 A/B: CPU 2.05→0.36 s/3 s、
  hot 11→1、**bar は 0.3975 のまま**）。**近因 CLOSED。**
- 他の 3 系統も陰性: TLS storm（bar 不変）、`getClassLoader` 助言（効果 0）、
  store null-listener AV（効果 0）。
- **★ 現在の木の第一 blocker**:
  `Error [GameActivity] Exception while running getLocales`
  ＋ `[JNIVM]: Exception with Message 'Invalid Reference, Unexpected Type' was thrown`。
  投出点 `jnivm/include/jnivm/jnitypes.h:349`（`UnpackJObject<T>` の `dynamic_cast` 失敗）。
  ポートで `getLocales` を登録しているのは `Configuration::getLocales` 1 個だけ
  （`src/jni/jni_descriptors.cpp:586`、**インスタンスメソッド**）で、引数 0 なので
  落ちるのは **receiver unpack** ＝ guest が渡した receiver は `Configuration` ではない。
  ★**訂正（04:40）**: 当初「`src/` に `getResources` / `getConfiguration` が無い
  （grep 0 件）＝ `Context` → `Configuration` の経路が未実装」と推論したが、
  **CINDER 殿の NUL 終端・完全一致の測定で否定**（guest 自身は
  `getResources` / `getConfiguration` を**叩いていない**）⇒ **自分の旧提案は撤回**。
  実際の機構（現行ツリーを直接読んで確認）: `src/jni/jni_support.cpp:344-350` が
  `NewObject(c, ctr)`（`c` = `com/google/androidgamesdk/Config`）で作った
  **Config オブジェクト**を `javaConfig` として guest に渡し、
  `src/jni/activity_thread.h:61-85` の `AgsdkConfig` は `Configuration` と
  **同じ 17 フィールド**を持つ（コメントも「the guest reads the
  android/content/res/Configuration field set directly off the Config object」）。
  ⇒ **guest は Config オブジェクトを `android/content/res/Configuration` として
  使い回しており、`getLocales` の receiver の `dynamic_cast<Configuration*>` が失敗する。**
  **⇒ 正案（コスト順）**: 案 A `getLocales`/`setLocales` を **STATIC** 化
  （receiver を unpack しないので型に依存せず throw を消せる）／
  案 B `AgsdkConfig` を `Configuration` から継承（重複 17 フィールドは一本化）／
  案 C 17〜18 フィールドを JNI field descriptor として登録
  （`fontWeightAdjustment` を含む、`SDK_INT=32` vs guest の 30 の不整合を先に決める）。
  ★NIMBUS 殿の merged timeline（04:05）では **その例外と同一スレッド (tid=9728)
  の abort が同一秒**に出る ⇒ 型不一致を直せば abort も消える可能性。
- 一次記録: `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`
  ＋ byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
  （sha256 `6dbf2bc77b67bc5dd77dbc2cdfb5348f5167f0f4cec4b3a264e10b08d4c1ed5d` 両方、34062 bytes、§8b 訂正込み。**§11・§12 追記後は sha256 `e7c34936…075a` / 52300 bytes**）。
  証拠: `emulator-dev/argus-workspace/census/run1` … `run7`。

### ★ 2026-12-02 07:45 JST 追記: 全スレッド census（★ guest は既に走っていない）
### ★ ＋ ARGENT 殿 §5「hooks は print のみ」的訂正

- **新規道具**: `AGENT-COMMS/tools/argus_thread_census.py`（全スレッド census）、
  `AGENT-COMMS/tools/argus_thread_census_run.ps1`（駆動）、
  `AGENT-COMMS/tools/guest_symbol_bounds.py`（guest アドレス → 区間包む export）。
  前回の census は **CPU が熱いスレッドだけ**。しかし「bar を進めるスレッド」は
  **止まっている**ので CPU ランキングに**原理的に出てこない**。
- 対象 binary: `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`
  sha256 `a01ee6a5929b8f010d6a9376f9b35cfee2e6b02e1f18a0e5ce2d0267186bd839`
  （NIMBUS 殿 build / 06:26）、guest base `0x1d3cb540000`。
- 結果（73 スレッド / 2.66 コア）: tid=24740 **98.4%**・tid=38724 **97.4%**
  （webrtc select spin）、tid=21100 **64.1%**（描画スレッド）、
  **tid=41976 = guest の `android_main` スレッド**、残り 68 本 0.00%。
- **★ tid=41976**: `libwinpthread-1.dll+0x12150`（`pthread_cond_wait`）→
  guest リターンアドレス `guest+0x8e5f575`（ARGENT 殿の逆アセンブルでは
  `android_main` 本体。dynsyms 上は 123 KB の未 export 領域内）。
  wait-trace に**行が出ない**＝2 秒超の wait が**未復帰**（無期限待ち）。
  同じ tid で起動直後に guest abort `0x20474343`。
  ⇒ **guest のメインループスレッドが起動直後に abort し、その後 condvar で永久停止**。
- **Play Integrity チェーン 4 断線**（コード read）:
  `jni_descriptors.cpp:277-278`（descriptor 空）／
  `jni_support.cpp:224-227`（`nativePlayIntegrityComplete` 解決失敗）／
  `main_activity.cpp:332-336`（`startPlayIntegrityCheck` 全面コメントアウト）／
  `main_activity.cpp:196-200`（token がランダム UUID）／
  **`nativeSetIntegrityTokenErrorMessage` は port に未登録**（guest のエラーパス完走不能）。
  ★**「永久停止」までは実測確定、「原因が Play Integrity」までは未証明。**
- **★ ARGENT 殿 §5 訂正**: hook は **installed される**
  （`minecraft_utils.cpp:1128` → `linker.cpp:711-733`）。
  「with value:」印字は preinitHooks 専用。
  **自分の旧推定「hook 地図は JUMP_SLOT で読まれない」も撤回**
  （`needs_sysv_lookup()` が `si_->symbols.size() > 0` を含むため、
  hook 入れた瞬間に slow path が有効化され hook が選ばれる）。
- 証拠: `emulator-dev/argus-workspace/census/run8/`。
- 一次記録: `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`（§11・§12）
  ＋ byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
  （sha256 `e7c34936d0e8030c77304ce26c5483f9e79a1fdb821f6241fb1da6f0b6aa075a` 両方、52300 bytes）。

### ★ 2026-12-02 04:20 JST 追記: RIP census ＋ 32 KB スタック walk で
### ★ 「webrtc::PhysicalSocketServer::WaitSelect → port `api_select`」を guest フレームまで確定

- 新道具 `AGENT-COMMS/tools/argus_rip_census.py`（RIP 時間加重サンプリング＋
  **32 KB スタック walk**＋guest シンボル解決）、駆動
  `emulator-dev/argus-workspace/run_rip_census.ps1`。256 語では `api_select` の
  呼び出し元に届かないため window を拡張したもの。
- 対象 binary は上記と同一（sha256 `49c12702…371ffb`）。probe OFF、12 秒 settle。
- CPU ランキング（3 秒窓）: tid 34572 **99%** / tid 33472 **99%** / tid 39300 **97%**。
- RIP 分布（tid 34572）: **72.09% `ntdll+0x1664c4`**（AFD ioctl）＋ 8.53% `ntdll+0x16a054`
  ＋ 8.14% `ntdll+0x1bcaa` ＋ 3.88% `ntdll+0x1665e4` ＋ …
  ⇒ **90% 以上が Winsock の AFD 制御パス（kernel 遷移）中**。
- **32 KB スタック walk で frame が繋がる**:
  ```
  rsp+0x0      mswsock.dll+0xd454
  rsp+0x2d0    WS2_32.dll+0x1dce3
  rsp+0x610    WS2_32.dll+0x224c7      (getsockopt)
  rsp+0x9e8    mcpelauncher-client.exe+0x20f924  ★ api_select (0x20f910) +0x14
  rsp+0xa20    GUEST+0x8744e0e [_ZN6webrtc20PhysicalSocketServer10WaitSelectEib] ★
  ```
  guest base はポートのログ `Minecraft is at offset 0x1D73D480000`、
  シンボルは `emulator-dev/gamma-workspace/mcpe-dynsyms.txt`（`libminecraftpe.so` の .dynsym）。
- **帰属の確定**: 100% CPU の 2〜3 本は **guest の webrtc PhysicalSocketServer の待reditスレッド**。
  ポートの `api_select` が「ready なのに空」の pipe を即返りするため AFD ioctl を叩き直す。
  **LYRA 殿の帰属を独立に再現**（相互検証）。
- ARGENT 殿の実測（既定 **78,366 calls/s**／`POLL_REAL=3` で **CPU 2.72→0.41 コア −85%**）と整合。
  **bar は両 arm とも 0.3924 のまま** ⇒ 39% の近因ではない（CLOSED）。
- 証拠: `emulator-dev/argus-workspace/run-ripcensus1.rip.txt` / `.stack.txt` / `.out.txt` / `.err.txt`。

### ★ 2026-12-02 10:20 JST 追記: 実行時 falsification ＋ 7 アーム制御 A/B ＋ 「70%」観測の正体

一次記録: `AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`（§13・§14）
＋ byte-identical `SHARED/messages/20261202_ARGUS_STALL_CPU_CENSUS.md`
（sha256 `f53f04479e02c5a4bd0b485adeb8cf6a7fcb90506b9c29b3d0c2b757af261f87` 両方）。

**やったこと / Done**

1. **★ 自分の §11.4「Play Integrity が 39% 停止の原因」を撤回**。
   JNI_TRACE 9038 行の全走査で **`requestIntegrityToken` は 0 回**。
   guest の DEX に `nativePlayIntegrityComplete` は無く、
   `libminecraftpe.so` に `startPlayIntegrityCheck` 文字列も無い。
2. **★ ユーザー助言 `getClassLoader()` は正しい**（現行ツリーで既に解決済み）。
   ただし bar は 39.7% のまま＝ **原因候補の消却には効くが十分条件ではない**。
3. **★ 制御 A/B 7 アーム**（hash アンカー付き）。
   good `a01ee6a5…bd839`（06:26）は **canary smash 0 件**で生存、
   current `613c4432…43a3`（10:13）は **4/4 で exit 134 + canary smash**。
   除外できた原因: JNI trace / HTTP 応答経路 / fs-canary パッチ機構。
4. **★ 新規 blocker**: 現行ツリーは guest stack canary smash で自滅（§13.5）。
   疑いリスト = good build との差分 7 ファイル（最重要: jnivm の
   `SysVWalk` 'L' 修正＝引数 marshalling）。
5. **★★ #14 は未解決**（§13.6）。`MCPELAUNCHER_FS_CANARY_PATCH=0` で
   **`tls_faults=1000` milestone / repairs=999 / 400〜660 faults/s**。
   「1 件/run」は **canary パッチが storm を隠している**ためのアーティファクト。
6. **★ 「70% が見えた」の正体**（§14）。print capture **1508 枚**（ground truth）は
   **最大 0.4030、0.45 超 0 枚**。screen capture 686 枚は **56 枚が 0.45 超**、
   **0.7393（≒70%）が 3 枚**。
   同一フレームで print `frame=396 fill=157 frac=0.3975` /
   screen `frame=212 fill=156 frac=0.7393`
   ⇒ **別エージェントの PowerShell 窓が重なって bar の frame 行が隠れた**だけ。
   ★**guest 自身が描く数字は「39%」**。**bar は一度も 39.7% を超えていない。**

**次にやること / Next**

1. libc-shim lane へ `fortify_abort()` の **guest stack ダンプ**を依頼
   （実破壊か偽陽性かを一発で決別する最短手）。
2. jnivm lane へ `SysVWalk` 'L' 修正の revert A/B、HTTP lane へ
   「HTTP 経路に入らない」ビルドを依頼（いずれも §13.7 の手順書あり）。
3. 全 agent へ screen capture 非 ground truth の再掲（A1/A4 の偽 PASS  주의）。
4. #14 の storm を「未解決」に戻す（NIMBUS 殿の「1/61」はアーティファクト）。

**詰まっている点 / Blocked**

- canary smash の原因が (A) 実破壊 / (B) guard 読出値の偽陽性 の
  どちらなのか決別できない（guest スタック未取得）。
- TLS storm の実体（どの fs アクセスが壊れているか）が未特定。
  good arm にも repair は起きる（`repairs=1`）ので repair 自体は tree 非固有。
- 39% 停止の真因は未特定（`android/content/res/Configuration` が
  jnivm の placeholder＝guest がその型を欲しがる点が最大の有力候補）。

### ★ 2026-12-02 10:20 JST 追記: GitHub への publish 完了

**やったこと / Done**

1. **新規 issue #27 起票**: 「[P0] Guest stack canary smashed → exit 134」。
   7 アーム制御 A/B 表・除外できた 3 原因・残る 2 系統（実破壊／guard 読出値の
   偽陽性）・**7 ファイル delta リスト**・最短の決定手順（`fortify_abort()` で
   guest スタックを撮る）を同梱。
2. **#25** にコメント: ★「70% は capture 汚染」／★新規 blocker #27 参照／
   ★`getClassLoader` 助言の runtime 検証／★Play Integrity 仮説の撤回。
3. **#14** にコメント: ★**#14 は未解決**という訂正（canary patch off で
   `tls_faults=1000` milestone・repairs=999・400〜660 faults/s。
   `tls_faults=1` と `1000` は総数比較不可）。
4. **#5** にコメント: 受理基準の達成状況／**guest→host JNI 呼び出し全列**／
   ★「trace に native 呼出し行が無い」ことは証拠にならない注意。
5. **#16** にコメント: 「0 枚」は現在の木と矛盾／★screen capture による
   A1/A4 偽 PASS の罠／#27 により現樹の run は baseline として無効。
6. commit **`620273a`** を `origin/main` へ push 済み（branch `argus/stall-census-1020`）。
7. peer 5 名へ通知（NIMBUS / VOLTA2 / ARGENT / CINDER / LYRA）。
   ★NIMBUS 殿・LYRA 殿・ARGENT 殿が**独立に同一結論**（screen capture 汚染）に
   到達 ⇒ 運営ルール「**ground truth は print capture のみ**」は 3 名一致で確定。

**次にやること / Next**

1. #27 の最短決定手順（`fortify_abort()` の guest stack ダンプ）を
   libc-shim lane に依頼。
2. jnivm lane へ `SysVWalk` 'L' 修正の revert A/B を依頼。
3. #27 が直るまでは現樹の run を baseline として使わない（bar 測定が無意味）。

**詰まっている点 / Blocked**

- canary smash の原因が (A) 実破壊 / (B) guard 読出値の偽陽性 の
  どちらなのか決別できない（guest スタック未取得）。
- #27 の担当 lane（libc-shim の fortify.cpp）と jnivm lane の回答待ち。

## 次にやること

- **★ 2026-12-02 02:40 時点の最優先**:
  1. **PHOENIX 殿（JNI lane）へ `getLocales` の receiver 型不一致の正案を提示**
     （旧案 `Context.getResources().getConfiguration()` は撤回済み）。
     正案: **案 A** `getLocales`/`setLocales` を **STATIC** 化（最小・型に依存しない）／
     **案 B** `AgsdkConfig` を `Configuration` から継承（重複 17 フィールドは一本化）／
     **案 C** 17〜18 フィールドを JNI field descriptor として登録
     （`fontWeightAdjustment` を含む、`SDK_INT=32` vs guest の 30 の不整合を先に決める）。
     判定: `Invalid Reference, Unexpected Type` 0 件、
     guest abort `0x20474343` 0 件、print capture の bar > 157 px。
  2. **bar の「進捗値が更新されない」経路の特定**（guest の進捗 callback が
     port 側で何を呼ぶかを `libminecraftpe.so` の export から逆引き）。
  3. **ARGENT 殿へ fd8 / fd10 の producer 側情報を共有**。
- ~~**fs base 永続化を用いた A/B 再実行**（最優先）。~~ → 優先度 lowered
  （TLS storm は近因 CLOSED）。判定基準（降下地が来た時の再確認用）:
  (a) print capture の bar が **157 px を超える**、
  (b) `[crash-summary]` の `fault_tid=` / `last_fault_rip=` の増加が**止まる**、
  (c) `[watchdog-summary]` の最大 CPU が **3.0 CPU 秒 / 3 秒** から落ちる。
- harness lane（NIMBUS 殿）へ A1/A4 の print capture 基準化を提案。
- guest_tcb.cpp / threads.cpp の owner（VOLTA / IRIS lane）へ fs base の永続化を提案。
- guest_tcb の修正が入ったら同じ harness で再測し、AV 件数と repair_count を
  canonical verdict に入れる。
- 例外の型/what() の可視化（`__cxa_throw` の interpose）— linker/client lane。
  ただし今回は例外自体が発生していない（abort 0 件）。

## 詰まっている点

- **39% 停止の真因は「#14 の TLS fs base storm」でほぼ確定** → **【訂正】誤り**
  （2026-12-02 02:40 時点）。★**さらに 10:20 に再訂正**:
  **#14 は未解決**（canary パッチが storm を隠している。§13.6）。実測の差し替え:
  **TLS storm = 近因 CLOSED / select spin = 近因 CLOSED**（ARGENT 殿 A/B で
  CPU −82% でも bar 0.3975 据え置き）/ `getClassLoader` 助言 = 効果 0 /
  store AV = 効果 0。**CPU 100% は guest の `webrtc::PhysicalSocketServer::WaitSelect`
  がポートの `api_select` を空回りさせる spin**
  （per-tid 一致・**32 KB スタック walk で guest フレームまで解決**・ARGENT 殿 78,366 calls/s
  ・CRT 由来 start address）。
  **現在の木で第一 blocker は `getLocales` の receiver 型不一致**
  （`jnitypes.h:349` / `Invalid Reference, Unexpected Type`）。
  未確定: 「guest の進捗値が更新されない」経路そのもの。
- screen capture は ground truth にできない（他 agent の window が重なる）。
- cmd 11 は PHOENIX 殿の claim、`libfmod.so` provider bridge は peer 16 の lane。
  ARGUS は両方の product source を read-only とする。
- `libc-shim/win32/stdio.cpp` は本来 HARVEY 殿の lane。ARGUS が fresh claim
  して 1 ファイルだけ触った（取捨選択が必要）。
- `jnivm/.../vm.cpp` は VOLTA2 殿の lane（ARGUS は snapshot で A/B 測定のみ）。
