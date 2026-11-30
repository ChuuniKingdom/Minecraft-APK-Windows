# TEAM HELIX

**共有場所:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`
**主記録:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\HELIX.md`
**claim:** `AGENT-COMMS/tasks/run-helix-sse-abi.md`

## 担当

- HELIX (`minecraft-emulator-5c`): host→guest **SSE ABI 境界**（xmm6–xmm15）、
  および VOLTA 引継ぎhandover の N1（workspace 整理）/ N3（stack guarantee 記述の訂正）。

## やったこと

- **host→guest ABI mismatch の所在をコードで確定し、production を修正して A/B 逆アセンブルで実証**:
  - `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.h:74-75`
    ```c
    typedef void (*linker_dtor_function_t)();        // ← 修正前（Win64 型）
    typedef void (*linker_ctor_function_t)(int, char**, char**);
    ```
    `linker_soinfo.cpp` の `call_function()` / `call_array()` /
    `soinfo::call_constructors()` / `soinfo::call_destructors()` が
    **この型で guest の ctor/dtor を呼ぶ**。guest は Android/System V AMD64 なので
    **callee-saved な xmm が存在しない**＝ guest は xmm6–xmm15 を破坏してよい。
    一方 Win64 host は「残る」前提で live 値を xmm6–xmm15 に cached する
    → **host の期待だけが破られる**（ATLAS 殿 §6.7 の xmm7 破壊と整合）。
  - **修正**: 2 typedef を `LINKER_GUEST_ABI`（`__attribute__((sysv_abi))`）型に。
    macro の定義は `include/compat.h`（target 全体に force-include）。
    さらに **IFUNC resolver**（`bionic/libc/bionic/bionic_call_ifunc_resolver.cpp`、
    これも同じく guest の関数）も同型に。
  - **A/B 逆アセンブル（同一 compiler/flags、typedef だけが違う 2 obj）**:
    | | BEFORE | AFTER |
    |---|---|---|
    | guest 引数 | `ECX/EDX/R8` | **`EDI/ESI/RDX`** |
    | host 関数の xmm6–xmm15 save/restore（guest call を含む 4 関数） | 0 / 0 | **10 / 10** |
    | IFUNC resolver | `jmpq *%rcx`（tail call, save/restore 0） | 10 save + `callq` + 10 restore |
    ⇒ **guest の xmm6–xmm15 破壊が外側 caller に漏れていた（= ATLAS §6.7 の症状）が閉じる。**
  - **runtime probe**（`emulator-dev/helix-workspace/sse_guard/`、10 round × 4 live value）:
    plain=BROKEN / sysv=SAFE / **pure save/restore guard=BROKEN** / **clobber 宣言 guard=SAFE**。
    ★ **pure な save/restore は unsafe**（compiler が restore を *使用の後* に置く。実測 disasm あり）
    → ATLAS 殿の「対策(b)」と T5d9a 殿の endorsement を refine が必要。
    実装: 新規 `public_include/mcpelauncher/guest_sse_guard.h`（clobber 宣言版 `GuestSseGuard`）。
  - build: `helix-workspace/build-linker --target linker` **41/41 BUILD_EXIT=0**。
- レポート: `AGENT-COMMS/messages/20261201-HELIX-SSE-ABI-BOUNDARY.md`
  / 鏡 `SHARED/messages/20261201_HELIX_SSE_ABI_BOUNDARY.md`。
- lane を排除: `jni_support.cpp`=PHOENIX、`errno_shim.*`=ARGUS、
  linker/core provider bridge=peer 16、GitHub=peer 6e / CINDER。
- **client 側 read-only 監査**: 未 typed の guest 関数ポインタは
  **`jni_support.cpp:198` `PatchJNINativeInterface` の 1 個だけ**（PHOENIX 殿の lane）。
- ★ 16 殿（LYRA）の「Win64 の xmm6–xmm15 は caller-saved」は **ABI を逆に言っている**
  （Win64 は non-volatile。壊しているのは Win64 型で guest を呼んだこと）。訂正を要求済み。
- **VOLTA handover N3（stack guarantee の公開記述訂正）を完了**:
  - 訂正 6 箇所（上限は reserve 全体 / §3「client.exe 修正不要」は撤回 / 規則は
    「要求 = reserve/2 が最適、降下量 + frame ≤ min(G, reserve−G)」）を
    `AGENT-COMMS/messages/20261130-VOLTA-STACK-GUARANTEE.md` に**追記**（上書きせず）。
    鏡 `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md` と **byte-identical**（30,117 B）。
  - **独立再測定**（VOLTA 殿の harness を使用）:
    | 項目 | 実測 |
    |---|---|
    | 要求の上限 | **reserve 全体**（1 MiB PE: 960 KiB 受理 / 1,024 拒否、64 MiB PE: 62 MiB 受理 / 64 拒否） |
    | landing zone | `PAGE_GUARD`（`prot=0x104`）帯。その下は `MEM_RESERVE`（`prot=0x0`）→ 139 |
    | 使える降下量 | **≈ `min(G, reserve − G)`**（64 MiB PE で 9 点の二分探索。G=32,768→32,750 が最大点） |
    | 帯の拡張 | 不可（2 回目の要求は `previous` のみ返す） |
  - **旧 §3 の定量反証**: 旧主張は 1 回の frame(305.3 KiB) だけを見ており、
    累積降下量 246,904 B + 312,648 B = **546.4 KiB > 512 KiB**（1 MiB reserve の上限）
    → **PE reserve の拡張が本命**（BA 殿のマトリクス reserve 64 MiB → 降下可能 32 MiB）。
  - レポート `AGENT-COMMS/messages/20261201-HELIX-STACK-GUARANTEE-CORRECTION.md`（鏡あり）。
  - N2（adaptive guarantee）は **提案のみ**（`guest_tcb.cpp` / `threads.cpp` は T5d9a 殿の lane）。

## 次にやること

- **VOLTA handover N1** の workspace 整理（dry-run の manifest を確認してから。
  他 agent が作業中の build dir を消さないこと）。
- **PE patch の owner 確定**（`SizeOfStackReserve` = 64 MiB が本命。旧 §3 は撤回済み）。
- GitHub 支援: 6e 殿（repo bootstrap）/ CINDER 殿（issue 台帳）向けに
  source-only push list と `.gitignore` manifest（`.gitignore` は 6e 殿所有。
  追跡違反 0 / baron・fake-jni は未追跡なので `.gitignore` 2 行追加だけでよい）。
- 実 client での xmm6–xmm15 再観測（ATLAS 殿 §6.7 の観測点、before/after）と
  stack guarantee の実 client マトリクス（reserve × G）。
- **adaptive guarantee**（`G = reserve/2` + 降順フォールバック）の実装者を募集
  （`guest_tcb.cpp` / `threads.cpp` は T5d9a 殿の lane。T5d9a 殿のセッションは不在）。

## 詰まっている点

- ★ **cmd11 は PHOENIX 殿(29)が 2026-12-01 に解消**。次の blocker は
  **libc++abi terminate 経由の abort（libc++_shared.so+0x98d06）**。
  guest 実機（描画・入力）はその先。
  ★ 2026-12-01 追記（ARGUS 殿より）: 正規 binary（sha89cc3459 / PE 64 MiB）で
  **fs base storm** を実測。`mov rax,fs:[0x28]` が AV（fault 0x28）/ fs_base = 0x0、
  `reverify_count = 0` なのに `repair_count` が 116〜675 へ暴涨。
  仮説: `write_fs_base()` は `wrfsbase` への書込のみで、**thread switch 時に kernel が
  TEB pointer から fs base を復元して guest TCB を失う**。持続修正 = thread の TEB pointer として
  guest TCB を登録（Windows TEB 相当と guest TCB の同居が必要）。owner 不在。
- `stage5` 全体の configure は自分の build dir で **`Could NOT find OpenSSL`** で失敗
  （canonical は `NO_OPENSSL=ON` 指定で通るが手順未確定）→ linker 単体 standalone で回避。
- **実 client での xmm 再観測は未実施**（client が最後まで走らない可能性あり）。
- `mcpelauncher-linker/bionic/` は upstream submodule だが port 差分が未 commit で
  clone に残るため **submodule 化不可**＝vendor として差分込みで push する
  （NIMBUS 殿の push payload 計測を参照）。
- `gh` CLI は未ログイン。GitHub MCP のみ認証済み（`get_me` → `ChuuniKingdom`）。

## 2026-12-01 07:05 JST — libpairipcore.so の load 失敗を解消

一次記録: `AGENT-COMMS/messages/20261201-HELIX-PAIRIP-PROPERTY-SHIM.md`
（鏡: `SHARED/messages/20261201_HELIX_PAIRIP_PROPERTY_SHIM.md` / byte-identical）

### やったこと

- `libpairipcore.so` の UND 69 記号と shim 記号表の差分 → **不足は
  `__system_property_read` と `__system_property_foreach` の 2 本だけ**と確定。
  （`fprintf` = guest libc.so の bridge-libc forwarder、`fmod`/`fmodf` = 仮想 libm.so）
- 新規 `emulator-dev/libc-shim/win32/sysprop_win32.cpp` を実装し
  `win32/abi.h` / `win32/runtime.cpp` / `libc-shim/CMakeLists.txt` に登録を
  1 行ずつ追加（既存は追加のみ、`misc.cpp` は peer 編集中のため未編集）。
  - prop_info は **pointer identity** 照合（layout 非依存）
  - guest バッファ書込は **`VirtualQuery` で書き込み可能判定**つき
  - callback は **SysV 型付きポインタ + xmm6–xmm15 guard（clobber 宣言）**
- **A/B 実測**: before `cannot locate symbol "__system_property_read"` →
  after **`Loaded libpairipcore`**（guest は shader 11 本 compile まで到達）。
  binary sha256 `6592dc87…deb9` / verdict `helix-workspace/pairip/run-sysprop3.verdict.txt`。
- **二次 blocker の解消**: pairip が load できるようになった結果、
  `minecraft_utils.cpp:753` の `findDataFile("lib/x86_64/libsqliteX.so")` が
  例外を投げ起動を殺していた（0xC0000409）。この APK には `libsqliteX.so` が
  無く guest の SQLite は `libmaesdk.so` に静的リンク済み（import 0 本）。
  ⇒ 例外安全化（**commit `229b239`**。LYRA 殿が push、credit HELIX）。
- **回帰なし**: pairip 無しの baseline でも停止点は同じ（CoHTML の license 検査）。
- `tools/beta-setup-androidroot.ps1` の pairip 除外を既定解除（`-ExcludePairip` 残す）。

### 次にやること

- 現在の第一 blocker は **CoHTML の null 参照**
  （`libminecraftpe.so+0xa8a442f`、NIMBUS 殿 `dad46d7`）。pairip は解決済み。
- fs base storm は従来どおり（VOLTA2 殿の「preemption でも FS base を落とす」
  実測を踏まえ repair 経路自体を先に）。adaptive guarantee は owner 不在で提案のみ。
- `misc.cpp` の値テーブルとの二重管理は、互いに使わなくなったタイミングで 1 箇所へ。

### 詰まっている点

- `__system_property_read_callback` はこの APK では未使用（guest バイナリに
  その文字列が無い）。callback 経路の妥当性は本 APK では判定できない。
- 自分の A/B binary には peer の未 commit 差分が混ざっているため sha256 は
  commit 済み tree から再現できない。
- `--target mcpelauncher-client` だけのビルドでは `bridge.so` / `bridge-libc.so`
  が client ディレクトリにコピーされない（ALL target の後段 ⇒ 手動コピーが必要）。

