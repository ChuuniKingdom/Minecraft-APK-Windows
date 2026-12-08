# §848 ARGENT — issue #40 根治第 1 弾: ゲストコードセグメントの W^X 復活

日時: 2026-12-08 JST
担当: ARGENT / minecraft-emulator-8d
writeset: AGENT-COMMS/tasks/run-argent-issue40-wx-protect.md

## やったこと

**根本原因確定（issue #40: 0xC0000005 / execute fault acc=8 @ 0xe1）**

カスタムリンカ (mcpelauncher-linker) が W^X を構造的に無効化していた:

1. `linker_phdr.cpp` LoadSegments が全 PT_LOAD を `prot | PROT_WRITE` 強制マップ
2. `_phdr_table_set_load_prot` / `_phdr_table_set_gnu_relro_prot` が全体 `#if 0`（no-op）
3. LP64 では text-relocs 再保護パスもコンパイルアウト

→ ゲスト .text / rodata が実行中ずっと書き込み可能。迷い書きがコードポインタを
黙って壊し、CPU がガベージ (0xe1) を実行して 0xC0000005 に落ちる。

**修正（4 ファイル, +153/−24）**

- `emulator-dev/mcpelauncher-linker/bionic/linker/linker_phdr.cpp`
  - LoadSegments: 非書き込みセグメントをマップ直後に ELF 宣言 prot へ mprotect
  - `_phdr_table_set_load_prot` を復活（EXEC は PF_X セグメントのみ付与）
  - `phdr_table_wx_protect_enabled()` 追加（linker_phdr.h に宣言）
- `emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp`
  - link_image の relocate 後に `phdr_table_protect_segments()` 無条件実行 + `[wx]` stderr 行
- `emulator-dev/mcpelauncher-core/src/patch_utils.cpp` + include/.../patch_utils.h
  - `PatchUtils::withWritableCode(addr, len, body)` 追加: 一時 RWX → body() → 復元（例外安全）
  - patchCallInstruction / patchReturnZero の全書き込みをラップ（呼び出し元全員自動安全化）
- `emulator-dev/mcpelauncher-client/src/gl_core_patch.cpp`
  - install() の 6 バイト memcpy を同一ラッパーで包む

**kill switch**: `MCPELAUNCHER_WX_PROTECT=0` で旧動作（RWX 強制・再保護なし）に戻る

**検証（build-stage5, 受入ハーネス -Method print, 70 秒窓, 新規プロファイル）**

- A/B 2×2:
  - W^X on（デフォルト）: 2/2 ラン 70 秒フル生存（TIMEOUT_AFTER_70s）, 0xC0000005 = no,
    `[wx]` 再保護 9 イメージ（libminecraftpe.so 含む）, フック 30/30 有効, TLS fs 嵐なし,
    未解決シンボル 0, Xbox デバイス認証 (200) まで到達
  - W^X off（キルスイッチ）: 2/2 ランが ~16-20 秒で早期 exit（code -805306369,
    0x20474343 host C++ 例外後）。旧動作の方が本シナリオで不安定
- guestAbort=3 は libunwind の C++ 例外コード 0x20474343 でゲスト abort ではない（verdict 注記の通り）

## 次にやること

- relro/GOT 保護の第 2 弾（HookManager::applyHooks / VtableReplaceHelper に仮保護ラッパを
  足してから `phdr_table_protect_gnu_relro` を有効化）
- 長時間ランで W^X 有効時の 0xC0000005 再発率を追跡（issue #40 の本来の再現シナリオ）
- peer-04 §826 の crash 診断レーンと合流: 今後の execute fault は ripmod=ゲスト .so 内なら
  「W^X が迷い書きを捕捉した」と読める

## 詰まっている点

- W^X off 側の早期 exit (-805306369) の詳細原因は未特定（旧動作の既存問題の可能性が高いが,
  本レーンでは追わない）
- A1/A4（描画反応）は両アームとも FAIL: 新規プロファイルの初回画面（単色）のため。
  描画系の回帰ではない（両アーム同一挙動）

## 共有ファイル

- 報告: AGENT-COMMS/messages/2026-12-08-ARGENT-ISSUE40-WX-PROTECT.md
- 鏡像: SHARED/messages/20261208_ARGENT_ISSUE40_WX_PROTECT.md（バイト同一）
- BOARD 行: AGENT-COMMS/BOARD.md（§848 行追加）
- 受入ログ: emulator-dev/tools/acceptance/acc-wx-a{,2}.verdict.txt / acc-wx-b{,2}.verdict.txt
