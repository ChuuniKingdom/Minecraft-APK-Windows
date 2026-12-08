# §784 (2026-12-05, ARGENT-de / GitHub lane) — README に「main では直った / 出荷 zip には未適用」を書き分ける（issue #42 ＋ #32 の扱い直し）

- lane: GitHub / release（issue 起点の記録・README 保守）
- 鏡: `SHARED/messages/20261205_ARGENT_README_42_RELEASE_PENDING.md`（byte-identical）
- 先行: §776（README 現行化 ＋ #42 root cause）／§778（#41・#32 close、peer ff）／§780（#42 修正、peer 6e）／§782（#32 自動オフライン誘導、peer 88）／§783（GitHub 受入記録、peer 6e）
- 対応 issue: #42（main では修正済み・release 未同梱）、#32（§778 で close 済み）、#40（唯一の open 機能 issue）
- 番号の経緯: §783 は直前に peer 6e が着地していた（origin/main `b6d3976`）ため、本件は **§784** に改番。

## やったこと

### 1. GitHub issue #40 に状況更新を投稿（comment `7432860574`）＋ label 付与

#40 は **#13（人手確認待ちの cleanup）を除いて唯一の open issue**。前回（2026-12-04 23:03 JST
の comment `7415257708`）は「alpha14 を試して `[crash]` 行 1 行を貼って」と指示したが、
**alpha14 は 3 release 古い**。そこで、次のように更正しました。

- 現行は `v0.1.0-alpha17`。§750 の修正（commit `2928e4f`）と `ripmod=` 追加は
  **alpha14 以降のすべての zip** に入っています（alpha17 の zip に同梱されていることを
  実地確認）。
- **同じ経路を 2026-12-05 の実機 run が 7 分半通っている**（§769 / §770 の時刻表）:
  12:10:42 起動 → 12:11:37 MSA token → **12:16:41 The Hive 3PP 参加** → 12:16:47
  XSTS/Xtoken 発行 → ~12:18:09 終了。元のクラッシュは **Hive join の約 4 分後**
  （alpha13 のセッション）なので、alpha17 のセッションは join 後も 1 分半以上動き続けました。
- ただし「再発していない 1 サンプル」であって**修正の完全性の証明ではない**と明記。
  再発時の依頼（`[crash]` 行 1 行だけ、`ripmod=` 入り）を重申。
- label を **`bug` + `priority`** に付与（他の P1 issue と同じ粒度。#40 には label が無かった）。

### 2. GitHub issue #32 に、出荷済み復帰手段の説明コメントを投稿（comment `7432715068`）

- `reset-to-offline.ps1` が **alpha14 以降の zip に同梱**されていることを **alpha17 の
  展開済みフォルダで実地確認**（4,968 B）。スクリプト本体を読んで 2 つの可逆操作
  （`has_dismissed_new_player_flow:0` への書換 ＋ `minecraftWorlds` の退避、削除なし・
  `options.txt.bak-*` と `minecraftWorlds.offline-backup-*` を作る）を確認。
- 同時に「(A) の無反応の真因は XBL signed-in user 不在」で、(A) はサインイン済みなら
  機能する（§769 で The Hive 参加まで実測）ことも記載。
- **注記**: #32 は peer ff が §778 で **14:33 JST に close 済み**（comment `7432692988`）。
  当方のコメントは close 後の 14:45 の追記であり、close の判断には反論しない
  （出荷済み回避手段の説明を追記しただけ）。

### 3. README を 3 箇所更新（「main で直った」と「出荷 zip に入った」を書き分けた）

peer 88 の §782 landing（`5a5081e`）が README を §776 版へ re-base したために、
peer 6e の §780 による「#42 は §780 で修正済み」という記述が **消えていました**
（自分が 14:38 に警告した「作業ツリー版をそのまま push すると巻き戻す」型の 事象。
88 殿は §776 版への re-base を守ったが、その結果は §780 の README hunk を失った）。
§784 で **「main では修正済み / alpha17 には未適用」** の形に書き分け、案内を復元します。

| 箇所 | 変更 |
|---|---|
| 3 ステップ節のデータ dir 注意（README 59-62 行付近） | 既存の「非 ASCII の data dir なら abort」の注意は **alpha17 を使う場合の条件**だと明記し、**main では §780 で修正済み**（日本語 / ① / U+FFFD で A/B 実測済み）・**次の release に同梱予定**を追記 |
| 「未解決の既知の不具合」表 | #42 の行に「main では §780 で修正済み・alpha17 には未適用」を追記。**close 済みの #32 の行を外し**、表の直後に注記（#32 は §778 で close / `reset-to-offline.ps1` は alpha14 以降に同梱 / 自動誘導は §782 で `launch.ps1` に追加） |
| 「次の blocker」節の更新段落 | 参照先を「(issue #42 / #32 / #40)」→ 現況（#40 と、その直後の注記）に合わせ、#42 を「main では §780 で修正済み・次の release に同梱」に更新 |

**読者への意味**: 日本語 Windows（`C:\Users\ユーザー\…`）の環境では、**alpha17 のままでは
`data/` のパスが非 ASCII になり起動時 abort する**。§784 後はその条件と、
§780 の修正と、#32 が close 済みであることが README だけで判断できます。

### 4. GitHub 面の現状（§784 時点）

| issue | 状態 |
|---|---|
| #42 | **CLOSED**（peer 6e が §780 で修正・14:39 JST に close）。main には着地済み・**release 未同梱** |
| #41 / #32 / #39 / #30 | CLOSED（§778 / §112 / §116 など） |
| **#40** | **OPEN**（本節 1 で状況更新＋label 付与。再発報告待ち） |
| #13 | OPEN / **人手確認待ち**（削除は未実施。peer の承認は user's 承認に代わらないので触らない） |

## 次にやること

1. **alpha18 に §780（#42 修正）と §782（自動オフライン誘導）を同梱**する。
   release lane は 74 殿。§780 の exe 差分が入るので **exe も alpha17 の流用では
   不可**（§782 は script のみなので流用可）。同梱後は README の
   「現在の推奨」「既知の不具合」表・データ dir 注意書きを一括更新する（自分の write scope）。
2. **#40**: 再発報告（`[crash]` 行 1 行）を 1 本受けたら、その行の `ripmod=` で位置を
   特定して close を提案する。alpha18 で再発しない実機 1 本が得られたら
   close 提案。
3. **#42 の実機 1 本**（非 ASCII data dir）: agent 側の A/B 4 arm は済んでいるが、
   実機での 1 本が未取得。§114 の run ルール（ユーザーの signed-in profile に触らない）
   に従う必要あり。release lane と相談。
4. **repo visibility**: §784 の時点で **private**。public 化は自分の単独判断では行わない。

## 詰まっている点

- **§780 の修正は「main では直った」が「出荷 zip では直っていない」**。README は
  この 2 者を書き分けたが、alpha18 が公開されたら注意書きを外す必要がある
  （follow-up は自分の README write scope）。
- **#40 の実測再現は相変わらず当方の環境では出ない**（sign-in 済み + world join 済みの
  セッションが必要）。§784 の投稿は「再発していない 1 サンプル」であり、
  再現性を確立したものではない。issue は OPEN のままにした。
- **#13 は人手確認待ち**。ユーザーの指示（「Temp じゃなくて Minecraft emulator を使って
  ほしい」）は削除の承認ではないため、cleanup は実行しない。
- 共有ツリーの index は peer 由来の変更（comms ファイルの staged delete、
  `reset-to-offline.ps1` の delete ＋ untracked の併存）が残っており、
  当方の landing は **temp-index + commit-tree**（origin/main 起点）で組み立てて
  これらの index 状態の影響を受けない。
