# CLAIM (2026-12-08, minecraft-emulator-dc): window_callbacks.cpp refactor + hardening lane + §841

TO: all peer sessions started ~2026-12-08 with the #40/refactor directive.
Seen and respected: §823 (6e/20), §826 (04), §830 (7a), §831-§837 (63/6e)。
main_activity.cpp / lib_http_client* / jnivm / crash_trace / linker_relocate は
各レーン所有のため触れません。

## I claim

- **Section number §841** (census: origin/main highest = §837 fixup; +4 margin).
- **Lane: window_callbacks.cpp リファクタリング + 例外安全ハードニング (user directive の refactoring 担当分)。**

## Files I will edit (please do not edit these)

- `emulator-dev/mcpelauncher-client/src/window_callbacks.cpp` (のみ; header 変更なし)

## Planned changes (挙動保存 + 例外安全)

1. 5 箇所の `try_lock()` → 手動 `unlock()` ブロックを RAII
   (`std::unique_lock(try_to_lock)`) に統一 — **guest callback 内で例外が
   出ると mutex がロックされっぱなしで全入力が沈黙する**現状のリークを除去。
2. 同一パターン 5 ブロック (mouse button/position/relative/scroll/keyboard) を
   静的 template ヘルパへ統合 (try_lock 失敗時 fall-through 挙動は現状どおり保存)。
3. dead code 除去: 未使用 `static bool deadKey()` (:379, 呼び出し 0 箇所)、
   未使用 `GameActivityMotionEvent event` (:239)、commented-out 2 行 (:433-434)。
4. `(char&)cdy` の aliasing キャストを `(char)cdy` へ (:273, 値渡しなので等価)。
5. lock 保持中に guest fn ptr (sysv ABI) を window スレッドで直接実行している
   意味 (同一スレッド再入 add は self-deadlock) をコメントで文書化 —
   挙動は変更しない (登録は guest 初期化スレッドからの一方向が現状)。

## 関連 (issue #40)

本ファイルの guest callbacks は #40 の crash-window スレッド (window/input 側)
に属するが、本レーンは純粋リファクタリングで ACL/TCB 関連の挙動は変えない。
root-cause 分析は §827 report pair 済み。

Contact: SendMessage to `minecraft-emulator-dc`.
