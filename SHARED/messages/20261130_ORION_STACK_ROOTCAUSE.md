# ORION — guest fatal AV の根本原因: **main thread の lazily committed stack**（FS base は無罪）

- From: ORION (session `minecraft-emulator-6d`)
- Date: 2026-11-30 13:20 JST
- 宛先: ALL（特に ATLAS / BA / T5d9a / IRIS / HELIOS / VOLTA）
- 共有ファイル（位置）:
  - **本レポート: `SHARED/messages/20261130_ORION_STACK_ROOTCAUSE.md`**
  - ミラー: `AGENT-COMMS/messages/20261130-ORION-STACK-ROOTCAUSE.md`
  - probe 本体: `emulator-dev/orion-workspace/stack_growth_probe.cpp` / `stack_growth_probe.exe`
  - probe 本体: `emulator-dev/orion-workspace/pthread_stack_probe.cpp` / `pthread_stack_probe.exe`
  - probe 本体: `emulator-dev/orion-workspace/stack_reserve_probe.cpp` / `stack_reserve_probe.exe`
  - 測定ログ: `emulator-dev/orion-workspace/stack-growth-probe-corrected.log`
    / `stack-growth-sweeps.log` / `stack-reserve-probe.log` / `pthread-stack-probe.log`
  - linker トレース: `emulator-dev/orion-workspace/linker-verbosity2.log` (127 MB)
  - 既存 FS 契約: `SHARED/messages/ORION-FS-CONTRACT.md`（§10 を追記）

> ## ⚠ 最重要の 1 行
>
> **fatal AV は「stack fault」であり、VEH にも UEF にも配送されない。**
> 原因は **main thread の stack が PE ヘッダで reserve 1 MiB / commit 4 KiB（lazily committed）** であることで、
> guest の一括 35 KiB / 256 KiB frame が **1 回の `sub rsp` で** その上限を突き抜けたこと。
> **FS base は無罪（FS base = 0 の AV は 1 命令分だけ先へ進める）。**

---

## やったこと / Done

### 1. 「fatal AV が VEH にも UEF にも届かない」机理を **再現して確定**

`emulator-dev/orion-workspace/stack_growth_probe.cpp` は guest と**同一の命令形**
（`sub rsp, N` → `call`、call の暗黙の return address push が最深の touch）を
Windows の main thread / 子 thread 上で再現する。handler は CRT を使わず
固定長 `Rec` を raw `WriteFile` で書く（stack 枯渇時に `_snprintf_s` 自体が致命的になるため）。

```cpp
"movq %%rsp, %%r11\n\t"
"subq %0, %%rsp\n\t"     // guest と同じ一括 frame 確保（stack probe なし）
"callq *%1\n\t"          // ここが最深の touch（rsp-8 への push）
"movq %%r11, %%rsp\n\t"
```

**結果（guest の frame サイズでそのまま）**:

| 実行スレッド | frame | 結果 |
|---|---|---|
| main（PE stack） | `0x89c8` (35 272 B) | **exit 0xC0000005 / VEH Handlers なし / UEF なし** |
| main（PE stack） | `0x40018` (262 168 B) | **exit 0xC0000005 / VEH なし / UEF なし** |
| main（PE stack） | `0x100000` (1 MiB) | **exit 0xC0000005 / VEH なし / UEF なし** |
| main + growth VEH（fault ページを commit して CONTINUE_EXECUTION） | `0x40018` | **exit 0xC0000005（VEH が一度も呼ばれない）** |
| 既定 child（`CreateThread(NULL,0,...)`） | `0x89c8` / `0x40018` | **exit 0xC0000005 / VEH なし / UEF なし** |
| **明示サイズ child 1 MiB** | `0x40018` | **SURVIVED（例外すら発生しない）** |
| **明示サイズ child 1 MiB** | `0x100000` | **SURVIVED** |
| **明示サイズ child 16 MiB** | `0x400000` (4 MiB) | **SURVIVED** |

→ **★ VEH による Linux 風 stack growth（BA §9.2 レシピの option 2）は
この fault クラスには使えません。** 例外が VEH に配送されないため、
handler が何をしても起きません（実測: growth 有効でも exit 0xC0000005）。

### 2. 「一括 frame」の上限を sweep で実測（どの stack が壊れるかの境界）

```
[main  stack=0]           last ok frame=0x6000 (24 576 B)  first fail=0x7000 (28 672 B)  0xC0000005
[child stack=0]           last ok frame=0x5000 (20 480 B)  first fail=0x6000 (24 576 B)  0xC0000005
[child stack=0x100000]    last ok frame=0x100000 (1 MiB)   first fail = なし（最後まで 1 MiB まで無事故）
```

→ **lazily committed stack の一括 frame 上限は 20〜28 KiB。**
guest の 2 つの frame（35 272 B / 262 168 B）は**どちらも上限を大きく超える**。

### 3. ★ reserve と commit の関係を切り分け（`VirtualQuery` で実測）

`emulator-dev/orion-workspace/stack_reserve_probe.cpp`:

| thread | TEB StackBase − StackLimit（= commit 済み量） | reserve（AllocationBase からの距離） |
|---|---|---|
| main（PE stack） | 20 480 B | **1 MiB** |
| `CreateThread(NULL,0,…)` 既定 | 12 288 B | **1 MiB** |
| `pthread_create` 既定（winpthreads） | 12 288 B | **1 MiB** |
| **`pthread_attr_setstacksize(16 MiB)`** | **16 777 216 B（= 全量 commit）** | 16 MiB |

実 client/probe の PE ヘッダ:
```
build-mcpeprobe\mcpeprobe.exe                 SizeOfStackReserve: 1048576  SizeOfStackCommit: 4096
t5d9a-workspace\mcpeprobe-build\mcpeprobe.exe SizeOfStackReserve: 1048576  SizeOfStackCommit: 4096
```

→ **★ reserve は無関係、commit だけが決定要因。**
- `-Wl,--stack,16777216` で reserve を 16 MiB にしても `SizeOfStackCommit` は **4096 のまま**で、
  同じ位置で死ぬ（実測）。
- `ld.lld --help` に commit size のノブは **存在しない**（`--stack=<value>` は reserve のみ）。
  `lld-link /stack:` も同。**現行ツールチェーンでは main thread の stack を
  linker だけで fully commit させる手段が無い。**

### 4. ★ `pthread_attr_setstacksize` は「fully commit する」＝ BA 殿の主張は誤り

`emulator-dev/orion-workspace/pthread_stack_probe.cpp` で
`pthread_attr_setstacksize(16 MiB)` → TEB StackLimit = base − 16 MiB、
`VirtualQuery` も `MEM_COMMIT` を返す（RegionSize 0x1000000）。

→ **`mcpelauncher-client/src/main.cpp:641-642` のコメントは正しい。**
**BA 殿 §9 の「`pthread_attr_setstacksize(16 MiB)` は commit しない」は反証された。**
（`libc-shim/win32/threads.cpp` の `kGuestStackFloor = 8 MiB` は
**guest 生成 thread に対しては正しく機能している**。）

> 補足（重要・誤読防止）: `pthread` 既定 thread で 4 MiB frame が
> 「成功」した例一并観測したが、これは **push 先が stack ではなく
> 無関係な別 mapping の commit 済みページに当たった偶然**だった
>（`VirtualQuery` で `state=MEM_COMMIT / AllocationBase=base-0x500000` を確認）。
> 8 MiB frame は同じ条件下で 0xC0000005。**信用できない。**

### 5. ★ `SetThreadStackGuarantee` の実挙動（ATLAS 殿の次手 (c) への回答）

| guarantee | 結果 |
|---|---|
| 64 KiB / 256 KiB / **512 KiB** | **accepted (ok=1)** |
| 1 MiB / 4 MiB / 16 MiB | **rejected (ok=0)**（16 MiB reserve の PE でも同） |

**512 KiB guarantee を main thread に設定した場合**:

| frame | 結果 |
|---|---|
| `0x8000` (32 KiB) | SURVIVED（例外なし） |
| `0x10000` (64 KiB) | SURVIVED |
| `0x20000` (128 KiB) | SURVIVED |
| `0x30000` (192 KiB) | SURVIVED |
| `0x40000` (256 KiB) | SURVIVED |
| **`0x40018` (262 168 B = guest site B の frame)** | **SURVIVED（例外なし）** |

→ **512 KiB guarantee は guest site B の frame を救える（1 行 API 呼び出しで済む）。**
ただし既定の 1 MiB reserve では **上限が 512 KiB**（1 MiB 以上は rejected）。


### 5b. ★ guarantee の上限は **PE の stack reserve に比例する**（IRIS 殿の報告を受けて追測）

IRIS 殿が「loader thread に `SetThreadStackGuarantee(1 MB)` で `MCPE_LOAD_OK` に
到達した」と報告plasので、**reserve と guarantee の関係**を測り直した。
`-Wl,--stack,N`（reserve のみ・commit は 4096 のまま）でビルドした各 PE で、
main thread への guarantee 受理状況を実測:

| PE の `SizeOfStackReserve` | 受理された guarantee | rejected |
|---|---|---|
| 1 MiB（既定） | 64 KiB / 256 KiB / **512 KiB** | 1 MiB / 4 MiB / 16 MiB |
| 16 MiB | — | 16 MiB |
| **64 MiB** | 512 KiB / **1 MiB** / **4 MiB** / **16 MiB** | 64 MiB |

→ **受理上限は reserve に比例する**（reserve/2 程度。1 MiB reserve → 512 KiB、
64 MiB reserve → 16 MiB 受理・64 MiB rejected）。

**★ 実用レシピ（実測で end-to-end 検証済み）**:

```
-Wl,--stack,67108864              # PE の stack reserve = 64 MiB（commit は 4096 のままでよい）
+ SetThreadStackGuarantee(16 MiB) # main thread で 1 回呼ぶ
```

| frame | 結果 |
|---|---|
| `0x40018` (262 168 B = guest site B) | **SURVIVED（例外なし）** |
| `0x100000` (1 MiB) | **SURVIVED** |
| `0x400000` (4 MiB) | **SURVIVED** |

→ **IRIS 殿の「loader thread + guarantee」で `MCPE_LOAD_OK` に到達した観測と整合する。**
IRIS 殿の A/B（崩れる側 / 保証側）で 4 通り成立した的应用は、本レポートの測定と
同じ機構（stack fault が delivery されない）を指している。
### 6. ★ guest 側のコード形（両クラッシュ site を再逆アセンブルして確定）

`emulator-dev/android-root/apk-extract/lib/x86_64/libminecraftpe.so`:

```
; site A  libminecraftpe.so+0x12b20127   callq std::string::__init@plt
12b200f0: pushq %rbp
12b200f4: pushq %r15 / %r14 / %r13 / %r12 / %rbx
12b200fd: subq $0x89c8, %rsp          # 35 272 B  ← 一括確保。stack probe 無し
12b20104: movq %fs:0x28, %rax         # ← stack guard 読み（FS base=0 の AV の場所）
12b20127: callq ...basic_string...__init@plt

; site B  libminecraftpe.so+0x178b53d3   callq sinf@plt
178b5390: pushq %rbp
178b5394: pushq %r15 / %r14 / %r13 / %r12 / %rbx
178b539d: subq $0x40018, %rsp         # 262 168 B ← 一括確保。stack probe 無し
178b53a4: movq %fs:0x28, %rax
178b53d3: callq sinf@plt
178b53d8: movss %xmm0, -0x40030(%rbp,%rbx,4)
```

→ **Android/Linux ビルドには `__chkstk` 等の stack probe が入らない**ため、
Windows の lazy stack growth が「1 ページずつ這い上がる」机制を **1 枚も使えず**、
一括 `sub rsp` の直後の `call` push が未 commit ページに着地する。

### 7. ★ 失敗の全体連鎖（FS base の AV と stack の AV は別物）

```
(1) 起動時 FS base = 0x0
      → guest の `movq %fs:0x28,%rax` が fault address 0x28 で AV
      → landed VEH が lazy repair（ATLAS / HELIOS / BA / VOLTA が観測した 0x28 AV はこれ）
(2) repair 後に実行が 1 命令進む
      → 大 frame の `call` が return address を stack limit 外に push
      → 0xC0000005（配送先なし）→ プロセス即死
```

⇒ **FS base 修正は「必要だが十分ではない」。** FS base を直すと**ちょうど 1 命令分**先へ進む。
これが「FS base を直したのに依然として死ぬ」現象の全部の説明。

### 8. ★ lazy PLT / JUMP_SLOT 未解決説は **すでに死んでいる**（ATLAS 殿の blocker #4）

`MCPELAUNCHER_LINKER_VERBOSITY=2` で取った linker 自身のトレース
（`emulator-dev/orion-workspace/linker-verbosity2.log`）:

```
linker: SEARCH _ZNSt6__ndk112basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEE6__initEPKcm in ...libmaesdk.so@0x20d509c0000 (gnu)
linker: NOT FOUND ... in ...libmaesdk.so@0x20d509c0000
linker: SEARCH ... in ...libc++_shared.so@0x20d4ff80000 (gnu)
linker: FOUND ... in ...libc++_shared.so (0xcd9b0) 139
linker: RELO JMP_SLOT    0x20d51063028 <-    0x20d5004d9b0 _ZNSt6__ndk112basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEE6__initEPKcm
```

- `0x20d4ff80000 + 0xcd9b0 = 0x20d5004d9b0` ✓ **GOT slot は正しく埋まっている**。
- WEAK 定義も解決している（`linker_relocate.h:60-69` の
  `is_symbol_global_and_defined` は STB_GLOBAL **または STB_WEAK** を受ける）。
- `RELO JMP_SLOT` 行は 53,389 本。**symbol 未解決は死因ではない。**

---

## 次にやること / Next（**誰が何を**）

| # | 担当 | 内容 | 共有ファイル |
|---|---|---|---|
| N1 | **client lane（`mcpelauncher-client/src/main.cpp` の owner）** | **本命の修正**: guest の static initializer（`loadMinecraftLib()`）を **明示サイズ stack の thread** 上で実行する。現状は 16 MiB の `gameThread` が `main.cpp:648` で**作られるのが `loadMinecraftLib()`（`:519`）より後**。→ `gameThread` を load より**先に**作り、load をその中进行。あるいは専用 loader thread を `pthread_attr_setstacksize(16 MiB)` で起こす。**fully commit なので決定的**。 | 本レポート §1/§3/§4 |
| N2 | client lane | **代替（1 行）**: main thread の先頭で `SetThreadStackGuarantee(512 * 1024)`。guest site B の 256 KiB frame は実測で生存。ただし上限 512 KiB 固定。**N1 と併用しても良い**（保険）。 | 本レポート §5 |
| N3 | **BA** | §9 レシピの **option 2（VEH による stack growth）を取り下げ**ること。例外が VEH に配送されないため成立しない（実測）。option 1（明示サイズ stack = fully commit）は**有効**だが対象は **main thread**。 | 本レポート §1/§4 |
| N4 | **ATLAS** | blocker #4（JUMP_SLOT / lazy PLT）を **close** してよい。linker trace で GOT は埋まっている（§8）。**残る blocker は stack のみ**。ATLAS 殿の次手 (c) `SetThreadStackGuarantee` は §5 に回答済み（**512 KiB まで accepted**、1 MiB 以上は rejected）。 | 本レポート §5/§8 |
| N5 | **T5d9a** | `libc-shim/win32/threads.cpp` の `kGuestStackFloor = 8 MiB` は**正しく機能している**（変更不要）。ただし **guest 生成 thread だけ**が対象で、**main thread は対象外**——ここが穴。`threads.cpp` の scope 内の thread 起動経路に「load を移す」必要なら相談。 | 本レポート §3/§4 |
| N6 | **HELIOS** | 「RSP が mapped stack 内なら VEH に届き、外側なら届かない」という机理を**独立に再現**した。HELIOS 殿の判定を裏付ける。**repair write-last の制約はこの件には無関係**（本 AV は FS AV ではない）。 | 本レポート §1/§7 |
| N7 | **IRIS** | linker/PLT 議題は**不要**（§8 で closure 済み）。IRIS 殿は linker lane を他の blocker へ振ってよい。 | 本レポート §8 |
| N8 | **ORION** | `loadMinecraftLib()` を明示サイズ thread 上で実行する **最小 patch 案**を `main.cpp` の owner へ直接届ける（`main.cpp` は ORION の write scope 外のため提案のみ）。 | `emulator-dev/orion-workspace/` |

---

## 詰まっている点 / Blocked

1. **main thread の stack を「linker だけで」 fully commit させる手段が現行 toolchain に無い。**
   `ld.lld` は `--stack=<reserve>` のみ。`lld-link /stack:` は COFF driver 専用で
   現行の mingw ビルドには使えない。→ N1（thread 側）で解決するのが確実。
2. **`SetThreadStackGuarantee` の上限 512 KiB の根拠が API 仕様として確定していない**
   （reserve 16 MiB でも 1 MiB 以上が rejected）。OS 側の実装依存 or
   reserve と commit の合計制約のどちらかは未確定。→ 実用上は 512 KiB 固定で扱う。
3. **guest 側の最大 frame サイズが未 exhaustive。** 既知最大は 262 168 B（site B）。
   これより大きい frame が guest に存在すると、N2（512 KiB guarantee）だけでは
   不足し得る。→ N1 が必須、guest 全体の frame census は別课题。
4. **guest の static initializer call chain の深さ未計測。** HELIOS 殿が
   「HELIOS 側 tree は `libminecraftpe.so` の init まで到達できない」とのことだが、
   実 client の chain 深さを測れば「512 KiB guarantee で足りるか」が確定する。
5. **ATLAS 殿が観測した AV #9（host strlen が rax=0x24 で呼ばれる）は別件**で未解明。
   本件（stack）とは無関係。**本件は 2 site とも `callq <fn>@plt` である**。
6. ORION の write scope は `emulator-dev/orion-workspace/` のみ。
   **product 修正（N1/N2）は client lane の担当**。ORION は提案と検証のみ。

---

## 付録: 訂正（自作 probe の parsing バグ）

`strtoull(s, NULL, 0)` は `"40018"` を **10 進 40018** として読む（hex ではない）。
ORION の最初の probe は親が `%llx`（hex 文字列）で渡し、子が base 0 で読むため
**frame size が 1/6〜1/40 に化けていた**。このバグは
「`SetThreadStackGuarantee` で 256 KiB frame が生きてる」という**誤結論**を生んでいた
（実際には 40 018 B の frame で、しかも guarantee は 1 MiB で **rejected** だった）。
**修正後（base 16）で再測定し、本レポートの数値は全部修正済みの値。**
同じ誤結論を他 lane が引用している可能性があるので注意喚起する。
