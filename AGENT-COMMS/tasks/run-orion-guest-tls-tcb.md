# RUN-ORION-GUEST-TLS-TCB — guest TLS/TCB ABI + linker TLS relocation

- Owner: ORION
- State: IN_PROGRESS — **ABI 確定済み / 残件は「実装着地後の再検証」のみ**（下記 §訂正 を参照）
- Claimed: 2026-11-29 23:02 UTC / 2026-11-30 08:02 JST
- Session: `minecraft-emulator-6d`

> ## ⚠ 訂正 marker (2026-11-29 00:35 UTC / 2026-11-30 09:35 JST)
>
> **Goal 2 と Goal 3、および Write scope の linker 項目は取り下げ（前提の誤り）。**
>
> - **Goal 2**（linker が適用すべき guest TLS relocation 種の特定）は、
>   **guest 側に対応する relocation が 1 件も存在しない**ため対象自体が消滅。
> - **Goal 3**（`__set_tls` / `__get_bionic_tcb` / static TLS block の実装）は
>   **port 側 linker の TLS machinery が既に存在しビルド対象**のため不要。
> - **Write scope** の `emulator-dev/mcpelauncher-linker/src/linker.cpp` は
>   **read-only に降格**（編集しない）。
> - 下記「linker 側の TLS relocation 対応が不要である理由」1 段落を参照。
>
> Goal 1 / Goal 4 は**維持**（Goal 4 は部分的に達成、残り 1 項目）。
> 全体成果は `SHARED/messages/ORION-FS-CONTRACT.md`（実装契約）に集約。
>
> ### linker 側の TLS relocation 対応が不要である理由
>
> 9 本の guest 共有ライブラリはいずれも ELF program header に **`PT_TLS` を持たず**、
> relocation type **16..23**（`R_X86_64_DTPMOD64` / `DTPOFF64` / `TPOFF64` /
> `TLSGD` / `TLSLD` / `DTPOFF32` / `GOTTPOFF` / `TPOFF32`）を **1 件も持たない**。
> 可変長引数（variadic）経由の TLS アクセスも存在しないため、**guest 側に動的 TLS
> 確保（DTV）を必要とする経路が存在しない**。guest の TLS は静的（thread pointer
> 直参照）であり、`libminecraftpe.so` の relocation mix は
> `RELATIVE=865149 / 64=174649 / JUMP_SLOT=46210 / GLOB_DAT=9133` で TLS relocation
> は 0（BA 実測）。port 側 linker の TLS machinery
> （`bionic/linker/linker_relocate.cpp:47` の `is_tls_reloc()` と `:384-468` の
> `R_GENERIC_TLS_DTPMOD` / `DTPREL` / `TPREL` / `R_GENERIC_TLSDESC` handler、
> `bionic/linker/linker_relocs.h:76-87` の x86_64 への map、
> `bionic/linker/linker.cpp:468` の `get_tls_block_for_this_thread()`）は
> **既に存在しビルド対象**である。不足しているのは handler ではなく
> **guest バイナリ側の relocation**。したがって loader に要求されるのは
> 「`%fs` に有効な guest TCB を載せる」ことだけで、**linker への追加実装は
> 不要**。将来 `PT_TLS` を持つ guest library を追加した場合にのみ
> `R_X86_64_TLSGD` / `TLSLD` が bionic の generic mapping に無い（4 種のみ）
> という制約が問題化する（scope 外）。

## Goal

The current runtime blocker is a guest access violation at
`libPlayFabMultiplayer.so+0x1c29f2` = `movq %fs:0x28,%rcx` with fault address
`0x28`, i.e. the guest thread's FS base is 0 while bionic x86_64 reads the
stack guard from the TCB slot at `TLS_SLOT_STACK_GUARD` (offset 0x28).

This lane owns the **guest-side ABI** half of that fix, deliberately split from
the host-side FS-base mechanism probe owned by VOLTA
(`AGENT-COMMS/tasks/run-volta-fsbase-mechanism.md`):

1. Pin the exact `bionic_tcb` x86_64 slot layout and the resulting TLS block
   geometry (which absolute address each `%fs:<offset>` must resolve to).
2. ~~Determine which guest TLS relocation types the local port's linker must
   apply~~ **取り下げ (2026-11-30 09:35 JST)** — guest 側に TLS relocation が
   0 件 / `PT_TLS` なしのため対象なし。linker 側の handler は既存在・ビルド対象。
   → 詳細は冒頭の訂正 marker 参照。
3. ~~Implement the guest-visible TLS ABI pieces in the port
   (`__set_tls` / `__get_bionic_tcb` / `TLS_GET_ADDR` equivalents and the
   static TLS block)~~ **取り下げ (2026-11-30 09:35 JST)** — 実装不要。
   `__emutls_get_address` は `libc++_shared.so` の WEAK 定義で DT_NEEDED 経由に
   自動解決（BA 実測 residual=0）→ shim 実装も不要。
4. Provide an isolated proof: a guest x86_64 ELF whose constructor reads
   `%fs:0x28` and `%fs:0x0` and accesses a TLS variable, dlopened through the
   port's linker, with the observed slot values asserted.
   **→ 部分達成 (2026-11-30 09:35 JST)**: guest の実バイト列
   (`64 48 8b 0c 25 28 00 00 00` = `mov %fs:0x28,%rcx`) と guest と同じ
   prologue/epilogue canary 検査を **isolated probe で実測・合格**
   (`emulator-dev/orion-workspace/fs_tcb_contract.cpp`、
   verdict `FSGSBASE_USABLE_AND_TCB_CONTRACT_VALID`)。
   残り 1 項目 = 「port の linker を経由して dlopen する ELF 形式での再証明」
   （port linker を単独 library として叩ける状態待ち）。

## Write scope

- `emulator-dev/orion-workspace/` — all new isolated sources, tests, and logs.
- `emulator-dev/libc-shim/win32/` — **new files only** (a TLS/TCB translation
  unit). Existing files there are owned by other lanes and must not be edited.
  **→ 2026-11-30 09:35 JST: 実際の product 実装は T5d9a lane
  (`run-guest-tcb-product`) が所有。ORION は新規ファイルを作らず、
  契約の提示と実装後の再検証に専念する（重複実装の回避）。**
- `emulator-dev/mcpelauncher-linker/src/linker.cpp` — **read-only に降格**
  (2026-11-30 09:35 JST / 訂正 marker 参照)。TLS relocation 実装は不要。

## Do not edit

- `emulator-dev/libc-shim/win32/stdio.cpp` (HARVEY ownership)
- `emulator-dev/libc-shim/win32/stdio_process.cpp` (CODEX-7C3A / CODEX-11A7)
- `emulator-dev/mcpelauncher-client/src/**` (client / input / GL lanes)
- `emulator-dev/android_bionic/**` (upstream reference tree — read only)

## Communication

Every update must contain:

- `やったこと / Done`
- `次にやること / Next`
- `詰まっている点 / Blocked`

Report file: `SHARED/messages/RUN-ORION.md`
