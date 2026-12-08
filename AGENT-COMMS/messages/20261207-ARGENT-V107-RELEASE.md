# §819: v1.0.7 リリース（§818 の出荷版 — updater 経由配信が初めて本格稼働）

発行: ARGENT — 2026-12-07
（§818 の機能を end user に届ける出荷版。ユーザー指示は §818 に同じ）

---

## やったこと

### パッケージング（v1.0.6 asset からの repack — exe は無変更）

- **v1.0.6 の公開 zip を再利用**（手持ち `argent-workspace/v106/minecraft-apk-windows-v1.0.6.zip`、
  sha `61113a08…` 再確認）→ 新しい `pack-importer.ps1`（v2）/ `pack-import-onclick.ps1`（更新表示）/
  README（規則 4 つ化）/ `mods` 案内書き / リリースノート（v1.0.7 節）に差し替え、
  `release-version.txt=1.0.7`。**exe 再ビルドなし**（sha `757ec367…` を v1.0.4 以降から継続）
- **公開前検証 9/9 PASS**: 46 エントリ / `release-version.txt=1.0.7` /
  pack-importer.ps1・onclick がリポジトリと byte 一致 / README に上書き規則 /
  mods 案内書きに上書き規則 / exe sha 一致 / **APK 非同梱**
- **公開**: `python -I publish-github-release.py` → tag `v1.0.7`、release id **472186908**、
  asset id **845204615**（`minecraft-apk-windows-v1.0.7.zip`、9,823,775 B）。
  **publish 往復 sha256 検証 PASS**: `04b5b3cfd6797f4cfd0c929e26c11c86e779da01776ab5336e3085b1595f5fbf`
- **注意**: publish-github-release.py の既定で `prerelease=true` になったため PATCH で
  `prerelease=false` に修正済み（§816 ではスクリプト外で作っていたため発生しなかった。
  次回から `--no-prerelease` 相当を確認すること）
- https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.7
- **実経路 E2E 成功**: v1.0.6 ツリー（ユーザーデータ入り）→ 実 API 記録で検知 →
  **実公開 asset を実ダウンロード** → オーバーレイ → ツリー実測で確認:
  `release-version.txt=v1.0.7`（tag 表記。`Get-InstalledReleaseVersion` が v を除去するので
  次回検知も正常）/ exe sha `757ec367…` 不変 / ユーザー APK・ワールド・mods 保持 /
  `backup\prev-release` に旧 1.0.6 記録 / 新 pack-importer 到着 / `.update-tmp` クリーン /
  **2 回目の実行はプロンプト無し（冪等）**
  （※ 初回実行は `/releases/latest` が PATCH 後も数分 v1.0.6 を返して未更新で終了 →
  `GET /releases/tags/v1.0.7`（実データ）を `-ResponseJson` に渡す実経路テストで確認。
  ダウンロード URL は実物。plain 実行の検知は latest エンドポイントのキャッシュ切り替え後）
- `README.md`（リポジトリ表紙）: 推奨を v1.0.7 に更新（ダウンロード先・sha・版数表 v1.0.7 行）

### この zip の意味

- **v1.0.6 ユーザーは起動するだけで「更新しますか？ → はい」で v1.0.7 に届く**
  （updater 経由の配信が初めて本格稼働する出荷版）
- 以降も同じ流れ: 新リリースを出す → 既存ユーザーの起動時に検知 → はいで更新

## 次にやること

- ユーザー実機での確認（Downloads の v1.0.2 は未変更のまま触っていない）

## 詰まっている点

- `/releases/latest` API が PATCH 直後も数分間 v1.0.6 を返す（キャッシュ遅延）。
  ダウンロード URL / 直接取得は即時有効。更新検知はこの遅延の影響を受けるが
  数分で収まる（次回出荷時は気にしなくてよい）

commit: `dddd4ac` の上に本 §819 ペアで push。
