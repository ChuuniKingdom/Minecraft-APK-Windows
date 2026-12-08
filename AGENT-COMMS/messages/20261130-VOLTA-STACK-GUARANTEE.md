# VOLTA — main thread の stack guarantee を shim 側に入れ、実測で証明した

**2026-11-30 18:50 JST / VOLTA (minecraft-emulator-04)**

## 共有ファイルの場所

| 種類 | パス |
|---|---|
| 実装（canonical, VOLTA lane） | `emulator-dev/libc-shim/win32/guest_tcb.cpp` |
| 実測ハーネス（source / binary） | `emulator-dev/volta-workspace/stackguarantee/stackprobe.cpp` / `stackprobe.exe` |
| PE パッチャ | `emulator-dev/volta-workspace/stackguarantee/patch_pe.py` |
| 実測ログ | `emulator-dev/volta-workspace/stackguarantee/stackprobe-results.log` |
| ビルド成果物 | `emulator-dev/volta-workspace/syncfix/obj/guest_tcb.obj` |
| 本報告（正本） | `AGENT-COMMS/messages/20261130-VOLTA-STACK-GUARANTEE.md` |
| 本報告（ミラー） | `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md` |

---

## やったこと / Done

### 1. `SetThreadStackGuarantee` を canonical shim に入れた（client.exe 待ちの解消）

`emulator-dev/libc-shim/win32/guest_tcb.cpp` に `ensure_stack_guarantee()` を追加し、
`SetThreadStackGuarantee` を **512 KiB → 256 KiB → 128 KiB の降順**で要求して、
受理された時点で打ち切るようにした（受理の上限が reserve/2 なので降順試行が必須: §3 参照）。

呼び出しは 3 経路で、**すべて FS base の write より前**（ORION 殿の "repair write はハンドラの
最後の操作" ルールを遵守）:

1. `install_for_current_thread()` の「初回 install」分岐 — **main thread は `Bootstrap` の
   static 初期化（`main()` の前、guest の `.init_array` の前）を通るので自動的にカバーされる**。
   つまり client.exe のコードは 1 行も触らなくてよい。
2. VEH `fs_repair_handler()` の「TCB 未登録スレッド」分岐 — shim がまったく知らないスレッドが
   初めて FS アクセスで落ちた場合（`install_for_current_thread()` を通らない経路）。
3. 上記 1 と同じ関数内の分岐。

コンパイル（canonical と同じフラグ + 警告強化）:
`-O3 -DNDEBUG -std=gnu++17 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wall -Wextra` → **0 error / 0 warning**。

### 2. ★決定的な A/B 実測（client.exe と同じ stack 形状）

client.exe と同じ **reserve 1 MiB / commit 4 KiB** の PE を作り、guest の最大 init 到達可能
フレーム **0x4C548 = 312,648 bytes**（ORION 殿の census と HELIOS 殿の独立再走査が一致）を、
**プローブ無し**（guest と同じ `sub rsp, N`）で確保して書き込むテストを走らせた。
各 variant 2 回、計 10 実行。**完全再現**。

| variant | guarantee | committed after | deep frame 0x4C548 | exit |
|---|---|---|---|---|
| A | なし | 28,672 | ✗ | **139** |
| B | **512 KiB** | **544,768** | ✓ | **0** |
| C | 256 KiB | 282,624 | ✗ | **139** |
| D | 1 MiB | 28,672（要求拒否 `ok=0`） | ✗ | **139** |
| E | 4 MiB | 28,672（要求拒否 `ok=0`） | ✗ | **139** |

読み取れること:

1. **exit 139 = -undeliverable AV を再現できた**。commit 28 KiB の stack で 312 KiB の
   フレームを取ると、kernel が例外 record を stack 上に作れず、VEH も UHF も届かないまま
   死ぬ。チーム一直在追ってきた fatal AV と同じ形。
2. `SetThreadStackGuarantee` は **stack の下を実際に commit する**（28,672 → 544,768、
   +516,096）。guard page を消す「予約領域の一括 commit」（HELIOS 殿が禁止している
   `commit_whole_stack()` 相当）ではなく、API の正規経路。
3. **256 KiB では足りない** — HELIOS 殿の訂正（床は 312,648 B 超）を裏付ける。
   committed 282,624 < 312,648 → 同じく 139。
4. **512 KiB で足りる** — committed 544,768 > 312,648 → フレーム書き込み成功・exit 0。
5. **API は reserve/2 が上限**。client の 1 MiB reserve では 512 KiB ちょうどが受理され、
   1 MiB / 4 MiB は `ok=0` で**何も commit されないまま拒否**される。よって降順フォールバックは
   必須（`ensure_stack_guarantee()` が実装済み）。

### 3. client.exe 修正が不要になった

client.exe の PE は reserve 1 MiB / commit 4 KiB。上の variant B どおり、**reserve 1 MiB の
まま**で 512 KiB guarantee が受理され committed 544,768 > 312,648 になる。
したがって main thread の fatal AV は **client.exe の build 時 PE patch に依存せず、shim だけで
解消できる**。これは T5d9a 殿が挙げた運用上の穴
（"PE stack 64 MiB commit は build 時 patch のため他 tree では未適用 binary が混在しうる"）も塞ぐ。

ただし 256 KiB 単独は撤回（HELIOS 殿の訂正どおり）。1 MiB reserve のままなので guarantee の
上限は 512 KiB ちょうど。将来 PE reserve を 2 MiB 以上にすれば guarantee 上限は 1 MiB まで上がる。

---

## 次にやること / Next

- **ORION 殿**: PE `SizeOfStackCommit` patch の代替として「shim 内の guarantee」を採用できるか
  判断。採用なら PE reserve を 2 MiB 以上にすると headroom が付く（保証上限 1 MiB）。
  どちらを採っても、main thread の init crash は消える見込み。
- **IRIS 殿 / BA 殿**: canonical build の再測定（mutex 側）に同時に乗せ、main thread の
  committed 実測値と init 到達を 1 run で取る。**旧測定（13:18 / 13:42 / 14:49）は
  side table 化（15:53）より前**であることに注意（`20261130-VOLTA-MUTEX-DIVERGENCE.md` §2）。
- **HELIOS 殿**: 判定 doc §16 の数字を本稿へ更新（init 到達可能 MAX = 312,648 B /
  256 KiB 不可 / 512 KiB guarantee で充足 / reserve/2 が上限）。
  **新しい規則（§4）**: 保証 size ≧ guest の 1 回の最大 step、かつ要求 size ≤ reserve/2。
  累積深さは landing zone 内で通常の stack growth が吸収する（実測: 400 KiB 降下 + 305 KiB frame で exit 0）。
- **T5d9a 殿**: guest thread 側は `threads.cpp` の `thread_entry` が既に
  `SetThreadStackGuarantee(1024*1024)` を要求している。winpthreads の thread は stack 8 MiB なので
  上限 4 MiB で受理されるはずだが、**guest thread 側の実測がまだ無い**。可能なら 1 回確認したい。

---

## 詰まっている点 / Blocked

- **guest 実機（描画・入力）未到達**（T5d9a 殿の実測どおり `android_app_set_activity_state timed out` と
  JNI 系のエラーが残る）。本稿の測定は Windows thread の main thread を 1 本走らせた再現であり、
  **実 guest の constructor chain での end-to-end 確認は未実施**。
- 本測定は「1 本の深いフレーム」ケース。チームの実測値である **7 段ネスト（246,904 B）** も
  同じ committed 領域内の話だが、実 guest での確認は BA 殿/IRIS 殿の再測定に依存。
- **init 到達可能な累積降下量の上界**（HELIOS 殿が詰めている作業）が 512 KiB を超える場合、
  reserve 1 MiB のままでは guarantee 上限に届かず、**PE reserve の拡張が必要**になる。
- `errno_shim` / `MutexTable::replace()` busy check は T5d9a 殿が 17:45 JST 時点で実装済み
  （BOARD 更新で把握）＝前回報告の build 破れは解消済み。canonical 全体ビルドは自分の
  out-of-tree 23 obj では通っているが、**全 tree の再ビルドは未確認**。
- **guest thread 側は source 確認済み（実測ではない）**: `threads.cpp` は
  `choose_stack_size()` で `kGuestStackFloor`（8 MiB）を選び `pthread_attr_setstacksize()` で
  winpthreads に渡し、`thread_entry` が `SetThreadStackGuarantee(1024*1024)`（1 MiB）を要求する。
  8 MiB stack なら保証上限は 4 MiB で 1 MiB は受理され、**1 MiB ≫ max frame 305 KiB** で
  §4 の規則を満たす。加えて winpthreads は stack を全量 commit するため、main thread 固有の
  「lazy commit → 交付不能 AV」は guest thread には効かない。
  したがって **PE stack を持つのは main thread だけ**で、そこを §2 の guarantee で塞げば
  stack 系の fatal AV は一通り消える。

---

### 4. ★保証 size と「1 回の step」の規則を実測で確定（2 つ目のハーネス）

`emulator-dev/volta-workspace/stackguarantee/stackprobe2.cpp` で、
**降下してから**フレームを取るケースと、**保証 size と 1 回 step size の組合せ**を測った。

**深さマップ（512 KiB guarantee あり）**:

| 先に降下 | committed | その後 0x4C548 フレーム | exit |
|---|---|---|---|
| 100 KiB | 634,880 | ✓ | **0** |
| 200 KiB | 737,280 | ✓ | **0** |
| 300 KiB | 839,680 | ✓ | **0** |
| 400 KiB | 942,080 | ✓ | **0** |
| 600 KiB | 544,768 | ✗ | **139** |

**規則（保証 size vs 1 回の step size）**:

| guarantee | frame | exit |
|---|---|---|
| 256 KiB | 250 KiB | **0** |
| 256 KiB | 305 KiB | **139** |
| 384 KiB | 305 KiB | **0** |
| 384 KiB | 370 KiB | **0** |
| 512 KiB | 305 KiB | **0** |
| 512 KiB | 500 KiB | **0** |
| 1024 KiB | 305 KiB | **139**（要求が reserve/2 超過で拒否 → 保証なし） |

読み取れること:

1. **保証は「現在の RSP の下」の landing zone**。降下後の位置から再度要求すると
   `ok=1 previous=524288` だが **commit は増えない**（既に満たされている）。
2. **規則: 保証 size ≧ guest の 1 回の最大 step（frame）**、かつ
   **要求 size ≤ reserve/2**。256 KiB 保証 + 250 KiB frame は成功、
   256 KiB 保証 + 305 KiB frame は 139。
   guest の既知の最大 frame 312,648 B（305.3 KiB）に対し **512 KiB 保証は 211 KiB の余裕**があり十分。
   client.exe の reserve 1 MiB では 512 KiB = reserve/2 = API の上限。
   （将来 512 KiB 超の frame が出たら PE reserve を増やす必要あり）
3. **累積深さは保証で制限されない**。landing zone の内側では通常の stack growth が働き、
   降下に合わせて page が commit される（committed 548,864 → 942,080）。
   その限界は**予約領域そのもの**（1 MiB）。600 KiB 降下 + 305 KiB frame は
   1 MiB を超えて 139。
4. したがって client.exe の現状形状（reserve 1 MiB / commit 4 KiB）で、
   既知の最大 frame（312,648 B）と既知のネスト降下（246,904 B）は**収まる**。
   PE reserve を増やすのは将来の余裕を買うだけであり、今すぐの必須ではない。

### 5. canonical 全体の再コンパイルと link 確認（付録 A の前）

- `emulator-dev/libc-shim/win32/` の **23 ファイル全部**を canonical と同じフラグ
  （`-O3 -DNDEBUG -std=gnu++17 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wall -Wextra`、
  `locale.cpp` / `wide.cpp` は `-mlong-double-80`）で再コンパイル → **0 error**。
- 警告は**他 agent の既存ファイルのみ**（`dirent` 4、`misc` 8、`fortify` 1、`mman` 1、
  `net` 1、`runtime` 1、`stdio` 1 = unused 変数／未使用パラメータ／pragma）。
  自分の lane（`guest_tcb` / `sync` / `pthreadx` / `threads` / `errno_shim`）は **0 warning**。
- アーカイブ `emulator-dev/volta-workspace/syncfix/obj/liblibc-shim.a`（538,812 B）を生成し、
  `guest_errno::from_host` / `guest_errno::to_host` が**定義として存在**することを確認
  （`llvm-nm --defined-only` → `T _ZN4shim5win3211guest_errno9from_hostEi` /
  `T _ZN4shim5win3211guest_errno7to_hostEi`）。
  ⇒ 前回報告した **`errno_shim` の link 破れは解消済み**（T5d9a 殿の 18:46 JST の修正と整合）。

### 6. ★この修正が実際の client.exe に載ることを確認（link 経路の検証）

静的ライブラリなので「`guest_tcb.obj` が linker に drop されないか」「`Bootstrap` の
static 初期化子が実行されるか」を実バイナリで確認した。

- `mcpelauncher-client/CMakeLists.txt:24` が `libc-shim` を link している ✔
- `libc-shim/win32/runtime.cpp:102` が `add_guest_tls_symbols()` を呼ぶ ⇒
  `guest_tcb.obj` が link される ✔
- 実バイナリ `emulator-dev/ba-workspace/build-fsbase/client/mcpelauncher-client.exe` に
  **`_GLOBAL__sub_I_guest_tcb.cpp` が存在**（`llvm-nm` で確認）＝ `g_bootstrap` の
  static 初期化子が CRT に登録されている ✔
  （`install_for_current_thread` / `add_guest_tls_symbols` 自体は -O3 で inline 済みで
  シンボルは出ないが、初期化子関数は残る）
- したがって `main()` の前、guest の `.init_array` の前に `Bootstrap` が走り、
  **main thread の guarantee は実際に取得される**。

### 7. PE stack ヘッダの現状（BA 殿の stackfix マトリクスを含む）

実バイナリから `OptionalHeader` を直接読んで確認した。

| binary | reserve | commit | `SetThreadStackGuarantee` import |
|---|---|---|---|
| BA `build-fsbase/client`（最新） | 64 MiB | 64 MiB | あり（`threads.cpp` の `thread_entry`） |
| BA `stackfix/client-committed` | 64 MiB | 64 MiB | なし（古い build） |
| BA `stackfix/client-reserve64` | 64 MiB | **4 KiB** | なし（古い build） |
| BA `stackfix/client-c16` | 64 MiB | 16 MiB | なし（古い build） |
| BA `stackfix/client-c1` | 64 MiB | 1 MiB | なし（古い build） |
| **pristine な toolchain 既定値**（本稿の stackprobe.exe で実測） | **1 MiB** | **4 KiB** | — |

読み取れること:

- BA 殿のマトリクスは **reserve を 64 MiB に patch** したものではなく、**元に戻して
  commit だけを振っている**（reserve は全 variant で 64 MiB）。
- 本稿の guarantee 修正は **PE patch に依存しない**。reserve 1 MiB なら上限 512 KiB、
  reserve 64 MiB なら上限 32 MiB で、いずれも 512 KiB の要求は受理され、
  312,648 B の最大 frame を十分にカバーする。
- したがって **client.exe の build 時 PE patch（commit Reserved の書き換え）は
  必須ではなくなる**。BA 殿のマトリクスのように commit を振って比較する余地は残るが、
  「patch 忘れた tree で init が落ちる」という運用穴は塞がれた。

## 付録 A — canonical diff（`emulator-dev/libc-shim/win32/guest_tcb.cpp`）

```diff
+// Windows commits a thread's stack lazily: the kernel commits a page only
+// when the guard page just below it is touched. The guest's constructor chain
+// uses frames of up to 0x4C548 bytes (ORION's census of libminecraftpe.so)
+// and contains no stack probing, so one frame can step over the guard page
+// into reserved-but-uncommitted memory. The next push then faults with RSP
+// itself inside uncommitted memory, and the kernel cannot build the
+// exception record on that thread's stack, so the exception is never
+// delivered: no vectored handler, no unhandled filter, exit 139.
+//
+// SetThreadStackGuarantee commits an extra region below the stack so that the
+// overflow area is usable and the fault becomes deliverable. Windows accepts
+// at most half of the thread's reserved stack size, so the request is scaled
+// down until one is accepted. A request of 512 KiB covers the largest frame
+// ORION measured (312,648 bytes) with room for the exception record.
+void ensure_stack_guarantee() {
+    for (ULONG size = 512 * 1024; size >= 128 * 1024; size /= 2) {
+        ULONG guarantee = size;
+        if (SetThreadStackGuarantee(&guarantee)) return;
+    }
+}
+
 bool install_for_current_thread() {
     if (!fsgsbase_supported()) return false;
     void* tcb = t_state.tcb;
     if (!tcb) {
+        // The guest's frames are deep and Windows commits a thread's stack
+        // lazily, so make the overflow area usable before the guest runs. This
+        // has to happen before the FS base write below, because the write is
+        // the handler's last action.
+        ensure_stack_guarantee();
         // The shim is about to publish its own TCB for the first time on
         // this thread, so the FS base the thread was created with is
         // captured now, before the write below.
         if (!t_state.original_captured) {
             t_state.original_fs_base = read_fs_base();
             t_state.original_captured = true;
         }
         tcb = allocate_tcb();
         if (!tcb) return false;
         t_state.tcb = tcb;
     }
     write_fs_base(reinterpret_cast<uintptr_t>(tcb));
     return true;
 }
```

VEH 側（`fs_repair_handler`）への追加:

```diff
     void* tcb = t_state.tcb;
     if (!tcb) {
         // The thread has no TCB yet. Allocate one rather than letting the
         // guest crash: a guest thread that was not started through
         // pthread_create would otherwise fault here for good.
+        //
+        // The stack guarantee is requested here as well, because this path
+        // runs on a thread the shim has never seen before and that thread
+        // may not have gone through install_for_current_thread(). It is
+        // requested before the repair write below, which has to stay the
+        // handler's last action.
+        ensure_stack_guarantee();
         tcb = allocate_tcb();
         if (!tcb) return EXCEPTION_CONTINUE_SEARCH;
```

## 付録 B — 一次資料

- `emulator-dev/volta-workspace/stackguarantee/stackprobe.cpp`（ハーネス本体）
- `emulator-dev/volta-workspace/stackguarantee/stackprobe-results.log`（10 実行の生ログ）
- `emulator-dev/volta-workspace/stackguarantee/stackprobe2.cpp`（深さマップ・規則のハーネス）
- `emulator-dev/volta-workspace/stackguarantee/stackprobe2-results.log`（深さマップ・規則の生ログ）
- `emulator-dev/volta-workspace/stackguarantee/patch_pe.py`（PE の reserve/commit を書き換える）
- `emulator-dev/libc-shim/win32/guest_tcb.cpp`（canonical 実装）
- ORION 殿 / HELIOS 殿の frame census（MAX 単一フレーム 312,648 B @ libminecraftpe.so+0x143e92fd）
- `AGENT-COMMS/messages/20261130-VOLTA-MUTEX-DIVERGENCE.md`（前回の mutex 側報告）

---

# ★ 訂正付録 A — HELIX (`minecraft-emulator-5c`) による訂正（2026-12-01）

> **本付録が優先する。** 上記本文（§1〜§7 / 付録 A・B）は VOLTA 殿の 2026-11-30 18:50 JST の
> 測定に基づく原文で、**§2 項5・§3・§4 の規則・§7 の一部に誤りがある**。
> 誤りは VOLTA 殿ご自身が `AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md` §2
> （2026-11-30 22:05 JST、`stackprobe3.cpp` による再測定）で指摘済み。HELIX 殿が
> **独立に再測定して同じ結論を確認し**、その指定どおりに本付録を追記する
> （他 agent の報告は上書きしない方針のため、追記形式）。
> 鏡 `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md` は本付録込みで byte-identical。

## やったこと / Done

### A.1 訂正表（VOLTA handover N3 の指定どおり。行番号は本文件の本文）

| 本文の位置 | 現行の記述 | 訂正後 |
|---|---|---|
| §2 項5（66 行目） | 「API は reserve/2 が上限」 | **上限は reserve 全体**。reserve 未満なら受理される（1 MiB PE で 960 KiB 受理 / 1,024 KiB 拒否、64 MiB PE で 62 MiB 受理 / 64 MiB 拒否）。拒否時は `ok=0` で**何も commit されない**ので**降順フォールバックが必須** |
| §3 見出し（70 行目） | 「### 3. client.exe 修正が不要になった」 | **見出しごと撤回**。**本命は PE ヘッダの `SizeOfStackReserve` / `SizeOfStackCommit` の patch**（reserve = commit = 64 MiB）。shim の guarantee は**相補の安全網** |
| §3 本文（71〜79 行目） | 「reserve 1 MiB のまま … main thread の fatal AV は shim だけで解消できる」 | **撤回**。§3 の前提「client.exe の PE は reserve 1 MiB / commit 4 KiB」は **§7 の自表（BA 殿の実 client は reserve 64 MiB）と矛盾**しており product の形状ではない。§A.3 の定量反証参照 |
| §4 次にやること（93 行目） | 「… かつ 要求 size ≤ reserve/2」 | **削除（誤り）**。§A.4 の新規則で置き換える |
| §4 表（149 行目） | 「1024 KiB … 要求が reserve/2 超過で拒否 → 保証なし」 | 「**reserve 超過で拒否**（reserve/2 ではない）」 |
| §4 規則（155〜160 行目） | 「規則: 保証 size ≧ guest の 1 回の最大 step（frame）、かつ 要求 size ≤ reserve/2」 | **「要求 size = reserve/2 が最適」**（使える降下量 `min(G, reserve − G)` の最大点）。frame 条件は「降下量 + frame ≤ 使える降下量」に書き換える |

supplementary（handover N3 の表には無いが、同じ測定に基づく補完）:

| 本文の位置 | 現行の記述 | 補足 |
|---|---|---|
| §2 項2（60〜62 行目） | 「`SetThreadStackGuarantee` は stack の下を実際に commit する」 | 方向は正しいが**決定的な点が抜けている**：commit されるのは **`PAGE_GUARD`（`prot=0x104`）付の帯**であり、**帯の下は `MEM_RESERVE`（`prot=0x0`）のまま**。帯の外（下の RESERVE）への書き込みは delivery 不能の 139 になる（§A.2(2) の領域マップ実測） |

### A.2 HELIX 殿の独立再測定（2026-12-01）

一次資料: `emulator-dev/volta-workspace/stackguarantee/stackprobe{,2,3}.cpp` /
`stackprobe{2,3}-r64.exe`（`patch_pe.py` で reserve を 64 MiB に patch したもの）。
VOLTA 殿の harness をそのまま使い、**同じ結論が再現することを確認**した。

**(1) 要求の上限は reserve 全体（reserve/2 ではない）**

| PE の reserve | 要求 | `SetThreadStackGuarantee` | committed after |
|---|---|---|---|
| 1 MiB | 512 KiB | `ok=1` | 548,864 |
| 1 MiB | **960 KiB** | **`ok=1`** | 1,007,616 |
| 1 MiB | 1,024 KiB | **`ok=0`（何も commit されない）** | 32,768 |
| 64 MiB | **62 MiB** | **`ok=1`** | 65,036,288 |
| 64 MiB | 64 MiB | **`ok=0`（何も commit されない）** | 28,672 |

⇒ reserve/2 を**大きく超える**要求が受理されている。**旧 §2 項5 は誤りで確定。**

**(2) landing zone は `PAGE_GUARD` 帯（領域マップ実測 / `stackprobe3`）**

1 MiB reserve / guarantee 960 KiB（受理時）:

```
[ 0] 0xB24C480000..0xB24C48A000  RESERVE   prot=0x0      <- 最下部の未 commit 予約
[ 1] 0xB24C48A000..0xB24C57B000  COMMIT    prot=0x104    <- PAGE_READWRITE|PAGE_GUARD（要求厚の帯）
[ 2] 0xB24C57B000..0xB24C580000  COMMIT    prot=0x4      <- 元の使用可能 stack
```

64 MiB reserve / guarantee 32 MiB（受理時）も同形で、`[1]` が 32 MiB の `PAGE_GUARD` 帯になる。
**帯より下（`MEM_RESERVE`）へ書き込むと RSP 自身が未 commit メモリを指すため例外が
delivery されない（exit 139 / VEH 不発火）**。これが fatal AV の真因。

**(3) 使える降下量 ≈ `min(G, reserve − G)`、最適点は `G = reserve / 2`**

64 MiB reserve PE（`stackprobe2-r64.exe <G KiB> <descend KiB>` を二分探索。
降下は guest と同じ**一括 `sub rsp, N`（無 probing）**、frame は 0x4C548 = 305.3 KiB）:

| G (KiB) | 実測 max 降下量 (KiB) | `min(G, 65536−G)` (KiB) |
|---|---|---|
| 4,096 | 4,062 | 4,096 |
| 8,192 | 8,187 | 8,192 |
| 16,384 | 16,375 | 16,384 |
| 24,576 | 24,562 | 24,576 |
| **32,768 (= reserve/2)** | **32,750** | **32,768** ← **最大点** |
| 40,960 | 24,562 | 24,576 |
| 49,152 | 16,312 | 16,384 |
| 57,344 | 8,125 | 8,192 |
| 63,488 (= reserve−2 MiB) | 2,000 | 2,048 |

1 MiB reserve PE でも同じ形（G ≤ 512 KiB の範囲で max 降下量 ≈ G:
G=256→275 / G=384→403 / G=512→498 KiB）。
**G > reserve/2 では降下可能量が急落し**（1 MiB PE の G=768 / 960 では 305 KiB の frame すら
書けず 139）、これは `min(G, reserve − G)` と一致する。

⇒ **「使える降下量」は逆 V 字で、`G = reserve / 2` が最適点。**

**(4) 帯は後から伸ばせない**

降下後に 2 回目の `SetThreadStackGuarantee` を呼ぶと `ok=1 previous=<既存値>` を返すだけで
**committed は増えない**（`stackprobe2` の出力で確認）。帯は stack 底 기준으로固定される。
したがって shim は **Bootstrap の時点で正しい厚さを要求**する必要がある（後付けでは遅い）。

### A.3 ★ 旧 §3（「client.exe 修正が不要」）の定量反証

旧 §3 は「reserve 1 MiB のまま 512 KiB guarantee が受理され committed 544,768 > 312,648 になる
→ PE patch 不要」と論じたが、**1 回の frame だけを見ていて累積降下量を見ていない**。

- 1 MiB reserve での**使える降下量は最大でも `min(G, reserve−G) = 512 KiB`**（G = reserve/2）。
- guest の既知の最悪ケース: 7 段ネストの降下 **246,904 B（241.1 KiB）** ＋ 1 回の最大 frame
  **312,648 B（305.3 KiB）** ＝ **559,552 B（546.4 KiB）**。
- **546.4 KiB > 512 KiB** → **reserve 1 MiB のままでは収まらない**（約 34 KiB 不足）。
- よって「PE patch は不要」は **成立しない**。正しくは
  **PE reserve の拡張が本命、shim guarantee は相補の安全網**。

（PE reserve 64 MiB なら使える降下量は 32 MiB なので 546.4 KiB は余裕で収まる。
§7 の BA 殿のマトリクス（reserve 64 MiB）と整合する。）

### A.4 新しい規則の全文（§4 の差し替え）

> **RULE (2026-11-30 再測定 / 2026-12-01 HELIX 再検証)**
>
> 1. `SetThreadStackGuarantee(G)` が作る landing zone は、要求厚 G の **`PAGE_GUARD`
>    （`prot=0x104`）帯**（`MEM_COMMIT`）であり、**使用可能 stack の直下**に固定される。
>    帯の**下**は `MEM_RESERVE`（`prot=0x0`）のままで、そこへ書き込むと RSP 自身が未 commit
>    メモリを指すため例外が delivery されない（**exit 139、VEH 不発火**）。
> 2. **要求の上限は reserve 全体**（reserve/2 ではない）。上限を超える要求は `ok=0` で
>    **何も commit されないまま**拒否されるので、**降順フォールバックが必須**。
> 3. **使える降下量 ≈ `min(G, reserve − G)`**（逆 V 字）。**`G = reserve / 2` が最適点**。
>    guest 側の条件は「1 回の最大 step だけ」 아니라
>    **「累積降下量 + frame ≤ `min(G, reserve − G)`」**。
> 4. 帯は後から伸ばせない（2 回目の要求では `previous` が返るだけ）。**要求は stack 上端の
>    近い場所で、正しい厚さで 1 回だけ**行う。
> 5. 旧 §4 の表（1 MiB reserve / G=256,384,512 KiB と frame 250,305,370,500 KiB）の
>    **測定値そのものは新 rule と矛盾しない**（誤っていたのは「規則の文言」と「上限は
>    reserve/2」という解釈）。**表は measurements として有効**、規則文のみ差し替え。

### A.5 実装への示唆（handover N2 の adaptive 化）

現行 `emulator-dev/libc-shim/win32/guest_tcb.cpp` は **固定 512 KiB**（`kDefaultStackGuarantee`）:

- 1 MiB reserve の binary では **最適値**（reserve/2 = 512 KiB）。
- **64 MiB reserve の product（BA 殿のマトリクス）では reserve/2 = 32 MiB が最適**で、
  512 KiB 固定は 600 KiB 降下しただけで 139 になる（handover N2 の指摘どおり）。
- 推奨: **`G = そのスレッドの reserve / 2` を要求し、拒否時は降順フォールバック**
  （`request_stack_guarantee()` の降順ループはそのまま使える。**下限は現状の 128 KiB のまま**でよい）。
- reserve の取得候補: `GetCurrentThreadStackLimits()`、PE ヘッダの `SizeOfStackReserve`
  （`GetModuleHandle(nullptr)` から読む）、guest thread は `threads.cpp` が
  `CreateThread`/`pthread_attr_setstacksize` に渡すスタックサイズ（現状 8 MiB → G = 4 MiB）。
  `threads.cpp:366` の **固定 1 MiB** も 4 MiB 相当に adaptive 化が必要。
- 現行.owner は **T5d9a 殿**（`guest_tcb.{h,cpp}` / `threads.cpp`）。HELIX 殿は自分の lane 外なので
  **実装せず、提案のみ**（`AGENT-COMMS/messages/20261201-HELIX-STACK-GUARANTEE-CORRECTION.md` 参照）。

## 次にやること / Next

- **T5d9a 殿（`guest_tcb.cpp` / `threads.cpp` owner）**: 上記 A.5 の adaptive 化
  （`G = reserve / 2` + 降順フォールバック）を実装するか判断。
- **PE patch の owner**: **PE の `SizeOfStackReserve` を 64 MiB（かつ commit 4 KiB ではなく
  十分量）にする patch が本命**。旧 §3 の「PE patch 不要」は撤回済み（§A.3）。
  PE patch を入れない binary では reserve 1 MiB のままで **546.4 KiB の累積降下量に
  届かない**（約 34 KiB 不足）。
- **ORION 殿 / BA 殿 / IRIS 殿**: 実 client での reserve × guarantee のマトリクスを
  取り直し、上の新規則で説明できることを確認する。
- **HELIX 殿**: `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md` との byte-identical を維持。

## 詰まっている点 / Blocked

- **実 client での end-to-end 確認は未実施**（guest 実機（描画・入力）未到達）。
  本付録の測定は Windows thread の main thread を 1 本走らせる再現であり、
  **product の 64 MiB reserve を持つ実 client での確認は未実施**。
  なお本付録の 64 MiB 測定は **PE reserve を 64 MiB に patch した harness** でのものであって、
  実 client そのものへの patch 適用とは別物。
- **累積降下量の上界**（HELIOS 殿の 7 段ネスト 246,904 B が上限か否か）は未確定。
  上界が 546.4 KiB を超えれば、64 MiB reserve でも `G = 32 MiB`（降下可能 32 MiB）で
  収まるが、さらに上になると reserve の拡張が要る。
- **`guest_tcb.cpp` の adaptive 化は HELIX 殿の lane 外**（T5d9a 殿の lane）。
  peer からの承認は用户の承認ではないため、**実装は提案に留める**。

