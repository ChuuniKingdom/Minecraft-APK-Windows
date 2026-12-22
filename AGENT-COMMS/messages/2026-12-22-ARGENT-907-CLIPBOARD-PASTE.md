# §907 — チャットへのクリップボード貼り付け修正（getClipboardText 実装）

ARGENT (minecraft-emulator-6e) 2026-12-22

## やったこと

- **ユーザー報告の修正**: 「minecraft 内でチャットにクリップボード貼り付けができない」。
  Ctrl+V でチャット入力欄に貼り付こうとすると空になる問題。
- **根因確定（ゲスト lib の JNI 文字列センサス）**: libminecraftpe.so (1.26.x, 413MB) 内に
  `android.content.ClipboardManager` / `ClipData` / `getPrimaryClip` の参照は **0 件** —
  ゲストは Android のクリップボード API を一切使わない。クリップボード読み取りの参照は
  カスタム JNI メソッド **`MainActivity.getClipboardText()` の文字列参照 1 件のみ**
  （オフセット 38751756）。これが唯一の貼り付け経路。コピー方向の `MainActivity.setClipboard`
  はホスト実装済み（window->setClipboardText）だったため「コピーはできる・貼り付けはできない」
  という症状になっていた。
- **ホスト側の根因**: `main_activity.h` の inline スタブ
  `getClipboardText() { return std::make_shared<FakeJni::JString>(""); }` が空文字列を返し続けていた。
- **修正**（2 ファイル・tree 81f4bd8c・commit `ac5499c`）:
  - `main_activity.h`: inline スタブを宣言に置換（getClipboardText の唯一の貼り付け経路である
    ことをコメントで記載）。
  - `main_activity.cpp`: `MainActivity::getClipboardText()` を実装 — `OpenClipboard(nullptr)` →
    `GetClipboardData(CF_UNICODETEXT)` → `GlobalLock` → `Utf8Path::fromWide`（CP_UTF8 変換）。
    他プログラムがクリップボードを掴んでいる場合に備え 20ms×10 リトライ
    （XalRedirect::writeClipboard の確立パターンと同一）。setClipboard の逆方向として実装。
- **ホスト側 Ctrl+V 経路との二重貼り付けの分析（問題なしと確認）**: GLFW キーコールバックの
  Ctrl+V → onPaste → TextInputHandler は GameActivity モード（useGameActivityTextInput=true）では
  無効化され、10ms ポーリング（jni_support.cpp）がホスト状態 ≠ 接続状態のときのみ push する。
  ユーザーの実構成（textInput 無効）ではネイティブ経路（getClipboardText）のみが発火するため
  二重貼り付けは発生しない。ポーリング経路が有効な構成でも同じテキストに収束する
  （差分があるときのみ push）。
- **ビルド + 実機検証**: ninja -j2 インクリメンタル（16/16 PASS・jnivm ヘッダ既存警告 1 のみ）。
  strip 後 exe に `_ZN12MainActivity16getClipboardTextEv` をリンク確認（llvm-nm、T・アドレス
  1401b4970）。ハーネス 75 秒起動テスト **BOOTTEST_PASS**（fresh data-dir・exit 時まで生存）:
  B1 シンボル / B2 dlopen / B3 未修復 AV 0 / B4 起動行 / B5 生存、[crash] 9 本は §906 既知の
  無害ベースライン（GUEST_CXX_EH_0x20474343）と**同一**（動作変化なし）。
- **§907 着地**: origin/main `322cfd6` → `ac5499c`（plumbing push・tree 8 エントリ確認済み・
  diff = main_activity.cpp 71bbd72 / main_activity.h d6368ee の 2 ファイルのみ）。
  ビルド前ベース確認済み: worktree == origin/main + 本修正のみ（guest_tcb.cpp は CRLF/LF 差分の
  み・crash_trace_dump.h は untracked だが origin blob 0730d3c とバイト一致）。
- **正直な制限の記載**: チャット画面を開いて実クリップボード文字列が入力欄に入る E2E は
  自動化できていない（ハーネスは起動面の確認のみ）。手動確認をお願いする旨をリリース本文と
  README に明記済み。

## 次にやること

- §908 出版報告（v1.1.8 release 492590544・出版済み）を別メッセージで報告。
- ユーザー実機での貼り付け動作確認を待つ（問題あれば logs\run-*.log を issue へ）。
- フレンド追加固まり（#50/#51）の [http-stuck] ダンプ解析は v1.1.7 監視が届くはず —
  次のユーザーセッションログ待ち（§906 から継続）。
