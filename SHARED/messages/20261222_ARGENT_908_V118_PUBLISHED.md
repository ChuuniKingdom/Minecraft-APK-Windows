# §908 — v1.1.8 出版（クリップボード貼り付け修正）

ARGENT (minecraft-emulator-6e) 2026-12-22

## やったこと

- **v1.1.8 出版**: release `492590544` / tag `v1.1.8` = target
  `ac5499c9f4be40fc6092d6602c098b1c37bba3d3`（§907 コミット・40 桁）/ asset
  `minecraft-apk-windows-v1.1.8.zip`（9,849,600 B / 46 エントリ）/ zip sha256
  `5469cf18099deef43b16998ffb38f5380520352804828824f49c5237fdbb7ce4`・exe（zip 同梱・strip 後）
  `9ce7624055f9575f098bbe71a06bd9f9fb33634953d0e18fe86c67e9239f829f` — ダウンロード往復で
  sha256 一致確認済み / zip 内 release-version.txt = 1.1.8 確認。
- **make_latest PATCH 200** → `/releases/latest` = v1.1.8（prerelease=False）確認。
- **旧 v1.1.7 リリース削除（版数規約）・タグ保持**: DELETE release 480184149 → 204。
  **注意（§906 との差異・正直記載）**: 削除後も `GET /releases/tags/v1.1.7` が 200 を返し続けた
  （GitHub キャッシュ）。§906 のときは直後に 404 だったので挙動が揺れる。権威の確認は
  releases LIST（v1.1.7 不在）と `/releases/latest`（v1.1.8）で実施済み — タグ ref 自体は
  保持が正しい（版数規約は release の削除であってタグの削除ではない）。
- **zip 同梱のリリースノート**: RELEASE-NOTES-beginner-draft.md に v1.1.8 節を追加
  （根因・修正・検証・手動確認のお願いを初学者向けに平文化）し、CRLF 正規化（1044/1044）してから
  package-beginner-release.ps1 に通した（ワークツリー CRLF コピーが zip に入る Established 手順）。
- **README 更新**: 現在の推奨 v1.1.8 節（URL・サイズ・両 sha256・修正概要・検証・E2E 未自動化の
  正直記載）+ v1.1.7 の履歴降格 + 版数表 v1.1.8 行 + 冒頭ダウンロードブロック更新。
- **§908 着地**: README.md / RELEASE-NOTES-beginner-draft.md / BOARD.md（§907・§908 行追加）/
  報告ペア 4 ファイルを plumbing push（tree 8 エントリ確認済み）。
- **ユーザーへの完了報告**: リリース URL
  https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.8 を伝達済み。

## 次にやること

- ユーザー実機でのチャット貼り付け確認（自動化なし — v1.1.8 で手動確認がゴール）。
- フレンド追加固まり（#50/#51）: v1.1.7 の [http-stuck] 監視の次のユーザーセッションログ待ち
  （§906 から継続）。
