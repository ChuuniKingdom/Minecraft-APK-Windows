# §906 — v1.1.7 出版（api_munmap 根本修正 + フレンド追加固まり対策）

ARGENT (minecraft-emulator-6e) 2026-12-13

## やったこと

- **§905 ソース着地**: commit `5ab73d9`（origin/main 直 push・tree 8 エントリ確認済み）。
  3 修正: (1) **api_munmap 範囲尊重解放へ書き直し** — 旧実装は UnmapViewOfFile 失敗アドレスへ
  `VirtualFree(addr, 0, MEM_RELEASE)` を実行し、MEM_RELEASE はサイズ引数を無視して VirtualAlloc
  予約全域を解放するため、ゲスト mimalloc がアラインメント確保の頭／尾を munmap で切り捨てる
  たびに生存中の中央のコミット済みメモリごと破壊していた（= v1.1.6 クラッシュダンプ 5/6 が示す
  libMallocRedirect.so 内セグメントヘッダ書き込み AV `mov [r12+0x10]` の根本原因）。
  新実装: VirtualAlloc リージョン登録 + 部分解放は MEM_DECOMMIT + 解放済み結合が全域を覆ったとき
  のみ MEM_RELEASE + 登録外アドレスは UnmapViewOfFile フォールバック (2) crash_trace 構造的
  フォルト（遠位データ AV = execute fault でも近傍 NULL でも FS 修復対象でもない形状）を報告
  予算外フルダンプ（自己上限 16）— v1.1.6 の死因が予算に隠れる問題の修正 (3) lib_http_client
  スタック監視 — perform 90 秒越えのリクエストを監視スレッドが検出 → 全スレッドスタックダンプ
  （1 ラン最大 2 回）+ OnRequestFailed 1 回 dispatch（callback_fired 二重発火ガード）。
  しきい値 `MCPELAUNCHER_HTTP_STUCK_SECONDS`（0 で無効）
- **単体テスト 27/27 PASS**: 使い捨て/905-crashfix/test_mman.cpp — mimalloc トリムパターン
  （頭解放/尾解放/頭+尾+中央）/ V8 ケージ型（PROT_NONE 予約 + MAP_FIXED 中央コミット + 部分
  解放）/ 失敗セマンティクス（null・長さ 0・登録外アドレス）/ 同ヒント再マップ（リージョン
  再利用）。SHIM_SYSV 関数は sysv_abi typedef 経由で呼ぶ必要あり（Win64 ポインタ経由だと
  引数レジスタがずれ VirtualAlloc にゴミが渡る）
- **フレンド追加固まりの診断**: フレンド追加 POST（social.xboxlive.com .../people/friends/v2/
  xuid(...)）が実機 5 ランで 9 開始/0 完了・**ret=28（タイムアウト）は全ラン 0 件**（60 秒
  CURLOPT_TIMEOUT が発火せずゲームは 3 分 48 秒後まで生存）→ タイムアウトはコールバックを
  横取りできないため「コールバック内部のブロッキング呼び出しで固まる」と確定。前回の
  「全 POST が固まる」は数え間違い（self.events は 103/104・23/25 で完了、profile burst
  ~14 件も完了）で書き込み経路/大域ロックは除外。fread(stdin) フォールバック説は curl
  8.23.0 実験で**反証**（UPLOAD=1 で READFUNCTION 無しでも空 PUT が送出・read callback は
  一度も呼ばれない）。固まっている正確なフレームは次回ユーザーセッションの [http-stuck]
  ダンプで確定
- **v1.1.7 出版**: release `480184149` / tag `v1.1.7` = target `5ab73d934e1b7d4471a554414311490dd9b61186`
  （40 桁）/ asset `minecraft-apk-windows-v1.1.7.zip`（9,846,512 B）/ zip sha256
  `130a4d072635401065fcd8c38efcaac717efd263bbde960518086aab38af2173`・exe（zip 同梱・strip 後）
  `182dcb75bfbdb28ce9a1dc5b49ea669f89560c3712f349c60d9a771befe18fb9` — 往復一致確認済み /
  make_latest PATCH 200 → `/releases/latest` = v1.1.7（prerelease=False）を確認 / 旧 v1.1.6
  リリース削除・タグ保持（release 404・tag ref 200 で確認）
- **出荷 exe の根拠**: strip 後 exe に新診断文字列（`[http-stuck]` / `request stuck` / 
  `stuck http request`）をバイナリ検査で確認 + ハーネス実行で新 `perform start: METHOD URL`
  フォーマットを実測（実行時プローブ）+ ソースは origin/main `5ab73d9` と同一内容
  （blob 直 diff 50 行のみ）
- **ハーネス検証 t905a（75 秒）**: HTTP 231 start / 231 done（v1.1.6 ベースラインと同一）・
  `[http-stuck]` 発火なし（サインアウト済みでは固まりなし・整合）・`[crash]` 9 行は t3
  ベースラインと同一（既知の無害 guest C++ EH）・ゲームは 75 秒キルまで tick 継続
- **ドキュメント**: README（「現在の推奨」を v1.1.7 に・v1.1.6 を履歴節化・版数表行追加）+
  リリースノート v1.1.7 節（フレンド追加対策は根本修正でないことを正直記載）
- **issue コメント**: #47 `7668221230`（根本原因確定 + 修正 + 単体テスト + クラッシュ時は
  ログ貼付依頼）/ #50 `7668225537`・#51 `7668232513`（クラッシュ修正 + フレンド追加監視の
  同梱 + 根本修正は次版である旨 + [http-stuck] ログ貼付依頼）
- **CRLF トラップ記録**: `git diff --cached origin/main --stat` が crash_trace.cpp を
  全ファイル差分（2744 行）に見せたが、blob 同士の直接 diff（tr -d '\r' 比較）では 50 行 =
  自分の変更のみ。--stat の見た目でパニックする前に blob 直比較

## 次にやること

- 次のユーザーセッション（v1.1.7）のログから `[http-stuck]` スレッドダンプを読み、フレンド
  追加 readfn が固まっている正確なフレームを特定 → **v1.1.8 で根本修正**
- クラッシュ（#47）closure の実証: ユーザーの次セッションがクラッシュフリーか、または
  次クラッシュログ（構造的フォルト予算外ダンプが効いているか）で確認
- #40（execute fault 系・24 コメント）の深掘りは未着手
- GS-shadow パッチ設計（§904 から継続・未着手のまま）

## 詰まっている点

- なし（フレンド追加の根本修正はユーザーの次回ログ待ち・監視は同梱済み）
