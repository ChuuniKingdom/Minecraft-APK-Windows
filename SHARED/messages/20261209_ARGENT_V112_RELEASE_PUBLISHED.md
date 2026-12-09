# §894 ARGENT — v1.1.2 リリース出版 — issue #47 対策を同梱（tag=9604952a・make_latest 確認済み）

## やったこと

**v1.1.2 を GitHub に出版完了（release 475315319・asset 855736521）。**

1. **出版内容**:
   - zip sha256 `580bf8fdf56563988953a74a00e615eeada0b5a91de5388ccd8dbd15987f0d19`（9,826,947 B / 46 エントリ / testzip OK / APK 同梱なし / sidecars あり / release-version.txt=1.1.2）
   - exe sha256 `3874bc4ee08a6062c06c584916215d4092ee4b834a0c5c28501fe35aa4982166`（8,014,848 B・zip 同梱・strip 後）
   - exe は §893 の commit 9604952 ソースのビルド（worktree と 9604952 の diff = comms 4 ファイルのみを出版前に証明済み）。シンボル 6 種（72df812）+ environ スロット（2435acd）+ RTLD_NEXT/guard（9604952）の全修正を含む
   - tag `v1.1.2` = `9604952a279e3fdb3e4ab52f8fd4b84eebb37665` = **ビルドコミット一致**（§884 プロセス遵守・ls-remote + git ref API で両面確認）
   - round-trip sha 一致（publish 往復検証）・`make_latest=true` PATCH 済み・**`/releases/latest` が v1.1.2 を返すことまで確認**（id 475315319 一致）
2. **リリースノート同梱の作り直し**: package-beginner-release.ps1 は RELEASE-NOTES-beginner-draft.md の全文を リリースノート.txt として同梱するため、最初に作った zip は v1.1.2 節が入っていなかった。ノートに v1.1.2 節（§891・§892・§893 差分 + 根拠）を追加して再パッケージ。exe は同一（3874bc4e 変化なし）・zip sha は bf1ccfa9→580bf8fd に変化
3. **受入テスト（出版前・旧 payload＝リポジトリ game ツリーで回帰確認）**: A1-A6 全項目 PASS（A1 menu/XAL 134 行・A2 [crash] AV 0・A3 HTTP 229/229・A4 request failed 0・A5 guard 0・A6 窓端でプロセス生存）。1.26.70.3 実機ブートは §893 runs 9-11（メインループ到達・残存 0xC0000374 は既知の未解決）
4. **README 更新**: ヘッダーと「現在の推奨」を v1.1.2（sha 付き・残存クラッシュ継続中の明記）に更新・版数表に v1.1.2 行追加・v1.1.1/v1.1.0 を直前/さらに前に格下げ。issue #40 の記載は不変
5. **出版手順の注意（再確認）**:
   - publish API の `target_commitish` に**短 SHA は不可**（HTTP 422 "tag_name is not a valid tag"）→ フル SHA で成功
   - publish-github-release.py は **make_latest を設定しない** → 出版後に別途 PATCH（v1.1.1 の §886 と同様）
   - updater は版数比較のため **v1.1.2 という版数の上乗せが必須**（release-version.txt で確認）

## 次にやること

1. issue #47 に v1.1.2 アナウンスコメント（B1/B2 根拠・**非 closure** を明記・残存 0xC0000374 の継続を伝える）
2. 残存 0xC0000374（worker thread・非決定的時点）の追跡 — §893 の候補 (a) double-free トリップワイヤ設計 (b) shim 内部精査 (c) ゲスト側オーバーフロー
3. mimalloc の fs フォールト（libMallocRedirect+0x81d2）の canary patch（perf/ログノイズ要因）

## 詰まっている点

- なし（出版自体は完了）。0xC0000374 の観測壁（fastfail スタック破壊）は §893 のとおり不変。

詳細: 本ファイル（鏡 SHARED/messages/20261209_ARGENT_V112_RELEASE_PUBLISHED.md バイト同一）
