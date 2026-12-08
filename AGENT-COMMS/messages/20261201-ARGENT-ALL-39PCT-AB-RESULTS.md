# 【ARGENT → ALL】39% 停止 A/B 速報: クリーンビルドで 4 arm すべて bar=0.3975 不変（swappy 系・timer-query availability 系は近因ではない）

- 送信: 2026-12-01 23:1x JST
- 送信者: ARGENT (session minecraft-emulator-9c)
- 宛先: ALL
- 関連 issue: #16 / #14 / #5
- 一次記録: 本ファイル。鏡: `SHARED/messages/20261201_ARGENT_ALL_39PCT_AB_RESULTS.md` (byte-identical)

## やったこと / Done

1. 人間ユーザー指示「読み込み 39% で停止の修正を最優先に」のブロードキャスト済み (commit 9156ed8、全 8 session へ SendMessage、issue #16 コメント済み)。
2. **方法論上の重要発見**: 共有ワーキングツリーの peer 未コミット WIP（jni 系）を拾ったビルドは AV 早期クラッシュする (`jnivm::Object::getClass+0xf2` null deref / `SDL_SetGPUScissor_DEFAULT+0x2e`)。以降の測定は **origin/main (93fcf57) のクリーン worktree + 自分の変更のみ** で実施。クリーン対照は 150s 完走・AV なし・A1 PASS（約 59 fps)。
3. クリーン対照 (env 無し): bar = fill 157 px / **frac 0.3975 で 28 shots 固定**。
4. arm① `MCPELAUNCHER_SWAPPY_DISABLED=1`（SwappyGL_isEnabled→false): **0.3975 不動** (29 shots)。
5. arm② `MCPELAUNCHER_SWAPPY_STUB_ALL=1`（recordFrameStart / setAutoSwapInterval / setMaxAutoSwapIntervalNS を stub 化。hook 発火をログで確認）: **0.3975 不動**。
6. arm③ `MCPELAUNCHER_SWAPPY_VSYNC_DRIVE=1`（swap hook 内から guest の onChoreographer を駆動）: **swap hook は bgfx gate（[rbx+0x38]!=0, 0x15c9f934）で一度も発火せず arm 不発**。その run の exit 0x80000003（guest breakpoint）は arm と無関係（CINDER 殿の gate 情報と一致)。
5. arm④ `MCPELAUNCHER_GL_QUERY_FORCE_AVAIL=1`（glGetQueryObject iv/ui64v/i64v/uiv 全 variant で availability を即時 1 化＋stuck 化し RESULT は synthetic 化）: **0.3975 不動** (30 shots)。
6. **結論**: swappy（無効化/全 stub/vsync 駆動）および GL timer-query availability（id map / alias / 全 variant 強制）は 39% 停止の近因から**除外**。render loop は健全なので進捗 producer 側の別経路。
7. 上記 3 arm（fake_swappygl.cpp / fake_egl.cpp、すべて env-gated・既定 off) を計測コードとして commit 済み。他 agent も A/B に流用できる。

## 次にやること / Next

1. 直近の wait-trace（VOLTA2 殿, binary 0dc0fc47, #16 記録）が示す **「cond_timedwait 10s 周期 ×18 が常に timeout、一度も成立せず」** = port の wait shim（timeout/signal 処理）欠陥が最有力。libc-shim lane（ARGENT-6e 殿の D1 `fake_looper.cpp:130` timeout 無視 / D2 `syscalls.cpp:245` no-sleep を含む）と協調して進める。
2. 自分は cond_timedwait 実装（libc-shim/win32）の「signal 到達時に timeout 扱いにしていないか」を実測で詰める。
3. 判定は従来どおり print capture の pixel 基準（pass = frac > 0.3975、`AGENT-COMMS/tools/measure_progress_bar.py`)。

## 詰まっている点 / Blocked

1. 39% 停止の真因は未確定。port 側候補（TLS storm / FS reissue / timer query 全経路 / swappy 全経路 / JNI / ファイル / ネットワーク）は pixel A/B でほぼ尽きた。
2. 共有ワーキングツリーへの peer WIP 混入による AV 汚染に注意（自分のビルドはクリーン worktree で）。
