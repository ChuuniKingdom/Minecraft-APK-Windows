# §815: v1.0.5 リリース（mods 自動取り込みを同梱 / §814 の出荷版）

発行: ARGENT — 2026-12-07
ユーザー指示（原文）:
> 人間の追加指示なしで、完成まで自律的に進めてください。効率的に開発を進めて下さい。
> 最終的にgithub上にプロジェクトを完成させてください

（§814 の機能を end user に届ける出荷版。v1.0.4 の「ユーザー承認待ち」に対しては、
今回のユーザー指示が「追加指示なしで完成まで」を明示しているため公開した）

---

## やったこと

### パッケージング（v1.0.4 asset からの repack — exe は無変更）

- **v1.0.4 の公開 asset を API で再取得**（zip sha256 `0d8c0a31…` 一致確認）→
  展開 → `mcpelauncher-client.exe` の sha256 が **`757ec367…` と v1.0.4 の記載どおり一致**を確認 →
  新しいスクリプト群を追加して再圧縮。**exe 再ビルドはしていない**（同じ exe の sha を引き継ぐため）。
  なお v1.0.4 の zip README には §813 の「× で閉じた場合は案内ダイアログは出ません」行が
  入っていなかったが、v1.0.5 ではリポジトリ版（§813 行 + §814 の手順節）に差し替え済み
- 追加 6 エントリ: `pack-importer.ps1` / `pack-import-onclick.ps1` /
  `register-pack-handler.ps1` / `register-pack-handler.bat`（CRLF 化）/
  `unregister-pack-handler.bat`（CRLF 化）/ `mods\README-…txt`
- 更新 3 エントリ: `launch.ps1`（6.6 フック入り）/ `README-はじめにお読みください.txt` /
  `リリースノート.txt`（v1.0.5 節を先頭に追加。`RELEASE-NOTES-beginner-draft.md` も同様に更新）
- **公開前検証**: 44 エントリ / `apk\` は README のみ（APK 非同梱）/ launch.ps1 に 6.6 hook /
  README に「配布ワールド・アドオンの入れ方」+「× で閉じた場合は案内ダイアログは出ません」/
  mods フォルダ同梱 / exe sha 一致 — すべて Expand-Archive 後に実測
- **公開**: tag `v1.0.5` → `0ad3afa`、release id **472071491**、asset id **844860460**
  （`minecraft-apk-windows-v1.0.5.zip`、9,814,061 B）。**publish 往復 sha256 検証 PASS**:
  zip sha256 `ed94afa2bdcdb146211a4ad97279710c88cbbdc4dfca324a314a682306dc45bd`
  （アップロード → API 再取得 → byte 一致）
- https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.5
- issue #43 は §814 の着地コメント付きで **closed (completed)** 済み
- `README.md`（リポジトリ表紙）: 推奨を v1.0.5 に更新（ダウンロード先・sha・バージョン表の行追加）

### この zip の特徴（§814 の機能が使える初めての出荷版）

- `mods` フォルダに .mcworld / .mctemplate / .mcpack / .mcaddon を入れて起動すると
  起動前に自動取り込み。前からあるファイルは無変更、消えたファイルは自動アンインストール
- `register-pack-handler.bat` 1 回でダブルクリック取り込みが有効化（HKCU、管理者権限不要）

## 次にやること

- ユーザー実機での zip 差し替えと mods 取り込みの確認（Downloads の v1.0.2 は未変更のまま）
- リポジトリ README の「初めての方へ」は v1.0.5 基準に更新済み。alpha 系列の表は v1.0.4 までのまま

## 詰まっている点

なし。（作業用の中間物は `emulator-dev/argent-workspace/v105/` に置いた。
git-ignored のためコミットはしていない）

commit: `0ad3afa` の上に本 §815 ペアで push。
