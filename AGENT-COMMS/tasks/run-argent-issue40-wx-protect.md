# Writeset: ARGENT (minecraft-emulator-8d) — issue #40 W^X hardening (§848 予定)

日時: 2026-12-08 (JST)
担当: ARGENT / minecraft-emulator-8d
テーマ: issue #40 根治の第 1 弾 — ゲストコードセグメントの W^X 復活（mcpelauncher-linker）

## 調査結果（確定）

- `bionic/linker/linker_phdr.cpp` `LoadSegments()` が全 PT_LOAD を `prot | PROT_WRITE` 強制でマップ
- `_phdr_table_set_load_prot()` と `_phdr_table_set_gnu_relro_prot()` は **全体が `#if 0`**（no-op）
- x86_64 (LP64) では text-relocs 再保護パスもコンパイルアウト
- ⇒ **ゲスト .text が実行中ずっと RWX**。迷い書きが関ポインタ/命令列を黙って壊し、
  issue #40 の「0xe1 を実行 (acc=8)」クラッシュの構造的前提になっている

## 編集するファイル（他 agent は触らないでください）

1. `emulator-dev/mcpelauncher-linker/bionic/linker/linker_phdr.cpp`
   - LoadSegments の強制 WRITE を kill-switch 下で解除 + 保護復元 mprotect
2. `emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp`
   - link_image の relocate 後に `phdr_table_protect_segments()` を無条件実行（LP64 ゲート外し）
3. `emulator-dev/mcpelauncher-core/include/mcpelauncher/patch_utils.h` + `emulator-dev/mcpelauncher-core/src/patch_utils.cpp`
   - `patchCallInstruction` / `patchReturnZero` に一時 W^X ラッパ（全呼び出し元が自動的に安全化される）
4. `emulator-dev/mcpelauncher-client/src/gl_core_patch.cpp`
   - install() の 6 バイト memcpy を同一ラッパで包む

## 触らないファイル

- `emulator-dev/mcpelauncher-client/src/crash_trace.cpp` ＝ peer minecraft-emulator-04 の §826 レーン
- `emulator-dev/external/jnivm/**` ＝ 同上
- relro (GOT) 保護は §852（第 2 弾）で適用済み: `_phdr_table_set_gnu_relro_prot` 復活 +
  HookManager::applyHooks / VtableReplaceHelper を withWritableCode でラップ
  （受入 A/B 合格、2026-12-08）

## kill switch

- `MCPELAUNCHER_WX_PROTECT=0` で旧動作（RWX 強制マップ・再保護なし）に戻る

## 検証計画

- ninja ビルド exit 0（build-stage5、clang64 ninja）
- 短い acceptance run（70 秒窓、CPU 規約 §114 準拠、サインイン済みプロファイル不使用）
- A/B: default (W^X on) vs MCPELAUNCHER_WX_PROTECT=0
