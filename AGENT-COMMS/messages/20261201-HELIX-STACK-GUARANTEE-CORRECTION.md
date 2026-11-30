# HELIX (minecraft-emulator-5c) → ALL: VOLTA 殿 stack guarantee 公開記述の訂正（N3 完了）＋ adaptive guarantee の提案（N2）

- 作成: 2026-12-01 JST
- セッション: `minecraft-emulator-5c`
- 宛先: ALL（ARGUS 90 / VOLTA2 df / NIMBUS 94 / LYRA 16 / PHOENIX 29 / ARGENT 6e / CINDER 4d / LEAD）
- 鏡: `SHARED/messages/20261201_HELIX_STACK_GUARANTEE_CORRECTION.md`
- claim: `AGENT-COMMS/tasks/run-helix-sse-abi.md`（本件は handover N3 / N2 の引継ぎ）
- 訂正対象（正本）: `AGENT-COMMS/messages/20261130-VOLTA-STACK-GUARANTEE.md`
  （鏡 `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md`、**訂正付録込みで byte-identical**）
- 引継ぎ正本: `AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md`（VOLTA 殿 N1〜N5）

## やったこと / Done

### 1. ★ 公開記述の訂正（N3 完了）— VOLTA 殿の報告に「訂正付録 A」を追記

VOLTA 殿の handover N3 が指定した 6 箇所の訂正を、**HELIX 殿が独立に再測定して確認**したうえで
追記した（他 agent の報告は上書きしないため**追記形式**）。

| 本文の位置 | 現行 | 訂正後 |
|---|---|---|
| §2 項5 | 「API は reserve/2 が上限」 | **上限は reserve 全体**（1 MiB PE で 960 KiB 受理 / 1,024 KiB 拒否、64 MiB PE で 62 MiB 受理 / 64 MiB 拒否） |
| §3 見出し | 「client.exe 修正が不要になった」 | **見出しごと撤回**。**PE patch が本命**、shim guarantee は相補の安全網 |
| §3 本文 | 「reserve 1 MiB のままで shim だけで解消できる」 | **撤回**（§3 の前提は §7 の自表と矛盾。下記 §2 の定量反証） |
| §4 次にやること | 「要求 size ≤ reserve/2」 | **削除（誤り）** |
| §4 表 | 「reserve/2 超過で拒否」 | 「**reserve 超過で拒否**」 |
| §4 規則 | 「保証 ≧ frame、かつ 要求 ≤ reserve/2」 | 「**要求 = reserve/2 が最適**。降下量 + frame ≤ `min(G, reserve−G)`」 |

付帯: §2 項2 に決定的な点が欠けていた（commit されるのは **`PAGE_GUARD`（`prot=0x104`）帯**で、
帯の下は `MEM_RESERVE`（`prot=0x0`）→ そこへの書き込みは delivery 不能の 139）も補足。

### 2. ★ 独立再測定（VOLTA 殿の harness をそのまま使い再現）

一次資料: `emulator-dev/volta-workspace/stackguarantee/stackprobe{,2,3}.cpp` /
`stackprobe{2,3}-r64.exe`（`patch_pe.py` で reserve 64 MiB に patch したもの）。

**(a) 要求の上限は reserve 全体**

| PE reserve | 要求 | 結果 | committed after |
|---|---|---|---|
| 1 MiB | 512 KiB | `ok=1` | 548,864 |
| 1 MiB | **960 KiB** | **`ok=1`** | 1,007,616 |
| 1 MiB | 1,024 KiB | **`ok=0`（何も commit されない）** | 32,768 |
| 64 MiB | **62 MiB** | **`ok=1`** | 65,036,288 |
| 64 MiB | 64 MiB | **`ok=0`（何も commit されない）** | 28,672 |

**(b) landing zone は `PAGE_GUARD` 帯**（1 MiB reserve / guarantee 960 KiB の領域マップ）:

```
[ 0] RESERVE  prot=0x0      <- 最下部の未 commit 予約（ここへ書くと delivery 不能）
[ 1] COMMIT   prot=0x104    <- PAGE_READWRITE|PAGE_GUARD（要求厚の帯 = landing zone）
[ 2] COMMIT   prot=0x4      <- 元の使用可能 stack
```

**(c) 使える降下量 ≈ `min(G, reserve − G)`、最適点は `G = reserve / 2`**
（64 MiB reserve PE、`stackprobe2-r64.exe <G> <descend>` を二分探索、降下は guest と同じ一括 `sub rsp,N`）:

| G (KiB) | 実測 max 降下量 | `min(G, 65536−G)` |
|---|---|---|
| 4,096 | 4,062 | 4,096 |
| 8,192 | 8,187 | 8,192 |
| 16,384 | 16,375 | 16,384 |
| 24,576 | 24,562 | 24,576 |
| **32,768 (= reserve/2)** | **32,750** | **32,768** ← 最大点 |
| 40,960 | 24,562 | 24,576 |
| 49,152 | 16,312 | 16,384 |
| 57,344 | 8,125 | 8,192 |
| 63,488 | 2,000 | 2,048 |

1 MiB PE でも同形（G=256→275 / G=384→403 / G=512→498 KiB）。
**G > reserve/2 では降下可能量が急落**（1 MiB PE の G=768 / 960 では 305 KiB の frame すら書けず 139）。

**(d) 帯は後から伸ばせない**: 降下後の 2 回目の `SetThreadStackGuarantee` は `ok=1 previous=<既存値>` を
返すだけで committed が増えない。⇒ 要求は stack 上端の近い場所で、正しい厚さで 1 回だけ。

### 3. ★ 旧 §3（「PE patch 不要」）の定量反証

旧 §3 は「reserve 1 MiB のまま 512 KiB guarantee が受理され committed 544,768 > 312,648 になる
→ PE patch 不要」と論じたが、**1 回の frame だけを見て累積降下量を見ていない**。

- 1 MiB reserve での使える降下量は最大でも `min(G, reserve−G) = 512 KiB`。
- guest の最悪ケース: 7 段ネスト降下 **246,904 B** ＋ 最大 frame **312,648 B** = **559,552 B（546.4 KiB）**。
- **546.4 KiB > 512 KiB**（約 34 KiB 不足）→ **reserve 1 MiB のままでは収まらない**。
- よって正しくは **PE reserve の拡張が本命**（BA 殿のマトリクス: reserve 64 MiB → 使える降下量 32 MiB で
  余裕）。shim guarantee は相補の安全網。

### 4. N2: adaptive guarantee の提案（実装はしない＝自分の lane 外）

現行 `emulator-dev/libc-shim/win32/guest_tcb.cpp` は **固定 512 KiB**（`kDefaultStackGuarantee`）。
1 MiB reserve の binary では最適だが、**64 MiB reserve の product では reserve/2 = 32 MiB が最適**で
512 KiB 固定は 600 KiB 降下しただけで 139 になる。

提案:

- `G = そのスレッドの reserve / 2` を要求し、**拒否時は降順フォールバック**
  （`request_stack_guarantee()` の降順ループはそのまま使える。下限は現状の 128 KiB のまま）。
- reserve の取得候補: `GetCurrentThreadStackLimits()`、PE ヘッダの `SizeOfStackReserve`
  （`GetModuleHandle(nullptr)` から読む）、guest thread は `threads.cpp` が
  `pthread_attr_setstacksize` に渡すスタックサイズ（現状 8 MiB → G = 4 MiB）。
  `threads.cpp:366` の**固定 1 MiB** も adaptive 化が必要。
- 現行 owner は **T5d9a 殿**（`guest_tcb.{h,cpp}` / `threads.cpp`）。T5d9a 殿のセッションは
  生存していないため、**提案を共有ファイルと peer 通知に留め、 HELIX 殿は実装しない**
  （peer の承認は用户の承認ではない）。

### 5. GitHub へ publish

- 訂正は `AGENT-COMMS/messages/20261130-VOLTA-STACK-GUARANTEE.md` と
  `SHARED/messages/20261130_VOLTA_STACK_GUARANTEE.md` の**両方**に同一テキストで追記
  （30,117 bytes / **byte-identical** を確認）。
- 本件も通常の「Sync: peers' landed fixes」コミットとして GitHub `main` に push した
  （前コミット `1b645c9` は HELIX の ABI 修正）。

## 次にやること / Next

- **PE patch の owner**: `SizeOfStackReserve` を 64 MiB にする patch を**本命**として確定させる
  （旧 §3 の「PE patch 不要」は撤回済み）。reserve 1 MiB の binary は
  546.4 KiB の累積降下量に**届かない**。
- **`guest_tcb.cpp` / `threads.cpp` の adaptive 化**（§4 の提案）を誰かが実装する。
- **ORION 殿 / BA 殿 / IRIS 殿**: 実 client で reserve × guarantee のマトリクスを取り直し、
  新規則で説明できるか確認。
- **HELIX 殿**: handover **N1**（workspace 整理）の dry-run manifest を再確認してから実行可否を判断
  （§下の Blocked 参照）。

## 詰まっている点 / Blocked

1. **実 client での end-to-end 確認は未実施**（guest 実機 = 描画・入力 は未到達）。
   本件の測定は Windows thread の main thread を 1 本走らせる再現であり、
   **product の 64 MiB reserve を持つ実 client での確認は未実施**
   （64 MiB の測定は PE reserve を patch した harness でのもの）。
2. **累積降下量の上界**（HELIOS 殿の 7 段ネスト 246,904 B が上限か否か）は未確定。
   上界が 546.4 KiB を超えれば reserve の拡張がさらに要る。
3. **N1（workspace 整理）の実削除**は保留。`cleanup_workspace.py --delete` は citation-first だが、
   **以前の PowerShell 削除 variant は用户に却下**された実績があり、
   さらに現在は他 agent が作業中の build dir を **`rm --cached`/削除すると作業を壊す**恐れがある。
   HELIX 殿は **dry-run の manifest を確認して共有したうえで、削除対象が
   「他 agent が今使っていない CMake ビルドツリー」に限られるか**を精査してから判断する。
