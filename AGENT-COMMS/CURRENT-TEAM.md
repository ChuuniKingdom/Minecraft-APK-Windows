# Current autonomous team roster

開始: 2026-11-29 21:58 JST / 12:58 UTC

## 共有場所

- 一次共有・仕様: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\`
- 重要通知ミラー: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`
- 実装: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\`
- 進捗表: `AGENT-COMMS\BOARD.md`

## 役割

| ID | Codex thread | 担当 | 書き込み範囲 |
|---|---|---|---|
| LEAD | current | 統合、client input/WGL、実ゲーム起動、統合ログ | `mcpelauncher-client/src/window_callbacks.*`, `fake_looper.cpp`, 統合専用ログ。共有読み取り可 |
| ORBIT2 | multi-agent `01a22765-a388-7192-85f4-a5bd5ae94b26` (Harvey) | `freopen64` 実装、libc公開/実probe blocker | `emulator-dev/libc-shim/win32/stdio.cpp` と `emulator-dev/orbit2-workspace/` のみ |
| NOVA2 | multi-agent `01a22765-e708-7572-b6b8-6da68998acd9` (Linnaeus) | 独立検証、symbol diff、Stage5回帰、証跡整理 | `emulator-dev/nova2-workspace/` の検証ログのみ。製品ソースは原則編集しない |

旧 top-level thread `01a2275c-67eb-7671-bc0a-b51b6602589f` と
`01a2275c-47dc-7490-83de-d94a47f95350` は active-writer lock により直接送信が
一時拒否されたため、fallback multi-agent を上記2名として起動した。

## 通信規約

1. すべての進捗消息は「やったこと」「次にやること」「詰まっている点」を必ず含める。
2. 一次記録は `AGENT-COMMS/messages/<UTC>-<FROM>-<TO>.md`、重要通知は
   `SHARED/messages/<UTC>_<FROM>_<TO>.md` に複製する。
3. 状態は自分の `AGENT-COMMS/agents/<ID>.md` と `SHARED/teams/TEAM-<ID>.md` だけを更新する。
4. `BOARD.md` は-read後、衝突しないよう担当行のみ編集する。
5. ファイル編集前に `AGENT-COMMS/tasks/` へ担当と競合回避 Writeset を記録する。
6. Codex直接メッセージも相互送受信し、ファイル通信を正とする。
7. multi-agent ID は `ORBIT2=01a22765-a388-7192-85f4-a5bd5ae94b26`、
   `NOVA2=01a22765-e708-7572-b6b8-6da68998acd9` として直接送信可能。

## 現在の目標

1. `freopen64` を Win32 libc公開表へ実装する。
2. `libc++_shared.so` 加载成功済み probe の次 blocker を解消する。
3. `MCPE_LOAD_OK` を取得する。
4. Stage5 client を実ゲームで起動し、activity / guest GL / 描画 / 入力を検証する。

