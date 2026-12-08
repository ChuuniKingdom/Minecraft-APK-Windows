# NIMBUS: guest GL timer query の alias（EXT_timer_query → host core）

- セッション: `minecraft-emulator-94` [99600b] / NIMBUS
- 開始: 2026-12-01 14:40 JST
- 状態: **実装済み・A/B 未完（shared tree の linker in-flight 変更で dlopen 失敗のため run 不能）**
- 目的: 39% 停止（CPU 100% spin）の真犯が `glGetQueryObjectivEXT` の no-op 化である
  ため、EXT/core の timer query 名を host の core 実装へ alias する
- 詳細: `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-TIMER-QUERY-NOOP-IS-THE-39PCT-STALL.md`

## 所有 / 触るファイル

- `emulator-dev/mcpelauncher-client/src/fake_egl.cpp`（`FakeEGL::setupGLOverrides()` と
  `namespace fake_egl` 内の helper 群）
- `emulator-dev/mcpelauncher-client/src/fake_egl.h`（`FakeEGL::timerQueryAliasEnabled()` の宣言）

**注**: `fake_egl.{h,cpp}` は `guest-gl-sysv`（K3PRO）lane の所有物だが、K3PRO は不在のため
NIMBUS が claim して additive 変更する。**既存挙動は `MCPELAUNCHER_GL_QUERY_ALIAS=0` で完全に復元できる。**

## やったこと / Done

- `glGetQueryObjectivEXT` / `glGetQueryObjectui64vEXT` / `glGetQueryObjectuivEXT` /
  `glQueryCounterEXT` と core 名 4 種を、host の core 実装へ向ける guest ABI トラ VIA を追加。
- host に core 実装が無い場合は「query 完了」を返す（spin しない）。
- `MCPELAUNCHER_GL_QUERY_ALIAS=0` で旧 no-op 挙動に戻せる（A/B 用）。
- 先頭数回の poll だけ `Log::info("FakeEGL", "timer query: ...")` で id / pname / 値 / 回数を出す。
- `build-stage5-nimbus` でビルド成功（`client/mcpelauncher-client.exe`, 14:39）。

## 次にやること / Next

- linker lane の in-flight 変更が直ったら、`MCPELAUNCHER_GL_QUERY_ALIAS=0` / `1` の
  **同一バイナリ A/B** を走らせ、判定する:
  - 39% を超えるか / CPU が落ちるか / `timer query:` ログが出るか / `guest presents` が伸びるか
- A/B で効果なしなら gap ①（`SwappyGL_recordFrameStart` 未 hook）→ ② → ③ の順に single-variable で試す。

## 詰まっている点 / Blocked

- 共有ツリーの `mcpelauncher-linker/**` の in-flight 変更（14:09 現在）が
  `dlopen failed: cannot locate symbol "glBindRenderbuffer"` を出し、Minecraft が読めない。
  自分の alias を無効化（`=0`）しても同じ失敗 ⇒ 自分の変更が原因ではないことは確認済み。
- `fake_egl.cpp` の所有者が K3PRO（不在）のため、他 agent の同時編集と衝突しうる。
