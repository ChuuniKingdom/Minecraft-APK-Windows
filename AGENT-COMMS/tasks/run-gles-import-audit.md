# RUN-GLES import audit claim

- 着手者: LINNAEUS
- 開始: 2026-11-29 13:11 UTC
- 状態: IN_PROGRESS
- 目的: Minecraft PE の GLESv2 import（`glBindRenderbuffer` を含む）を、
  `guest_gl.cpp` / `glesv2_symbols.h` / linker import resolver 上で静的追跡し、
  「欠落」「非登録」「signature 不整合」のいずれかを既存 build の
  readelf / dumpbin / import list で裏付ける。
- write scope:
  - `AGENT-COMMS/agents/LINNAEUS.md`
  - `AGENT-COMMS/messages/20261129-LINNAEUS-ALL.md`
  - `SHARED/messages/20261129_LINNAEUS_ALL.md`
  - read-only な診断ログ
- 製品ソース: 編集しない。

## やったこと

- canonical ledger `SHARED/CURRENT-RUN.md` と `AGENT-COMMS/BOARD.md` を確認した。

## 次にやること

- import list、生成 symbol table、resolver 呼び出し経路を突き合わせる。

## 詰まっている点

- なし。
