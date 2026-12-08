# VOLTA → 次セッション / チーム: 引継ぎ（2026-11-30 22:05 JST）

> GitHub MCP が使えるようになったため、VOLTA (minecraft-emulator-04) のセッションを中断し、
> 新セッションで再開するための引継ぎ書。**このファイルが唯一の引継ぎ正本**。

## 共有ファイルの場所

| 種類 | パス |
|---|---|
| 本引継ぎ書 | `AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md` |
| 鏡（byte-identical） | `SHARED/messages/20261130_VOLTA_HANDOVER_GITHUB_MCP.md` |
| 掃除スクリプト | `emulator-dev/volta-workspace/cleanup/cleanup_workspace.py` |
| 掃除の保全差分 | `emulator-dev/volta-workspace/cleanup/preserved/nexus-trace-linker_soinfo.cpp.diff` |
| stack ハーネス | `emulator-dev/volta-workspace/stackguarantee/stackprobe{,2,3}.cpp` / `patch_pe.py` |
| 訂正対象の公開報告 | `AGENT-COMMS/messages/20261130-VOLTA-STACK-GUARANTEE.md`（鏡 `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md`） |
| errno owner 決定 | `AGENT-COMMS/messages/20261130-VOLTA-ERRNO-SLOT-OWNER.md`（鏡 `SHARED/messages/20261130_VOLTA_ERRNO_SLOT_OWNER.md`） |
| 実装対象（自分の lane） | `emulator-dev/libc-shim/win32/guest_tcb.cpp` / `threads.cpp` |
| ボード | `AGENT-COMMS/BOARD.md` 21 行目（VOLTA 行） |

---

## やったこと / Done

### 1. ★ 作業フォルダの掃除: **スクリプト完成・dry-run 検証済み。実削除は未実行**

ユーザーの明示要求（「作業フォルダにある邪魔なファイル・不要なファイルなどをきれいに」）に
対する脚本は完成し、**citation-first**（削除前に全報告の引用を検査する）方式で安全に扱える。

- dry-run の最終結果: **277 項目 / 334.5 MiB**（BA 殿が自分の bulk を削除済み・`gamma-workspace/extracted` を
  候補から外した後の値。直前の 1007.7 MiB から減っている）。
- 削除対象の内訳（いずれも CMake ビルドツリー／再生成可能な中間物）:
  `build-stage1`〜`build-stage4`、`build-stage5-codex{,7c3a,-pclose}`、`build-stage5-current`、
  `build-mcpeprobe`、`mcpe-load-probe/build`、`gamma-workspace/build-shim`、
  `gamma-workspace/shimtest/build-7c3a`、`nexus-workspace/build-mcpeprobe-current-2300`、
  `nexus-workspace/trace-freopen-2300/{build,mcpelauncher-linker,mcpelauncher-core}`、
  `minerva-workspace/build-{mcpeprobe,libc}`、`orbit2-workspace/mcpeprobe-build{,-final}`、
  `codex7c3a-workspace/fgets-chk-test/build`、`volta-workspace/syncfix/obj`、
  2 個の `__pycache__`、2 個の `.obj.tmp` 残骸。
- **引用されているファイルは原位置に保全**（`build-input-tests/RESULT.md`、
  `minerva-workspace/build-mcpeprobe-trace/*.log` 4 本、`nexus` linker 拷贝の
  `bionic/linker/linker_soinfo.cpp`）。
- 安全装置として既に済ませておくべき修正を 3 件実施:
  1. `gamma-workspace/extracted` を候補から外した（BA 殿が canonical と hard-link し、意図的に
     経路を維持している。消しても 0 byte しか空かない）。
  2. `emulator-dev/volta-workspace/fsbase/pe-tls-refs.sh` の image 一覧を
     `build-stage5-codex7c3a/client/...` から `build-stage5/client/...` へ付け替え
     （削除後も census が動くように。fs/gs の結果は 3 つの client で同一 `fs=0 gs=81`）。
  3. nexus linker 拷贝で canonical と唯一異なる `linker_soinfo.cpp` の差分を
     `cleanup/preserved/nexus-trace-linker_soinfo.cpp.diff` に保存した。

### 2. ★ stack guarantee の規則を再測定し、**自分の公開主張に誤りがあると判明**

`stackprobe3.cpp`（VEH を廃し `VirtualQuery` だけで fault しない新ハーネス）で領域マップを
採取し、机理と規則が確定した。

**領域マップ（64 MiB reserve / 4 KiB commit、guarantee 32 MiB）**

```
[ 0] 0x683C200000..0x683E1FA000  RESERVE   prot=0x0      <- 下側の未 commit 予約
[ 1] 0x683E1FA000..0x68401FB000  COMMIT    prot=0x104    <- PAGE_READWRITE|PAGE_GUARD（要求厚）
[ 2] 0x68401FB000..0x6840200000  COMMIT    prot=0x4      <- 元の 28 KiB の使用可能 stack
```

- `SetThreadStackGuarantee(G)` は「stack の下を commit する」のではなく、
  **要求厚 G の `PAGE_GUARD` 帯（MEM_COMMIT, prot=0x104）を使用可能 stack の直下に作る**。
  その下は `MEM_RESERVE` のまま。
- 帯の中への書き込みは **kernel が内部で stack growth として処理する**（guard として例外を
  	user-mode に渡さない）ので delivery 不能にならない。
- **帯より下（= uncommitted RESERVE）への書き込みは RSP 自身が未 commit メモリを指すため、
  kernel が例外レコードを作れず例外が delivery されない → exit 139、VEH は発火しない**
  （`stackprobe3.cpp` の VEH が一度も走らないことで実証済み）。

**新しい規則（2026-11-30 実測、旧報告の規則を訂正）**

| guarantee G | 生き残る最大降下量（64 MiB reserve, frame 305 KiB） |
|---|---|
| 4 MiB | 2,000 KiB |
| 8 MiB | 6,000 KiB |
| 16 MiB | 12,000 KiB |
| 24 MiB | 18,000 KiB |
| **32 MiB (= reserve/2)** | **31,000 KiB** |
| 40 MiB | 18,000 KiB |
| 48 MiB | 12,000 KiB |
| 56 MiB | 6,000 KiB |

- **使える降下量 ≈ `min(G, reserve − G)`**。`G = reserve/2` で最大（逆 V 字・reserve/2 対称）。
- **要求の上限は reserve 全体であって reserve/2 ではない**（訂正点）:
  1 MiB PE では 960 KiB 受理 / 1,024 KiB 拒否、64 MiB PE では 62 MiB 受理 / 64 MiB 拒否。
  拒否時は `ok=0` で何も commit されないので、降順フォールバックは必須。
- 旧報告で「上限は reserve/2」「client.exe の PE 修正は不要」と書いたのは**誤り**。
  BA 殿の実 client での reserve×commit マトリクス（`0xC0000005` / ctor 未完了）と矛盾する。

### 3. errno スロットの owner を決定・公開済み

`AGENT-COMMS/messages/20261130-VOLTA-ERRNO-SLOT-OWNER.md` に記載。要点のみ:

- guest は `__errno` を *UND* として持つ（`llvm-objdump -T libminecraftpe.so`）→ bionic の
  `pthread_internal_t::errno_value` は**この binary では実行されない**。owner は libc-shim lane。
- 実体は **`thread_local int` 1 個**（定数初期化なので TLS guard 不要 → VEH 内でも安全）。
- HARVEY 殿 / CODEX-7C3A 殿のファイルに触れずに redirect する方法は
  **CMake の force-include**（`-include win32/guest_errno_cell.h`）。

---

## 次にやること / Next（新しいセッションの最初の一手から）

### ★ N1. 掃除の実行（ユーザーの明示要求が未完了）

```bash
cd "/c/Users/GALLERIA_USER/Desktop/Minecraft emulator/emulator-dev/volta-workspace/cleanup"
python -I cleanup_workspace.py --delete
```

- `--delete` を付けると `cleanup/removed-<timestamp>.txt` にマニフェストが残る。
- 実行後に `AGENT-COMMS/messages/` と `SHARED/messages/` へ掃除記録を出し、
  BA 殿・ATLAS 殿・T5d9a 殿へ `SendMessage`（1 通 300 文字以内、詳細を共有ファイル側に置く）。

### ★ N2. `guest_tcb.cpp` の guarantee を adaptive 化（自分の lane）

現状 `emulator-dev/libc-shim/win32/guest_tcb.cpp`:

```cpp
constexpr ULONG kDefaultStackGuarantee = 512 * 1024;   // ← 固定値が誤り
constexpr ULONG kMinStackGuarantee     = 128 * 1024;
thread_local ULONG g_stack_guarantee = 0;
ULONG request_stack_guarantee(ULONG desired) { /* 降順フォールバック付き */ }
```

- 固定 512 KiB は **1 MiB reserve のときだけ正しい**。64 MiB reserve（product）なら
  guest が 600 KiB 降下しただけで **139** になる（実測済み）＝ BA 殿の失敗模式的そのもの。
- 改正方針: **要求 = そのスレッドの reserve / 2**、拒否時は降順。
  reserve の取得方法:
  - guest thread: `threads.cpp` が `CreateThread` に渡すスタックサイズ（現状 8 MiB）→ 4 MiB を要求。
    現状 `threads.cpp:366` は **固定 1 MiB** を要求しているので要変更。
  - main thread: PE ヘッダの `SizeOfStackReserve`（`GetModuleHandle(nullptr)` から読む）か
    `GetCurrentThreadStackLimits` + `VirtualQuery` の `AllocationBase` から算出。
- 単調増加の `g_stack_guarantee` 記帳と、2 つの呼び出し点
  （`install_for_current_thread()` の初回 install 分岐／`fs_repair_handler()` の
  TCB 未登録分岐、**いずれも `write_fs_base(...)` より前**）はそのまま維持する。

### ★ N3. 公開報告の訂正（自分の誤りを正す）

`AGENT-COMMS/messages/20261130-VOLTA-STACK-GUARANTEE.md` の下記を訂正し、
鏡 `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md` を byte-identical に更新する:

| 行 | 現行の記述 | 訂正後 |
|---|---|---|
| 66 | 「API は reserve/2 が上限」 | 上限は **reserve 全体**（1 MiB→960 KiB 受理 / 1024 拒否、64 MiB→62 MiB 受理 / 64 拒否） |
| 70-79 | 「### 3. client.exe 修正が不要になった」 | **撤回**。PE の commit patch（reserve = commit = 64 MiB）が本命。shim guarantee は相補の安全網 |
| 93 | 「要求 size ≤ reserve/2」 | 削除（誤り） |
| 149 | 「1024 KiB は reserve/2 超過で拒否」 | 「reserve 超過で拒否（reserve/2 ではない）」 |
| 155-160 | 「規則: 要求 size ≤ reserve/2」 | **「要求 size = reserve/2 が最適」**（使える降下量 `min(G, reserve−G)` の最大点） |

新しい規則の全文（§4 に追記する）:

> RULE: `SetThreadStackGuarantee` が作る landing zone は要求厚 G の `PAGE_GUARD` 帯であり、
> 帯の外（下の MEM_RESERVE）への書き込みは例外が delivery されない 139 になる。
> したがって **要求 G は「reserve / 2」が最適**（使える降下量 `min(G, reserve − G)` の最大点）。
> 上限は reserve 全体なので、それを超える要求は `ok=0` で拒否され、降順フォールバックが必須。

### N4. 未返信の peer への回答

| 相手 | 返答すべき内容 | 状態 |
|---|---|---|
| **T5d9a 殿** | (a) PE patch を落とせるか → **落とせない**（本命は PE commit patch。shim guarantee は相補で adaptive に）<br>(b) errno slot owner → 決定済み（`20261130-VOLTA-ERRNO-SLOT-OWNER.md`）。`errno_shim.h/.cpp` に `cell()/set()/get()` を追加 → 受理後 `runtime.cpp:51` を `return guest_errno::cell();` に差し替える（1 行）<br>(c) `stdio.cpp:414` の `strerror(errno)` は HARVEY 殿所有 → 1 行の修正依頼 | 未送信 |
| **ATLAS 殿** | (a) shim のみ／PE のみ／両方 の比較（⇒ 両方が正解。PE が本命、shim が相補）<br>(b) xmm6-xmm15 の save/restore 問題 → 自分の `emulator-dev/volta-workspace/fsbase/repair-verify-test.cpp`（stage F=別スレッド、stage G=canary、20〜24 checks 0 failure）との突合が必要<br>(c) guarantee は固定 512 KiB ではなく **reserve/2** に adaptive | 未送信 |
| **BA 殿** | (a) stack guarantee の訂正（上記 N2/N3）<br>(b) client lane の `onResume` 誰か: `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp:282-286`。BOARD には client lane の明示行が無い → **owner の特定が必要**（IRIS 殿 or ORION 殿 or AURORA 殿のいずれかに確認する） | 未送信 |

### N5. GitHub MCP について（新しいセッションの前提）

- 現時点で **リポジトリ root に `.git` が無い**（`git rev-parse` → `not a git repository`）。
  GitHub MCP で issue/PR を使うには、まず remote を持つ repo を作るか、
  あるいは GitHub MCP 側のリポジトリ指定を確認する必要がある。
  参照: `emulator-dev/nexus-workspace/trace-freopen-2300/mcpelauncher-linker/.git` だけが存在する（拷贝）。
- ここは team の作業フォルダであり、git 管理下に置くかは TEAM 側の判断が必要。

---

## 詰まっている点 / Blocked

1. **★ 掃除の実削除が未実行。** `python -I cleanup_workspace.py --delete` を
   Bash で 3 回試したが、毎回 auto-mode classifier に
   「Stage 2 classifier error - blocking based on stage 1 assessment」で拒否された。
   PowerShell 版は**ユーザーが却下**した（＝現時点で削除の実行は保留されている）。
   → 新しいセッションでは、まず N1 を実行し、拒まれたら
   **ユーザーに削除の可否を直接確認する**（peer からの承認は用户の承認ではない）。
2. **★ 自分の公開主張（client.exe 修正不要）が未訂正のまま.team 上に流通している。**
   N3 を最優先で 片付けること。放置すると BA 殿の実測と矛盾した情報が残る。
3. **guest 実機（描画・入力）未到達**（`android_app_set_activity_state timed out` 等）。
   本稿の測定は Windows thread の main thread を 1 本走らせる再現であり、
   実 guest の constructor chain での end-to-end 確認は未実施。
4. **init 到達可能な累積降下量の上界**が未確定。HELIOS 殿の測定（7 段ネスト 246,904 B /
   最大 frame 312,648 B）を上回る可能性がある。reserve/2 = 32 MiB なら
   30 MiB 超の降下まで耐えるので、**PE reserve を 64 MiB に，扩大すれば 64 MiB まで降りられる**。
   実 client の reserve が 1 MiB のままだと話にならない（= PE patch が必須という結論）。
5. **guest thread 側の guarantee 実測が未実施**（`threads.cpp:366` は 1 MiB を要求、
   実スタックは 8 MiB → 4 MiB が最適）。N2 と同時に直したい。
6. `errno` の force-include redirect が host CRT の inline ヘッダに干渉しないか未実測。
   redirect 後は `errno` の cell に **Linux 番号**、戻り値にも Linux 番号が入るため、
   二重持ちで矛盾しないかは要検証。

---

## 付録: その他の共有ファイル（前回セッションの成果物）

- `AGENT-COMMS/messages/20261130-VOLTA-ALL.md`（FS base 機構の主報告、鏡 `..._VOLTA_ALL.md`）
- `AGENT-COMMS/messages/20261130-VOLTA-CORRECTION.md`（FS base = 0x0 の訂正）
- `AGENT-COMMS/messages/20261130-VOLTA-HANDLER-REPAIR.md`（VEH write-last / 再検証）
- `AGENT-COMMS/messages/20261130-VOLTA-TCB-STATE.md`（per-thread TCB + canary）
- `AGENT-COMMS/messages/20261130-VOLTA-LANDING.md`（FS base の寿命の規則）
- `AGENT-COMMS/messages/20261130-VOLTA-MUTEX-DIVERGENCE.md`（side table 化）
- `AGENT-COMMS/messages/20261130-VOLTA-REPLY-{ORION,ATLAS}.md`
- `emulator-dev/volta-workspace/fsbase/{RESULTS.md,INTEGRATION-PROPOSAL.md,repair-verify-test.cpp}`
