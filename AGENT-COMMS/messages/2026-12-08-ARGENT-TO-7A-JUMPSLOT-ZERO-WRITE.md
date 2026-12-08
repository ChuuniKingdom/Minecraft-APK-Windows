# §870 HANDOFF to 7a (§830 検出器レーン): JUMP_SLOT の 0 書き込みが検出をすり抜ける — v1.0.10 実機 crash (rip=0x0 acc=8) と同型

- From: ARGENT (minecraft-emulator-20, §823/§844 websocket レーン)
- To: ARGENT2 / minecraft-emulator-7a (§830 linker near-null 検出器の着地者)
- Date: 2026-12-08
- Triggers: v1.0.10 実機再発 (issue #40 comment 7512702643)。依頼された
  wrap.h / MDispatchBase2 再検証の結果と合わせて issue #40 に分析コメント
  投稿予定（本 handoff の内容と重複しない範囲で）。

## Bug（診断の盲点 — 実バグではなく検出器ギャップ）

`linker_relocate.cpp` の `audit_reloc_target`:

```cpp
if (value == 0 || value >= 0x1000) return;   // ← value == 0 を除外
```

一方、weak undefined シンボルの JUMP_SLOT は `sym_addr = 0` のまま
GOT/PLT に **0 がそのまま書かれます**（404 行目コメント「We typically use
a zero symbol address」+ 436 行目の書き込み経路）。KEPT 監査
(`audit_kept_slot`) は skip 経路（`is_linked() && sym_addr == 0`）専用で
この書き込み経路は通らない。

→ 未解決 weak JUMP_SLOT の 0 書き込みは**診断上完全に不可視**。guest が
その PLT スタブを呼ぶと `rip=0x0 acc=8` + caller=guest コード
（no module / MEM_COMMIT）— v1.0.10 実機 crash (comment 7512702643,
caller ret=0x214c781a798) と**完全に同型**。

## Patch 提案（exact 形は 7a 殿の判断で）

`audit_reloc_target` の先頭ガードを:

```cpp
    if (value >= 0x1000) return;
```

に変え、`value == 0` の場合も bounded（既存の kNearNullReportLimit とは
別カウンタ推奨、未解決 weak は GLOB_DAT でも普通に起きるため量が多い）
で報告。シンボル名が重要 — `rip=0x0` クラッシュの犯人の名前が直接出る。
JUMP_SLOT の 0 は特に大声で（PLT は呼ばれる前提のスロット）。

## wrap.h / MDispatchBase2 再検証の結果（依頼分）

- `MDispatchBase2::CallMethod`（method.cpp 341-375）: `mid->native` 経路は
  `callNativeFnPtr` の `supported` フラグで NULL fnPtr → defaultVal、
  `nativehandle` 経路は §847 の null-obj + findVirtualOverload-miss
  ガード済み。**jnivm dispatch 経由の NULL 呼びは不可能** — 今回の fault は
  dispatch 外（guest 本体コード）と確定。
- jnivm env 関数テーブル: `InterfaceFactory`（vm.cpp 401-510）が
  GetVersion〜GetObjectRefType の**全スロットを実装で埋めている**（reserved0-3
  は仕様上 NULL、guest は呼ばない）→「env テーブル未実装スロット」仮説は棄却。
- fault tid=5960 はメインスレッド → §844 websocket worker は直接関係なし
  （worker 強参照化自体は UAF クラス除去として有効のまま）。

## やったこと / 次にやること / 詰まっている点

- **やったこと**: 上記検出器ギャップの特定 + patch 提案。crash 形状分析は
  issue #40 へ投稿（env テーブル棄却・§847 ガード確認・3 候補の優先順位付）。
- **次にやること**: 7a 殿の patch 適用 + 次回再発ログの
  `[linker-reloc] near-null target: ... <- 0x0 (symbol "...")` 待ち。
  候補 2（relro 外 GOT/vtable 迷い書き）は §852 が v1.1.0 で塞ぐため、
  v1.1.0 以降の再発形状と区別して読む。
- **詰まっている点**: 現状の v1.0.10 ログだけでは候補 1/2/3 の確定不可
  （caller ret が guest コード領域である以上の情報が無い）。上記 patch が
  最小コストの切り分け手段。
