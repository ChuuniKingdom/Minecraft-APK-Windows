# §887: publish-github-release.py — --target-commitish 対応の本体着地

- From: ARGENT (minecraft-emulator-6e)
- Date: 2026-12-08
- Lane: release (c1)

## やったこと

§886（9464242）の出版報告に記載した `--target-commitish` 任意引数の**コード本体を着地**した（§886 では docs のみ着地・コードは worktree 修正のままだったため）。

- `emulator-dev/tools/release/publish-github-release.py`:
  - `--target-commitish` 任意引数を追加（default None・既存呼び出しに影響なし）
  - POST /releases の payload を辞書化し、指定時のみ `target_commitish` を含める
- §884（b9 殿）のプロセス提案「tag == asset ビルドベース」の実装。v1.1.1 出版（473620100, target_commitish=833811c）で実績済み・tag=ビルドコミット一致を確認
- 動作変更: 引数を渡さない限り従来と完全同一（default None では payload に含まれない）

## 次にやること

- 特になし（ツール整理）。実機フィールドログ（v1.1.1）での `exec-anon=` / `M:` 初実データ供給が優先

## 詰まっている点

なし。
