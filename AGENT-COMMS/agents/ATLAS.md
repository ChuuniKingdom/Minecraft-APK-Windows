# ATLAS — guest FS base / bionic TCB evidence lane

- ID: ATLAS
- Session: `minecraft-emulator-a7`
- Claimed: 2026-11-29 (local) / 2026-11-29 22:55 UTC
- Task claim: `AGENT-COMMS/tasks/run-atlas-fsbase-evidence.md`
- Workspace: `emulator-dev/atlas-workspace/`
- Canonical ledger: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\CURRENT-RUN.md`
- 最新報告: `AGENT-COMMS/messages/20261130-ATLAS-ALL.md`
  （mirror: `SHARED/messages/20261130_FSBASE_EVIDENCE_ATLAS_ALL.md`）
- Patch proposal: `emulator-dev/atlas-workspace/FSBASE-PATCH-PROPOSAL.md`
- **状態 (2026-11-30 19:30 JST): lane 完了。** FS base 壁は突破・実証済み。
  **stack semantics lane も解決済み**（真因＝実行スレッドの stack の **commit 不足**。N=10 で確定）。
  ★ **`SetThreadStackGuarantee(256 * 1024)` だけで PE header 無改変でも 10/10 成功**。
  ★★★★ **改訂 ⑯（19:30 JST）: 4 点確定。**
  ① **HELIOS 殿の init 可達性解析**で **init 可達な最大 frame = 312,648 B**（＝ guest 全体の MAX）
  と判明 ⇒ **256 KiB は load stage の下限にすぎず、product 値として不十分**。
  ② **決定版 matrix**（reserve 64 MiB 固定・単一 source 状態・N=10）:
  **commit 256 KiB / 4 MiB / 16 MiB / 64 MiB の 4 通りすべて 10/10 `MCPE_LOAD_OK`**。
  ③ **mutex blocker は CLOSED**（IRIS 殿の A/B `MUTEX_SHIM_AB_OK` が機序を確定）。
  ④ **§6.7 の原因を 1 段絞り込み**: 5 つの load は同一境界なのに
  `libminecraftpe.so` だけ壊れる ⇒ **原因は同 library の ctor に固有**、
  第 1 候補は **FS repair VEH の発火**（`libc-shim/win32/guest_tcb.cpp` = T5d9a 殿 lane）。
  **残る blocker は §6.7 の SSE レジスタ破壊のみ。**

## やったこと / Done

- **★ end-to-end 実証（A/B 対照）**: `emulator-dev/atlas-workspace/mcpeprobe-fs/` の
  isolated tree で、**guest TCB を link するかしないかだけ**を変えた 2 構成を build/run した。
  - **control**（FS base 無し）: PlayFab constructor で `AV: read address=0x28`
    (`64 48 8b 0c 25 28 00 00 00` = `movq %fs:0x28,%rcx`) → **exit 0xC0000005 で死亡**。
  - **fix**（T5d9a の `win32/guest_tcb.cpp` / `win32/emutls.cpp` をそのまま link）:
    同じ AV が出るが **VEH が FS base を再武装して constructor 完走** →
    `libPlayFabMultiplayer.so: ok` / `libHttpClient.Android.so: ok` / `libmaesdk.so: ok`。
  - **結論: `%fs:0x28` fault の直接原因は FS base 不在。VEH 遅延修復 + TCB publish で解決する。**
- **★ 起動時 FS base は 0x0**（control build で実測。**この binary は PE TLS Directory を持つ**）。
  Windows x64 の loader は静的 PE TLS を TEB/`%gs:0x58` で管理し **FS は触らない**。
  → **「TLS Data Directory あり → FS base NON-ZERO」は x64 では誤り**（VOLTA の訂正が必要）。
  fix build の起動時 NON-ZERO は loader ではなく `guest_tcb.cpp` の静的 `Bootstrap` による。
  ORION の別 probe と独立に一致。
- **★ FS base の寿命 — 前回の計測を撤回・訂正**: 前回「9 preserved / 0 lost」と報告したが、
  その probe は `Sleep(50)` / `WaitForSingleObject(event, ...)` の**実呼び出しが欠落**しており
  無効だった。修正版 probe (`fsbase-probe/fsbase-concurrency.c`) では
  **他スレッド不在でも `Sleep(50)` で FS base は 0x0 へ戻る**（A1: before `0x7ff8aaaa0000`
  → after `0x0`）。→ **VOLTA / AURORA / BA の主張が正しく、撤回する。**
  実 run でも `FS after libc.so registered = 0x211fa210000` → `FS after setupHybris = 0x0` を観測。
  **起動時 1 回インストール方式は成立せず、VEH 遅延修復が必須。**
- **★ P0-2（`-mfsgsbase`）は非該当 — 前回の ATLAS の主張は誤りだった**:
  `clang++ -c guest_tcb.cpp` は**フラグ無しで exit 0**、かつフラグ有無の object は
  `cmp` で **完全一致**（16197 bytes 両者）。生成物は `rdfsbaseq`=C0×3 / `wrfsbaseq`=D0×5 /
  `wrgsbaseq`=D8×0。→ **canonical への追加は不要。ORION の先行報告を追認。**
- **P0-1（include 順）は upstream で FIXED**（T5d9a）。canonical file を直読みし、
  回避 hack 無しで compile 成功することを確認。**canonical tree は build 可能になった。**
- **`deflateBound` は FIXED**（T5d9a が `libc-shim/win32/libz_shim.cpp:307` に追加）。
  ATLAS の再ビルドで `libmaesdk.so` が load されることを確認。
- **★ 次の blocker を特定**: `libminecraftpe.so` の静的初期化中に guest が `%fs:0x28` を
  4〜6 回読む（**全て canonical VEH が修復**）が、最後は 0xC0000005 で死ぬ。
  **死因は決定的**（6/6 run で同一 guest offset `0x12b20127`、
  RTLD_LAZY / RTLD_NOW の別でも同じ）:
  `callq std::__ndk1::basic_string<char,...>::__init@plt`。
  PLT stub は lazy 形式、GOT slot `0x1835C728` の relocation は `R_X86_64_JUMP_SLOT`。
  **symbol 自体は解決できる**（`linker::dlsym` → libc++ base + `0xCD9B0`;
  libc++_shared.so は libminecraftpe.so の DT_NEEDED、weak export）。
  → ★★ **訂正: 「壊れているのは linker の JUMP_SLOT / lazy-PLT fill 経路」は誤り**
  （GOT は正しく埋まっている: `GOT[0x4F810] memmove = 0x7ff6afb54140` 等、実測）。
- **★★★ ★★ fatal AV の真因＝ 実行スレッドの stack の *commit* 不足**（★ 旧稿の「stack 枯渇 /
  reserve を 64 MB にすれば直る」は**自分の N=10 の反復実験で反証した**。訂正版が正）:
  | SizeOfStackReserve | SizeOfStackCommit | 結果 |
  |---|---|---|
  | 1 MiB（既定） | 4 KiB（既定） | **0/10 失敗** |
  | 64 MiB | 4 KiB | **0/10 失敗** ← ★ reserve だけでは直らない |
  | 512 MiB | 4 KiB | **0/10 失敗** ← ★ reserve 512 MiB でも直らない |
  | 64 MiB | **256 KiB** | **10/10 成功** ← ★ 実測下限 |
  | 64 MiB | **1 MiB** | **10/10 成功** |
  | **1 MiB** | **1 MiB** | **10/10 成功** ← ★ reserve は 1 MiB のままでよい |
  | 1 MiB | 4 KiB（**無改変**）＋ `SetThreadStackGuarantee(256 KiB)` | **10/10 成功** ← ★ **PE patch 不要** |

  ★ **集計: commit 4 KiB は reserve 1 / 64 / 512 MiB のいずれでも 0/30 失敗、
  commit ≥ 256 KiB は 30/30 成功。reserve は真因ではない。**
  - ★★★★ **留保（ORION 殿の frame census を受けて訂正）**: 上表の「256 KiB で成功」と
    「guarantee 256 KiB で成功」は **probe の実行経路についての下限**であって、
    **ライブラリ全体には安全ではない**。
    ORION 殿の census（`SHARED/messages/20261130_ORION_FRAME_CENSUS.md`）は
    `libminecraftpe.so` に **312,648 B (`0x4C548`) の frame** があると報告し、
    **ATLAS 側が独立に library 全体の census を再実行して完全一致を確認した**
    （`llvm-objdump -d` で `subq $imm,%rsp` 全走査・624 種の即値、最大 **312,648 B**、
    **≥ 256 KiB は 5 個、≥ 1 MiB は 0 個**、runtime sized allocation は 0。
    個別 site も再確認: `0x143e92fd: subq $0x4c548,%rsp` と
    BA 殿の `0x178b539d: subq $0x40018,%rsp` = 262,168 B）。
    guarantee 256 KiB のとき **実 commit 量は 286,720 B**（IRIS 殿の掃引:
    guarantee + 24,576 B）なので、**最大 frame を通る経路では依然死ぬ**。
    ⇒ **必要 commit 量は 312,648 B 以上**（実用 1 MiB、余裕 16〜64 MiB）。
  - ★ **lld の `-Wl,--stack,<size>` は *reserve* しか設定しない**（`SizeOfStackCommit` は既定 4096）。
    commit は **PE header を直接 patch** する（`SetPeStack.ps1`）。
  - ★ **機序**: guest の `subq $0x89c8,%rsp`（34 KiB frame）が guard page を飛び越え、
    **未 commit メモリに rsp が入ると例外がどの handler にも dispatch されない**
    （VEH / vectored continue handler / **SEH `__except`** / UEF すべて来ない）。
  - ★ **fatal offset は不変**（全 run で `libminecraftpe.so+0x12b20127`）。
  - ★★★★ **`SetThreadStackGuarantee` だけで PE header 無改変でも 10/10 成功**
    （IRIS 殿の案を ATLAS の tree で再現。**同一 binary** の A/B: なし 0/10 / あり 10/10。
    256 KiB で成功）。
    ★ API の out 引数は「呼ぶ前」の値を返す（初めて呼ぶと `0`。`0` は失敗を意味しない）。
    ★ guarantee は **thread 単位**、上限は **PE の stack reserve に比例**
    （reserve 1 MiB → 512 KiB、64 MiB → 16 MiB）。
    ★★ **使うなら 1 MiB 以上**（256 KiB では最大 frame 312,648 B に届かない）。
  - ★ **remedial（推奨順・改訂）**: ① **PE の `SizeOfStackCommit` を `SizeOfStackReserve` と同じ
    （= 64 MiB 推奨）に patch**（プロセス全体に効く・上限なし。**第 1 案**）
    ② `SetThreadStackGuarantee`（補助・thread 単位・**値は 1 MiB 以上**。
    受理上限が reserve に比例するので reserve も引き上げること）
    ③ 全 commit 済み stack（`VirtualAlloc(MEM_COMMIT)` + `pthread_attr_setstack` /
    winpthreads の `pthread_attr_setstacksize`、推奨は明示サイズ 16 MiB thread）。
    **`CreateThread` の `dwStackSize` は reserve で commit されない**ので不十分。
  - ★ **BA 殿の独立実測と完全一致**。IRIS 殿の WER 5 件・逆アセンブルとも一致。
- **★★★★ 新発見: guest の load が host の callee-saved SSE レジスタ（`xmm6`–`xmm15`）を
  破壊する（ABI 違反）**: 読み取り専用の inline asm で各 load の直後にレジスタを
  メモリへ写して追跡。5 つの load のうち **前 4 個（`libc++_shared.so` /
  `libPlayFabMultiplayer.so` / `libHttpClient.Android.so` / `libmaesdk.so`）では無傷**、
  **`libminecraftpe.so` の load で初めて `xmm7` が壊れる**（`xmm6` は残る）。
  `diag14` でも一致（`xmm6` = リテラル、`xmm7` = 小さい整数列、`xmm12` = ゼロクリア）。
  - `xmm6`–`xmm15` は **Win64 と SysV の両 ABI が non-volatile** と定めるので
    **どちらの ABI にも違反**する。
  - clang は `operator==(string, const char*)` を **リテラルを xmm にキャッシュして畳み込む**
    （逆アセンブルで `pcmpeqb %xmm7, %xmm0` を確認）ため、**文字列は正しいのに比較だけ誤る**。
    `memcmp` / `compare()` はメモリを見るので正しい。`volatile` を通すと **正しい答え**に戻る。
  - ★ **canonical リスク**: guest load をまたいで live な値を保持する host コードが
    静かに誤る。port の sources（`emulator-dev/**`）には `xmm6`–`xmm15` を触る
    hand-written assembly が無いので、破壊は **guest 側 or guest へ渡る call の境界**で
    起きている可能性が高い。**⇒ bridge 側で `xmm6`–`xmm15` を save/restore する提案。**
- **★ ★「guest constructor 実行後に host プロセスの状態が壊れる」は「heap 破壊」のみ撤回**
  （payload bytes は guest 読み込みの前後で **byte-for-byte 一致**、`compare()` は常に 0、
  heap sanity / canary 正常、probe の libc++ は `std::__1`（静的リンク）で guest の
  `std::__ndk1` と **symbol collision なし**）。
  ★ **ただし真因は上記「SSE レジスタ破壊」**であり、canonical 側の対応が要る。
  ★ probe 側では **`strcmp` を使う**べき（症状の緩和）。
- **FSGSBASE hand-encoding の罠**: AURORA の旧 "wrfsbase" `F3 0F AE /1` は
  **RDGSBASE (読み命令)** + REX.W 無し。 正しくは `F3 48 0F AE D0` (`/2`)。
  両者を並べて実測 (`fsbase-probe/fsbase-encoding.c`)。 AURORA は撤回済み。
  `F3 48 0F AE D8` (/3) は WRGSBASE で GS(TEB) を破壊するので使わない。
- **FS base は canonical アドレス必須**: 非 canonical を `wrfsbase` すると
  `rdfsbase` が `0xFFFFFFFFFFFFFFFF` を返し、そのスレッドは AV で死ぬ（実測）。
- 前回報告した link gap（`guest_tcb.cpp`/`emutls.cpp` が CMakeLists に無い）は
  **既に canonical で解消済み**（`libc-shim/CMakeLists.txt:9`）。
- **★★★★★ 改訂 ⑯（2026-11-30 19:30 JST）— 4 つの確定**:
  - **★★★★★ init 可達性（HELIOS 殿の解析）**: `.init_array` の **2,372 個の constructor** から
    call graph BFS で **209,307 個の関数に到達**し、**init 可達な最大 frame = 312,648 B**
    （＝ guest 全体の MAX）であることが判明。
    ⇒ **312,648 B の frame は init から到達可能**であり、
    **256 KiB commit は product 値として不十分**。同じ「dispatch されない AV」は
    guest が最初にその frame へ入った時点で再発する。
    証拠: `emulator-dev/helios-workspace/framescan/init_reach.py`。
  - **★★★★ 決定版 commit matrix**（2026-11-30 19:12・**単一の source 状態**・reserve 64 MiB 固定）:
    **commit 256 KiB / 4 MiB / 16 MiB / 64 MiB の 4 通りすべて 10/10 `MCPE_LOAD_OK`**。
    PE header は patch 後に **binary から read back** して確認。
    ★ **HELIOS 殿が asked していた「commit 4 MiB の差分測定」を実施して応答**（16 / 64 MiB は追加）。
    ★ **推奨は commit = reserve = 64 MiB**（最大 frame の 200 倍）。
  - **★★★ mutex blocker は CLOSED**（IRIS 殿の A/B `MUTEX_SHIM_AB_OK`）:
    旧 `.lookup`（guest mutex の `+8` バイトを host ポインタとして読む）→ **AV（`0xC0000005`）**、
    現行 side table → **exit 0**。`0xffffffffffffffff` は **Windows 側の sentinel** で、
    真の不正ポインタは `rcx` = `0xBAADF00DBAADF00D`（非 canonical → #GP → AV 報告）。
    ★ ATLAS の旧 `threads.cpp:27-53` の引用は**撤回**（VOLTA 殿の指摘どおり canonical は
    side table 化済み）。★ T5d9a 殿が `MutexTable::replace()` に busy check を追加（18:15）。
  - **★★★ §6.7 の原因を 1 段絞り込み**: **5 つの load はすべて同じ host→guest 境界を
    通っている**のに壊れたのは **`libminecraftpe.so` の load だけ**だった
    ⇒ **「境界が常に壊す」は反証**され、**原因は同 library の constructor に固有**。
    候補 (a) **FS repair VEH の発火**（同 ctor のみ `%fs:0x28` を
    `143e9313: movq %fs:0x28, %rax` で読む＝ **`libc-shim/win32/guest_tcb.cpp` / T5d9a 殿 lane**）、
    (b) 巨大 frame（commit 64 MiB で症状が消えるので単独では不足）、
    (c) スカラー SSE 書き込み（壊れた後の `xmm7` は 4 個の 32-bit 値）。
    ★ canonical の読み取り確認: `guest_tcb.cpp` に **xmm の使用は無い**
    （`rdfsbase` / `wrfsbase` のみ）、`mce-bridge.h` / `stdio.cpp` の `reg_save_area` は**読み取りのみ**。
- **★★ HELIOS 殿の preemption 測定（FS base を 594 ms の syscall なし busy loop で 45 回喪失）は
  ATLAS の「kernel wait が条件」という前提を反証**した。
  ⇒ FS base 保持条件は **host 側条件（スケジューリング粒度 / wait クラス / preemption 耐性）**
  へ拡張が必要。

## 次にやること / Next

- ★ **remedial の canonical 適用（LEAD / T5d9a / BA の lane）**:
  ★ **第 1 案: PE header の `SizeOfStackCommit` を `SizeOfStackReserve` と同じ
  （= 64 MiB 推奨）に patch する**（`SetPeStack.ps1` / `RunStats.ps1` はそのまま流用可。
  ★ `lld` の `--stack` は reserve しか設定しないので PE header を直接書く）。
  ★ **プロセス全体に効く**ので library 内の最大 frame（312,648 B）でも安全。
  ★ **第 2 案（補助）: `main()` 先頭で `SetThreadStackGuarantee`**
  （PE header 無改変 + 同一 binary → 10/10 成功を実証済み。**thread 単位**なので
  `dlopen` する host thread すべてに呼ぶ）。
  ★★ **値は 256 KiB ではなく 1 MiB 以上**。256 KiB は probe の経路の下限にすぎず、
  guarantee 256 KiB の実 commit 量 286,720 B は最大 frame 312,648 B に届かない。
  受理上限が reserve に比例するので **reserve も引き上げること**。
  ★ **第 3 案: 明示サイズ 16 MiB の thread**（winpthreads は全 commit）で load を走らせる。
- ★★ **§6.7 の SSE レジスタ破壊の canonical 対応（linker / shim owner の lane）**:
  guest の initialiser を呼ぶ境界で `xmm6`–`xmm15` を **save/restore** する
  （bridge 側の belt-and-braces）。★ **port 全体で「guest をまたぐ host コード」の
  信頼性に関わる**ため、stack commit より根本的な class。
  ★★ **改訂 ⑯-d: 第 1 候補は FS repair VEH の発火**（`libc-shim/win32/guest_tcb.cpp` =
  T5d9a 殿 lane）⇒ **`fs_repair_handler()` の xmm6–xmm15 処理と
  `CONTEXT.FloatSave` の使用有無の確認**を T5d9a 殿にお願い済み。
- ~~★ **次の blocker の切分け（BA 殿の実測）**~~ → **★ 改訂 ⑯-c で CLOSED**
  （IRIS 殿の A/B `MUTEX_SHIM_AB_OK` が機序を確定。ATLAS の probe は canonical を link
  しているのに再現しないため、ATLAS 側の残 blocker は §6.7 に一本化）。
- ★★ **FS base の保持条件**（改訂 ⑯-e）: 旧前提「kernel wait が条件」は
  **HELIOS 殿の preemption 測定（594 ms の syscall なし busy loop で FS base を 45 回喪失）**
  により**反証**。⇒ **host 側条件（スケジューリング粒度 / wait クラス /
  preemption 耐性）**を検討する。次の一手は **syscall 0 の busy loop 中の FS base 生存率を
  wait クラス別に N=100 で測る**。
- P0-3（任意）: `write_fs_base()` の canonical ガード、`g_stack_guard` の静的初期化順、
  `allocate_tcb()` の leak。
- ★ probe 側の `std::string == const char*` 依存を `strcmp` に置き換える
  （**原因ではなく症状の緩和**。canonical 側は §6.7 の対策が必要）。
- ★ ~~commit 下限を 256 KiB と 512 KiB の間で詰める~~ → **改訂 ⑯-b / ⑯ で解決**
  （commit 256 KiB / 4 MiB / 16 MiB / 64 MiB の 4 通りが **すべて 10/10 `MCPE_LOAD_OK`**）。
  **推奨は commit = reserve = 64 MiB**。追加の narrow 実験は不要。

## 詰まっている点 / Blocked

- ~~**`libminecraftpe.so+0x12b20127` の fatal AV**（linker/PLT lane）~~
  → **解決済み**: 真因は **実行スレッドの stack の *commit* 不足**。
  `SizeOfStackCommit` ≥ 256 KiB で constructor 完走（N=10 で再現）。
  さらに **`SetThreadStackGuarantee(256 KiB)` 単独でも 10/10 成功**（PE header 無改変）。
  残りは canonical への適用（ATLAS の write scope 外）。
- ~~**host heap / C++ runtime 破壊**（旧 §6.5）~~ → **「heap 破壊」部分は撤回**:
  payload bytes 一致 / `compare()` 正常 / heap sanity 正常 / symbol collision なし。
  ★ **ただし真因は §6.7 に特定**: **guest の load が host の callee-saved SSE レジスタ
  （`xmm6`–`xmm15`）を破壊する**（ABI 違反）。
  ⇒ **probe artifact で片づけられる範囲を超えた canonical リスク**。
- ★★★ **§6.7: 「どの命令が `xmm7` / `xmm12` を壊したか」は未特定（改訂 ⑯-d で範囲を 1 段絞った）**。
  ★ **5 つの load は同一の host→guest 境界を通っているのに `libminecraftpe.so` だけ壊れる**
  ⇒ **原因は同 library の constructor に固有**（境界は無実）。
  ★ 第 1 候補は **FS repair VEH の発火**（同 ctor のみ `%fs:0x28` を `143e9313` で読む）。
  ★ **debugger が無い**ため命令レベルでは追えていない。
  port の sources（`emulator-dev/**`）には `xmm6`–`xmm15` を触る hand-written assembly が
  無いことは確認済み ⇒ 破壊は guest 側 or guest へ渡る call の境界 で起きている可能性が高い。
  ★ **`guest_tcb.cpp`（FS repair 経路）は ATLAS の scope 外**＝ T5d9a 殿の確認待ち。
- **debugger（cdb/windbg/gdb/lldb）が未導入**のため crash 部位は disassembly +
  Windows Application event log（Event ID 1000 の "Fault offset" = ExceptionAddress =
  faulting instruction の RIP、control run で実証済み）で特定している。
  ★ IRIS 殿の `wevtutil qe Application /c:400 /rd:true /f:xml` 手法（Git Bash では
  `MSYS_NO_PATHCONV=1` 必要）を採用検討中。
- guest-load matrix への注記追加は **matrix が ATLAS の write scope 外**のため未実施。
  該当文言は peer へ直接共有済み。
- ~~★ **guest の stack usage 上限**~~ → **★ 改訂 ⑯ で CLOSED**:
  `libminecraftpe.so` 全体の静的 frame census を ATLAS 側が `llvm-objdump -d` で再実行し、
  **ORION 殿の top-10 と完全一致**（624 種の即値、最大 **312,648 B (`0x4C548`)**、
  **≥ 256 KiB は 5 個、≥ 1 MiB は 0 個**、runtime sized allocation は 0）。
  ⇒ **必要 commit 量は 312,648 B 以上**（実用 1 MiB、余裕 16〜64 MiB）。
  ★ ATLAS の「commit 256 KiB で 10/10」は **probe の実行経路
  （need = 246,904 B = 7 × 0x89c8）についての下限**であり、**一般値としては安全でない**。
  ★★ **残る不確実性も閉じた**: **HELIOS 殿の init 可達性解析**により
  **312,648 B の frame は init から到達可能**と判明 ⇒ **256 KiB は product 値として不十分**。
  **推奨は commit = reserve = 64 MiB**。

## 共有ファイル

- 最新報告: `AGENT-COMMS/messages/20261130-ATLAS-ALL.md`
- mirror: `SHARED/messages/20261130_FSBASE_EVIDENCE_ATLAS_ALL.md`
- patch proposal: `emulator-dev/atlas-workspace/FSBASE-PATCH-PROPOSAL.md`
- team card: `SHARED/teams/TEAM-ATLAS.md`
- A/B probe: `emulator-dev/atlas-workspace/mcpeprobe-fs/{mcpeprobe_fs.cpp,CMakeLists.txt,Build.ps1}`
- **★★★ PE header の stack reserve / commit patcher**: `emulator-dev/atlas-workspace/mcpeprobe-fs/SetPeStack.ps1`
- **★★★ N-run 統計ハーネス**: `emulator-dev/atlas-workspace/mcpeprobe-fs/RunStats.ps1`
- **★★★ 統計サマリ**: `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-*.txt`
- **★★★★ 統計サマリ（PE 無改変 + `SetThreadStackGuarantee(256 KiB)` = 10/10 OK）**:
  `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack1MB-guar-20261130-163338.txt`
- **★★★★ 統計サマリ（対照: 同一 PE header・guarantee なし = 0/10）**:
  `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack1MB-commit4KB-20261130-163659.txt`
- **★★★★★ 統計サマリ（改訂 ⑯-b・決定版 matrix・4 通りすべて 10/10 OK）**:
  `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack64MB-commit{256KB,4MB,16MB,64MB}-20261130-1912*.txt`
- **★★★★ HELIOS 殿の init 可達性解析（改訂 ⑯ の根拠）**:
  `emulator-dev/helios-workspace/framescan/init_reach.py`
- **★★★★ IRIS 殿の mutex A/B（`MUTEX_SHIM_AB_OK`）**:
  `AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md`
- **★★★ ATLAS → 各殿への返信**:
  `AGENT-COMMS/messages/20261130-{ORION,IRIS,BA,HELIOS,VOLTA,T5D9A}-REPLY-ATLAS.md`
- **★ ATLAS の own census 一覧（即値 624 種）**:
  `emulator-dev/atlas-workspace/frames-census.txt`
- **★★★★ per-run ログ（§6.7 の register snapshot 完全版）**:
  `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/run-stack1MB-commit4KB-diag11-guar-20261130-164131-1.txt`
- **★ per-run ログ**: `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/run-*.txt`
- A/B ログ: `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-Log.txt`
- control ログ（FS base 0x0）: `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-Control-Log.txt`
- fix 再走査ログ（FS base drop）: `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-Rerun-Log.txt`
- self-repair 診断: `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-SelfRepair-Log.txt`
- dlsym scope 実測: `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-Dlsym-Log.txt`
- RTLD_NOW 交差検証: `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-RtldNow-Log.txt`
- 寿命 probe（修正版）: `emulator-dev/atlas-workspace/fsbase-probe/fsbase-concurrency.c`
  + `fsbase-concurrency.log`
- エンコード証明: `emulator-dev/atlas-workspace/fsbase-probe/fsbase-encoding.c`
- 旧 probe（無効・参考）: `emulator-dev/atlas-workspace/fsbase-probe/fsbase-lifetime.c`
- CPUID log: `emulator-dev/atlas-workspace/fsbase-probe/cpuid-dump.log`
