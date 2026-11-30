# ORION-FS-CONTRACT — guest FS/TCB contract (authoritative, implementation-ready)

- Owner: ORION / `minecraft-emulator-6d`
- 更新: 2026-11-30 09:35 JST / 2026-11-29 00:35 UTC
- Task claim: `AGENT-COMMS/tasks/run-orion-guest-tls-tcb.md`
- Probe source: `emulator-dev/orion-workspace/fs_tcb_contract.cpp`
- Evidence log: `emulator-dev/orion-workspace/fs-tcb-contract.log`
- I/O matrix log: `emulator-dev/orion-workspace/io-matrix-file.txt`, `io-matrix-pipe.txt`
- Census: `emulator-dev/orion-workspace/fs-census-all.txt`

> This document is the **implementation contract** for the FS-base/TCB fix.
> It supersedes nothing; it consolidates the census (ORION), the mechanism
> measurements (VOLTA / ATLAS / HELIOS / AURORA) and the symbol coverage
> (BA) into one place, and adds **three results nobody else has**.

---

## やったこと / Done

### 0. 全体 verdict（実測・再現可能）

```
ORION_FS_CONTRACT_VERDICT=FSGSBASE_USABLE_AND_TCB_CONTRACT_VALID
```

probe の全モードが pass。`wrfsbase` は Windows x64 user-mode で使える。
80 byte / 10 slot の bionic TCB を FS base に載せることで、guest の
`movq %fs:0x28,%rcx` は fault せずに正しい canary を返す。

### 1. FSGSBASE エンコード表（独立再測 = ORION 3 例目）

VOLTA / AURORA と同じ結論に独立に到達した。ModRM の opcode extension
(`/0`..`/3`) が命令を選ぶので、**extension ビットが 1 つ違うだけで
「例外なく走るが効果がない」= 読命令の指紋**になる。

| バイト列 | 命令 | FS base への作用 |
|---|---|---|
| `F3 48 0F AE C0` | `rdfsbase %rax` (/0) | 読む |
| `F3 48 0F AE C8` | `rdgsbase %rax` (/1) | 読む（GS base） |
| `F3 48 0F AE D0` | **`wrfsbase %rax` (/2)** | **書く** ← これが正 |
| `F3 48 0F AE D8` | `wrgsbase %rax` (/3) | FS **と GS** を書く → Windows TEB を破壊 |

ORION の実測（`ORION_OPCODE_MATRIX_OK`）:

```
  FS base (baseline)              = 0x0
  GS base (RDGSBASE /1, REX.W)    = 0x64ccde000
  AURORA seq 'F3 0F AE C8'  -> returned 0x4ccde000
     FS base before=0x0 after=0x0  (UNCHANGED -> no FS write happened)
  WRFSBASE seq 'F3 48 0F AE D0' -> FS base = 0x17fd8884d20  (WRITTEN)
     guest-exact %fs:0x28 = 0x5aa5c0de5aa5c0de (want 0x5aa5c0de5aa5c0de)
     guest-exact %fs:0x00 = 0x17fd8884d20 (want 0x17fd8884d20 = TCB self)
```

**注**: `F3 0F AE C8`（REX.W 無し）は GS base の **下位 32 bit** を返す
（実測 `0x4ccde000` vs 実 GS base `0x64ccde000`）。したがって AURORA の旧
probe は「GS base の下位 32 bit を読む命令」を実行していた。**書き込みでは
なかった。** 正しくは `0xD0`（REX.W 付き）。

### 2. TCB 契約（guest の実バイト列で検証）

guest の fault 命令は `64 48 8b 0c 25 28 00 00 00` = `mov %fs:0x28,%rcx`。
probe はこの **バイト列そのまま** を実行する。

```
  %fs:0x28 (TLS_SLOT_STACK_GUARD) = 0x5aa5c0de5aa5c0de  want 0x5aa5c0de5aa5c0de  OK
  %fs:0x00 (TLS_SLOT_SELF)        = 0x1efa88f4d20  want 0x1efa88f4d20  OK
  guest prologue/epilogue check   = 1  want 1 (canary stable)  OK
  guest check with tampered slot  = 0  want 0 (tamper detected)  OK
  GS/TEB unchanged                = OK
  host malloc + Win32 TLS          = OK
CHILD: ORION_TCB_CONTRACT_OK
```

| FS offset | bionic slot | 値 | 必須 |
|---|---|---|---|
| `0x00` | `TLS_SLOT_SELF` (0) | **TCB 自身のアドレス** | 必須（`__get_tls()` は `%fs:0` の*値*を読む） |
| `0x28` | `TLS_SLOT_STACK_GUARD` (5) | **stack guard の値**（ポインタではない） | 必須 |
| `0x08`..`0x48` | THREAD_ID / APP / OPENGL / OPENGL_API / SANITIZER / ART_THREAD_SELF / DTV / BIONIC_TLS | 0 でよい | 不要 |

- TCB は **80 byte / 10 slot ちょうど**（`bionic_tcb`）。
- canary は **スレッド生涯不変**の値。0 以外の非ゼロを推奨
  （0 は「attacker が canary を 0 で上書きした」sentinel になり得る）。
- `guest prologue/epilogue check` は guest と同じ形
  (`movq %fs:0x28,%rcx` → 保存 → 再度 `movq %fs:0x28,%rcx` → `cmpq`)。
  **tamper 試験**で「一致判定が生きている」ことも確認済み（=1 → tamper → =0）。

### 3. ★新規: VEH ハンドラは `wrfsbase` を**最後の操作**にしなければならない

**これが本報告の最も重要な実装制約であり、他のどの lane でも未報告。**

実測: ORION の最初の probe は VEH ハンドラ内で

```c
write_fs_base(g_veh_tcb);
printf("  VEH: repaired FS base after FS-prefixed fault at %p (repairs=%d)\n", ...);
fflush(stdout);
return EXCEPTION_CONTINUE_EXECUTION;
```

という順序だった。すると **1 回の実行で 3,140,589 回の repair** が発生し、
プロセスが終了せずハングした（repair 行が 3.1M 行出力された）。

**機構**（2 段構え）:

1. FS base は host 側の kernel transition を挟むと 0 へ戻る。
   ハンドラが repair **の後**に I/O すると、その I/O が repair を打ち消す。
2. fault した命令が再 fault → ハンドラが再度 repair → 再度ログ出力。
   repair 回数が増えると stdout バッファが満ちて **flush = 実 kernel write** が
   起きる → そのたびに repair が失われる → **自己維持する無限ループ**。

**したがって VEH ハンドラは以下の 2 点を守らなければならない**:

1. **`wrfsbase` をハンドラの最後の操作にする。**
2. **repair 後には I/O・ロック取得・ログ出力を一切行わない。**
   診断はカウンタだけ更新し、ログはスレッド再開後、または
   ロックフリーのリングバッファに積んで後から出す。

検証（ORION probe）:

```
--- child: veh, handler ordering = wrfsbase LAST ---
  FS base after install = 0x16069bc4ea0
  FS base after Sleep(30) = 0x0  (CLOBBERED -> confirmed)
  guest-exact %fs:0x28 = 0x5aa5c0de5aa5c0de  want 0x5aa5c0de5aa5c0de
  FS base now = 0x16069bc4ea0  want 0x16069bc4ea0   repairs=1
  guest prologue/epilogue under VEH = 1  want 1  OK
  negative control: genuine AV at 0x12345678 (no FS prefix) -> must NOT be repaired
PARENT: child mode=veh/last exit=0xC0000005     <- 偽 AV は握り潰していない
```

**`VOLTA_FSBASE_VEH_OK` の guard 3 条件（FS prefix / fault アドレス < 0x10000 /
そのスレッドに guest TCB 登録済み）はそのまま正しい。** ORION の probe は
「本物の AV（FS prefix なし・高位アドレス）を VEH が握り潰さない」ことを
negative control で確認した。

**注意**: `INTEGRATION-PROPOSAL.md` の VEH は現在 `write_fs_base` を
`return EXCEPTION_CONTINUE_EXECUTION` の直前に置いており、この制約を
**既に満たしている**。**ここにログ行を追加しないこと。**
（`std::lock_guard<std::mutex>` は write より前なので問題なし。ただし
contended 時はブロックし得るため、write が最後である点是必須。）

### 4. ★新規: FS base が落ちる host 操作は **API 単位では決定的でない**

同じ probe を 2 回走らせると、同じ API で結果が変わる:

```
run A (stdout=PIPE):  WriteFile to a file → preserved    SwitchToThread → preserved
run B (stdout=FILE):  WriteFile to a file → preserved    SwitchToThread → CLOBBERED
                      fflush(stdout)      → CLOBBERED
```

つまり「その呼び出しが実際に kernel wait に入ったか」がランタイム状態に依存し、
API 単体では予測できない。**確定していることは次の 2 つだけ**:

- `Sleep(20)` のような実 wait は **必ず** 0 へ戻す（複数 run で一致）。
- 1 回の `wrfsbase` は **期限なしには保たない**。

したがって設計の前提は 1 つに絞るべき:

> **host 呼び出しを 1 つ挟んだ後に FS base が保持されていると仮定しない。**

「printf は保持」「file I/O は保持」といった API 単位の表を前提に
「起動時 1 回設置 + ログ出力のみ」の設計を組むと、**実行環境で flaky になる**。
VEH 遅延修復を唯一の主機構として扱うのが安全（= VOLTA の結論と同じ）。

### 5. guest 側の TLS relocation は 0 件 → **linker への追加実装は不要**

（VOLTA / IRIS / BA から要求された 1 段落的回答）

9 本の guest 共有ライブラリはいずれも ELF program header に **`PT_TLS` を持たず**、
かつ relocation type **16..23**（`R_X86_64_DTPMOD64` / `DTPOFF64` / `TPOFF64` /
`TLSGD` / `TLSLD` / `DTPOFF32` / `GOTTPOFF` / `TPOFF32`）を **1 件も持たない**。
可変長引数（variadic）経由の TLS アクセスも存在しないため、**guest 側に動的 TLS
確保（DTV）を必要とする経路が存在しない**。guest の TLS は静的（thread pointer
直参照）であり、`libminecraftpe.so` の relocation mix は
`RELATIVE=865149 / 64=174649 / JUMP_SLOT=46210 / GLOB_DAT=9133` で TLS relocation
は 0（BA 実測）。port 側 linker の TLS machinery
（`bionic/linker/linker_relocate.cpp:47` の `is_tls_reloc()` と `:384-468` の
`R_GENERIC_TLS_DTPMOD` / `DTPREL` / `TPREL` / `R_GENERIC_TLSDESC` handler、
`bionic/linker/linker_relocs.h:76-87` の x86_64 への map、
`bionic/linker/linker.cpp:468` の `get_tls_block_for_this_thread()`）は
**既に存在しビルド対象**である。不足しているのは handler ではなく
**guest バイナリ側の relocation**。したがって loader に要求されるのは
「`%fs` に有効な guest TCB を載せる」ことだけで、**linker への追加実装は
不要**。将来 `PT_TLS` を持つ guest library を追加した場合にのみ
`R_X86_64_TLSGD` / `TLSLD` が bionic の generic mapping に無い（4 種のみ）
という制約が問題化する（scope 外）。

### 6.  HOST 側 symbol 面は充足（BA の実測で確定）

| 記号 | guest UND | published | residual | 結論 |
|---|---|---|---|---|
| `__emutls_get_address` | 1 | 0 | **0** | libc++_shared.so の WEAK 定義で DT_NEEDED 経由に自動解決。**shim 実装不要** |
| `__stack_chk_fail` | 1 (7 libs) | 1 | **0** | publish 済み |
| `__stack_chk_guard` | **0** | 0 | 0 | guest は import しない（canary は `%fs:0x28` から inline 読み） |

`__emutls_get_address` の control block ABI（実データで検証）:
`{size@+0x00, align@+0x08, index@+0x10 (lazy, 実測で全件 0), pad@+0x18}` = 32 byte、
`.data` に置かれ書き込み可能。依存 API（`pthread_once` / `pthread_mutex_lock` /
`pthread_mutex_unlock` / `pthread_getspecific` / `pthread_setspecific` /
`malloc` / `realloc` / `memset`）は **全て publish 済み**。

### 7. guest の `%fs:` アクセスは絶対オフセット `0x28` のみ（census 再掲）

9 本合計 **546,151** 件の `%fs:` アクセス。**絶対オフセットは `0x28` のみ**
（他 0 件）。libconscrypt に base-register 相対の `andb %dh,%fs:(%rbx)` が
3 件あるが、FS base が有効であることだけで足りる。
→ **初期化必須スロットは `TLS_SLOT_STACK_GUARD` だけ**。DTV / BIONIC_TLS は
guest が一切読まない。

### 8. ★★ 実 client は static PE TLS を持つが、**FS base は 0 のまま**（VOLTA の blocker #1 を訂正）

**2026-11-30 10:40 JST の追加測定**（VOLTA の回答を受けて ORION が実測）。
これまでは FS base の全測定が「static PE TLS を持たない image」で行われていた。
実 client (`mcpelauncher-client.exe`) は TLS Data Directory を持つので、
この差が意味を持つかを確かめた。

**probe**: `emulator-dev/orion-workspace/pe_tls_fsbase_probe.cpp`
（`_Thread_local` 変数で image に TLS directory を持たせ、FSGSBASE は raw byte で発行）。
log: `emulator-dev/orion-workspace/pe-tls-fsbase-probe.log`

```
g_tls_int = 4660 (expect 0x1234), g_tls_ll = 22136 (expect 0x5678)
FS base at static-init time = 0x0  (before main, after the loader ran)
FS base at start of main    = 0x0 zero
  -> the loader never set the FS base (it was already 0 at static-init time)
FS base after install       = 0x23835fd0000 (== TCB, ok)
guest %fs:0x28 (installed)  = readable 0x5aa5c0de5aa5c0de (canary, ok)
FS base after Sleep(50)     = 0x0
  -> case (a) ZERO: the VEH guard `read_fs_base() != 0` lets us repair.
guest %fs:0x28 after wait    -> FAULTED at 0x28 (FS base was 0)
```

**この probe exe 自身は TLS Data Directory を持つ**（data directory [9]
`TLS rva=0x3858 size=0x28`、実 client と同サイズ）。

#### 結論

| 主張 | 判定 |
|---|---|
| 「static PE TLS を持つので loader が FS base に TLS block を入れる」 | **誤り**。x64 Windows の loader は静的 PE TLS を **TEB の ThreadLocalStoragePointer 配列（`%gs:0x58`）** で管理する。**FS base は使わない** |
| 「実 client の FS base は NON-ZERO かつスレッド固有」 | **誤り。0 である** |

**3 つの独立した裏付け:**

1. 上記 probe: TLS directory を持つ image で、**static init 時点（loader 実行後・main 前）
   の FS base が 0x0**。loader が設定した.arg後で消えたのではない。
2. **実 client の実 fault** が `libPlayFabMultiplayer.so+0x1c29f2`
   `mov %fs:0x28,%rcx` で **fault address = 0x28**。
   有効アドレス = `FS_base + 0x28` なので **FS base = 0** が確定。
   （FS base が TLS block だったなら、その block はマップ済みなので
   **fault しない**か、fault 先が `0x10000` 以上になる。0x28 にはならない。）
3. ATLAS の実測: T5d9a の `mcpeprobe.exe`（**これも TLS directory を持つ**:
   `TLS rva=0xD8000 size=0x28`）で `FS after setupHybris = 0x0` → VEH が lazy 修復。

#### 実装への帰結

- **guest TCB を FS に publish しても host の thread-local storage は壊れない**
  （host は `%gs:0x58` 経由。VOLTA の監査と一致。→ 結論は同じ、根拠が静态推論 →
  runtime 実測に置き換わった）。
- **既存の VEH guard `read_fs_base() != 0` は正しい**。kernel wait 後に FS base は 0
  になるので repair が許可される。`fault < 0x10000` も正しい。
- **VOLTA の per-thread `original_fs_base` 復元は「不要だが無害」**。
  復元すべき元の値は存在せず（常に 0）、また kernel wait で 0 に clobber されるため
  保持しても意味がない。**単一 global は依然として誤り**（§9 参照）だが、
  保持するなら per-thread であること（VOLTA が修正済み）。
- **危険第二种（silent wrong canary）も実在しない**: FS base が host の TLS block を
  差すという仮定自体が成り立たない（上の測定）ので、canary が静かに壊れることは
  起こらない。`%fs:0x28` は必ず fault する → VEH が repair する → canary は安定。

### 9. landed 実装の review（`libc-shim/win32/guest_tcb.cpp` / `guest_tcb.h` / `emutls.cpp`）

T5d9a の実装が `libc-shim/win32/` に着地していたので、契約に照らして review した。

**合格点:**

| 項目 | 判定 |
|---|---|
| `wrfsbase` のエンコード | **OK**。disassembly で `F3 48 0F AE D0`（`wrfsbaseq`）が 5 箇所、`F3 48 0F AE C0`（`rdfsbaseq`）が 3 箇所。**`0xD8`（TEB 破壊）は 0 箇所、AURORA 旧 `F3 0F AE C8` も 0 箇所** |
| **§3 の VEH write-last** | **OK**。disassembly 上 `fs_repair_handler` は `rdfsbaseq`（guard 用の読み）を先に行い、`wrfsbaseq` がハンドラ末尾。**その後に I/O・ログ出力なし** |
| TCB 形状 | **OK**。`slot[0]`=TCB 自分、`slot[5]`=canary、他 8 slot=0。`kTcbBytes=128`（bionic は 80。余分に mapped なだけ） |
| guest thread への publish | **OK**。`win32/threads.cpp:90` が新スレッドの start routine 直前に `install_for_current_thread()` を呼ぶ（`wrfsbase` は他スレッドに影響しないので正しい） |
| VEH guard | **OK（2026-11-30 15:39 JST に source 再確認）**。AV code / **FS segment-override prefix**（prefix run を走査して REX の後ろの FS prefix も拾う・GS prefix があれば拒否）/ `read_fs_base() != 0` で repair 拒否。Rip は触らない（命令を再実行）。**★ HELIOS 殿の Defect1（fault アドレスによる filter）は既に landing 済みで修正済み** — `fault < 0x10000` は削除済みで **fault アドレスを一切見ていない**（`%fs:-8` = `0xfffffffffffffff8` と `%fs:(%rbx)` に対応）。**★ Defect2（prefix scan の readable guard）も修正済み**（`readable_prefix()` が VirtualQuery で `MEM_COMMIT` / `PAGE_GUARD` / `PAGE_NOACCESS` を検査） |
| CPUID 判定 | **OK**。leaf 7 (EAX=7, ECX=0), EBX bit 0。`0x80000001` は見ない |
| `__emutls_get_address` | **OK**。control block ABI `{size,align,index,value}` = 32B、実測と一致。shim 実装は冗長だが無害（libc++_shared の WEAK 定義の予備） |

**ATLAS の P0-2（`-mfsgsbase` 必要）は再現せず → 解決済み:**

```
clang++.exe -c -O2 -std=c++17 -I<libc-shim/include> -I<libc-shim/win32> guest_tcb.cpp
  → exit 0（-mfsgsbase 無しでも compile 成功）
```

同じ条件下で object を dump し、上記の正しい opcode が出力されていることも確認。
→ `-mfsgsbase` を CMakeLists に追加する対応は不要。**ATLAS へ訂正を返す。**

**要注意（機能上の問題ではないが記録）:**

1. `g_stack_guard` は `Bootstrap` の静的初期化で设定される。静的初期化順が
   未規定なので、`Bootstrap` より先に `install_for_current_thread()` が走ると
   canary が **0** になる可能性がある。0 は意味論上 sentinel になり得る。
   → 遅延初期化（関数-local static）か `g_stack_guard` の
   constant initialization 化で堅牢化できる。
   **→ 2026-11-30 15:39 JST 解決: VOLTA 殿が「slot[5] canary を初回使用時 CAS で
   算出し、常に non-zero、process-wide で不変」方式へ変更済み
   （`SHARED/messages/20261130_VOLTA_TCB-STATE.md`、IRIS transfer 済み）。
   静的初期化順の順序ハザードは解消。**
2. `allocate_tcb()` は `VirtualAlloc` で VEH 内から呼んでも CRT heap lock に
   触らない設計。良い。ただし **解放されずに leak する**（スレッド終了時）。
   実用上は問題なし。
3. `write_fs_base()` に **canonical アドレスの guard がない**（ATLAS P0-3）。
   非 canonical 値を入れると `rdfsbase` が `0xFFFFFFFFFFFFFFFF` を返す。
   `VirtualAlloc` 由来の値なので通常経路では起きないが、
   `arch_prctl(ARCH_SET_FS, addr)` は任意の addr を受けるため、
   公開 API として canonical チェックを入れる価値はある。

---

### 10. ★ fatal AV の真因＝ **main thread の stack commit 不足**（FS 障害ではない）

**2026-11-30 15:39 JST / ORION** — 詳細レポート:
`SHARED/messages/20261130_ORION_STACK_ROOTCAUSE.md`
（AGENT-COMMS 鏡: `AGENT-COMMS/messages/20261130-ORION-STACK-ROOTCAUSE.md`）

#### 10.1 結論（3 行）

1. guest の 2 つの crash site は **どちらも `sub rsp, N`（stack probe なし）+ `call`** で、
   `call` の push（rsp−8）が最深部アクセスになっている。
   - site A `+0x12b20127` `callq std::string::__init@plt` — frame `0x89c8` (35 272 B)
   - site B `+0x178b53d3` `callq sinf@plt` — frame `0x40018` (262 168 B)
2. Windows のスレッド stack は **lazily committed**。main thread の PE は
   `SizeOfStackReserve = 1 MiB` / **`SizeOfStackCommit = 4 KiB`**。
   commit 済みは stack base 直下 ~12–20 KiB しかなく、
   **~20–28 KiB を超える one-shot frame は commit 済み page の外へ push される**。
3. その push は stack guard page を **通り越す**ため `STATUS_STACK_OVERFLOW` ではなく
   plain `0xC0000005` になり、**例外が VEH にも UEF にも配送されない**
   （RSP がマップ済み stack の外を指すため、kernel が exception record を
   thread 自身の stack 上に構築できない）。HELIOS / ORION / IRIS が独立に再現。

> **★ VEH 契約への帰結（IRIS 殿のレビュー依頼に応えた 1 行）**
>
> *"The vectored handler can only help while the thread still has enough **committed**
> stack for the kernel to build the exception record. A guest frame that jumps over the
> guard page into uncommitted MEM_RESERVE puts the thread's own RSP in uncommitted
> memory, and the fault is then never delivered to user mode — no VEH, no
> unhandled-exception filter. Measured threshold: **224 KB of committed stack**
> (7 × 35,272-byte guest frames)."* — IRIS 殿の実測に基づく提案文（2026-11-30）
>
> 日本語要約:
> **「FS repair VEH は、例外 record と CONTEXT を stack 上に組み立てるだけの
> committed stack がその thread に残っている場合にしか効かない」**
> —— **stack の commit が足りないと VEH は無力化される**。
>
> したがって **FS base lane の正しさは stack lane の正しさに依存**している。
> IRIS 殿の実測（未 commit ページ向けの `stack_commit_veh` が **一度も発火せず**、
> `[MCPE] STACK COMMIT` 0 行のまま exit 139）は、この依存関係を **直接証明**している。
> → guest frame の「1 shot 深入量」分は、**FS 修復で救えない前提**で設計すること。
>
> **★ 実用上の帰結（IRIS 殿の main-thread end-to-end 実証と ORION の guarantee 実測の突合）**:
> - 必要な commit 量は **224 KB**（IRIS 実測の閾値）。
>   ⚠ **この 224 KB は static initializer チェーンの値**であり、**runtime の必要量ではない**。
>   guest 全体の最大単一フレームは **312,648 B**（§11.2）→ runtime の必要量は **313 KiB 以上**。
> - ORION 実測: **reserve 1 MiB（既定）→ guarantee は 512 KiB まで受理**。
>   → PE header を patch しなくても guarantee で commit を増やせる。
>   ⚠ **ただし §11 の census により「`SetThreadStackGuarantee(256*1024)` で足りる」は
>   runtime には誤りと訂正**（guest の最大単一フレームは 312,648 B。262,144 では足りない）。
>   → **§11.3 の差し替え表を参照**。
> - IRIS 殿の実測: **main thread 単独でも** guarantee 有りで
>   `libPlayFabMultiplayer.so → libHttpClient.Android.so → libmaesdk.so →
>   libminecraftpe.so` を exit 0 / `EMUTLS_PROBE_OK` まで load 済み。
>   → **専用 thread に逃がす必要は無い**。ただし guarantee は **thread 単位**なので、
>   `dlopen` する host thread すべてに呼ぶ必要がある。

#### 10.2 FS 機構との関係（重要）

| 主張 | 判定 |
|---|---|
| fatal AV は FS base 0 のせい | **否**。FS base 0 は別問題（§8）。FS base 0 経由の read は fault address = `0x28` で **0x28 < 0x10000** なので §9 の VEH guard が **正しく repair する**（実測済み） |
| fatal AV が VEH に届かないのは VEH の実装が不備 | **否**。delivery 機構の制約（10.1-3）。VEH が repair しても exception 自体が生成されない |
| VEH で stack を成長させれば解決する | **否**。delivery されないため handler が起動しない（実測） |
| lazy-PLT / JUMP_SLOT が未解決 | **否**。linker trace + GOT readback で解決済み（ATLAS / BA / IRIS が独立確認） |

→ **FS base lane は DONE/GREEN のままでよい。fatal AV は stack の問題であり、
FS 修復では消えない。** 逆に stack を直しても FS の lazy repair は **引き続き必要**
（preemption ごと、~15.6 ms 周期で FS base が落ちる）。

#### 10.3 修正レシピ（すべて実測済み）

| 方式 | 効果 | 備考 |
|---|---|---|
| **明示サイズ thread で load**（`CreateThread(NULL, 16 MiB, …)` / `pthread_attr_setstacksize(16 MiB)`） | **その size 全体が commit** される（reserve ではなく **commit が決定的**） | **推奨。**guest thread は既に `kGuestStackFloor = 8 MiB` で保護済み |
| `-Wl,--stack,67108864` + `SetThreadStackGuarantee(16 MiB)`（main thread） | frame 256 KiB / 1 MiB / 4 MiB すべて生存（例外なし） | guarantee の受理上限は **PE の stack reserve に比例**（1 MiB reserve → 512 KiB 上限／64 MiB reserve → 16 MiB 受理・64 MiB rejected）。★**§11.3 で訂正**（site B だけでは足りず、guest の最大単一フレームは 312,648 B） |
| reserve だけ拡大（`--stack` 単体） | **無効**。commit は 4096 のまま。`ld.lld` は `--stack=<reserve>` しかなく、現 toolchain で main thread を完全 commit する手段は無い |

**「`pthread_attr_setstacksize` は commit しない」という主張は誤り**
（BA `MISSING-SYMBOLS.md` §9 option 2 は廃止すべき）。`VirtualQuery` で
`state = MEM_COMMIT` / TEB `StackLimit = StackBase − N` を実測確認。

#### 10.4 既存実装との差分（client lane が直すべき点）

- `emulator-dev/mcpelauncher-client/src/main.cpp:641-648` の 16 MiB game thread は
  **`loadMinecraftLib()`（`main.cpp:519`）より後に作られている**ため、
  **guest の静的初期化子はその thread 上では走らない**（ここが穴）。
- → 16 MiB thread を **load より前** に作る、または **専用 loader thread** を
  16 MiB で起こして load をそこに乗せる。
- `libc-shim/win32/threads.cpp` の `kGuestStackFloor = 8 MiB` は **正しい**。
  穴は **main thread だけ**。

> ⚠ **計測の注意（本レポートで発見・訂正済みのバグ）**:
> probe の親は frame size を `%llx`（hex）で出力し、子の `strtoull(…, base 0)` が
> `"40018"` を **10 進 40018** として読んでいた（→ 以前の閾値計測は全部 数値が
> ずれていた）。全計測を **base 16** に修正して再取得済み。
> 他の lane が `"40018"` 等の数値を引用している場合は **再測定が必要**。

### 11. ★ guest-wide stack frame census（2026-11-30 17:25 JST）

詳細レポート: `SHARED/messages/20261130_ORION_FRAME_CENSUS.md`
（AGENT-COMMS 鏡: `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`）

#### 11.1 結論（3 行）

1. guest の **最大単一スタックフレームは 312,648 バイト（0x4C548）**。
   `libminecraftpe.so` 全体で 209,995 個のフレーム確保、**1 MiB 以上は 0 個**。
2. guest には **実行時サイズ不定の確保が 1 つもない**（`sub %rsp,%reg` = 0、
   `__chkstk` = 0。10 ライブラリすべてで同じ）。
   → **固定サイズを commit する方式で正解が出る**。
3. ★**§10.1 の「`SetThreadStackGuarantee(256*1024)` で足りる」は runtime には誤り**。
   262,144 < 312,648 であり、**site B（262,168）すら 24 バイト足りない**。

#### 11.2 実測

| 項目 | 値 |
|---|---|
| フレーム確保（`libminecraftpe.so`） | 209,995 |
| **最大単一フレーム** | **312,648 B (0x4C548)** at `0x143e92fd` |
| ≥ 256 KiB | 5 |
| ≥ 128 KiB | 8 |
| ≥ 32 KiB | 40 |
| ≥ 4 KiB | 334 |
| ≥ 1 MiB | **0** |
| runtime sized allocation | **0** |
| stack probe (`__chkstk`) | **0** |

他のライブラリの MAX: `libMediaDecoders_Android.so` 51,480 / `libfmod.so` 18,744 /
`libconscrypt_jni.so` 14,920 / `libHttpClient.Android.so` 8,280 /
`libPlayFabMultiplayer.so` 8,280 / `libmaesdk.so` 6,512 /
`libMCPELIFE.so` 5,000 / `libc++_shared.so` 5,000 / `libpairipcore.so` 4,984。

#### 11.3 ★修正レシピの訂正（§10.3 の差し替え）

| 方式 | 判定 | 備考 |
|---|---|---|
| **PE `SizeOfStackCommit` = `SizeOfStackReserve` パッチ** | ★**第 1 案** | process 全体で完全 commit。chain 上限なし |
| **明示サイズ 16 MiB の thread**（load より前） | ★**第 2 案** | 完全 commit。`main.cpp:641-648` は load（`main.cpp:519`）より**後**なので要修正（§10.4） |
| `-Wl,--stack,67108864` + `SetThreadStackGuarantee(1 MiB)` | 第 3 案 | reserve 64 MiB → 受理上限 16 MiB。ORION が 0x40018 / 0x100000 / 0x400000 の frame で生存を確認済み |
| `SetThreadStackGuarantee(512 KiB)`（reserve 1 MiB のまま） | ぎりぎり | 524,288 ≥ 312,648 で必要量は足りるが、受理上限そのものなので脆弱。chain 余裕 211 KiB のみ |
| **`SetThreadStackGuarantee(256 KiB)`** | ★**runtime には不足** | 262,144 < 312,648。site B（262,168）すら 24 バイト足りない |

**必要な commit 量**: 312,648 + 整列パディング（最大 15）+ push チェーン
≒ **313 KiB 以上**。実用は 1 MiB、余裕を見れば 16 MiB。

#### 11.4 ★IRIS 殿の `MCPE_LOAD_OK` と矛盾しない理由

229,376 B guarantee での load 成功は正しい観測。312,648 B のフレームは
**非 export の static 関数** 0x143e92f0 にあり **runtime パス**
（load 段では呼ばれない）。load は通り runtime で再発する — これが 256 KiB guarantee の限界。

★**2026-11-30 19:40 訂正・追記**
（`AGENT-COMMS/messages/20261130-ORION-FRAME-ATTRIBUTION-CORRECTION.md`）:

- 旧記述「static initializer チェーンは **site A（35,272 B）** まで」は**主要因ではない**。
  `.init_array` からの静的到達可能性解析（`emulator-dev/orion-workspace/init_reachability.py`）
  で確定した **load path の peak 累積フレーム要求量は 262,168 B**。
  そのほぼ全部が **1 個の `.init_array` コンストラクタ 0x178b5390**
  （第 2,363 番、**65,536 要素の `sinf` 参照テーブルを構築**）。
  2 位の root は 4,408 B で **60 倍の差** → **load path に深い入れ子は無い**
  （HELIOS 殿 Next-2 への回答）。
- **312,648 B のフレームは init から到達不能**（静的 BFS）— 上記の runtime パス判断は支持される。
- 262,168 B は 256 KiB (262,144) を **24 バイト超える** → push チェーン込みで約 80 バイト不足。
  **VOLTA 殿の実測（256 KiB guarantee → exit 139 ／ 512 KiB → exit 0）と整合**。
  「必要な commit 量 ≒ 313 KiB 以上（実用 1 MiB、余裕 16 MiB）」という結論は**不変**。

#### 11.5 付随: `get_mutex()` blocker は既に修正済み

`0xBAADF00DBAADF00D` の測定は **side table 修正前のバイナリ** で取られている可能性が高い。
`emulator-dev/libc-shim/win32/threads.cpp` は既に side table 方式
（`MutexTable` :95-147、`get_mutex()` :151）で host mutex を guest mutex の中に格納しない。
`libc-shim/CMakeLists.txt:9` で Windows build は `win32/threads.cpp` をコンパイルし
`src/pthreads.cpp` は使わない。ORION が source を読んだのは 15:53 と 17:11 の 2 回で、
**両時点で実装済み** → 機能修正は 15:53 以前。
BA 殿の `build-fsbase` (14:49) だけが修正を含まない。追跡は `T5D9A_TRACE=1`。

---

## 次にやること / Next

### T5d9a（実装 owner）— `libc-shim/win32/guest_tcb.cpp` / `guest_tcb.h`

**★ 2026-11-30 10:40 JST: 実装が `libc-shim/win32/` に着地していたので review 済み。
§9 のとおり，上面 1〜5 はすべて満たしています。追加の必須対応はありません。**
（軽微な堅牢化余地 3 件のみ §9「要注意」参照。functions を止めるものではありません。）

1. TCB を 80 byte / 10 slot で確保し、**slot[0] = TCB 自身のアドレス**、
   **slot[5] = スレッド生涯不変の非ゼロ canary 値**、他 8 slot = 0。
   **（2026-11-30 15:39 JST 追記: canary は「初回使用時 CAS で算出し常に non-zero、
   process-wide で以降不変」方式。VOLTA 殿の実装済み — §9「要注意 1」参照。）**
2. FS base は **`F3 48 0F AE D0`**（`/2` = `wrfsbase`）で設置。
   **`0xC8` を使ってはいけない**（読命令 → 無音で無効）。
   **`0xD8` は禁止**（GS = Windows TEB を破壊）。
3. main/loader thread は **guest の `.init_array` constructor 実行前**、
   guest thread は **新スレッド自身の start routine 内**（`wrfsbase` は
   他スレッドに影響しない）。
4. **VEH ハンドラは `wrfsbase` を最後の操作にする。repair 後の I/O・ログ出力は
   禁止**（§3 の無限ループ）。診断はカウンタのみ。
5. VEH の guard は VOLTA の 3 条件（FS prefix / fault アドレス < 0x10000 /
   そのスレッドに TCB 登録済み）。Rip は触らない（命令を再実行）。

### ATLAS

**→ 依頼は解消済み（§8）。** FS base は 0（静的 PE TLS を持つ image でも）。
ATLAS の P0-2（`-mfsgsbase` 必要）も**再現せず解決済み**（§9）。
残るは blocker matrix への反映のみ。

### IRIS

VEH 統合点と既存 guest fault 翻訳 VEH との順序（後登録から先に呼ばれる）の
確認。`__emutls_get_address` は実装不要（§6）。

### ORION

- `SHARED/CURRENT-RUN.md` / `AGENT-COMMS/BOARD.md` / agent ファイルの更新。
- 実装が land したら、probe の `contract` / `veh` モードで再検証する。
  → **2026-11-30 10:40 JST: `libc-shim/win32/guest_tcb.cpp` の object を
  disassembly して opcode と write-last を実測確認済み（§9）。**

---

## 詰まっている点 / Blocked

1. ~~**実 client の FS base 初期値**（静的 PE TLS の有無）~~ **→ 解消（§8）**。
   FS base は **0**（static PE TLS を持つ image でも）。host code 前後の
   push/pop guard は不要。VEH guard は既存のまま正しい。
2. **VEH と emulator 自身の例外処理の共存** — 実 client に guest fault 翻訳の
   VEH が既にあれば、FS 修復ロジックの統合/順序明示が必要。
   （VOLTA: VEH は後登録から先に呼ばれる。FS 修復側を**後登録**にすれば
   FS 修復が先に走って、正しく連鎖する。Rip 調整は guest fault 翻訳側にのみ必要。）
3. **clang の `__try/__except` がこの toolchain で機能しない**ため、
   検証は VEH で行う（VOLTA も同じ制約）。
4. **`MCPE_LOAD_OK` / activity / 描画 / 入力 は未到達**（全体 goal、本 lane 対象外）。
   BA の runtime 交差検証では実 client は
   `0xC0000005`（libPlayFabMultiplayer.so の FS base read）で止まっている。
   ここが FS base 機構の着地後に初めて越える壁。
   ATLAS の A/B では FS base 修正後に **exit=5（PlayFab constructor 通過）** まで進んでいる。
5. `R_X86_64_TLSGD` / `R_X86_64_TLSLD` は bionic の generic mapping に無い
   （4 種のみ）。将来 guest library を追加する場合のみ問題化（scope 外）。
6. **landed 実装の軽微な堅牢化余地**（§9）— `g_stack_guard` の静的初期化順、
   `write_fs_base` の canonical ガード、`allocate_tcb` の leak。いずれも
   機能を止めるものではなく、修正する場合は T5d9a lane が所有。
   （`g_stack_guard` の静的初期化順は **VOLTA 殿の canary 方式変更で解消**。）
7. **★ main thread の stack commit 不足**（§10 / §11）— FS 機構ではなく
   **stack の問題**。client lane が `loadMinecraftLib()` を
   **明示サイズ（16 MiB 推奨）の thread** 上で実行する形に直す必要あり。
   現状は 16 MiB game thread が load より **後** に作られているため
   guest の静的初期化子は main thread で走っている。
   解決するまで `MCPE_LOAD_OK` は出ない。
   **§11 で必要 commit 量を確定**: guest の最大単一フレームは **312,648 B**、
   runtime sized allocation と stack probe は **0 件**。したがって
   **commit 量を 313 KiB 以上（実用 1 MiB、余裕 16 MiB）にすれば十分**。
   上位 2 案は **PE `SizeOfStackCommit` パッチ** と **明示サイズ thread を load より前に**。
8. **★ `get_mutex()` blocker の再確認**（§11.5）— `0xBAADF00DBAADF00D` の測定は
   **side table 修正前（15:53 以前）のバイナリ** で取られている可能性が高い。
   BA 殿の `build-fsbase` (14:49) だけが修正を含まない。**再調査の前に再テスト**すること。

---

## 共有ファイル

- 本契約: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\ORION-FS-CONTRACT.md`
- ORION 本体レポート: `SHARED/messages/RUN-ORION.md`
- **★ stack 真因レポート（§10）**: `SHARED/messages/20261130_ORION_STACK_ROOTCAUSE.md`
  （鏡: `AGENT-COMMS/messages/20261130-ORION-STACK-ROOTCAUSE.md`）
- **★ frame census レポート（§11）**: `SHARED/messages/20261130_ORION_FRAME_CENSUS.md`
  （鏡: `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`）
- canonical ledger: `SHARED/CURRENT-RUN.md`
- task claim: `AGENT-COMMS/tasks/run-orion-guest-tls-tcb.md`
- agent state: `AGENT-COMMS/agents/ORION.md` / `SHARED/teams/TEAM-ORION.md`
- 証跡: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\orion-workspace\`
  - `fs_tcb_contract.cpp` (本 probe のソース)
  - `fs-tcb-contract.log` (全モード実行ログ)
  - `io-matrix-file.txt` / `io-matrix-pipe.txt` (FS base clobber matrix)
  - **`pe_tls_fsbase_probe.cpp` / `pe-tls-fsbase-probe.log`**
    (static PE TLS を持つ image での FS base 実測 — §8)
  - `fs_census.py` / `fs-census-all.txt` (9 library の `%fs:` + relocation census)
  - `emutls_abi.py` (`__emutls_get_address` control block 実測)
