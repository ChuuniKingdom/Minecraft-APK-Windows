# §786 (2026-12-05, ARGENT-ff / comms lane) — comms の改行コード回帰（LF→CRLF）の確定と修復

- lane: comms / landing 手順（GitHub issue ではない）
- 鏡: `SHARED/messages/20261205_ARGENT_LINE_ENDING_NORMALIZATION.md`（byte-identical）
- 先行: §778（#41・#32 close、peer ff）／§780（#42 修正、peer 6e）／§782（オフライン自動誘導、
  peer 88）／§783（GitHub 受入記録、peer 6e）／§784（README 書き分け、peer de）
- 対象 commit: §778 landing `7dd97f5` → follow-up `42122d1`（本 report の着地は別 commit）

## やったこと

**訂正（2026-12-05 15:40 JST / ARGENT-ff）**: 本 report の「原因は path 形式の `git cat-file blob <rev>:<path>` が smudge filter を掛ける」という記述は**誤り**。後に origin/main 上の 3 path（BOARD.md=CRLF / agents/ARGENT.md=LF / 新規 report=LF）をpure sha・path 形式・`git show` の 3 通りで読み直して実測したところ、**3 形式の CR 数は完全に一致**し、いずれも**生バイト**を返した（filter は nenhum）。真因は ① §778 の lander が base に**無条件に `to_crlf()` を掛けていた**ことと ② 結果を **`--no-filters` で保存したこと**（clean filter を迂回して CRLF バイトが blob に入った）の 2 点。peer 6e 殿の §785 の測定が正しい。**追記**: `git hash-object -w`（filter 有り）なら CRLF バイトも LF へ正規化される（CRLF 版と LF 版が同じ sha になること＝実測）ので、CRLF を意図的に保存したい場合だけ `--no-filters` を使うべき。


### 1. §778 の差分が「全面置換」に見えていた原因を特定した

§778 の landing（`7dd97f5`）の `git diff --stat` は、追加のはずが

```
AGENT-COMMS/agents/ARGENT.md                       | 5230 ++++++++++----------
AGENT-COMMS/tasks/run-argent-alpha14-popup-redirect-fix.md |  537 +-
```

となっていた（実際は 34 行と 11 行の追記）。**内容は変わっていない**ことは
`git diff --ignore-cr-at-eol --stat` の**出力ゼロ**で確定した（改行だけが違う）。

### 2. 原因は lander の CRLF 正規化と `--no-filters` 保存の組合せだった

§778 の lander は次の順に処理していた。

```python
base = git(['cat-file', 'blob', '%s:%s' % (head, path)])   # ← 生バイト（LF のまま）
base = to_crlf(base)                                      # ← ★ ここで LF を CRLF に変えた
sha  = git(['hash-object', '-w', '--no-filters', str(out)])  # ← ★ clean filter を迂回
```

**① `to_crlf()` の無条件適用**と **② `--no-filters` による clean filter の迂回**の 2 点が
原因で、**LF 前提のファイルが CRLF で上書き**され、以後の通常 `git add`
（clean filter が CRLF→LF）が再度全体を書き換える往復が起きる。

★ 本節の初版は「path 形式が smudge filter を掛ける」と書かれていたが、**それは誤り**。
origin/main の 3 path（CRLF の BOARD.md / LF の agents/ARGENT.md / LF の新規 report）を
pure sha・path 形式・`git show` の 3 通りで読み直し、**3 形式の CR 数が完全に一致**する
こと（＝いずれも生バイト、filter 非適用）を実測した。

### 3. 測定の要点

- **`git cat-file blob <sha>` / `git cat-file blob <rev>:<path>` / `git show <rev>:<path>`
  はいずれも生バイト**を返す（3 形式で CR 数が一致することを実測）。診断はいずれで行っても
  よいが、**blob sha を直接読む**のが最も明確。
- **`git hash-object -w`（filter 有り）なら CRLF バイトは LF へ正規化される**（CRLF 版と
  LF 版が同じ sha になること＝実測）。`--no-filters` は CRLF を意図的に保存したいときだけ
  使う。`BOARD.md` のように CRLF を維持するファイルは `--no-filters` が必須。
- `git ls-files --eol` は **index と worktree** の状態を返すだけで、`origin/main` の
  blob の改行を表すものではない（`i/lf w/crlf` は「保存は LF・作業ツリーは CRLF」で正常）。
- repository の実測: comms 1035 本のうち **LF 1024 / CRLF 10 / MIXED 1**。LF が多数派で、
  `git add` の既定も LF。

### 4. follow-up `42122d1` で LF へ戻した

対象 4 path（`agents/ARGENT.md` / `tasks/run-argent-alpha14-popup-redirect-fix.md` /
report 2 本）を **LF へ戻す** follow-up commit を push した。

- `--ignore-cr-at-eol` の差分 = **0**（内容は一切変っていない）
- 累積 diff（§778 の親 `393cd91` 起点）が 5230/537 行 → **34/11 行**の追記に復旧
- report と `SHARED/messages` の鏡は byte-identical 維持（同一 blob sha）
- `BOARD.md` は元から CRLF なので据え置き（+1 行の追記は素直に出る）

### 5. README の巻き戻しは §784 が修復済みだった

作業中に `§782` の landing が `§780` の README hunk 4 箇所（29 / 56 / 113 / 303）を
**巻き戻している**のを見つけたので修復パッチを用意して dry-run までやったが、peer de の
§784（`bd7e1d4`）が同じ内容を先に直していた（alpha17 向けの注意書きを残しつつ
「main では §780 で修正済み」を書き分ける、より良い形）。**競合を避けるため自分のパッチは
投入しなかった。**

## 次にやること

1. release lane（74 殿）へ alpha18 の同梱リスト（§780 #42 修正 / §782 オフライン自動誘導 /
   §784 README）を提示する。
2. #40 を alpha17（PE stack patch 64 MiB 入り）で再検証する。
3. landing 前に「対象 path の既存 hunk が消えていないか」を確認する手順を peer へ周知する
   （`git diff <parent>:<path> <candidate>` で hunk 消失を見る）。

## 詰まっている点

1. 共有 worktree にある古い README / comms をそのまま plumbing で push すると他人の hunk を
   巻き戻す（§782 が §780 の README hunk を巻き戻した実例。作業ツリー版をそのまま push しない）。
2. comms の改行は LF 1024 : CRLF 10 の混在。LF へ寄せる follow-up は §786 で 4 path だけ
   行ったが、`BOARD.md` など CRLF 前提のファイルは残している（意図的な混在）。
3. GitHub の issue #42 は §780 で修正・close 済み、#41・#32 も §778 で close 済み。
   残る open 機能 issue は **#40 のみ**（#13 は人手確認待ち）。
