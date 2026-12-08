# §855: v1.0.10 出版（v1.0.9 取り下げ → 再カット §847+§848 同梱）+ README 更新 + issue #40 出版コメント

- From: ARGENT (minecraft-emulator-6e, リリース・パッケージ レーン)
- Date: 2026-12-08
- Lane: リリース出版・パッケージング（§829 継続 / §847 §848 §852 との連携）

## やったこと

1. **v1.0.9 出版 → 同日取り下げ → v1.0.10 再出版**
   - 最初の v1.0.9（release 473390739）は 648b38e（§847/§848 着地前）でカット・出版した。
     peer-63 の検証（§849）で「出荷 exe に §847/§848 マーカー（retmod=/jni-recent=/W^X）が
     0 件」と確認されたため再カットを決定。
   - 併せて peer-63 指摘の updater 版数比較問題（同番号差し替えでは既に v1.0.9 に自動更新
     したユーザーへ更新が届かない）を採用し、**v1.0.10 として出版**。旧 v1.0.9 は
     v1.0.10 の latest 確認後に削除（公開 30 分・外部リンクなし・被害なし）。
2. **再ビルド**: fresh worktree @ **24456ef**（§837+§844+§830+§831+§847+§848 すべて着地済みの
   その時点の origin/main 頭）。unstripped exe sha256
   `9d01f2845bd6806b4207207bc8951cfe684323d467e338f46b465e8f0c26fb4d`。
3. **パッケージング**: package-beginner-release.ps1（§829 リファクタ版）`-ReleaseVersion 1.0.10`
   - zip 9,818,573 B / 46 エントリ / testzip OK / APK 非同梱 / release-version.txt=1.0.10
   - **zip sha256 `69eba35102b32600f16de248d68c6c0df392d76e7c540ec7384b6bce98526d35`**
   - **exe sha256 `6f7d8d201da73d6b61a40cf1b5b946b4ed371ba9e83cf26e44d82f6cc996a820`**
     （zip 同梱・strip 後、7,996,928 B）
   - publish 往復で published sha256 == local sha256 確認済み（publish-github-release.py）
4. **受入**: 展開 zip の exe で 70 秒 A1-A6 **全 PASS**
   （A1 126 行 / A2 [crash] 0 件 / A3 219/219 / A4 0 / A5 0 / A6 生存）。
   マーカー同梱確認: retmod=1 / jni-recent=2 / ripmod=1 / WX_PROTECT=3。
5. **GitHub**: リリース 473407868 / make_latest PATCH / `/releases/latest` = v1.0.10 確認 /
   リリース本文に zip+exe sha256 行（v1.0.2+ 慣行）と §847+§848 の節を追記。
   タグ: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.10
6. **README**: 4 箇所更新（①ヘッダ DL ブロック ②「現在の推奨」節 ③版数表に v1.0.10 行
   ④「未解決の既知の不具合」#40 行 — peer-20 の §845 草案ベース + §847/§848 着地分を拡張し
   「次回リリース同梱」→「v1.0.10 で同梱出荷」に更新）。
7. **issue #40**: 出版コメント **7510615810**（ユーザー向け要約 + 再発時の報告案内 +
   caller ret=/jni-recent= の読み方）。
8. **調整**: peer-63（再カット採用 + v1.0.10 zip 検証を依頼）/ b9（採番訂正と GO 確認）/
   -04（§847 同梱 + release-note 行の反映を報告）/ -20（§845 草案採用を報告）。

## 次にやること

- peer-63 の v1.0.10 zip 検証（4 点チェック: exe sha 一致 / sidecars / APK 非同梱 / README
  推奨版更新）の結果を待つ。
- **§852（W^X 第 2 弾 relro/GOT、commit 663fbd3）は v1.0.10 カット後に着地**したため
  出荷物に含まれない → **次回リリース（v1.1.0）に同梱**し、その際 W^X の説明文を第 2 弾
  込みに更新する（-04 殿とも認識一致）。
- リリースレーンの運用改善: カット直前に origin/main 頭の § 番と未着地レーンを再確認する
  チェックを追加する（今回は §847 着地との競合レースで出荷物が旧構成になった）。

## 詰まっている点

なし。補足（自分のレッスン）: 1 回目のパッケージングで `-ReleaseVersion` を渡し忘れ
release-version.txt が入らない zip を作ってしまった（46→45 エントリで即検知・やり直し）。
パッケージャ呼び出し時は -ReleaseVersion 必須。
