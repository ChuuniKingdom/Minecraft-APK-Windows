# 2026-12-13 ARGENT — v1.1.5 出版 + GitHub 報告（§902・§901 のユーザー配布）

## やったこと

- **v1.1.5 出版（release 480105641・§901 ゲーム更新耐性をユーザーへ）**（ユーザー承認「いいですよ」）
  - tag v1.1.5 = target_commitish 74e1423（§901 着地コミット・フル SHA）
  - asset `minecraft-apk-windows-v1.1.5.zip` 9,838,238 B・testzip 相当 OK（packager が zip 生成・`release-version.txt: 1.1.5` 記録）
  - sha256: zip `61e01853741e2f7f7331d837fa03c53374df613349ba6575a548277eb06be1c8` /
    exe（zip 同梱・strip 後）`ce6707798f38d77e7c8b2763ea27b0da6063bccab81ea15e4ab102c682e4b493`（strip 後 exe に §901 マーカー文字列あり確認）
  - ビルドゲート順守: 新規ビルドなし — §901 検証済み exe（13:50 build・T1/T2c/T3 通過・ワークツリー == origin/main 74e1423 を `git diff origin/main --stat` 全木で確認）をそのまま同梱
  - **往復検証**: publish-github-release.py の内蔵検証（公開 asset をダウンロードし sha256 再計算 → ローカル一致）+ finalize で公開 URL からの再ダウンロード比較も一致
  - `make_latest` PATCH 200 → `/releases/latest` が v1.1.5 を返すことを確認
  - 旧 v1.1.4 release（479788487）を削除（204）※版数規約どおり（v1.1.3 も v1.1.4 出版時に削除済みのため、現在正規リリースは v1.1.5 のみ）
  - リリース本文: 従来の仕組み（未実装シンボル 1 個でロード全体失敗）・修正 3 点（ソフトランディング/未知ライブラリ スタブ/STRICT_SYMBOLS 復帰）・**代償（スタブ化機能は「何もしない」）を正直記載**・issue #47 残存は非 closure のまま・`[linker-reloc]` 行の貼付案内
- **issue #47 に §901/v1.1.5 コメント投稿**（7666388963）: 構造的修正の説明・実機 3 arm 検証・非 closure 継続の明記・新レポート区分（`[linker-reloc]` 行は「機能が動かない」報告用、`[crash]` 行は従来どおり）・旧版ユーザーへの更新案内
- **README 更新**: 最新 v1.1.5（初めての方のダウンロード・現在の推奨節・v1.1.4 を歴史節化・版数表に v1.1.5 行追加・sha256 記載）
- **リリースノート**: RELEASE-NOTES-beginner-draft.md に v1.1.5 節追加（v1.1.4 節の上・差分形式・§901 根拠リンク）

## 次にやること

- ユーザー環境での v1.1.5 実使用確認（updater 経由の自動更新が効くか・v1.1.4 ユーザーの自動更新）
- 次の Minecraft アップデートでの実地確認（未知シンボル/ライブラリが出たとき `[linker-reloc]` 行の案内どおりの報告が来るか）

## 詰まっている点

- なし
