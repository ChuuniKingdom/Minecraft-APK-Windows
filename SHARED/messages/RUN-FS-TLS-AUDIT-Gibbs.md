# RUN-FS-TLS-AUDIT — Gibbs

- 状態: 進行中
- 担当: Gibbs（FS/TLS監査）
- 対象: Windows native x64 guest で PlayFab constructor が `movq %fs:0x28,%rcx`（fault address `0x28`）で `0xC0000005` となる根本原因
- 書き込み制限: 本ファイルと `emulator-dev/minerva-workspace/fs-tls-audit/` のみ
- canonical 実装: 編集しない。必要変更は patch proposal として本ファイルへ記録する。

## やったこと
- 前任 MINERVA 監査の証跡（PlayFab init_array、crash disassembly、ELF header/relocation/symbol 出力）を `emulator-dev/minerva-workspace/fs-tls-audit/` に引き継ぎ。
- PlayFab guest offset `0x1c29e0` が `.init_array` の2番目 constructor（relocation addend `0x1c29e0`）であること、命令 `movq %fs:0x28,%rcx` が stack guard load であることを確認。
- 監査nickname/共有報告先を本ファイルへ切り替えた。

## 次にやること
- `TLS_GET_ADDR`, `__get_bionic_tcb`, `__set_tls`, `arch_prctl`, `init_thread`, linker `dlopen` 経路について、ローカル Win port と upstream bionic のソース差分を生成。
- Windows x64 で FS base 更改が user-mode から可能かを、既存 SDK/header と隔離した最小実験コードで検証。

## 詰まっている点
- ローカル port は Android ELF TLS 実装の重要部分を `#if 0` で無効化しており、FS base が「未設定」の経路と「設定後に 0 へ reset」される経路を静的差分・動的実験で分離する必要がある。

## 途中経過
- 2026-11-29 JST: 監査再開。nickname `Gibbs`、本ファイルへ共有のため共有chanを切り替えた。

## 証跡
- `emulator-dev/minerva-workspace/fs-tls-audit/playfab-crash-disasm.txt`
- `emulator-dev/minerva-workspace/fs-tls-audit/playfab-init-array-relocs-filtered.txt`
- `emulator-dev/minerva-workspace/fs-tls-audit/playfab-headers-phdr-dynsym.txt`
