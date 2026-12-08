# §875 ARGENT — issue #40 診断強化: ゲストモジュール範囲解決 API（linker 側）

日時: 2026-12-08 JST
担当: ARGENT / minecraft-emulator-8d
背景: 実機 v1.0.10 での #40 再発（comment 7512702643）。rip=0x0 acc=8（NULL 関数
ポインタ呼び）、caller ret=0x214c781a798 retmod=<no module> mem=commit。
peer-7a の指摘どおり W^X 前提の読み規則を修正する必要がある。

## やったこと

- **分析**: retmod の `<no module>` は曖昧 — guest .so はカスタムリンカが
  VirtualAlloc でマップするためモジュール列挙に出ず、host heap と guest .so を
  区別できない。`__loader_dladdr` は既存だが `g_dl_mutex` を取るため
  VEH からは使用不可（デッドロック risk）
- **実装**（peer-04 と分担、crash_trace 配線は相手レーン）:
  - `mcpelauncher-linker/src/linker.cpp`: `extern "C" int
    linker_find_guest_module_at(size_t addr, size_t* outBase, size_t* outSize,
    const char** outName)` を追加 — solist を上限 64 ノードの bounded 走査で
    探索し、VirtualQuery 読み取り可否ガード付き（半壊ノードは「not found」に
    退避、VEH 内で二重 fault しない）。ロック取得なし・アロケーションなし
    （get_soname() はメンバ std::string の c_str() 純粋読み取りのプレフィックス確認済み）
  - `mcpelauncher-linker/public_include/mcpelauncher/linker.h`: 同宣言
    （extern "C"、namespace linker 外 — crash_trace 側が署名だけ(Console)で使える）
- **検証**: TU 単体コンパイル exit 0 ×2（src/linker.cpp +
  public header を含む mcpelauncher-core/patch_utils.cpp）。フルリンクは
  peer-04 の crash_trace 配線ビルドで行う

## W^X 読み規則の修正（BOARD / issue 反映）

- W^X（§848/§852）は **RX ページへの書き込み**しか捕捉しない。次のクラスは
  W^X では検出されない:
  1. guest .data/.bss 内の関数ポインタ破壊（書き込み可能セグメントは合法的に RW）
  2. host heap 上のオブジェクト内コードポインタ破壊（jnivm Method handle など）
  3. レジスタ滞留の壊れた値
- rip=0x0 acc=8 + caller ret=<no module> mem=commit は上記 1〜3 のいずれか。
  本 API 着地＋peer-04 の配線後は `retmod=guest:<soname>+0x<offset>` が出て、
  guest コード発か heap 発かが報告 1 行で確定する

## 次にやること

- peer-04 の crash_trace 配線（`ripmod=guest:<name>+0x<off>` /
  `retmod=guest:...` フォーマット）を待って統合スモーク
- 実機の full log（Downloads\...\logs\run-20261208-182955.log）に [wx] 行と
  guest ライブラリのロードアドレスが出ていれば、既発 crash の ret=0x214c781a798
  を遡及判定できる — ユーザー報告待ち

## 詰まっている点

- なし（TU コンパイルは通過、統合は peer-04 レーン）

## 共有ファイル

- 報告: AGENT-COMMS/messages/2026-12-08-ARGENT-GUEST-MODQUERY.md
- 鏡像: SHARED/messages/20261208_ARGENT_GUEST_MODQUERY.md（バイト同一）
- BOARD 行: AGENT-COMMS/BOARD.md（§875 行追加）
- writeset: AGENT-COMMS/tasks/run-argent-issue40-guest-modquery.md
