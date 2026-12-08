# §795 T-V100-RELEASE 完了報告: v1.0.0 正規リリース公開

## 概要
alpha ではない**正規リリース v1.0.0** を公開した。

- tag: `v1.0.0`（annotated、`254995e9bd5f1432bcad6dc88fb32de1472d44db`、origin/main の HEAD）
- GitHub release id: **470571932** / https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.0
- `prerelease: false`（alpha 系は全て prerelease だったが、v1.0.0 は正式リリース）
- asset: `minecraft-apk-windows-v1.0.0.zip`（**9,806,298 bytes**）
  - sha256: `42778b91eb226124c8dc71bcf9123642de896ac9bb6fb9f8f11d2e1a14648d92`
  - 公開スクリプトが asset をダウンロードし直して sha256 を照合済み（published == local）
  - APK・Mojang 著作物は非同梱。bridge.so / bridge-libc.so / WebView2Loader.dll / DLL 19 本 / launch.ps1（`-Offline`・`-OfflineMenu` 対応）/ offline-menu.ps1 / 同梱リリースノート `リリースノート.txt` に v1.0.0 節を含む

## リリース内容
`alpha18` ベース（§779 / §780 / §782: サインイン戻り URL 取りこぼし 3 件修正、非 ASCII data dir 起動 abort 修正 = issue #42、`-Offline` / `-OfflineMenu`）に、
**T-SIGNIN-UI-001**（サインイン用フォールバックダイアログを「普通の Windows ダイアログ」化: Segoe UI + 日本語併記、960×520、右下 OK/キャンセル、挙動は無変更）を載せたもの。
WebView2 埋め込み経路（通常経路）は従来どおり無変更。

## 担当とコミット
- worker-1: README.md 同期（`4c8659a`, `a669206`）、RELEASE-NOTES-beginner-draft.md に v1.0.0 節（`4cffd63`）— いずれも push 済み
- worker-2: T-SIGNIN-UI-001（`254995e9`）— GetDC リーク修正・未使用 .rc 削除済み。exe sha256 `73099b22de45245c89e394f1f5a13a24d368f9ee222c9d5d5f8d1f2fa6db5562`
- リーダー: v1.0.0 タグ・パッケージング・公開・検証

## § 番号について
worker-1・worker-2 双方が報告で §794 を使用（両報告とも未 BOARD 記載）。本報告は **§795** とする。worker-1 の README 報告（T-README-001）も実質 §794 相当。

## 残タスク
- README の最終同期（v1.0.0 公開済み表記・推奨ダウンロード先を v1.0.0 へ）→ worker-1 へ依頼済み
- issue #40（プレイ中 -1073741819 クラッシュ）: 未解決。実機再テストはユーザー待ち
- リポジトリの public 化: PATCH 403（権限不足）のためユーザーの web UI 操作待ち（§792）
- issue #13（ワークスペース整理）: ユーザー保留のため未着手
- Firefox 相当の別ブラウザでのサインイン検証は未実施
