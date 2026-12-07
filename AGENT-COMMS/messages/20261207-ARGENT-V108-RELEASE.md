# §821: v1.0.8 リリース（§820 updater 強化の出荷版 + 「自動更新が効かない」原因の特定）

発行: ARGENT — 2026-12-07
（ユーザー指示: 「リリースの自動更新がうまく動作しません　修正してください」）

---

## やったこと

### 原因の特定（ユーザー実機の実測）

- Downloads に `minecraft-apk-windows-v1.0.4/` と `minecraft-apk-windows-v1.0.7/` が
  併存。**v1.0.4 には updater.ps1 が同梱されていない**（updater は v1.0.6 で初同梱）＝
  v1.0.4 をお使いの間は自動更新が物理的に動かない、が「うまく動作しない」の原因。
  ユーザーは手動で v1.0.7 をダウンロード済みで、**現行インストールは v1.0.7（最新）**。
  data/ に実ユーザーデータ（ワールド・pack-imports.json・V26.60 アドオン）あり → 触っていない
- 対応: (1) v1.0.5 以前には効かない旨を README（リポジトリ表紙 + zip 同梱）と
  リリースノートに明記、(2) 検知方式そのものを強化して §820 → 本 v1.0.8 として出荷

### パッケージング（v1.0.7 asset からの repack — exe 無変更）

- v1.0.7 公開 zip（sha `04b5b3cf…`）を展開 → `updater.ps1`（§820 版）/ zip 同梱 README
  （自動更新節に v1.0.5 以前の注意書き）/ `リリースノート.txt`（v1.0.8 節）を差し替え、
  `release-version.txt=1.0.8`
- **公開前検証**: 46 エントリ / 必須 6 ファイル在 / exe sha `757ec367…` 不変
  (8,017,408 B) / **APK 非同梱** / zip 内 updater に `Select-NewestUpdateRelease` 在 /
  testzip 正常
- **公開**: `--prerelease false` で publish → tag `v1.0.8`、release id **472229376**、
  asset id **845340300**（`minecraft-apk-windows-v1.0.8.zip`、9,824,822 B）。
  **publish 往復 sha256 検証 PASS**: `ec2c15387c64c76372cd89a60c037a25dd20718bb0fbe0fde4f84d6b0413a451`
  （1 回目は相対パス指定ミスで FileNotFoundError → 絶対パスで再実行。リリース実体は 1 本のみ）
- PATCH `{"prerelease": false, "make_latest": "true"}` → **`/releases/latest` が即時
  v1.0.8 を返すことを確認**（§819 の遅延教訓を適用）
- https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.8

### 実経路 E2E 成功

- v1.0.7 zip 展開ツリー（＝**旧 v1.0.7 updater のまま**）+ 擬似ユーザーデータ
  （apk/user.apk・ワールド・mods）→ `Update-CheckAndPrompt -AnswerOverride yes` 実行:
  **実ネットワークで v1.0.8 を検知 → 実公開 asset を実ダウンロード → 更新完了**
- 更新後ツリー実測: `release-version.txt=v1.0.8` / exe sha `757ec367…` 不変 /
  apk・ワールド・mods 保持 / `backup\prev-release` に旧 1.0.7 記録 /
  新 updater（`Select-NewestUpdateRelease`）到着 / `.update-tmp` クリーン
- この結果、**v1.0.7 ユーザー（旧 updater）も次回起動時に v1.0.8 を検知して更新できる**
  （latest ポインタは make_latest 済みなので旧方式でも正しく返る）

## 次にやること

- ユーザーが次に `Minecraft-Windows.bat` を起動すると v1.0.7 → v1.0.8 の更新確認が
  出る（はいで §820 の新 updater に入れ替わる）。Downloads の v1.0.4 フォルダは
  廃棄候補（データは v1.0.7 側にある。ユーザー判断）

## 詰まっている点

- なし（§820 の selftest 46/46 PASS、E2E 実経路成功）
- commit: `619620b`（§820）+ 本 §821 ペアで push。tag `v1.0.8` は `619620b` 指定

