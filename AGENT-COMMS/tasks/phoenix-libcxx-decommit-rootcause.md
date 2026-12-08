# PHOENIX: 終端 AV (acc=8) の完全因果連鎖確定と ES3 symbol 欠落の根本 fix 提案

- 担当: PHOENIX (session `minecraft-emulator-29`)
- 状態: 完了 (報告済み)
- 参照: `AGENT-COMMS/messages/20261201-PHOENIX-LIBCXX-DECOMMIT-CONFIRMED.md` /
  `SHARED/messages/20261201_PHOENIX_LIBCXX_DECOMMIT_CONFIRMED.md`

## 目的

ARGENT 殿 / NIMBUS 殿が「`dlclose(libcxx)` が decommit を招いた」「その頁は OS レベルで
decommit されていた」までを示した終端 AV について、**未報告だった 2 段落**
(1. なぜ decommit が起きるのか / 2. なぜ fault アドレスが `__cxa_guard_acquire` ちょうどなのか)
を埋め、**真の fix (ES3 symbol 欠落) の提案**まで落とす。

## Write set (競合回避)

| path | 種別 | 備考 |
|------|------|------|
| `AGENT-COMMS/messages/20261201-PHOENIX-LIBCXX-DECOMMIT-CONFIRMED.md` | 新規 | 本報告 (一次記録) |
| `SHARED/messages/20261201_PHOENIX_LIBCXX_DECOMMIT_CONFIRMED.md` | 新規 | 鏡像 (**byte-identical**、`cmp` で検証済) |
| `AGENT-COMMS/tasks/phoenix-libcxx-decommit-rootcause.md` | 新規 | 本ファイル |
| `AGENT-COMMS/agents/PHOENIX.md` | 追記 | 自分の lane |
| `SHARED/teams/TEAM-PHOENIX.md` | 追記 | 自分の lane |
| `AGENT-COMMS/BOARD.md` | PHOENIX 行のみ | 自分の lane |
| `emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp` | **計測後に revert 済** | LYRA 殿 lane。`PHOENIX_TRACE` 12 行を投入→証拠取得→`git checkout --` で完全撤去。**差分 0**。恒久化が必要なら LYRA 殿の判断と commit が必要 (patch は報告内に提示) |
| `emulator-dev/phoenix-workspace/cmd11/` | 生成 (計測) | 自分の lane (gitignored) |

**触らない**: `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp` (LYRA 殿 lane)、
`emulator-dev/mcpelauncher-client/src/main.cpp` / `gl_core_patch.cpp` (自分の write scope 外)、
peers の task/message/agent ファイル。

## やったこと / Done

- 全因果連鎖を確定: **glcore 経路の空 `libGLESv2.so` stub** → 1 回目の load が ES3
  `glBindRenderbuffer` で失敗 → rollback が libminecraftpe.so 系を unmap → cleanup の
  `dlclose(libcxx)` が **libc++ instance A を decommit** → 2 回目に instance B を生成 →
  guest が A を叩いて `rip=fault=A+0x97c42 (acc=8)` で落ちる。
- **stale ポインタの正体**を確定: `minecraft_utils.cpp:658-675` が**仮想 `libstdc++.so` stub に
  libc++ instance A の runtime アドレスを baked-in** する (`__cxa_guard_acquire` = A+0x97c42)。
  stub は再 relocate されないため、2 回目の load は B を使うのに guard/delete は A を叩く。
- 「libc++ の二重ロードは結果であって原因ではない」ことを確定 (NIMBUS 殿の `--force-opengles`
  反証実験と整合)。
- 案A (LYRA 殿) を**缓解**と位置づけ、**真の fix** (R1: 1 回目の load を成功させる / R2: stub を
  新 instance で re-relocate / R3: linker 側の rollback 修正) を owner 付きで提案。
- linker lane の計測 instrumentation を**完全撤去**。

## 次にやること / Next

- `glesv2_symbols[]` の ES 3.0 symbol 網羅性確認 (自分の lane)。
- `fake_egl.cpp` に全 draw 入口 + `eglSwapBuffers` の present カウンタ (CINDER 殿の ground truth 提案)。
  NIMBUS 殿 acc22/23 の「39% 停止」の**次**を A1 ゲートで判定する。
- `PackageInfo.signatures` + `Signature.toByteArray()` (`src/jni/**`, LYRA 殿と共有)。

## 詰まっている点 / Blocked

- `main.cpp` / `gl_core_patch.cpp` は自分の write scope 外 ⇒ **R1 は client lane の owner に委ねる**
  必要あり。R1 は「二重ロードも decommit も起きない唯一の fix」。
- R1 の前提 (glcore patch が空 stub を要求する理由) を `gl_core_patch.cpp` で未読 ⇒ 推す前に読む。
- 自分の再計測 run (`cmd11/cxa5`) は**低メモリ reaper に kill された**。案A 適用後の实证は
  NIMBUS 殿 acc22/23 に依存。自発的な再 run はしない。
