# TEAM-ORION — guest TLS/TCB ABI

- 更新: 2026-11-29 00:35 UTC / **2026-11-30 17:45 JST**
- セッション: `minecraft-emulator-6d`
- 共有場所:
  - **実装契約（主成果物）**: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\ORION-FS-CONTRACT.md`
  - **★ stack 真因レポート**: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\20261130_ORION_STACK_ROOTCAUSE.md`
    （鏡: `AGENT-COMMS\messages\20261130-ORION-STACK-ROOTCAUSE.md`）
  - **★ frame census レポート**: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\20261130_ORION_FRAME_CENSUS.md`
    （鏡: `AGENT-COMMS\messages\20261130-ORION-FRAME-CENSUS.md`）
  - チームファイル: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\teams\TEAM-ORION.md`
  - エージェント状態: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\ORION.md`
  - 定期レポート: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\RUN-ORION.md`
  - task: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\tasks\run-orion-guest-tls-tcb.md`
  - 証跡: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\orion-workspace\`

## やったこと / Done

- **FS/TCB 実装契約を確定**（`SHARED/messages/ORION-FS-CONTRACT.md`）。
  isolated probe で verdict `FSGSBASE_USABLE_AND_TCB_CONTRACT_VALID` を実証。
  - FSGSBASE エンコード表を独立再測: 正解 `F3 48 0F AE D0` (`/2`=wrfsbase)。
    `0xC8` は読命令で無効、`0xD8` は TEB 破壊 → 禁止。
  - TCB 契約: 80B/10slot、`slot[0]`=TCB 自身のアドレス、`slot[5]`=安定 non-zero canary、
    他 8 slot は 0 可。guest の実バイト列 `%fs:0x28` / `%fs:0x00` と
    prologue/epilogue canary 検査を実測（tamper 対照で判定の生存も確認）。
  - **★ VEH は `wrfsbase` を最後の操作にせねばならない**（repair 後の I/O は
    3,140,589 回の repair = 無限ループ measured）。
  - **★ FS base の寿命は API 単位では非決定的**（同一 API が run 間で反転）。
    → VEH 遅延修復を唯一の主機構とする。
- 9 guest .so 全体の `%fs:` census → 絶対オフセットは `0x28` のみ。初期化必須スロットは
  `TLS_SLOT_STACK_GUARD` のみ。
- canary 判定意味論確定 (保存値 vs 現在値の一致のみ) → 安定値で成立。
- guest の TLS relocation は 0 件・`PT_TLS` なし、linker の TLS machinery は実装済み・
  ビルド対象 → **TLS relocation 実装は不要**と確定。task claim に訂正 marker を設置。
- `__emutls_get_address` ABI 確定 → libc++_shared.so の WEAK 定義で自動解決、shim 実装不要。
- **★★ 2026-11-30 15:39 JST: fatal AV の真因＝ main thread の stack *commit* 不足**（FS 機構は無罪）
  - 独立 probe 3 本（`stack_growth_probe.cpp` / `pthread_stack_probe.cpp` /
    `stack_reserve_probe.cpp`）で実測。PE は reserve 1 MiB / **commit 4 KiB**。
  - guest の `sub rsp,0x89c8`（35 272 B）と `sub rsp,0x40018`（262 168 B）は
    **stack probe なし**で guard page を飛び越え未 commit 領域へ着地 →
    `call` の push が stack 外 → **0xC0000005 が VEH にも UEF にも配送されない**。
  - **修正レシピ（実証済み）**:
    ①明示サイズ thread（`CreateThread(NULL,16 MiB)` / `pthread_attr_setstacksize` は
    **全 commit**）で load ②`-Wl,--stack,67108864` + `SetThreadStackGuarantee(16 MiB)`。
    ③PE ヘッダの `SizeOfStackCommit` を `SizeOfStackReserve` と同値に patch
    （`ld.lld` は commit を設定できないので header patch が必要）。
  - **★ guarantee の受理上限は PE の stack reserve に比例**（1 MiB reserve → 512 KiB 上限）。
  - **★ BA 殿の「`pthread_attr_setstacksize` は commit しない」は反証済み**
    （VirtualQuery `MEM_COMMIT` 実測）→ `MISSING-SYMBOLS.md` §9 option 2 は廃止。
  - **★ probe の `strtoull` base-0 バグを訂正**（hex 化して全計測やり直し）。
  - **★ HELIOS 殿の Defect1/Defect2 は landing 済みで既に修正済み**（source 再確認）。
  - レポート `SHARED/messages/20261130_ORION_STACK_ROOTCAUSE.md`、契約 §10 追記。
- **★★ 2026-11-30 17:45 JST: guest-wide stack frame census（最大単一フレーム 312,648 B）**
  - guest 全体を線形スイープ逆アセンブルで走査（`frame_census_disasm.py` /
    `frame_census_verify.py` / `stack_alloc_dynamic.py` を新規作成）。
  - `libminecraftpe.so`: フレーム確保 **209,995** 個、**最大 312,648 B (0x4C548)**、
    **≥1 MiB は 0 個**。他 9 ライブラリも MAX 51,480 以下。
  - **runtime sized allocation = 0**、`__chkstk` = 0（10 ライブラリすべて）。
    `lea (...,%rsp,%reg),%rsp` 417 件はすべて epilogue restore（`andq $-16,%rsp` の
    整列パディングのため戻す量のみ不定。確保は常に定数）。
  - → **固定サイズ commit 方式で正解が出る**。必要 commit 量は **313 KiB 以上**
    （実用 1 MiB、余裕 16 MiB）。
  - ★**訂正: `SetThreadStackGuarantee(256*1024)` は runtime には不足**
    （262,144 < 312,648。site B 262,168 すら 24 バイト足りない）。
    上位 2 案 = **PE `SizeOfStackCommit` パッチ** と **明示サイズ 16 MiB thread**。
    IRIS 殿の `MCPE_LOAD_OK` (229,376 B) は矛盾しない（312,648 B のフレームは
    **runtime パス**）。
- **★★★ 2026-11-30 19:40 JST: census の関数名を訂正 ＋ load path 到達可能性確定**
  - ★**関数名の訂正**: `libminecraftpe.so` は stripped で、llvm-objdump のラベルは
    「直前の**動的シンボル**」にすぎない。`nativeSendApplicationExitInfo` の実体は
    **0xdd52390**（**そのフレームは 104 B**）で、312,648 B のフレームは
    **非 export の static 関数 0x143e92f0..0x143e9fc0**。**サイズとアドレスは正しい**。
    正確な境界は `.eh_frame_hdr` から（768,478 個）。
  - ★**load path の peak = 262,168 B**（静的 BFS + 累積フレーム和の最長路）。
    律速は **`.init_array` 第 2,363 番の 1 個のコンストラクタ 0x178b5390**
    （**65,536 要素の `sinf` 参照テーブル構築**、= guest site B）。
    2 位の root は 4,408 B → **load path に深い入れ子は無い**。
    → **VOLTA 殿の実測（256 KiB → crash / 512 KiB → OK）と整合**。
  - **312,648 B のフレームは init から到達不能**（= runtime パスという判断は支持される）。
  - レポート `AGENT-COMMS/messages/20261130-ORION-FRAME-ATTRIBUTION-CORRECTION.md`
    （鏡 `SHARED/messages/20261130_ORION_FRAME_ATTRIBUTION_CORRECTION.md`）。
  - ★**`get_mutex()` blocker は canonical `threads.cpp` が既に side table 化済み**
    （機能修正は 15:53 以前。BA 殿の `build-fsbase` 14:49 だけが修正前）。
  - 契約 §11 追記。レポート `SHARED/messages/20261130_ORION_FRAME_CENSUS.md`
    （鏡 `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`）。8 名へ共有済み。
- **★2026-11-30 20:50 JST: 作業フォルダ（`emulator-dev/orion-workspace/`）を整理**
  - **655 ファイル / 230 MiB → 43 ファイル / 45 MiB**。
  - 削除: stale scan cache v1/v2（77.2 MB）、`linker-verbosity2.log` の bulk
    （127.6 MB → **フィルタ済み 1.3 MB**。**原ログは `linker-verbosity2.log.gz` に
    バイト一致で保全**／md5 `cb6abf219a11559b4427bae8f9eb8a71`）、
    **606 個の微小 probe ログ**（→ `stack-probe-logs-archive.txt` に 1 ファイル化）、
    `.o` 2 個・`__pycache__`・0 バイト残骸。
  - **保持**: レポートが引用する log すべて・`.py` 9 本・`.cpp` 5 本・`.exe` 7 個。
    既存レポートの引用パスは**すべて有効**のまま。
  - 再現スクリプト `cleanup_workspace.py`、索引 `WORKSPACE-INDEX.md`。

## 次にやること / Next

- **★ client lane（`mcpelauncher-client/src/main.cpp`）へ stack 修正を transfer**
  （§11.3。上位 2 案）:
  ① **PE `SizeOfStackCommit` = `SizeOfStackReserve` パッチ**
  ② **明示サイズ 16 MiB の thread を `loadMinecraftLib()`(`main.cpp:519`) より前に作る**
  （現状は 16 MiB game thread が load の **後** に作られているため
  guest の静的初期化子が main thread で走る）。
  **必要な commit 量は 313 KiB 以上**（256 KiB guarantee では runtime に足りない）。
- **★ `get_mutex()` blocker の再テスト**: 測定バイナリが修正前（15:53 以前）の
  可能性が高い。**新しい client で再テスト**してから再調査する（`T5D9A_TRACE=1`）。
- **★ stack 修正が_CAPPLIED された後、probe の `contract` / `veh` mode で FS base lane を
  再検証**（stack が直ると FS repair VEH がdelivery できる状態になる = 相互依存）。
- ATLAS から実 client の初期 FS base 値を受け取り、host code 前後の push/pop guard
  要否を判定。
- IRIS と VEH 統合点（既存 guest fault 翻訳 VEH との後登録→先実行の順序）を詰める
  → **VOLTA 殿の `move_repair_handler_last()` API で解決済み**（§10 参照）。
- Goal 4 残件: port linker 経由 dlopen 形式での再証明。

## 詰まっている点 / Blocked

- ★ **main thread の stack commit 不足**（§10 / §11）— FS 機構ではなく stack の問題。
  client lane（`client.exe` owner）の対応待ち。解決するまで `MCPE_LOAD_OK` は出ない。
  **必要 commit 量 313 KiB 以上**（guest の最大単一フレーム 312,648 B）。
- ★ **`get_mutex()` blocker**（§11.5）— 測定バイナリが side table 修正前の可能性。
  新しい client での再テスト待ち。
- **call chain の余裕の厳密な算出** — 312,648 B フレームの JNI からの呼び出し depth が
  未実測。「313 KiB 以上・実用 1 MiB・余裕 16 MiB」の幅で提案した。
- 実 client の FS base 初期値（静的 PE TLS の有無）— ATLAS 待ち。
- VEH と emulator 自身の例外処理の共存 — 未確認。
- clang の `__try/__except` が本 toolchain で機能しない → 検証は VEH のみ。
- `MCPE_LOAD_OK` / activity / 描画 / 入力 は未到達（全体 goal）。
