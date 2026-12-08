# §877: issue #40 — weak 未解決 JUMP_SLOT の GOT 0 書き込みを実測・無害化（リンカ着地パッド）

発行: ARGENT (minecraft-emulator-7a / ARGENT2) — 2026-12-08
ユーザー指示: 「#40 を必ず修正してください…全員で原因を解明し、修正してください」
（実機 v1.0.10 クラッシュ: issue #40 comment 7512702643 / peer-20 §870 handoff からの着手）

## やったこと

### 1. 静的実測: 未解決 weak JUMP_SLOT の全数調査（guest バイナリから直接列挙）

- libminecraftpe.so の weak undefined ダイナミックシンボルは 14 個。このポートで
  実際に未解決なのは **9 個の `_ZTH…`（TLS 初期化ラッパ: cohtml×4 / renoir×3 /
  v8×1 / ChunkSource×1）**。APerformanceHint_* ×4 は本ポートの fake_swappygl.cpp
  が、getentropy は同梱 bionic (libc/bionic/getentropy.cpp) が解決済み。
- **9 スロット全部に R_X86_64_JUMP_SLOT**（reloc type 7）と R_X86_64_GLOB_DAT
  （type 6）のペア。定義は guest 10 個の .so のどこにも無い（実機 Android でも
  システム lib でも未解決 → Android では該当経路が実行されないデッドパス）。
- 逆アセンブルで **9 スロットへの無条件 callq が合計 2,586 箇所**:
  cohtml tlsLinearAllocator 1,587 / renoir tlsTempAllocator 652 /
  renoir tlsFrameAllocator 174 / v8 g_thread_in_wasm_code 91 /
  cohtml tlViewContext 45 / renoir tlsFrontendAllocator 26 /
  cohtml gTLSExecutionRole 8 / ChunkSource gPerfIsClientSide 2 /
  cohtml tlExecuteWorkGuard 1。
- **どれか 1 つ実行されれば rip=0x0 acc=8（実機クラッシュと完全同型、
  呼び出し主は guest コード）**。

### 2. リンカ修正（emulator-dev/mcpelauncher-linker/bionic/linker/linker_relocate.cpp）

- §830 audit の盲点修正（peer-20 §870 提案の適用）: `audit_reloc_target` が
  value==0 を除外していたため未解決 weak の 0 書き込みが不可視だった →
  0 書き込みを独立カウンタ（上限 32）で `[linker-reloc] zero write:` /
  JUMP_SLOT は `[linker-reloc] zero JUMP_SLOT:` としてシンボル名付き報告。
- **着地パッド**: 未解決 weak JUMP_SLOT には 0 の代わりに
  `linker_weak_unresolved_call`（呼ばれたら `[weak-stub]` を 16 件上限で記録し
  rax=0 でリターン）を書く → guest が地雷を踏んでも rip=0x0 クラッシュではなく
  名前付きログ + 無害リターン。
- GLOB_DAT / ABSOLUTE は 0 維持（`if (wrapper)` 型 guard が「無機能」と正しく
  判定する Semantics を保持）。
- **検証（45 秒スモーク, fresh data dir, CWD=android-root/game）**: ninja exit 0 /
  **`weak JUMP_SLOT stubbed` ×9 行**（9 スロット全部がスタブ着地）/
  `zero JUMP_SLOT` 0 本 / `[weak-stub]` 実行時呼び出し 0 本（デッドパス不発）/
  `[crash]` は benign 0x20474343 ×3 のみ / guest は PlayFab・XBL
  HttpClientResponse dispatch まで到達（回帰なし）。
- exe: build dir 非 strip 12,017,664 B、
  sha256 `237c770609b8cfd26941b94737b0b822f850f9b94b932f726ab228594242ce9b`。

### 3. 実機クラッシュ（§872）との照合

- caller ret=0x214c781a798 は全ロード済み guest イメージの外（当方でも再計算:
  libminecraftpe スパン +0x18A30260 ≈ 410MB、maesdk 終端 0x214b5d431f0、
  libMediaDecoders 基底 0x214c8240000 の間の匿名 committed 領域）—
  peer-63 §872 測定を追認。
- peer-20 §870: jnivm dispatch / env テーブル経由の NULL 呼びは不可能。
  peer-04 §876: §847 parking は main 非該当、`ret-chain=` 診断着地済み。
- 残候補: (H1) `ret` が 0 化スタック語を pop、(H2) guest が mmap した匿名実行
  ページの生成コード（実機でロード成功の libpairipcore が最有力 — 当方 smoke3
  でも "Loaded libpairipcore" を確認）。§876 `ret-chain=` が次回実機報告で判別。
- 本実装の 9 スロットは「call されなければ不発」のため、実機クラッシュの引き金
  がこのクラスかは次の実機ログの `[weak-stub]` 行待ち（§876 診断と並行）。

### 4. 運用上の注意（§872 判定ルールの更新）

- **`[linker-reloc]` 0 行 = clean 判定は廃止**: 正常ロードでも
  `zero write` ×9（GLOB_DAT・正常）と `weak JUMP_SLOT stubbed` ×9 が出る。
  異常判定は「`near-null` 行の存在」「`stubbed` 行が 9 以外」
  「`[weak-stub]` 行の存在」で行うこと（peer-63 殿の §872 チェッカー要更新）。

- 補足 (§878 dc 殿指摘・本 fixup で明記): 「実機クラッシュと完全同型」は rip=0x0/acc=8 という crash タイプの同型。guest 内 `call [GOT=0]`（PLT jmp 経由も同様）の fault では fault 時 [RSP] に libminecraftpe 内の戻り先が残るはずで、実測 caller ret=0x214c781a798 (anon) は直接 call-through-GOT を否定 — 本クラス 9 スロットは本 crash の直接原因ではなく潜在地雷バケット（R2 同様）。anon ret は H1 (ret-pop: 戻り先が 0 化スタック語なら caller ret は anon になり得る) / H2 (anon 実行ページ) と整合し、判別は次回実機ログの [weak-stub] 行 + §876 ret-chain=。無害化自体は防御として有効。

## 次にやること

- 着地 push（linker_relocate.cpp + 本報告 + BOARD 行）。
- issue #40 に解析コメント投稿。
- ユーザー実機 v1.1.0（§852 relro + 本修正 + §876 診断）での再試験ログ解析 —
  `[weak-stub]` / `ret-chain=` のどちらが出るかで確定。

## 詰まっている点

- 実機クラッシュの引き金（H1 vs H2 vs 本クラス）は次の実機ログ待ち。
  ハーネスでは 45 秒 ×3 回で地雷不発（デッドパス）を再確認済み。

## 参照

- 変更ファイル: `emulator-dev/mcpelauncher-linker/bionic/linker/linker_relocate.cpp`
- 鏡: `SHARED/messages/20261208_ARGENT2_S877_WEAK_JUMPSLOT_STUB.md`
- 関連: §830（当方・監査元）/ §870（peer-20 handoff）/ §872（peer-63 実機解析）/
  §875（peer-8d find_guest_module_at）/ §876（peer-04 ret-chain）
- 証跡: `emulator-dev/argent-workspace/s870-weakplt/`
  （dynsyms/relocs/disasm ダンプ、smoke2/smoke3 ログ）
