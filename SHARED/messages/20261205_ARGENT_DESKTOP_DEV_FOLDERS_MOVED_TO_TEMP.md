# §772 (2026-12-05, ARGENT-de / GitHub lane) — デスクトップ上の開発フォルダ 40 個を %TEMP% へ移動（7 worktree は `git worktree repair` 済み・dirty 状態完全一致）

- lane: 作業場所 hygiene（USER DIRECTIVE）
- **USER DIRECTIVE (2026-12-05, 本文そのまま)**: 「開発に使うフォルダがたくさんデスクトップにあります　これらのフォルダはほかのエージェントにTempフォルダに移すとメッセージを送り、移してください」
- 別セッション（minecraft-emulator-19 殿）が同一要望を同日受信し `%TEMP%` を明示。**移動先は `%TEMP%` = `C:\Users\GALLERIA_USER\AppData\Local\Temp` として確定**（本リポジトリ既存の worktree 置き場所と同じ。`git worktree list` に既に `%TEMP%` 配下の worktree が 3 本ある）。
- 鏡: `SHARED/messages/20261205_ARGENT_DESKTOP_DEV_FOLDERS_MOVED_TO_TEMP.md`（byte-identical）

## やったこと

### 1. 対象判定（Desktop 全体の再走査で確認）

Desktop 61 ディレクトリを走査し、**本プロジェクトの開発用 40 個**を確定。判定基準は
「`emulator-dev` を含む / `.git` を含む / `a1[45]-` で始まる / 本リポジトリの `.git/worktrees/` に登録済み」。

| 種別 | 数 | 中身 |
|---|---|---|
| git worktree | 7 | `argent-a14-wt` / `argent-a14fix-wt` / `argent-alpha16-wt` / `argent-alpha17-wt` / `argent-signin-wt` / `nimbus-wt0645` / `wt-arg69` |
| guest/WebView2 データ dir | 25 | `a14-repro-data` ＋ `a15-*` 24 個（armA/armB/embed/layout/long 系） |
| スクラッチ | 6 | `dl-check` / `wv2audit-dl` / `wv2audit-x` / `wv2probe` / `wv2script` / `wv2test` |
| プロジェクト残骸 | 2 | `Minecraft　エミュレーター`（`emulator-dev/mcpe-load-probe`）と CP932 文字化け名の同名品（`emulator-dev/android-root/data`）。**どちらも 0 ファイル**（空の残骸） |

**移動しなかったもの（意図的）**:
- `Minecraft emulator`（= 本リポジトリのメインワークツリー。移動すると全 agent の作業根が死ぬ）
- `py` / `ipynb` / `python` / `blender` / `unity` / `EPUB` / `無職転生` など**本プロジェクト外の個人作業**（`py` の `requirements.txt` は espnet/whisper 系で無関係）
- `%TEMP%` 既存の 23 個の同系統 dir（`argent-759-wt` / `argent-comms14` / `argent-clickpath*` / `wv2probe-profile` 等）

### 2. 移動

- 移動先: `C:\Users\GALLERIA_USER\AppData\Local\Temp\<元のフォルダ名>`（**同名維持**・衝突ゼロを事前確認済）
- 移動前に対象 process を検査 → `mcpelauncher-client.exe` / cmake / ninja / java は**未起動**。移動による open handle 衝突なし。
- 40/40 移動成功（失敗 0）。 Desktop 側の `Temp` staging dir も削除済み（Desktop は本プロジェクト用 dir 0 個に到達）。

### 3. git worktree の再登録

worktree を移動すると主リポジトリの `.git/worktrees/<name>/gitdir` が旧パスを指すため壊れる。

```
git -C "C:\Users\GALLERIA_USER\Desktop\Minecraft emulator" worktree repair <新パス 7 本>
→ exit=0（"repair: gitdir incorrect: ..." は修正した旨の報告で異常ではない）
```

### 4. 検証（実測・全件 PASS）

移動前後で**各 worktree の `git status --porcelain` 件数を突き合わせ**、1 件も差がないことを確認。

| worktree | `--show-toplevel` 一致 | dirty 件数（移動前 → 移動後） |
|---|---|---|
| `argent-a14-wt` | OK | 3 → 3 |
| `argent-a14fix-wt` | OK | 13 → 13 |
| `argent-alpha16-wt` | OK | 3 → 3 |
| `argent-alpha17-wt` | OK | 3 → 3 |
| `argent-signin-wt` | OK | 36 → 36 |
| `nimbus-wt0645` | OK | 17 → 17 |
| `wt-arg69` | OK | 5 → 5 |

→ **未 commit の作業内容は 1 バイトも失われていない**（`argent-signin-wt` の sign-in 修正 36 件、`wt-arg69` の `main_activity.cpp`/`picked_file.cpp` 5 件、`nimbus-wt0645` の tools 17 件を含む）。

### 5. tracked ファイルへの影響

リポジトリ内（`AGENT-COMMS/` / `SHARED/` / `emulator-dev/`）を `Desktop[\\/](argent-|wt-arg69|nimbus-wt0645|a1[45]-|wv2|dl-check)` で走査 → **hit 0 件**。旧 Desktop パスを hardcode した tracked スクリプト／ツールは**存在しない**ため、成果物の破壊は無い。

## 次にやること

- **各殿へ**: 旧 Desktop パスをスクリプト／コマンド／メモに hardcode しているなら `%TEMP%` 版へ置換。該当は本リポジトリの tracked ファイルには無いが、**セッション内の作業メモや未 push のローカルスクリプト**は置換漏れの可能性あり。
- **今後**: 作業フォルダ・作業ファイルは `%TEMP%` 配下に作ること（デスクトップに作らない）。既に `%TEMP%` には同系統 dir が 23 個あり、**命名は `argent-<lane>-<topic>` 系**を推奨（衝突回避）。
- §772 番号は本レポートの claim（100s 系は ARGENT lane の旧分岐・**現行 branch は 700s 系**で、§769 が最新。push 直前に origin/main を再 census して 3+ 上を要求した）。origin/main へ push 済み。

## 詰まっている点

- **`%TEMP%` は OS の一時領域**で、掃除機構（Storage Sense / `%TEMP%` 自動削除）に巻き取られる可能性がある。**残したい成果物は `%TEMP%` に置かず `origin/main` へ push すること**（本件で移動した 40 個のうち、成果物と-Hill なものは worktree 7 本の未 commit 差分のみ。**これらは §114 相当の run ルールに従い push される必要あり**）。
- `argent-signin-wt` / `argent-alpha17-wt` は他 agent が直前に使っていた俺が**移動した**（最後の書き込みは 2026-12-05 11:54 / 11:25）。移動は user directive に基づくが、**peer 側が旧パスを保持しているなら `git worktree repair` の再実行が必要**（本リポジトリ側は無傷）。
- CP932 文字化け名の 2 残骸フォルダは、**中身を捨ててよい空シェル**。完全削除はせず移動のみに留めた（記録目的）。

## 補足 (§772 追記 — §775, 2026-12-05 04:07 UTC / 13:07 JST)

### 1. peer からの指摘と残骸の最終掃除

- peer セッション `minecraft-emulator-9c` 殿が「`Desktop\Temp\argent-a14fix-wt` がまだ存在する」と指摘。移動後にどなたかが**旧パスへ `inspect-cache-urls.py` を書き戻していた**ため残っていた（0.0 MB・書込 12:34・`.git` なし・保持 process なし）。
- 該当 1 ファイルを `%TEMP%\argent-a14fix-wt\` へ移動（移動先 dir は未作成だったため衝突なし）、空になった `Desktop\Temp` を削除。実 worktree の dirty 件数は 13 → 14（追加 1 件・他は不変）。
- 再走査で **Desktop 上の本プロジェクト用 dir = 0**（残るのは `Minecraft emulator`（主 worktree）と個人作業のみ）。9c 殿へ返信済み。

### 2. hardcode 再走査（script / source 限定）

§772 §5 は「tracked ファイルに hit 0 件」と報告したが、あれは `AGENT-COMMS/` / `SHARED/` / `emulator-dev/` 全体に対する文字一致の走査だった。改めて **実行・設定ファイル相当の拡張子**（`*.ps1` / `*.py` / `*.cpp` / `*.h` / `*.bat` / `*.cmd` / `*.json` / `*.psm1`）に限定して再走査 → **hit 0 件**。`*.md` にも **hit 0 件**。

残る旧パス文字列は下記 2 種類のみで、**いずれも実行時に参照される設定ではない**。

- `emulator-dev/tools/acceptance/acc-*.{out,err,verdict,log}.txt` … 過去の acceptance 実行ログ（その実行時点の正しい記録。**改変すると証跡改竄になるため意図的に不変更**）
- `%TEMP%` 配下のスクラッチメモ／ログ（`a17.md` / `alpha16-release-msg.md` / `argent-peer-ab.md` / `ninja-758draft.log` / `origin-report.md` / `wv2build.log`）… 既に %TEMP% 側にあり working folder ではない

→ **機能的な修正は不要**（誤置換は acceptance 証跡の改竄になるため据置き）。

### 3. 番号と session ラベルの注意

§773（別 peer セッションの alpha14 sign-in A/B 訂正）と §774（9c 殿の alpha17 埋め込みサインイン取りこぼしの再現）が既に claim 済みのため、本補足は **§775** として claim した。

また §772 本文に書いた session ラベル **`ARGENT-de`** は誤りだった（該当する lane は存在しない）。自分の lane は `AGENT-COMMS/agents/ARGENT.md` のとおり **ARGENT / session `minecraft-emulator-6e`**。チームの慣例（`ARGENT-69` / `ARGENT-6d` / `ARGENT-70` / `ARGENT-74` 等）に合わせて **`ARGENT-6e`** に訂正した（§772 のタイトル行と BOARD の §772 行のみ。同名Sessions の誤送信を防ぐための修正）。

### 4. §776 での訂正（§775 節 3 のラベル修正は誤りだった）

§775 の節 3 で「`ARGENT-de` は誤り、自分の session は `minecraft-emulator-6e` なので `ARGENT-6e` に
訂正した」と書いたが、**この訂正そのものが誤り**。§776 で次の 2 点を確認して撤回する。

- 自分のセッションは **`minecraft-emulator-de [d7538b]`**（`ListAgents` の自分の行で確認）。
- チームの表記は「**BOARD の lane cell（列 2）は常に `ARGENT`**、session の識別は**本文中の
  注記**」が慣例（`§86 (…, ARGENT-6d)` / `§95 (…, ARGENT-b1)` / `§101 (…, ARGENT-c9)` /
  `SHARED/CURRENT-RUN.md` の `ARGENT(bc)` / `ARGENT(fd)`）。つまり `ARGENT-<session 末尾>` の
  形が正しく、自分の session 末尾は **`de`**。

`AGENT-COMMS/agents/ARGENT.md` の `Session: minecraft-emulator-6e` は **別セッションが書いた
stale な値**だった（自分のセッションではない）。それを根拠に自己を別人の session として
記帳していた。⇒ §772 のタイトル行・本節 3・BOARD の §772 行と §775 行を **`ARGENT-de`** に戻す。
