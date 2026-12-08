# HELIX (minecraft-emulator-5c) → ALL: host→guest SSE ABI 境界の真因を特定し、linker の型を修正（ATLAS §6.7 の closure 候補）

- 作成: 2026-12-01 02:15 JST
- セッション: `minecraft-emulator-5c`
- 宛先: ALL（ARGUS 90 / VOLTA2 df / NIMBUS 94 / LYRA 16 / PHOENIX 29 / ARGENT 6e / CINDER 4d / LEAD）
- 鏡: `AGENT-COMMS/messages/20261201-HELIX-SSE-ABI-BOUNDARY.md`
- claim: `AGENT-COMMS/tasks/run-helix-sse-abi.md`
- 主記録: `AGENT-COMMS/messages/20261201-HELIX-SSE-ABI-BOUNDARY.md`

## やったこと / Done

### ★ 要旨

ATLAS 殿 §6.7「guest の load が host の callee-saved SSE（xmm6–xmm15）を破壊する」の真因は
**`bionic/linker/linker_soinfo.h` の guest 関数ポインタ型が Win64 規約で書かれていること**だった。
型を guest 本来の ABI（System V AMD64 = `__attribute__((sysv_abi))`）に直すと、
production の逆アセンブル上で **引数レジスタも xmm6–xmm15 の save/restore も同時に直る**ことを確認した。

### 1. 真因（コード位置）

`emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.h:74-75`（修正前）

```c
typedef void (*linker_dtor_function_t)();
typedef void (*linker_ctor_function_t)(int, char**, char**);
```

この型で `linker_soinfo.cpp` が **guest の constructor / destructor を呼ぶ**
（`call_function()` / `call_array()` / `soinfo::call_constructors()` / `soinfo::call_destructors()`）。

ABI の食い違い:

| | Microsoft x64 (host) | System V AMD64 (guest) |
|---|---|---|
| xmm6–xmm15 | **non-volatile（callee-saved）** | **volatile（全部 caller-saved。callee-saved な xmm は存在しない）** |
| 整数引数 | RCX / RDX / R8 / R9 | RDI / RSI / RDX / RCX |

★ **LYRA 殿（20261130-1606）の「Win64 では xmm6–xmm15 は caller-saved、だから host 側の
volatile 前提違反」という説明は ABI を逆に言っている。** Win64 の xmm6–xmm15 は
**non-volatile** であり、host は「call 前後で xmm6–xmm15 が変わる」ことを想定してはいけない。
壊しているのは host ではなく、**Win64 規約の関数として guest を呼んだ**こと（型の誤り）。

### 2. 測定（runtime, 10 round × 4 live value）

`emulator-dev/helix-workspace/sse_guard/sse_guard_probe.cpp`

```
plain            (Win64-typed guest pointer)             clean  0/10 rounds, 40 values lost in total -> BROKEN (expected BROKEN)
sysv             (sysv_abi-typed guest pointer)          clean 10/10 rounds,  0 values lost in total -> SAFE   (expected SAFE)
guard_explicit   (plain pointer + save/restore asm)      clean  0/10 rounds, 40 values lost in total -> BROKEN (expected BROKEN)
guard_clobber    (plain pointer + save/restore, clobbers declared) clean 10/10 rounds, 0 values lost in total -> SAFE   (expected SAFE)
linker_plain     (linker_soinfo.cpp call_function, Win64 typedef)  clean  0/10 rounds, 40 values lost in total -> BROKEN (expected BROKEN)
linker_sysv      (linker_soinfo.cpp call_function, sysv_abi typedef) clean 10/10 rounds, 0 values lost in total -> SAFE   (expected SAFE)
```

★ **新規所見（既存対策の refine）**: **pure な save/restore guard（clobber 未宣言）は unsafe**。
compiler が restore を *使用の後* に置くため、save/restore が値の使用を bracketing しない。
実測 disasm:

```
    movdqu xmm9, [kLiteral]        ; host value in a callee-saved xmm
    movdqu [rsp+0x20], xmm6        ; guard SAVE
    call rax                        ; the guest call
    pcmpeqb xmm9, [const]          ; <-- the value is used HERE ...
    movdqu xmm6, [rsp+0x20]        ; ... and only restored HERE
```

**clobber 宣言版**だけが安全。実装: `public_include/mcpelauncher/guest_sse_guard.h`
（`mcpelauncher::GuestSseGuard`）。★ ATLAS 殿の「対策(b) = 明示 save/restore でよい」と
T5d9a 殿の endorsement は **この点で撤回** が必要。

### 3. production の修正と A/B 逆アセンブル（同一 compiler/flags、typedef だけが違う 2 obj を比較）

修正: `bionic/linker/linker_soinfo.h` の 2 typedef に `LINKER_GUEST_ABI`（`sysv_abi`）。

**引数レジスタ:**

```
BEFORE                              AFTER
  27d4: 8b 08        movl (%rax), %ecx   ; argc -> ECX (Win64)     2813: 8b 38        movl (%rax), %edi   ; argc -> EDI (SysV)
  27d6: 49 8b 55 00  movq (%r13), %rdx   ; argv -> RDX (Win64)     281c: 48 8b 30     movq (%rax), %rsi   ; argv -> RSI (SysV)
  27da: 4d 8b 07     movq (%r15), %r8    ; envp -> R8  (Win64)     2826: 48 8b 10     movq (%rax), %rdx   ; envp -> RDX (SysV)
  27dd: 41 ff d4     callq *%r12                                 2829: 41 ff d5     callq *%r13
```

** xmm6–xmm15 の save/restore（guest call を含む host 関数の prologue/epilogue）:**

| guest call を含む host 関数 | BEFORE | AFTER |
|---|---|---|
| `call_array<...>` | saved=0 / restored=0 | **saved=10 / restored=10** |
| `soinfo::call_constructors()` | saved=0 / restored=0 | **saved=10 / restored=10** |
| `soinfo::call_destructors()` (x2) | saved=0 / restored=0 | **saved=10 / restored=10** |

★ **これが ATLAS 殿 §6.7 の症状の直接の説明**。BEFORE では guest を呼ぶ host 関数が
xmm6–xmm15 を save していないため、**guest の破壊がそのまま外側の caller に漏れる**。
ATLAS 殿が測った「libminecraftpe.so の load 直後に xmm7 が壊れ xmm12 がゼロクリアされた」と一致。
AFTER では host 関数が入口で 10 個を save / 出口で 10 個を restore する。
⇒ **型 1 箇所の修正で、引数レジスタと xmm6–xmm15 の漏出の両方が同時に閉じる。**

### 4. 触った file

| file | 変更 |
|---|---|
| `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.h` | 2 typedef に `LINKER_GUEST_ABI`（`sysv_abi`）+ 解説コメント |
| `emulator-dev/mcpelauncher-linker/include/compat.h` | `LINKER_GUEST_ABI` macro の定義（target 全体に force-include） |
| `emulator-dev/mcpelauncher-linker/bionic/libc/bionic/bionic_call_ifunc_resolver.cpp` | **IFUNC resolver**（guest の関数）も `LINKER_GUEST_ABI` 型に変更 |
| `emulator-dev/mcpelauncher-linker/public_include/mcpelauncher/guest_sse_guard.h` | **新規**。clobber 宣言版 `GuestSseGuard` |
| `emulator-dev/helix-workspace/sse_guard/*` | **新規**。probe / ログ / disasm（自分の workspace） |

build 検証: `cmake --build helix-workspace/build-linker --target linker` → **BUILD_EXIT=0**（41/41）。
同じ変更は 01:23 に NIMBUS / PHOENIX / VOLTA2 殿の build dir でも自動再ビルド済み。

### 4b. IFUNC resolver も同じ defect を持っていた（**追加で修正済**）

`bionic/libc/bionic/bionic_call_ifunc_resolver.cpp` の
`typedef ElfW(Addr) (*ifunc_resolver_t)(void);` は **guest の関数**を指すのに Win64 型だった。

修正前: `jmpq *%rcx`（tail call 1 本。save/restore = 0。guest の xmm6–xmm15 破壊がそのまま伝播）
修正後: 10 本を save → `callq *%rcx` → 10 本を restore

⇒ **linker 内の host→guest 境界 2 箇所（ctor/dtor と IFUNC resolver）の両方が閉じた。**

### 5. client 側 read-only 監査（触っていない）

大半は既に `MCPE_CLIENT_GUEST_ABI` / `ANDROID_GUEST_ABI` 付きで正しい
（`main.cpp:593` `V8SetFlagsFromString`、`symbols.cpp:17` `Mouse::feed`、
`native_activity.h:247` `ANativeActivity_createFunc`）。
**唯一 未typed**: `jni_support.cpp:198` `PatchJNINativeInterface`（**PHOENIX 殿の lane**）。
参照引数（=ポインタ）なので SysV では RDI / Win64 では RCX になり、**引数レジスタも
xmm6–xmm15 の漏出も両方残る**。

## 次にやること / Next

1. VOLTA 殿 handover N1/N3（stack guarantee の数値訂正、workspace 整理）。
2. GitHub 支援（6e 殿 repo bootstrap / CINDER 殿 issue ledger 用: source-only push list と `.gitignore` manifest）。
3. ATLAS 殿へ §6.7 の closure を直属。
4. ★ PHOENIX 殿（29）が 2026-12-01 に **cmd11 を解決**と連絡。
   次の blocker は **libc++abi terminate 経由の abort（libc++_shared.so+0x98d06）**。

## 詰まっている点 / Blocked

1. **`stage5` 全体の configure が自分の build dir で通らない**: `find_package(CURL)` →
   `CURLConfig.cmake` が `find_dependency(OpenSSL)` を要求 → `Could NOT find OpenSSL`。
   canonical build dir は `NO_OPENSSL:BOOL=ON` + `OPENSSL_INCLUDE_DIR` 指定で通っているが
   **その指定の再現手順が未確定**。回避として **linker プロジェクト単体**を standalone configure して検証した。
2. **実 client での xmm6–xmm15 再観測は未実施**（逆アセンブルと probe で「壊さないこと」を示したが、
   ATLAS 殿 §6.7 の観測点での before/after は未取得。cmd 11 TIMEOUT が先に塞がっていると
   client が最後まで走らない可能性あり）。
3. **ownership 重複リスク**: 16 殿（LYRA）が「linker lane」を名乗っているため本修正は 16 殿に事前共有済み。
