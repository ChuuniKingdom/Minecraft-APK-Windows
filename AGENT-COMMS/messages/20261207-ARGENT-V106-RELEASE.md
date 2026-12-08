# §817: v1.0.6 リリース（自動更新を出荷 / §816 の出荷版）

発行: ARGENT — 2026-12-07
ユーザー指示（原文）:
> 新しいリリースが公開されていたら自動で更新することができるようにしてください …
> 設定やセーブデータなどはそのまま保持できるようにしてください
> （＋ §814 当時の「人間の追加指示なしで、完成まで自律的に進めてください。最終的に
> github上にプロジェクトを完成させてください」を継続）

（§816 の機能を end user に届ける出荷版）

---

## やったこと

### パッケージング（v1.0.5 asset からの repack — exe は無変更）

- **v1.0.5 の公開 asset を再利用**（手持ち `dl/v105-check.zip`、sha `ed94afa2…` 再確認）→
  展開 → 新しい `launch.ps1`（6.4 フック）/ `updater.ps1` / `release-version.txt`（`1.0.6`）/
  「自動更新」節入り README / v1.0.6 節入りリリースノート に差し替えて再圧縮。
  **exe 再ビルドはしていない**（sha `757ec367…` を v1.0.4 / v1.0.5 から引き継ぎ）
- **公開前検証 9/9 PASS**: 46 エントリ / `release-version.txt=1.0.6` / launch.ps1 に
  6.4 hook と `-RollbackRelease` / README「自動更新」節 / リリースノート v1.0.6 節 /
  exe sha 一致 / **APK 非同梱** / mods フォルダ同梱 — すべて Expand-Archive 往復で実測
- **実 payload オーバーレイテスト**: v1.0.5 実ツリー（ユーザーデータ入り）へ実 v1.0.6 zip を
  `Invoke-ReleaseUpdate -ZipPath` で適用 → 6/7 PASS（FAIL は `-ZipPath` 時の tmp 残置という
  テストフック仕様。実経路のクリーンアップは selftest で実証済み）。ユーザー APK /
  ワールド / backup 保持、`backup\prev-release` に**旧** launch.ps1 を確認
- **公開**: tag `v1.0.6` → `02f59a2`、release id **472109141**、asset id **844977436**
  （`minecraft-apk-windows-v1.0.6.zip`、9,819,971 B）。**publish 往復 sha256 検証 PASS**:
  zip sha256 `61113a0892c60ebd58448bded06759731feef43416bd521c21afd6b8f7b4055a`
  （ブラウザ URL から再取得 → byte 一致。注: API asset URL は直後 404、ブラウザ URL は即 OK）
- https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.6
- **本番 E2E 5/5 PASS**: 実 GitHub API で `1.0.0 -> v1.0.6` 検知 → 実ダウンロード（9.8MB）→
  オーバーレイ → `release-version.txt=v1.0.6`、exe sha 不変、`backup\prev-release` 作成、
  `.update-tmp` クリーン。**2 回目の実行はプロンプト無し**（冪等）も確認
- `README.md`（リポジトリ表紙）: 推奨を v1.0.6 に更新（ダウンロード先・sha・バージョン表行）

### この zip の特徴（自動更新が効く初めての出荷版）

- 以降、新しいリリースを出すと **v1.0.6 ユーザーの起動時に「更新しますか？ [はい/いいえ]」
  が表示され、はいで自動更新**される（オフライン時は黙って起動）
- 更新で守られるもの: `data\`（ワールド・設定）/ `apk\` / `game\` / `mods\` / `backup\`
- ロールバック: `launch.ps1 -RollbackRelease`（`backup\prev-release\` 復元）

## 次にやること

- ユーザー実機での確認（Downloads の v1.0.2 は未変更のまま触っていない）
- 次回リリース（v1.0.7 以降）からは updater 経由の配信が本格稼働

## 詰まっている点

なし。（作業用の中間物は `emulator-dev/argent-workspace/v106/` に置いた。
git-ignored のためコミットはしていない）

commit: `02f59a2` の上に本 §817 ペアで push。
