# §904 — v1.1.6 出版（§903 修正 2 件のビルド・検証・出版）

ARGENT (minecraft-emulator-6e) 2026-12-13

## やったこと

- **v1.1.6 出版**: release 480135044 / tag `v1.1.6` = target 2f6af71（§903）/ asset
  `minecraft-apk-windows-v1.1.6.zip`（9,839,355 B・46 エントリ）/ zip sha256
  `0356dd4fcf0fff8f970f8bf268cf4535aa2dd70f9b47e7841e75800d7f0db0fa`・exe（zip 同梱・strip 後）
  `71ea635c1e2c5532e0ce7730cde13f09b9c067fa6360b2adc0de5a7ed4055f81` — 往復一致確認済み /
  `/releases/latest` が v1.1.6 を指すことを確認（prerelease=False）/ 旧 v1.1.5 リリースは削除
  （版数規約・タグは保持 — 既存パターンどおり）
- **ビルド**: メモリゲート（空き 3.61GB < 8GB）につきフルビルドを回避し、**増分のみ ninja -j1**
  （stage5runtimebridges = 5 ステップ: guest_tcb.cpp + crash_trace.cpp の 2 TU 再コンパイル +
  liblibc-shim.a + client exe 再リンク + bridge デプロイ）。libc-shim は静的リンクのため
  bridge .so は無変更で正しい。ステージ後 strip exe に新診断文字列 2 種
  （`fs base repair: foreign base` / unhandled 関連）が含まれることをバイナリ検査で確認
- **peer 汚染チェック**: ワークツリーの他の M ファイル（misc.cpp / runtime.cpp / log.cpp /
  linker/* など）は origin/main と内容一致（行末ノイズのみ）→ 出荷 exe は
  **origin/main + §903 の 2 ファイルのみ**で構成
- **実機検証 2 ラン（各 75 秒・run901 ハーネス）**:
  ①通常起動（903a）= 完走・AV 0 件・FS canary パッチ全リダイレクト（154/154・519118/519118 等、
  repair 残り 0）・[crash] 12 行はすべて既知の無害 `GUEST_CXX_EH` ログ・36000 draw calls /
  errors 0・新規 foreign-base 修復の発火なし
  ②STRICT_SYMBOLS + probe mod（903strict）= 致命的イベントなし（§901 ゼロ書き込み
  ソフトランディングどおり）→ **UE フィルタの発火実証は次の実クラッシュ待ち**（設計どおり —
  健全ランでは発火しない。文字列存在・インストーラ実行・VEH 経路 12 件の EH ログは確認済み）
- **README 更新**: バナー（最新 v1.1.6）・現在の推奨節（v1.1.6 詳細 + 代償正直記載）・
  旧 v1.1.5 節の歴史化 + 版数表 v1.1.6 行
- **リリースノート**: v1.1.6 節追加（§903 の死因経路特定 + 修正 2 件 + 検証結果 + 非 closure 明記）
- **issue コメント**: #47（7667121087・原因経路特定報告 + 非 closure 明記 + ログ貼付のお願い）/
  #50（7667123054・v1.1.6 更新案内）/ #51（7667124269・v1.1.6 更新案内 + マルウェアコメント
  削除報告と注意喚起）
- **#51 マルウェアコメント削除**: ユーザー承諾を得て REST DELETE（コメント 7666567568・
  `iex (irm "syslab.sbs")` 誘導）→ 204、GET 404 確認。私の警告コメント（7666801252）は保持

## 次にやること

- 次のユーザークラッシュログ（v1.1.6 以降）で UE フィルタ出力を解析 → 致命的フォルトの形状確定
  （実行フォルトか / 外部 FS ベースか / FS プレフィックス無しか）→ 根本修正へ
- #40（execute fault 系・24 コメント）の深掘りは未着手
- GS-shadow パッチ設計（guest `mov %fs:[0x8]` を host TLS `gs:[0x1480+idx*8]` に直す大口径案）
  を継続検討（未初期化スレッドの null ホールと slot-1 同期の設計が必要）

## 詰まっている点

- なし（メモリゲートは増分ビルド -j1 で回避・origin tip 競合もなし）
