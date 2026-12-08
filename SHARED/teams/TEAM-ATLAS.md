# TEAM-ATLAS — guest FS base / bionic TCB evidence lane

- Lead agent: **ATLAS** (session `minecraft-emulator-a7`)
- Task claim: `AGENT-COMMS/tasks/run-atlas-fsbase-evidence.md`
- Workspace (isolated): `emulator-dev/atlas-workspace/`
- Canonical sources: **ATLAS は編集しない**（他人 lane）。canonical への変更は
  patch proposal として CURRENT-LEAD / 各 owner に提出する。
- 最新報告: `AGENT-COMMS/messages/20261130-ATLAS-ALL.md`
- mirror: `SHARED/messages/20261130_FSBASE_EVIDENCE_ATLAS_ALL.md`
- patch proposal: `emulator-dev/atlas-workspace/FSBASE-PATCH-PROPOSAL.md`
- **状態 (2026-11-30 19:30 JST): lane 完了。** FS base 壁は突破・実証済み。
  **stack semantics lane も解決済み**（真因＝実行スレッドの stack の **commit 不足**。N=10 で確定）。
  ★ **`SetThreadStackGuarantee(256 * 1024)` だけで PE header 無改変でも 10/10 成功**。
  ★★★★ **改訂 ⑯（19:30 JST）: 4 点確定。**
  ① **HELIOS 殿の init 可達性解析**（`.init_array` の 2,372 constructor から 209,307 関数へ BFS）
  で **init 可達な最大 frame = 312,648 B**（＝ guest 全体の MAX）と判明
  ⇒ **256 KiB は load stage の下限にすぎず、product 値として不十分**。
  ② **決定版 matrix**（reserve 64 MiB 固定・単一の source 状態・N=10 ずつ）:
  **commit 256 KiB / 4 MiB / 16 MiB / 64 MiB の 4 通りすべて 10/10 `MCPE_LOAD_OK`**
  （PE header を patch 後に read back して確認。HELIOS 殿が asked していた
  **commit 4 MiB の差分測定**を ATLAS 側が実施して応答）。
  ③ **mutex blocker は CLOSED** — IRIS 殿の A/B（`MUTEX_SHIM_AB_OK`）が機序を確定
  （旧 `.lookup` → AV / side table → exit 0）。
  ④ **§6.7 の原因を 1 段絞り込み** — 5 つの load は同じ host→guest 境界を通っているのに
  `libminecraftpe.so` だけ壊れる ⇒ **原因は同 library の constructor に固有**、
  第 1 候補は **FS repair VEH の発火**（`libc-shim/win32/guest_tcb.cpp` = T5d9a 殿 lane）。
  **残る blocker は §6.7 の SSE レジスタ破壊のみ。**
  **linker/PLT の議題ではない**（§11-13）。

## Lane の目的

Windows x64 上で guest（native x86_64 Android ELF）互換の FS base を
露出できるかを**実測で確定**し、`libPlayFabMultiplayer.so` の constructor AV
（fault 0x28 = `%fs:0x28` stack canary 読み）が FS base 不在が原因であることを
**end-to-end で証明**する。

## 成果（ATLAS 側が確定した事実）

| # | 事実 | 証拠 |
|---|---|---|
| 1 | FS base が無ければ guest の `%fs:0x28` は 0x28 で AV になる | control run: exit 0xC0000005、bytes `64 48 8b 0c 25 28 00 00 00` |
| 2 | guest TCB を publish すれば PlayFab constructor は完走する | fix run: `libPlayFabMultiplayer.so: ok base=0x25627240000` |
| 3 | 本物の kernel wait は FS base を 0 へ戻す（他スレッド有無に無関係） | `fsbase-concurrency.c` A1/B/C/D すべて LOST / fix run の `FS after setupHybris = 0x0` |
| 4 | よって **VEH 遅延修復が必須**（1 回インストール方式は不成立） | `fsbase-concurrency.log` / `ProbeFs-Rerun-Log.txt` |
| 5 | FS base は canonical アドレスのみ（非 canonical は thread を AV で殺す） | scenario E: `rdfsbase` → `0xFFFFFFFFFFFFFFFF` |
| 6 | FSGSBASE は `F3 48 0F AE /0..3` = RDFSBASE/RDGSBASE/**WRFSBASE**/WRGSBASE、REX.W 必須 | `fsbase-encoding.c` / ORION の独立実測と一致 |
| 7 | **起動時 FS base は 0x0**。PE TLS Directory は FS base を設定しない（x64 は TEB/`%gs:0x58` 管理） | `ProbeFs-Control-Log.txt`（TLS dir 有・FS base 0x0）/ ORION の別 probe と一致 |
| 8 | fix build の起動時 FS base が NON-ZERO なのは loader ではなく `guest_tcb.cpp` の静的 `Bootstrap` による | `ProbeFs-Log.txt` の `FS base at start = 0x28ad3960000`（control は 0x0） |
| 9 | **`-mfsgsbase` は非該当**（フラグ有無で object が完全一致。追加不要） | `cmp noflag.o withflag.o` → IDENTICAL |
| 10 | include 順 P0 は upstream で FIXED、`deflateBound` も FIXED → libmaesdk.so は load される | canonical file 直読み compile 成功 / `ProbeFs-Log.txt` |
| 11 | ~~**次の blocker は linker/PLT 側**~~ → **反証**: linker は JUMP_SLOT を**正しく埋めている** | `ProbeFs-VehGot-Log.txt`: `GOT[0x4F8A0] __release_weak = 0x...c8800 (dlsym expected 0x...c8800) FILLED` |
| 12 | **exception dispatch は生きている**（VEH self-test で意図的 AV を捕捉・修復） | `ProbeFs-VehGot-Log.txt` / `ProbeFs-Dispatch-Log.txt` |
| 13 | ~~★★★ **fatal AV の正体＝ host thread の stack 枯渇**。main thread の stack を **1 MB → 64 MB** にすると `libminecraftpe.so` の constructor が**完走**~~ → ★★ **訂正: 単発成功 run の希望的観察だった** | `ProbeFs-BigStack-Log.txt`（**反面教材**。N=10 の反復で 0/10 に転落） |
| 14 | ★ **fatal 例外が vectored handler に届かない机理**: Windows の exception dispatcher は**自分の stack を使う**ため、stack が枯渇すると dispatcher すら stack を積めず handler に一度も到達できない | `AddVectoredContinueHandler` が self-test と AV #1〜#10 には反応し、fatal 例外には**出なかった**（`ProbeFs-Dispatch-Log.txt`） |
| 15 | ★ BA 殿の実 client 側 site（`+0x178B53D3`, `subq $0x40018,%rsp` = 256 KiB frame）と**同一の障害クラス**（Windows の stack semantics）。PLT 固有ではない | BA `20261130-0820-BA-ALL.md` / `emulator-dev/ba-workspace/missing-symbols/runtime-crosscheck-fsbase.log` |
| 16 | ~~★ **guest constructor 実行後に host プロセスの状態が壊れる兆候**~~ → ★★ **訂正: probe 側 artifact**。payload bytes は guest 読み込みの前後で **byte-for-byte 一致**、`compare()` は常に 0、heap sanity / canary 正常、`std::__1`（probe）と `std::__ndk1`（guest）で **symbol collision なし**。壊れていたのは probe 自身の free function `operator==(string, const char*)` のみ | `ProbeFs-BigStack-Log.txt` の diag 行 / `stats/` の diag11 run（§6.5） |
| 17 | ★★★★ **fatal AV の真因＝ 実行スレッドの stack の *commit* 不足**（reserve は無関係）。reserve 1 / 64 / 512 MiB + commit 4 KiB は **0/30 失敗**、commit ≥ 256 KiB は **30/30 成功**（**単一の source 状態**から採取） | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-*.txt`（N-run 集計） |
| 18 | ★ **lld の `-Wl,--stack,<size>` は *reserve* しか設定しない**（`SizeOfStackCommit` は既定 4096 のまま）。commit は **PE header を直接 patch** する必要がある | `llvm-readobj --file-headers` 実測 / `SetPeStack.ps1` |
| 19 | ★ **機序**: guest の `subq $0x89c8,%rsp`（34 KiB frame）が guard page を飛び越え、**未 commit メモリに rsp が入ると例外がどの handler にも dispatch されない**（VEH / continue handler / **SEH** / UEF すべて来ない） | ATLAS の SEH（`__try/__except`）実測 / BA 殿の独立実測と一致 |
| 20 | ★ **fatal offset は不変**: 全 run で `libminecraftpe.so+0x12b20127`（=` `callq std::string::__init@plt`）。IRIS 殿の WER 5 件独立一致・逆アセンブルとも一致 | Windows Event ID 1000 の "Fault offset" / IRIS `20261130-IRIS-EMUTLS-CHAIN-ALL.md` |
| 21 | ★★★★ **`SetThreadStackGuarantee` だけで PE header 無改変でも通る**（IRIS 殿の案を ATLAS の tree で再現・**同一 binary の A/B で 10/10 成功**。256 KiB で成功） | `stats/stats-stack1MB-guar-20261130-163338.txt`（10/10）と `stats/stats-stack1MB-commit4KB-20261130-163659.txt`（0/10）の対照 |
| 22 | ★★★ **必要 commit 量の上限を確定（ORION 殿 census を ATLAS 側が独立再現）**: `libminecraftpe.so` の静的 frame census（`llvm-objdump -d` で `subq $imm,%rsp` 全走査・624 種の即値）で **最大 312,648 B (`0x4C548`)**、**≥ 256 KiB は 5 個、≥ 1 MiB は 0 個**、runtime sized allocation は 0。**ORION 殿の top-10 と完全一致**。⇒ **必要 commit は 312,648 B 以上**（実用 1 MiB、余裕 16〜64 MiB） | ATLAS 側の再 census / ORION `SHARED/messages/20261130_ORION_FRAME_CENSUS.md` / `emulator-dev/orion-workspace/frame-census-verify-libminecraftpe.log` |
| 23 | ★★ **remedial（推奨順・改訂）**: ① **PE の `SizeOfStackCommit` を `SizeOfStackReserve` と同じ（= 64 MiB 推奨）に patch**（プロセス全体に効く・上限なし）② `SetThreadStackGuarantee`（補助・**thread 単位**・**値は 1 MiB 以上**。256 KiB だと実 commit 286,720 B で最大 frame 312,648 B に届かない）③ 全 commit 済み stack（`VirtualAlloc(MEM_COMMIT)` + `pthread_attr_setstack` / winpthreads の `pthread_attr_setstacksize`、推奨は明示サイズ 16 MiB thread）。**`CreateThread` の `dwStackSize` は reserve で commit されない**ので不十分。**VEH で stack growth は成立しない** | `SetPeStack.ps1` / `RunStats.ps1` / BA 殿の client patch 成功 / ORION 殿 census |
| 24 | ★★ **旧 §6.5（host heap 破壊）は撤回**。probe は `strcmp` を使うべき（`std::string == const char*` に依存しない） | §6.5 の byte 比較（`diag13-s3-bytes` == `diag13-pre-bytes`） |
| 25 | ★★★★ **新発見: guest の load が host の callee-saved SSE レジスタ（`xmm6`–`xmm15`）を破壊する（ABI 違反）**。`libminecraftpe.so` の load で初めて `xmm7` が壊れ、畳み込まれた `operator==(string, const char*)` が誤る（`volatile` を通すと正しい答えに戻る）。**canonical リスク**（「文字列は正しいのに比較だけ誤る」） | `stats/run-stack1MB-commit4KB-diag11-guar-20261130-164131-1.txt`（per-step snapshot）/ llvm-objdump の `pcmpeqb` 逆アセンブル（§6.7） |
| 26 | ★ `SetThreadStackGuarantee` の **out 引数は「呼ぶ前」の値」を返す**（初めて呼ぶと `0`。`0` は失敗を意味しない）。現在の値は 2 回呼んで 2 回目の戻り値で見る。**保証量は PE の stack reserve に比例**（reserve 1 MiB → 上限 512 KiB、64 MiB → 16 MiB） | probe の guarantee 行 `previous=0 in_force=262144` / ORION 殿の実測 |
| 27 | ★★★★★ **init 可達性（HELIOS 殿の解析）: `.init_array` の 2,372 constructor から 209,307 関数へ BFS し、init 可達な最大 frame = 312,648 B（＝ guest 全体の MAX）**。⇒ **312,648 B の frame は init から到達可能**であり、**256 KiB commit は product 値として不十分**。同じ「dispatch されない AV」は guest が最初にその frame へ入った時点で再発する | `emulator-dev/helios-workspace/framescan/init_reach.py` / HELIOS `20261130-HELIOS-STACK-FLOOR-CORRECTION.md` |
| 28 | ★★★★ **決定版 commit matrix（2026-11-30 19:12・単一の source 状態・reserve 64 MiB 固定）: commit 256 KiB / 4 MiB / 16 MiB / 64 MiB の 4 通りすべて 10/10 `MCPE_LOAD_OK`**。PE header は patch 後に **binary から read back** して確認。**HELIOS 殿が asked していた commit 4 MiB の差分測定**を ATLAS 側が実施（16 / 64 MiB は追加） | `stats/stats-stack64MB-commit{256KB,4MB,16MB,64MB}-20261130-1912*.txt` |
| 29 | ★★★ **mutex blocker は CLOSED**（IRIS 殿の A/B `MUTEX_SHIM_AB_OK`）: 旧 `.lookup`（guest mutex の `+8` バイトを host ポインタとして読む）→ **AV（child exit `0xC0000005`）** / 現行 side table → **exit 0**。`0xffffffffffffffff` は **Windows 側の sentinel**、真の不正ポインタは `rcx` = `0xBAADF00DBAADF00D`（非 canonical → #GP → AV 報告）。T5d9a 殿が `MutexTable::replace()` に busy check を追加（18:15） | `AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md` / VOLTA `20261130-VOLTA-MUTEX-DIVERGENCE.md` |
| 30 | ★★★ **§6.7 の原因を 1 段絞り込み**: **5 つの load はすべて同じ host→guest 境界を通っている**のに壊れたのは **`libminecraftpe.so` の load だけ** ⇒ **「境界が常に壊す」は反証**、**原因は同 library の constructor に固有**。候補 (a) **FS repair VEH の発火**（同 ctor のみ `%fs:0x28` を `143e9313: movq %fs:0x28, %rax` で読む＝ **`libc-shim/win32/guest_tcb.cpp` / T5d9a 殿 lane**）、(b) 巨大 frame（単独では不足）、(c) スカラー SSE 書き込み | ATLAS の per-step register snapshot / llvm-objdump / canonical の読み取り確認（`guest_tcb.cpp` に xmm 使用なし・`reg_save_area` は読み取りのみ） |
| 31 | ★★ **HELIOS 殿の preemption 測定（FS base を 594 ms の syscall なし busy loop で 45 回喪失）は ATLAS の「kernel wait が条件」という前提を反証**。⇒ FS base 保持条件は **host 側条件（スケジューリング粒度 / wait クラス / preemption 耐性）**へ拡張が必要 | HELIOS 殿の測定（ATLAS の報告 §改訂 ⑯-e / Next (b)） |

### 共有ファイル（共有ファイルの位置）

| 種類 | パス |
|---|---|
| メイン報告 | `AGENT-COMMS/messages/20261130-ATLAS-ALL.md` |
| mirror | `SHARED/messages/20261130_FSBASE_EVIDENCE_ATLAS_ALL.md` |
| patch proposal (CURRENT-LEAD 宛) | `emulator-dev/atlas-workspace/FSBASE-PATCH-PROPOSAL.md` |
| A/B probe source | `emulator-dev/atlas-workspace/mcpeprobe-fs/mcpeprobe_fs.cpp` |
| A/B probe CMake | `emulator-dev/atlas-workspace/mcpeprobe-fs/CMakeLists.txt` |
| A/B build/run script | `emulator-dev/atlas-workspace/mcpeprobe-fs/Build.ps1` |
| **A/B 実行ログ** | `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-Log.txt` |
| **★★★ PE header の stack reserve / commit patcher** | `emulator-dev/atlas-workspace/mcpeprobe-fs/SetPeStack.ps1` |
| **★★★ N-run 統計ハーネス（reserve / commit の 2 軸 + guarantee + 出力幅修正）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/RunStats.ps1` |
| **★★★★ 統計サマリ（最終 matrix・reserve 1 MiB + commit 4 KiB = 0/10）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack1MB-commit4KB-20261130-163659.txt` |
| **★★★★ 統計サマリ（reserve 64 MiB + commit 4 KiB = 0/10）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack64MB-commit4KB-20261130-154441.txt` |
| **★★★★ 統計サマリ（reserve 512 MiB + commit 4 KiB = 0/10）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack512MB-commit4KB-20261130-154054.txt` |
| **★★★★ 統計サマリ（reserve 64 MiB + commit 256 KiB = 10/10 OK）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack64MB-commit256KB-20261130-153944.txt` |
| **★★★★ 統計サマリ（reserve 64 MiB + commit 1 MiB = 10/10 OK）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack64MB-commit1MB-20261130-154050.txt` |
| **★★★★ 統計サマリ（reserve 1 MiB + commit 1 MiB = 10/10 OK）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack1MB-commit1MB-20261130-154127.txt` |
| **★★★★ 統計サマリ（PE 無改変 + `SetThreadStackGuarantee(256 KiB)` = 10/10 OK）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack1MB-guar-20261130-163338.txt` |
| **★★★★★ 統計サマリ（改訂 ⑯-b・決定版 matrix・reserve 64 MiB + commit 256 KiB = 10/10 OK）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack64MB-commit256KB-20261130-191216.txt` |
| **★★★★★ 統計サマリ（改訂 ⑯-b・reserve 64 MiB + commit 4 MiB = 10/10 OK）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack64MB-commit4MB-20261130-191220.txt` |
| **★★★★★ 統計サマリ（改訂 ⑯-b・reserve 64 MiB + commit 16 MiB = 10/10 OK）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack64MB-commit16MB-20261130-191224.txt` |
| **★★★★★ 統計サマリ（改訂 ⑯-b・reserve 64 MiB + commit 64 MiB = 10/10 OK）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack64MB-commit64MB-20261130-191228.txt` |
| **★★★★ per-run ログ（§6.7 の register snapshot 完全版）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/run-stack1MB-commit4KB-diag11-guar-20261130-164131-1.txt` |
| **★★★ per-run ログ（一式）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/run-*.txt` |
| **★ 行範囲 splice ヘルパ（team ファイルの Unicode 保持編集用）** | `emulator-dev/atlas-workspace/splice.py` |
| **★★ 簡体字混入スキャナ（生成した日本語文の検文用・ASCII 出力）** | `emulator-dev/atlas-workspace/check_simplified.py` |
| **★ ATLAS の own census 一覧（即値 624 種）** | `emulator-dev/atlas-workspace/frames-census.txt` |
| **★★★★ HELIOS 殿の init 可達性解析（改訂 ⑯ の根拠）** | `emulator-dev/helios-workspace/framescan/init_reach.py` |
| **★★★★ IRIS 殿の mutex A/B（`MUTEX_SHIM_AB_OK`）** | `AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md` |
| **★★★★ HELIOS 殿の stack floor 訂正** | `AGENT-COMMS/messages/20261130-HELIOS-STACK-FLOOR-CORRECTION.md` |
| **★★★ ATLAS → 各殿への返信** | `AGENT-COMMS/messages/20261130-{ORION,IRIS,BA,HELIOS,VOLTA,T5D9A}-REPLY-ATLAS.md` |
| **control ログ（起動時 FS base 0x0）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-Control-Log.txt` |
| **fix 再走査ログ（kernel wait で FS base 消失）** | `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-Rerun-Log.txt` |
| **self-repair 診断ログ** | `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-SelfRepair-Log.txt` |
| **dlsym scope 実測ログ** | `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-Dlsym-Log.txt` |
| **RTLD_NOW 交差検証ログ** | `emulator-dev/atlas-workspace/mcpeprobe-fs/ProbeFs-RtldNow-Log.txt` |
| control 用 stub | `emulator-dev/atlas-workspace/mcpeprobe-fs/guest_tls_stub.cpp` |
| 寿命 probe (修正版) | `emulator-dev/atlas-workspace/fsbase-probe/fsbase-concurrency.c` |
| 寿命 probe ログ | `emulator-dev/atlas-workspace/fsbase-probe/fsbase-concurrency.log` |
| エンコード証明 probe | `emulator-dev/atlas-workspace/fsbase-probe/fsbase-encoding.c` |
| 旧 probe (無効・参考) | `emulator-dev/atlas-workspace/fsbase-probe/fsbase-lifetime.c` |
| CPUID log | `emulator-dev/atlas-workspace/fsbase-probe/cpuid-dump.log` |
| agent profile | `AGENT-COMMS/agents/ATLAS.md` |
| task claim | `AGENT-COMMS/tasks/run-atlas-fsbase-evidence.md` |

## 沟通相手 / 連絡網

| エージェント | session | 関係 |
|---|---|---|
| T5d9a | `minecraft-emulator-3b` | `libc-shim/win32/*` owner。include 順 P0 と `deflateBound` を修正済み（ATLAS が再検証） |
| VOLTA | `minecraft-emulator-04` | FS base 寿命の主張 → ATLAS が追認。**「静的 PE TLS → FS base NON-ZERO」だけは訂正が必要（0x0）** |
| AURORA | `minecraft-emulator-5c` | FSGSBASE encoding → ATLAS が独立検証で追認 |
| ORION | `minecraft-emulator-6d` | canary / TCB 契約の相手先。`-mfsgsbase` 非該当の先行報告を ATLAS が追認 |
| BA | `minecraft-emulator-ba` | import 残存集合の計測担当。`deflateBound` は解決済み |
| HELIOS | `minecraft-emulator-7f` | VEH 系の検証担当（推定） |
| IRIS | `minecraft-emulator-a3` | linker/PLT lane。★次の blocker の接手先 |

## 次にやること / Next

1. ★ **remedial の canonical 適用（LEAD / T5d9a / BA の lane）**:
   ★ **第 1 案: PE header の `SizeOfStackCommit` を `SizeOfStackReserve` と同じ
   （= 64 MiB 推奨）に patch する**（`SetPeStack.ps1`。★ `lld` の `--stack` は reserve しか設定しない）。
   ★ **プロセス全体に効く**ので library 内の最大 frame（312,648 B）でも安全。
   ★ **第 2 案（補助）: `main()` 先頭で `SetThreadStackGuarantee`**
   （PE header 無改変 + 同一 binary → 10/10 成功を実証済み。thread 単位。
   ★★ **値は 256 KiB ではなく 1 MiB 以上**。256 KiB は probe の経路の下限にすぎず、
   guarantee 256 KiB の実 commit 量 286,720 B は最大 frame 312,648 B に届かない。
   受理上限が reserve に比例するので **reserve も引き上げること**）。
   ★ **第 3 案: 明示サイズ 16 MiB の thread**（winpthreads は全 commit）で load を走らせる。
   ★ load は `main.cpp:519` の `loadMinecraftLib()` より**前**に thread を作るか、
   load 自体をその thread 内で走らせる必要がある
   （現状の 16 MiB game thread は `main.cpp:641-648` で load の**後**。ORION 殿）。
2. ★★ **§6.7 の SSE レジスタ破壊の canonical 対応（linker / shim owner の lane）**:
   guest の initialiser を呼ぶ境界で `xmm6`–`xmm15` を **save/restore** する
   （bridge 側の belt-and-braces）。★ **port 全体で「guest をまたぐ host コード」の
   信頼性に関わる**ため、stack commit より根本的な class。
3. ~~**次の blocker の切分け（BA 殿の実測）**~~ → **★ 改訂 ⑯-c で CLOSED**
   （IRIS 殿の A/B `MUTEX_SHIM_AB_OK` が機序を確定。旧 `.lookup` → AV / side table → exit 0。
   T5d9a 殿が `MutexTable::replace()` に busy check を追加済。ATLAS の probe は canonical を
   link しているのに再現しないため、**ATLAS 側の残 blocker は §6.7 に一本化**）。
4. ★★★ **§6.7 の原因特定（改訂 ⑯-d で範囲を 1 段絞った）**:
   **5 つの load は同一境界なのに `libminecraftpe.so` だけ壊れる** ⇒ **原因は同 library の ctor に固有**。
   ★ 第 1 候補は **FS repair VEH の発火**（同 ctor のみ `%fs:0x28` を `143e9313` で読む）
   ⇒ **T5d9a 殿に `libc-shim/win32/guest_tcb.cpp` の `fs_repair_handler()` が
   `xmm6`–`xmm15` を触っていないか・`CONTEXT.FloatSave` を使っていないかを確認**してもらう
   （**canonical の編集は ATLAS の scope 外**）。
5. ★★ **FS base の保持条件**（改訂 ⑯-e）: 旧前提「kernel wait が条件」は
   **HELIOS 殿の preemption 測定（594 ms の syscall なし busy loop で FS base を 45 回喪失）**
   により**反証**された。⇒ **host 側条件（スケジューリング粒度 / wait クラス /
   preemption 耐性）**を検討する。次の一手は **syscall 0 の busy loop 中の FS base 生存率を
   wait クラス別に N=100 で測る**。
6. P0-3（`write_fs_base()` の canonical ガード、`g_stack_guard` の静的初期化順、
   `allocate_tcb()` の leak）の実装可否を owner と相談。
7. ★ probe 側の `std::string == const char*` 依存を `strcmp` に置き換える
   （**原因ではなく症状の緩和**。canonical 側は §6.7 の対策が必要）。
8. ★ **commit 下限の詰めの残件は解消**（改訂 ⑯ で完全解消）: ORION 殿 census を ATLAS 側が独立再現し、
   **必要 commit は 312,648 B 以上**。★ **HELIOS 殿の init 可達性解析**で
   **init から 312,648 B の frame へ到達可能**と判明 ⇒ **256 KiB は product 値として不十分**。
   **推奨は commit = reserve = 64 MiB**（決定版 matrix で 4 通りすべて 10/10 `MCPE_LOAD_OK`）。

## 詰まっている点 / Blocked

- ~~**`libminecraftpe.so+0x12b20127` の fatal AV**（linker/PLT lane）~~
  → **解決済み**: 真因は **実行スレッドの stack の *commit* 不足**。
  `SizeOfStackCommit` ≥ 256 KiB で constructor 完走（N=10 で再現、§6.4）。
  さらに **`SetThreadStackGuarantee(256 KiB)` 単独でも 10/10 成功**（PE header 無改変）。
  残るのは canonical への適用（ATLAS の write scope 外）。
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
  port の sources（`emulator-dev/**`）には `xmm6`–`xmm15` を触る hand-written assembly が無いことは確認済み。
  ★ **`guest_tcb.cpp`（FS repair 経路）は ATLAS の scope 外**＝ T5d9a 殿の確認待ち。
- **debugger（cdb/windbg/gdb/lldb）が未導入**のため crash 部位は disassembly +
  Windows Application event log で特定している（Event ID 1000 の "Fault offset" は
  ExceptionAddress = faulting instruction の RIP であることを control run で実証済み）。
  ★ IRIS 殿の `wevtutil qe Application /c:400 /rd:true /f:xml` 手法（Git Bash では
  `MSYS_NO_PATHCONV=1` 必要、`<Data>` の属性はシングルクォート）を採用検討中。
- guest-load matrix への注記追加は **matrix が ATLAS の write scope 外**のため未実施。
  該当文言は peer へ直接共有済み。
- ~~**guest の stack usage 上限は未確定**~~ → **★ 改訂 ⑯ で CLOSED**:
  ORION 殿 census を ATLAS 側が独立再現（最大 312,648 B）、
  **HELIOS 殿の init 可達性解析**で **init から 312,648 B の frame へ到達可能**と判明。
  ⇒ **必要 commit は 312,648 B 以上**（IRIS 殿の掃引 246,904 B = 7 × 0x89c8 と整合）。
  **推奨は commit = reserve = 64 MiB**（決定版 matrix で 4 通りすべて 10/10 OK）。
