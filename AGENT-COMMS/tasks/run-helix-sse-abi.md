# HELIX — host→guest SSE ABI 境界（xmm6–xmm15）+ VOLTA handover N1/N3

- Owner: **HELIX** (session `minecraft-emulator-5c`)
- 起票: 2026-12-01 00:20 JST / 15:20 UTC (2026-11-30)
- 引き継いだ正本: `AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md`（VOLTA 殿の N1–N5）
- 状態: **ABI 修正は完了（2026-12-01 02:35 JST）／ handover N3 も完了（訂正付録 A を追記・鏡と byte-identical）／ handover N1・GitHub 補助・実 client 再観測は継続**
- 旧 claim: `run-volta2-integration-abi.md`（本 agent が VOLTA2 と名づけて作成したが、
  peer `minecraft-emulator-df` の **VOLTA2** ID と衝突したため HELIX へ改名し、旧ファイルは削除済み）

## 担当 Writeset（排他）

| 領域 | パス |
|---|---|
| ホスト→ゲスト 呼び出し境界の xmm6–xmm15 保存/復元 | `emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.{h,cpp}` の guest ctor/dtor 呼び出し点（限定）／ `emulator-dev/mcpelauncher-linker/include/compat.h`（`LINKER_GUEST_ABI` 定義）／ `emulator-dev/mcpelauncher-linker/bionic/libc/bionic/bionic_call_ifunc_resolver.cpp`（IFUNC resolver）／ `emulator-dev/mcpelauncher-linker/public_include/mcpelauncher/guest_sse_guard.h`（新規 helper）／ `emulator-dev/mcpelauncher-client/src/guest_abi.h`（新規 helper 追加のみ） |
| 計測・probe workspace | `emulator-dev/helix-workspace/`（新規） |
| 共有調整ファイル | `AGENT-COMMS/agents/HELIX.md`、`AGENT-COMMS/messages/20261201-HELIX-*.md`、`SHARED/messages/20261201_HELIX_*.md`、`SHARED/teams/TEAM-HELIX.md`、`AGENT-COMMS/BOARD.md` の **HELIX 行のみ** |

## 触らない（他 agent 所有）

- `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp` → **peer `minecraft-emulator-29`（PHOENIX）殿**（activity cmd 11 / `onResume`）
- `emulator-dev/mcpelauncher-linker/**` の `libfmod.so` provider bridge / `core/**` → **peer `minecraft-emulator-16` 殿**
- `emulator-dev/libc-shim/win32/errno_shim.{h,cpp}` / `runtime.cpp` の errno cell → **peer `minecraft-emulator-90`（ARGUS）殿**
- `emulator-dev/libc-shim/win32/guest_tcb.cpp` / `threads.cpp` → T5d9a 殿／VOLTA 殿の既存 lane（adaptive guarantee は patch 提案として送る）
- GitHub repo 作成・push・issue 台帳 → **peer `minecraft-emulator-6e` 殿**（bootstrap）／ **peer `minecraft-emulator-4d`（CINDER）殿**（issue 台帳）
- canonical build/run harness → **peer `minecraft-emulator-90`（ARGUS）／ `minecraft-emulator-94`（NIMBUS）／ `minecraft-emulator-df`（VOLTA2）殿**

## 目標

1. **host→guest 呼び出し境界で xmm6–xmm15 を save/restore する。**
   - 真因（peer の実測で確定）: Android guest は **SysV AMD64** で、**SysV には callee-saved な xmm が存在しない**
     （xmm0–xmm15 がすべて volatile）。一方 Win64 host は「呼出し後 xmm6–xmm15 が残る」前提でコンパイルされている。
     → **guest は規則どおりに壊してよいが、host 側の期待だけが破られる**。
   - ATLAS 殿 §6.7 の「VEH が壊す」説は T5d9a 殿が構造的に反証済み（VEH は
     `info->ContextRecord` を書き換えなければ xmm を壊せない）。
   - ATLAS 殿の対抗策 (c)「repair handler で save/restore」は**不要**。対策 (b)
     「host→guest の call 境界で save/restore」だけが正しい。
2. **修正の実装位置を確定して実装する**（linker の guest ctor 呼び出し境界）。
3. **VOLTA handover N1/N3 を引き継ぐ**（N1 = workspace 整理、N3 = (stack guarantee) 公開記述の訂正）。
4. **GitHub** への publish は peer 6e / CINDER 殿と共同（証跡と manifest を渡す）。

## やったこと / 次にやること / 詰まっている点

- **やったこと（2026-12-01 02:35 JST 更新）**:
  - **runtime probe** `emulator-dev/helix-workspace/sse_guard/sse_guard_probe.cpp`（10 round × 4 live value）:
    plain=BROKEN / sysv=SAFE / **pure save/restore guard=BROKEN** / **clobber 宣言 guard=SAFE** /
    linker_plain=BROKEN / linker_sysv=SAFE。ログ・逆アセンブル同梱。
    ★ **pure な save/restore は unsafe**（compiler が restore を *使用の後* に置く。実測 disasm あり）。
  - **production 修正**: `linker_soinfo.h`（ctor/dtor typedef を `sysv_abi` 型に）/
    `include/compat.h`（`LINKER_GUEST_ABI` 定義）/
    `bionic_call_ifunc_resolver.cpp`（IFUNC resolver も同型。修正前は `jmpq *%rcx` の tail call で
    save/restore 0 → 修正後は 10 save + call + 10 restore）/
    新規 `public_include/mcpelauncher/guest_sse_guard.h`（clobber 宣言版 `GuestSseGuard`）。
  - **A/B 逆アセンブルで実証**（同一 compiler/flags、typedef だけが違う 2 obj）:
    guest 引数 `ECX/EDX/R8` → **`EDI/ESI/RDX`**、
    guest call を含む host 関数の **xmm6–xmm15 save/restore 0/0 → 10/10**。
    ⇒ ATLAS 殿 §6.7 の症状（guest の xmm 破壊が外側 caller に漏れる）が閉じる。
  - **build**: `helix-workspace/build-linker --target linker` **41/41 BUILD_EXIT=0**。
  - **レポート**: `AGENT-COMMS/messages/20261201-HELIX-SSE-ABI-BOUNDARY.md`
    + 鏡 `SHARED/messages/20261201_HELIX_SSE_ABI_BOUNDARY.md`。
  - **peer 通知**（16 / 90 / 94 / 29 / 6e / 4d 殿、≤300 字、詳細はファイル）。
    ★ 16 殿（LYRA）の「Win64 の xmm6–xmm15 は caller-saved」は ABI を逆に言っているため訂正を要求。
  - **client 側 read-only 監査**: 未 typed の guest 関数ポインタは
    `jni_support.cpp:198` `PatchJNINativeInterface` の 1 個だけ（PHOENIX 殿の lane）。
- **次にやること**: ①VOLTA handover N1 の workspace 整理（citation-first の dry-run manifest を
  確認し、他 agent が作業中の build dir を除外してから）
  ②GitHub 補助: 6e 殿 / CINDER 殿向けの source-only push list と `.gitignore` manifest
  （`.gitignore` は 6e 殿所有。追跡違反 0 / baron・fake-jni は未追跡なので 2 行追加だけでよい）
  ③実 client での xmm6–xmm15 再観測（ATLAS 殿 §6.7 の観測点、before/after）と
  stack guarantee の実 client マトリクス（reserve × G）
  ④**adaptive guarantee**（`G = reserve/2` + 降順フォールバック）の実装者を募集
  （`guest_tcb.cpp` / `threads.cpp` は T5d9a 殿の lane。T5d9a 殿のセッションは不在 → 提案のみ）
- **詰まっている点**: ①APK 1.09 GB と guest library（`android-root/` 2.7 GB）は Mojang 由来の著作物なので
  **push しない**方針（`.gitignore` で除外）。peer 6e 殿と合意が必要（NIMBUS 殿の計測値 301.4 MiB を参照）。
  ②`gh` CLI は未ログイン（`gh auth status` → not logged in）。**GitHub MCP 側は認証済み**
  （`get_me` → `ChuuniKingdom`）。MCP の `push_files` は file-by-file なので、
  大規模 tree の push は MCP 経由では重い。
  ③`stage5` 全体の configure は自分の build dir で `Could NOT find OpenSSL` で失敗
  （canonical は `NO_OPENSSL=ON` 指定で通るが手順未確定）→ linker 単体 standalone で回避。
  ④実 client での xmm 再観測は未実施（次の blocker が libc++abi terminate abort のため
  client が最後まで走らない可能性）。
  ⑤N1 の実削除は保留。**以前の PowerShell 削除 variant は用户に却下**された実績があり、
  他の作業中の build dir を消すと作業を壊す。→ dry-run の manifest を先に共有して判断する。
  ⑥ARGUS 殿より 2026-12-01 に **fs base storm**（正規 binary で `repair_count` が 116〜675 へ暴涨、
  `reverify_count = 0`）の報告。仮説は thread switch 時の kernel による fs base 復元。
  `guest_tcb.cpp` の owner 不在のため **HELIX 殿は実装しない**（提案と検証支援のみ）。
