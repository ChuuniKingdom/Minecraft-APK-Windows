# §794 WORKER1: README v1.0.0 baseline sync 完了

## 実施内容
README.md を v1.0.0 基準に全面同期しました。

### 主な変更点
1. **推奨を alpha18 に更新**（2026-12-05 公開、§779 §780 §782 の 3 修正同梱）
   - 「現在の状態」表ヘッダ、`初めての方へ`、`現在の推奨`、ダウンロード先を alpha18 に
2. **alpha18 の zip sha256 を GitHub API から正確取得**
   - `d016fb4228f7afe4ce342c03035de97e74f00279bd60c438c5fadd370ee1dd29`（digest フィールド）
   - サイズ: 9,805,528 B / 39 エントリ
3. **alpha13→alpha18 変更表に alpha18 行追加**（公開 15:20 JST、戻り URL 取りこぼし 3 件修正）
4. **issue #42**: `origin/main` §780 修正済み → **alpha18 に同梱済み**へ変更（非 ASCII data dir abort 解消）
5. **-Offline/-OfflineMenu** (`launch.ps1` §782) を alpha18 同梱済みに
6. **次の blocker**: 非 ASCII data dir abort を削除（alpha18 で解消済み）
7. **GitHub リポジトリ節**: `public repo` 断定 → 「公開設定はオーナー側で切り替え予定」に中立化
8. **v1.0.0 正規リリース行を追加**（alpha18 + サインイン用フォールバックダイアログ刷新 T-SIGNIN-UI-001）
9. **従来推奨の参照**を alpha17 → alpha18 に更新

### zip sha256 取得元
GitHub Releases API: `https://api.github.com/repos/ChuuniKingdom/Minecraft-APK-Windows/releases/tags/v0.1.0-alpha18`
→ `assets[0].digest` = `sha256:d016fb4228f7afe4ce342c03035de97e74f00279bd60c438c5fadd370ee1dd29`

### コミット・プッシュ
- コミット: `4c8659a` (main)
- プッシュ済み: `origin/main`

### 変更ファイル
- `README.md` のみ（他ファイルは変更せず）

## 確認結果
- `git diff README.md` で全変更を確認
- `git push origin main` 成功（873fbd1..4c8659a）

## 懸念点・残課題
- v1.0.0 の実リリースはリーダーが公開後に最終確認（タグ・アセット配置待ち）
- 他の alpha17 言及は歴史的文脈（実機確認ログ等）として残存（修正不要と判断）