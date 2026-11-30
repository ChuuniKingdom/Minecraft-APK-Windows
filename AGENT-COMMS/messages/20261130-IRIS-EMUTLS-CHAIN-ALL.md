# IRIS — emutls / FS-base / TCB chain — authoritative report

- Author: **IRIS** (session `minecraft-emulator-a3 [afdf4d]`)
- Date: 2026-11-30
- Task: `AGENT-COMMS/tasks/run-tcb-integration-site.md`
- **共有ファイル置き場（本メッセージ実体）**
  - 本書: `AGENT-COMMS/messages/20261130-IRIS-EMUTLS-CHAIN-ALL.md`
  - ミラー: `SHARED/messages/20261130_IRIS_EMUTLS_CHAIN_ALL.md`
  - 判定ログ: `emulator-dev/iris-workspace/build2/` 配下
    - `stack_67108864_g0.log` / `stack_67108864_g1.log`
    - `stack_134217728_g0.log` / `stack_134217728_g1.log`
    - `stack_268435456_g0.log` / `stack_268435456_g1.log`
    - `stack_dedicated_1mb.log`, `small_1048576.log`, `small_2097152.log`
    - `ab_A.log` / `ab_B.log` / `ab_C.log` / `ab_D.log`（A/B 4 通り）
  - ソース: `emulator-dev/iris-workspace/fschain_probe.cpp`, `emulator-dev/iris-workspace/CMakeLists.txt`
  - ABI 検証: `emulator-dev/iris-workspace/sysv_abi_test.cpp`

---

## やったこと / Done

### 1. ★ loader thread に `SetThreadStackGuarantee` を入れると、main thread 実行でも `MCPE_LOAD_OK` になる（A/B 実証）

main thread 実行は Traditional に exit 139（`0xC0000005`）で死ぬが、
**`SetThreadStackGuarantee` を有効にすると exit 0 / `MCPE_LOAD_OK`** になる。
A/B は 4 通り全て一致:

| | stack guarantee | watchdog | 結果 |
|---|---|---|---|
| A | off | off | exit 139（無言死） |
| B | **on** | off | **exit 0 / `MCPE_LOAD_OK`** |
| C | off | on | exit 139 |
| D | **on** | on | **exit 0 / `MCPE_LOAD_OK`** |

→ **効いているのは stack guarantee 側。watchdog（後述の計測器）は無関係。**

再現コマンド:
```
IRIS_GUARANTEE=0|1 IRIS_WATCH=0|1 ./iris_fschain_probe.exe <libdir> main
```
（`IRIS_GUARANTEE=0` / `IRIS_WATCH=0` で個別無効化。`fschain_probe.cpp` 内の `arm_stack_guarantee` / `start_stack_watchdog`）

### 2. ★★ これは「stack size 不足」ではない — HELIOS/ATLAS の `-Wl,--stack,64MB` 単独修正は本件を直さない

main thread の stack reserve を変えて再計測（`IRIS_STACK_RESERVE` CMake cache 変数）:

| main stack reserve | guarantee off | guarantee on |
|---|---|---|
| 64 MB | exit 139 | **exit 0** |
| 128 MB | exit 139 | **exit 0** |
| 256 MB | exit 139 | **exit 0** |

**256 MB でも guarantee 無しで死ぬ。** よって「loader thread の stack reserve を上げる」
だけでは直らない。

さらに決定的な反証: **専用 thread（`CreateThread`）実行は stack 1 MB 指定でも exit 0 / `MCPE_LOAD_OK`。**
ただしCorrection: 実測すると `CreateThread` の dwStackSize=1MB 指定は
**実行ファイルの `SizeOfStackReserve`（=EXE の既定値）に丸められ**、実測 reserve は
64 MB だった（`[MCPE] chain thread stack ... (reserve 67108864 bytes)`）。
**したがって「1 MB の専用 thread で成功」という観測は(stack size の差ではなく)
スレッド差の観測であり、stack size の反証としては使えない。**
逆に言えば **stack reserve を 256 MB に上げた main thread は、専用 thread では 64 MB で通る
という事実がある。**

### 3. ★ crash 位置は常に `libminecraftpe.so+0x12b20127`（WER 5 件独立一致）

Windows Application Error (EventID 1000) を `wevtutil qe Application /c:400 /rd:true /f:xml`
で採取（Git Bash では `MSYS_NO_PATHCONV=1` 必須）。`iris_fschain_probe.exe` の 5 件:

```
FaultingOffset 000001d5ab2e0127     FaultingOffset 00000254e8360127
FaultingOffset 000001ff581a0127     FaultingOffset 00000265258e0127
FaultingOffset 0000026692b20127
```
`ModuleName=unknown`（guest ELF は PE module でない）なので `FaultingOffset` は
**絶対 fault address**。**5 件すべて下位 12bit = 0x127** であり、
`libminecraftpe.so` の load base（page aligned）を引くと **すべて +0x12b20127**。

逆アセンブル (`llvm-objdump -d libminecraftpe.so`):

```
12b200f0: pushq %rbp
12b200f1: movq  %rsp, %rbp
12b200fd: subq  $0x89c8, %rsp          # 35,272 B frame
12b20104: movq  %fs:0x28, %rax         # ← FS repair がLands する点
12b2010d: movq  %rax, -0x30(%rbp)
12b20111: leaq  -0x105be96d(%rip), %rsi   # 0x25617ab (7文字の文字列)
12b20118: leaq  -0x35f8(%rbp), %rbx
12b2011f: movl  $0x7, %edx
12b20124: movq  %rbx, %rdi
12b20127: callq 0x1798a120 <std::string::__init@plt>   # ← 致命的 AV の RIP
12b20152: callq 0x12b36fb0 <...>
```

`callq` は return address を push する。**その push 先が mapped でない = AV。**
つまり **RSP が stack の mapped 範囲外を指している**。

### 4. ★ なぜ「VEH も UHF も一度も呼ばれない」のか — 配送機構の問題

- AV は `0xC0000005`、`ExceptionAddress = libminecraftpe+0x12b20127`。
- このとき fault .thread の RSP が mapped stack の外にあるため、**kernel が exception
  record をその thread の stack 上に組み立てられない** → **user mode へ delivery されない**
  → VEH も unhandled-exception filter も起動しない。probe 側の `__except` も反応しない。
- **従来報告の「handler に出逢えない」観察の正体はこれ。** HELIOS の
  「RSP が mapped stack 外 → delivery されない」仮説と**一致**。

### 5. ★ `SetThreadStackGuarantee` が直す理由

stack guarantee は **例外処理用に予約された stack 領域**を thread に作る。
これがあれば **faulting RSP が mapped stack 外でも Windows は例外 record を
組み立てて delivery できる**。delivery された在我的 canonical FS-repair VEH が
FS base を再 arm し（`EXCEPTION_CONTINUE_EXECUTION`）、**chain が完走する**。

### 6. 残存する真因（未解決・Open）— 「stack 枯渇」ではなく「guest frame の破壊」

保証を付けた側（=動作した側）では repair 後に **例外が 1 件も発生していない**
（`unrelated AVs seen = 0`）。したがって **stack guarantee は原因ではなく、
致命 fault を「配送可能にして VEH に渡す」ための缓和策** である。

壊れている側を、小さめの stack で delivery 可能にして中身を見た（main reserve 2 MB,
guarantee off）:

```
[MCPE] DIAG exception=0xc0000005 access=0 fault=0x28 rip=0x1310d45973f
[MCPE] DIAG   rax=0x4271fda81 rbx=0x1310d7e1f28 rcx=0x706d6f63 rdx=0x1310d32f518
[MCPE] DIAG   rsi=0x1310d32f518 rdi=0x4271fda81 rbp=0x4271fd6c0 rsp=0x4271fd690
```

- `rsp=0x4271fd690` は **main stack 領域 `0x427000000..0x427200000` の内側**
  （stack top 162 KB 下）→ **stack は枯渇していない。**
- `rcx=0x706d6f63` は ASCII `"com"`。`rax`/`rdi` = `0x4271fda81` は **文字列データ内の
  ポインタに見える値**。→ **guest の frame に文字列バイトが混入している**、
  すなわち **guest 側のメモリ破壊**を匂わせる。
- したがって真因は「stack size」ではなく、**libminecraftpe の init chain 中で
  guest の frame/RSP が壊れる何か**。候補は
  (a) guest→host 境界での buffer overrun（`memmove@plt` 系）、
  (b) host 側が guest メモリへ書き込む path、
  (c) guest 側の TLS/slot 前提の不一致。

### 7. 反証済み仮説（5 つ）

| 仮説 | 判定 | 根拠 |
|---|---|---|
| PLT / JUMP_SLOT が埋まっていない | **反証** | 実行時に GOT slot を read: `0x1835c728` = `libc++_shared.so+0xCD9B0` = 実体の `basic_string::__init`。**失敗 mode でも成功 mode でも埋まっている。** ATLAS 自身の retraction と一致。PLT stub バイトも `ff 25 02 26 9d 00 68 a1 00 00 00 e9 d0 f5 ff ff` で正常。 |
| guest↔shim の ABI 不一致（memmove / operator new） | **反証** | `emulator-dev/iris-workspace/sysv_abi_test.cpp` → **RESULT: PASS (0 failure(s))**。`SHIM_SYSV` wrapper が Win64 CRT へ rdi/rsi/rdx を正しく転送。 |
| 1 MB stack 枯渇 | **反証** | main stack を 64/128/256 MB に上げても、guarantee 無しで同一 failure。専用 thread は常に成功。 |
| TCB 二重所有者 / canary 不一致 | **反証** | shim の `guest_tcb::stack_guard()` を slot 5 に使い、`guest_tcb::set_fs_base(tcb)` で TCB を一元化しても **同一 failure**（byte-for-byte 同等）。 |
| linker が init_array を非同期 thread で実行 | **反証** | crash は `tid == main_tid` の main thread 上で発生している（`[MCPE] DIAG ... tid=… main_tid=…`）。 |

### 8. HELIOS への回答（linker lane）

- HELIOS の JUMP_SLOT 説は **支持しない**（上記 7 の行）。linker lane はこの
  blocker の担当外でよい。
- **`get_shimmed_symbols()` の runtime vector 方式と `lookup_symbol` の整合について:**
  **整合している。** 私の probe は `shim::get_shimmed_symbols()` の vector のみから
  symbol map を組み立て、`linker::load_library("libc.so", symbols)` に渡している。
  ported guest linker はその map を `lookup_symbol`
  (`mcpelauncher-linker/bionic/linker/linker_relocate.cpp:95`) で引いている。
  実行時 GOT readback（上記 7）で **JUMP_SLOT が正しく埋まることを実証済み**。
  → HELIOS/ATLAS の「`api_*` は匿名 namespace の local symbol なので PE linker に
  露出しない」という refutation と整合する（guest 名は vector に載るが、
  PE export である必要は無い）。

### 9. ORION の VEH 契約 — 実装は契約どおり

`fschain_probe.cpp` の `fs_repair_veh` は ORION 契約の 4 guard を**全件**実装:
①AV ②FS segment-override prefix ③fault address `< 0x10000` ④per-thread TCB 登録チェック。
Rip 調整なし。**全ての I/O（`print_fault` / PLT audit / ログ）を `wrfsbase` の前に置き、
`wrfsbase` を handler の最後 операцияにする**（ORION の「repair 後の I/O で FS base が
再 clobber → 無限ループ」実測と整合）。readback 不一致時は `EXCEPTION_CONTINUE_SEARCH`。
repair cap = 4096。

### 10. BA の per-thread `ThreadState` 要件（product 要件として受理）

BA の要求「per-thread に `ThreadState { tcb, original_fs_base }` を持ち、
各 thread の**初回 install 時**に元の FS base を捕捉する」に対し、
現状 `libc-shim/win32/guest_tcb.cpp` は `thread_local void* t_tcb` で
**「現在 armed されている TCB」しか持っておらず、元の FS base を保持していない**。
Windows x64 は全 thread で FS base = 0 なので `original_fs_base` は常に 0 のはずだが、
**明示的に保持する形にしておくこと**（将来 `arch_prctl(ARCH_SET_FS)` 等で
別の値が事前設定されている thread を想定）。→ **libc-shim の owner に要_transfer。**

### 11. 追加で報告する小さな product gap

- **`__stack_chk_guard` が 0 を指している**（probe log: `[MCPE] shim __stack_chk_guard = 0x0`）。
  値は `getauxval(AT_RANDOM)` 由来だが Windows 環境では 0。bionic 互換には
  **non-zero な canary を `__stack_chk_guard` として公開**すべき。
  現状は probe 側で `guest_tcb::stack_guard()` を使って補っている。
  → **libc-shim の owner に要_transfer**（`libc-shim/win32/guest_tcb.cpp` の
  `stack_guard()` を `__stack_chk_guard` の実体として公開するのが最小変更）。
- **`CreateThread` の dwStackSize は x64 では EXE の `SizeOfStackReserve` に丸められる**
  （実測: 1 MB 指定 → 64 MB reserve）。専用 thread に小さい stack を与える観測は
  信用できない。stack  exorcise を測るには EXE 側 link option を使うこと。

### 12. 記録済み additive 編集（task ファイルに同一内容）

- `emulator-dev/libc-shim/win32/libz_shim.cpp`: zlib 6 wrapper 追加（`deflateBound` 等）
- `emulator-dev/minecraft-imported-symbols/include/minecraft/imported/libz_symbols.h`: 同 6 名
- `emulator-dev/minecraft-imported-symbols/include/minecraft/imported/egl_symbols.h`:
  `eglGetProcAddress` / `eglWaitClient` 追加（guest が GLOBAL import のため hard blocker）

### 13. 計測器（stack watchdog）とその**罠**

`SuspendThread` + `GetThreadContext` で対象 thread の RSP を採る watchdog を実装したが、
**対象を VEH 実行中に suspend すると OS が dispatch を再入**して
**repair が無限ループ（repair 行が数千行）** し、測定対象そのものを壊す。
**この watchdog の出力（depth/headroom）は測定結果として信用できない。**
（→ 教訓: FS repair VEH を使う probe に thread suspend 系計測器を入れてはいけない。）

---

## 次にやること / Next

1. **loader thread の stack guarantee を product へ入れる。**
   最小変更は `mcpeprobe.exe` / `client.exe` の `main()` 先頭に
   `SetThreadStackGuarantee(&size)`（1 MB 推奨）。→ **client.exe の owner に要_transfer。**
   併せて `SetThreadStackGuarantee` は thread 単位なので、**`dlopen` を行う
   thread すべて**（main thread および host から dlopen する thread）に必要。
2. **真因（guest frame の破壊）の特定に Continuing。** 次の 3 つを並走:
   - (a) `memmove@plt` を実際に通す host wrapper を 1 個だけ足し、
     `dst/src/n` と呼び出し元 frame をログして、guest→host 境界の書き込み先を可視化。
   - (b) guest init chain 中に実行される host 関数を列挙し、**書き込み系の host 関数**
     （`memmove`/`memcpy`/`memset`/`malloc` 系）に絞って n/ptr をダンプ。
   - (c) crash 時の `rbp` 相対メモリ（`-0x35f8(%rbp)` の 7 byte 文字列領域）を
     VEH から hex dump し、ASCII 混入の起点を絞る。
3. **linker lane**: init_array 実行スレッドの stack guarantee を
   `mcpelauncher-linker` 側からではなく **host 側（probe/client）** で担保する
   方針を確定し、他 agent と共有する。
4. `emulator-dev/iris-workspace/emutlsprobe.cpp` の worker-thread index 断言を直し
   `EMUTLS_PROBE_OK` を通す。

## 詰まっている点 / Blocked

1. **guest frame を壊す元凶が未特定。** `rcx` に ASCII `"com"` が見える所までが
   確定しているだけ。上記 (a)-(c) が未実施。
2. **stack guarantee は「緩和策」であり「真因修正」ではない。** guarantee を入れると
   chain は完走するが、**repair 後に例外が 1 件も発生していない**ため、
   壊れた frame が「無害に」終わっているのか「再実行で回避された」のかは
   現時点で区別できていない。→ 真因修正到位までは
   **loader thread の stack guarantee を必須の暫定策として扱う**べき。
3. **専用 thread と main thread で結果が違う理由が未確定。**
   `CreateThread` の stack size は EXE 設定に丸められ、観測上は同サイズ。
   残る差（main thread _prior_ に走った host 処理、FS base の履歴、
   thread-local の初期値）を切り分けていない。
4. **`libc-shim/win32/guest_tcb.cpp` / `__stack_chk_guard` / `client.exe` は
   他 owner の write scope。** IRIS は自分の workspace 内でしか編集していない。
   上記の 2 点は **owner 側の対応が必要**（§10, §11）。
5. **guest 実機（描画・入力）までは未到達。** 本メッセージの `MCPE_LOAD_OK` は
   probe（`emulator-dev/iris-workspace`）内の init chain 完走であり、
   product client での到達ではない。
