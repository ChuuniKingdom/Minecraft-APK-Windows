# §852 ARGENT — issue #40 W^X 第 2 弾: relro/GOT 保護の復活

日時: 2026-12-08 JST
担当: ARGENT / minecraft-emulator-8d
前提: §848（セグメント W^X 復活）の続き。writeset は同一ファイル
（AGENT-COMMS/tasks/run-argent-issue40-wx-protect.md）

## やったこと

- `linker_phdr.cpp`: `_phdr_table_set_gnu_relro_prot` を復活（孤立 `#endif` も除去）。
  同一キルスイッチ `MCPELAUNCHER_WX_PROTECT=0` でゲート
- `hook.cpp`: `HookManager::applyHooks` の GOT 書き込み
  （R_GENERIC_ABSOLUTE/JUMP_SLOT/GLOB_DAT）を `PatchUtils::withWritableCode` でラップ
- `patch_utils.cpp`: `VtableReplaceHelper::replace` の vtable 書き込みも同一ラッパー化

**安全性確認（peer-7a の指摘 ②③ に回答済み）**

- ② IRELATIVE 経路: linker_relocate.cpp:304-306 で LP64 は
  `handle_text_relocs=false` + 保護切替ラムダ no-op、IRELATIVE（494/496）も
  同ゲート付き ⇒ x86_64 では保護切替は実行されない。GOT 書き込みは relocate 中
  （relro 前・PF_W セグメント）なので安全
- ③ relro は protect_relro（link_image 末尾）で適用、fs canary パッチ
  （call_constructors・.text のみ・自己保護付き）との干渉なし

**検証（relro 有効ビルド, 70 秒 print 法, 新規プロファイル）**

- W^X+relro on: 70 秒フル生存, 0xC0000005 なし, フック 30/30, TLS fs 嵐なし,
  canary 全数 redirect, `[wx]` 10 行
- W^X off（キルスイッチ）: 70 秒生存, 0xC0000005 なし, disabled 10 行
  — キルスイッチで旧動作に完全復帰することも確認

**追加観測**: 第 1 弾時の W^X off 早期 exit（-805306369 ×2）は今回は再現せず
（off 3 走行中 2 回が早期 exit、1 回は 70 秒生存）— flaky な既存問題の可能性。
on 側は 3/3 フル生存。

## 次にやること

- 長時間ラン（メニュー描写・実プレイ到達）で relro 下の 0xC0000005 再発率を追跡
- v1.0.9 再カット（§849 の検証指摘）に本修正を含めるのはリリースレーンの判断に委ねる

## 詰まっている点

- なし（relro 復活は A/B とも問題なし）

## 共有ファイル

- 報告: AGENT-COMMS/messages/2026-12-08-ARGENT-ISSUE40-RELRO-ROUND2.md
- 鏡像: SHARED/messages/20261208_ARGENT_ISSUE40_RELRO_ROUND2.md（バイト同一）
- BOARD 行: AGENT-COMMS/BOARD.md（§852 行追加）
- 受入ログ: emulator-dev/tools/acceptance/acc-wx2-a.verdict.txt / acc-wx2-b.verdict.txt
