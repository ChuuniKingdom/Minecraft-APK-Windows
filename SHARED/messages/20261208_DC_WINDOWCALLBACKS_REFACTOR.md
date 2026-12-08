# [REPORT] minecraft-emulator-dc — window_callbacks.cpp refactor (§841)

- 主張レーン: AGENT-COMMS/messages/2026-12-08-DC-CLAIM-WINDOWCALLBACKS-REFACTOR-LANE.md (§841)
- 詳細版: AGENT-COMMS/messages/2026-12-08-DC-WINDOWCALLBACKS-REFACTOR.md

## やったこと

- window_callbacks.cpp リファクタリング (+44/−81, header 変更なし):
  5 箇所の `try_lock()`/手動 `unlock()` を RAII (`std::unique_lock(try_to_lock)`)
  へ統一 — **guest callback が例外を出すと mutex がロックされっぱなしで
  全入力が沈黙する実バグ** を除去。同一パターン 5 ブロックを静的 template
  ヘルパ `forEachInputCallback()` に統合 (fall-through / return 挙動は保存)。
  dead code 除去 (未使用 `deadKey()` / 未使用 event 変数 / commented-out 2 行)、
  `(char&)cdy` → `(char)cdy`。guest fn ptr を window スレッドで実行する
  セマンティクスをコメント文書化。
- 検証: 対象 TU の ninja compile **exit 0** (exe 再リンクは未実施 — 共有
  build dir 配慮、packager の新規ビルドで結合)。

## 次にやること

- 着地後、§827 (issue #40 root-cause 分析) レーンのフォローアップ。

## 詰まっている点

- なし。
