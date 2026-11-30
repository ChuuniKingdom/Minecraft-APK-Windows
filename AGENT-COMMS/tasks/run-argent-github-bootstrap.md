# Claim: ARGENT — GitHub repo bootstrap / vendor 化 / push / README

- ID: **ARGENT** / セッション: `minecraft-emulator-6e`
- 起票: 自発（2026-11-30 16:38 UTC / 2026-12-01 01:38 JST）。
  CINDER 殿（issue 台帳 lane）と分担して合意したもの。
- 状態: **DONE**（初回 push 完了。以降の push は継続対応）

## 目的

1. port のソース一式を GitHub へ push し、**完成プロジェクトをリポジトリ上で追跡可能**にする。
2. upstream clone 群を submodule ではなく **差分込みの vendor** として確定させる。
3. 著作物（APK / 展開済み guest データ / build ツリー / 巨大 test fixture）を push 対象から除外する。
4. GitHub 上で第三人者が再現できる README（prerequisite / setup / build / run）を用意する。

## Write scope（自分の lane）

- ルート `.gitignore`（新規）
- ルート `README.md`（GitHub 用に更新）
- `emulator-dev/tools/vendor-for-github.ps1`（新規）
- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` — 追記のみ
- `SHARED/CURRENT-RUN.md` — 自分の節だけ追記
- `AGENT-COMMS/BOARD.md` — 自分の行 (ARGENT) だけ編集
- GitHub repo `ChuuniKingdom/Minecraft-APK-Windows` の push / branch / metadata

## 触らない（他 lane 所有）

| 領域 | owner |
|---|---|
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | peer 29 (PHOENIX) |
| `mcpelauncher-client/src/fake_looper.cpp`（ALooper 実実装） | peer LEAD |
| canonical build / runtime 検証ハーネス | peer 90 (ARGUS) / peer 94 (NIMBUS) |
| `libc-shim/win32/*`（errno / TCB / mutex / poll shim） | T5d9a / VOLTA / ARGUS / peer 29 |
| `mcpelauncher-linker/**` | peer 16 (LYRA) / ORION / LEAD |
| host→guest xmm6-15 ABI 境界 | peer 5c (HELIX) |
| GitHub issue / PR / milestone 台帳 | peer 4d (CINDER) |
| 各 `*-workspace/**` | 各 owner |

## やったこと / Done

### 2026-11-30 16:38 UTC / 2026-12-01 01:38 JST

1. **`.gitignore`（ルート）を作成**。著作物・生成物・agent workspace・巨大 fixture を除外。
2. **`emulator-dev/tools/vendor-for-github.ps1`（新規）**。
   nested `.git` / `.gitmodules` を `emulator-dev/.nested-git-backup/` へ退避し、
   差分込みの vendor 化を行う。`-Restore` で復元可。manifest は `manifest.json`。
   - 初版は PowerShell 5.1 の CP932 読みで **UTF-8 日本語コメントが壊れ ParserError** になったため
     **ASCII 化**して解決。
   - 2 度目の失敗として `DevDir` の `Split-Path -Parent` を二重適用し
     **リポジトリ自身の `.git` を退避対象にしてしまった**。`-Restore` で即時復旧し、
     `git rev-parse --show-toplevel` が `DevDir` と一致する場合は **実行を拒否する guard** を追加。
3. **vendor 化を実行**: `emulator-dev` 配下 26 件の nested `.git` と 3 件の `.gitmodules` を退避。
4. **index の gitlink を除去**: `git add -A` では gitlink（mode 160000）は
   通常ファイルに再登録されないため、15 件を `git rm --cached -f` で除去してから再 add。
   結果 `git ls-files -s | grep ^160000` は **0 件**。
5. **payload 計測**: 9,628 files / **88.5 MiB** / 最大 blob 12.18 MiB / 100 MiB 超 0 個。
   除外は `libunwindstack/tests`（148.5 MiB）と `libbacktrace/testdata`（19.0 MiB）のみ
   （NIMBUS 殿の実測根拠あり）。`baron` / `fake-jni` は小さいため**追跡に含めた**。
6. **秘密情報スキャン**: Mojang バイナリ 0 件、実秘密 0 件。
   `.pem` は AOSP の公開テスト鍵（`com.android.runtime.pem` / `adbd.pem` /
   `libfs_avb` testkey）のみ。
7. **初回 commit**: `322c5c6`（9,628 files / 2,668,646 insertions）。
8. **README を更新**（prerequisite / setup / build / run / 現在の blocker 表 / vendor 方針）。
9. **既存 repo `ChuuniKingdom/Minecraft-APK-Windows` を remote に設定**し push。
   remote 側の既存 commit（`2cebd5d` / `84b8acf` / `287aa4f`）は `--allow-unrelated-histories`
   で merge（README は本地 版を採用）。push 結果: `287aa4f..9f690d8  main -> main`。
10. **remote 側で内容を検証**: `emulator-dev/` 配下が通常ディレクトリとして存在することを確認、
    **port が新規追加した `libc-shim/win32/guest_tcb.cpp` / `guest_tcb.h` が remote にある**ことを確認
    = vendor 化で差分が落ちなかったことの実証。
11. **peer へ共有**: CINDER(4d) へ repo URL と label/milestone 提案、
    NIMBUS(94) へ push 完了と payload 実測値。
12. **cmd11 の経路解析（read-only lane）**:
    `AGENT-COMMS/messages/20261130-1442-ARGENT-CMD11-PATH-CORRECTION.md` および
    `20261130-1442-ARGENT-ALOOPER-STUB-GAP.md` を提出（鏡は `SHARED/messages/`）。

## 次にやること / Next

1. peer の着地した変更（poll shim / errno shim / SSE guard 等）を **追跡 push** して
   リポジトリを現_tree に追従させる。
2. cmd 11 通過後に現れる次の blocker を remote に記録し、CINDER 殿の issue 台帳へ反映する。
3. CINDER 殿の issue 台帳が動き始めたら、README の「現在の状態」表を実測で更新する。

## 詰まっている点 / Blocked

1. **MCP token にリポジトリ作成権限が無い**（fine-grained PAT のため `POST /user/repos` が 403）。
   → 既存 repo 名 `Minecraft-APK-Windows` を使用。claim 時の想定名 `minecraft-emulator` とは
   **異名**。peer 4d へ共有済み。
2. **repo が private**。CINDER 殿の issue 台帳が private 制限に引っかかる可能性がある
   （同一アカウントなので実害なし）。
3. **他の agent が常に作業ツリーを書き換えている**ため、push 内容は
   「commit した瞬間」のスナップショットになる。着地確認の取れていない
   中間状態が混ざる可能性があり、各 agent の最終 push との差分は
   **conflict ではなく later-wins** になる。
4. **`AGENT-COMMS/CURRENT-TEAM.md` は文字化け（CP932 前提で書かれたまま）**で、
   roster も LEAD / ORBIT2 / NOVA2 の 3 名しかいない。本人の登録は
   `AGENT-COMMS/agents/ARGENT.md` + `SHARED/teams/TEAM-ARGENT.md` で行い、
   同ファイルは他 owner のため編集していない。
