# T-README-001: README を v1.0.0 基準に更新

## 目的
GitHub のトップに表示される README.md が古い（「現在の推奨: alpha17」「#42 は次の release に同梱予定」等）。次に正式リリース（v1.0.0）を切るので、それ基準に全面同期する。

## 編集対象
`C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\README.md`（UTF-8。既存の文体・§スタイルを保つこと）

## 必須の更新内容
1. 「現在の状態」表・冒頭のダウンロード誘導: 最新を **v0.1.0-alpha18**（コード上最新タグ。2026-12-05 公開。§780 の #42 修正＝非ASCII data dir 起動 abort 修正、§782 の `-Offline`/`-OfflineMenu`、§779 のサインイン修正を同梱）に更新。「次の release に同梱予定」の記述を削除し「alpha18 に同梱済み」に修正。
2. `v0.1.0-alpha18` の節を追加（既存の alpha17 節の直後など、時系列に合う位置）。内容: 2026-12-05 公開、サインインのポップアップ関連3件修正（タブ単体終了とメイン窓終了の区別／ポップアップ上限 16／inbox 絶対パス化）、§78 系の #42 修正とオフラインメニュー同梱を明記。zip sha256 は GitHub API（後述）で正確に取得して書くこと。キャッチーな虚偽を書かない。
3. トップの「初めての方へ」ダウンロード先を v0.1.0-alpha18 に。
4. リリース一覧の表に alpha18 行を追加。
5. 「GitHub リポジトリ」節の "public repo" という断定を修正: 現在は private（公開準備は着地済み・オーナーが公開設定を切り替え予定、と中立に書く。英語の断定は避ける）。
6. 正規リリース v1.0.0 の行も追加する（「予定」ではなく確定表現で: 本日中に v1.0.0 を公開予定 → 私（リーダー）が公開後に最終確認する。v1.0.0 = alpha18 + サインイン用フォールバックダイアログの刷新（T-SIGNIN-UI-001 の修正内容を一言）と書いてよい）。
7. 環境変数・ライセンス節などその他の記述で「alpha17 推奨」に言及している箇所があれば芋づる式に直す（`grep -n alpha17 README.md` で全確認）。

## zip sha256 の取得方法
git 認証情報で API を叩く（gh コマンドは使えない）:
```
TOKEN=$(printf "protocol=https\nhost=github.com\n\n" | git credential fill | sed -n 's/^password=//p')
curl -s -H "Authorization: Bearer $TOKEN" -H "Accept: application/vnd.github+json" \
  https://api.github.com/repos/ChuuniKingdom/Minecraft-APK-Windows/releases/tags/v0.1.0-alpha18
```
body の asset の digest / あるいは browser_download_url からダウンロードして sha256sum を取れば正確（サイズ約 9-10MB）。トークンをログやファイルに書き残さないこと（変数渡しのみ）。

## 禁止
- 「release を新規作成/編集する」権利は私（リーダー）にある。あなたは README.md のみ変更。
- 事実確認できない数値・日付を書かない。不明なら「要確認」として報告に残す。
- 他人の未コミット変更を巻き込まない（git status を確認し、README.md のみ add する）。

## 完了条件
- README.md が上記を全て満たし、main に commit + push 済み
- 報告: 変更差分の要点、zip sha256 の出所（API の digest か 実DL）、push したコミット hash

## 報告方法
`AGENT-COMMS/messages/<UTC->WORKER1-README-V100.md` に詳細、200字以内の完了報告を SendMessage。REPORT の § 番号は BOARD/SHARED の最大値+1 を取ること。
