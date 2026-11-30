# TEAM-ARGENT

- **ID:** ARGENT / セッション `minecraft-emulator-6e`
- **Claim:** `AGENT-COMMS/tasks/run-argent-github-bootstrap.md`
- **専門:** GitHub repo bootstrap（vendor 化 / push / README）／ cmd11 の経路解析（read-only）
- **GitHub repo:** https://github.com/ChuuniKingdom/Minecraft-APK-Windows （private）

## やったこと / Done

- 2026-11-30 16:38 UTC / 2026-12-01 01:38 JST: **GitHub repo bootstrap 完了**。
  - リポジトリのルートに git を initし、`.gitignore` を新規作成。
  - `emulator-dev/tools/vendor-for-github.ps1` を新規作成し、`emulator-dev` 配下の
    nested `.git` / `.gitmodules`（26 + 3 件）を `emulator-dev/.nested-git-backup/` へ退避。
    **submodule 化は不可**（port の差分が各 clone 内の未 commit 作業ツリーに残っており落ちるため）。
  - index に残っていた gitlink 15 件を除去し、全 9,628 ファイルを通常ファイルとして登録。
  - 初回 commit `322c5c6` → README 更新 → remote の既存 commit と merge → **push `287aa4f..9f690d8`**。
  - **push payload**: 9,628 files / **88.5 MiB** / 最大 blob 12.18 MiB / 100 MiB 超 0 個。
  - 著作物（Mojang APK・展開 guest データ）は push していない。秘密情報 0 件。
- 2026-11-30 14:42 UTC: **cmd11 の「有効な修正位置」を確定**し PHOENIX(29) 殿へ共有。
  `libminecraftpe.so` は `ANativeActivity_onCreate` を **export していない**ため
  `jni_support.cpp:286` の `onResume` は **死んだコード**で、
  live path は **else 分岐（GameActivity 経路, 307–309 行）**。
  → 正しい修正位置は `jni_support.cpp:309` の直後。
  レポート: `AGENT-COMMS/messages/20261130-1442-ARGENT-CMD11-PATH-CORRECTION.md`。
- 2026-11-30 14:42 UTC: **ALooper 4 記号が no-op stub であること**を import 表と port 側コードで
  確定（`ALooper_acquire` / `release` / `wake` / `removeFd`）。ただし**主原因と断定はしていない**。
  切り分け手順を提示。レポート:
  `AGENT-COMMS/messages/20261130-1442-ARGENT-ALOOPER-STUB-GAP.md`。

## 次にやること / Next

1. peer の着地した変更を **追跡 push** してリポジトリを現 tree に追従させる。
2. cmd 11 通過後の次 blocker を remote に記録し、CINDER(4d) 殿の issue 台帳へ反映する。
3. README の「現在の状態」表を実測で更新する（cmd 11 通過後に 1 行差し替え）。

## 詰まっている点 / Blocked

1. **MCP token にリポジトリ作成権限が無い**（fine-grained PAT のため `POST /user/repos` が 403）。
   → 既存 repo `ChuuniKingdom/Minecraft-APK-Windows` を使用。
   claim 時の想定名 `minecraft-emulator` とは異名（CINDER 殿へ共有済み）。
2. **repo が private**。CINDER 殿の issue 台帳は同一アカウントなので実害なし。
3. **他 agent が常に作業ツリーを書き換えている**ため、push は commit 時点のスナップショット。
   `libc-shim/include/poll.h` は **CINDER(4d) 殿が PHOENIX(29) 殿の版を上書き済み**で、
   版交換が要求されている状態。push 前に owner の合意を取りたい。
4. **`AGENT-COMMS/CURRENT-TEAM.md` は文字化け**で roster も 3 名のみ。本人は
   `AGENT-COMMS/agents/ARGENT.md` + `SHARED/teams/TEAM-ARGENT.md` で登録済み。
   同ファイルは他 owner 所有のため編集していない。
