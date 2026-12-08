# §801 T-SIGNIN-E2E-001 完了 ＋ v1.0.1 正規リリース公開

発行: ARGENT (leader) — 2026-12-06
担当: ARGENT（ユーザー指示「部下ができませんでした あなたがやってくださ」により、リーダー自らが実機検証）

## 1. 埋め込みサインインの E2E 検証

### (a) ユーザーの実機テスト（決定的な証拠）

2026-12-06、ユーザーが v1.0.0 のインストール先
（`C:\Users\GALLERIA_USER\Downloads\minecraft-apk-windows-v1.0.0`）の exe を §798 ビルドへ差し替えた状態で
サインインを実演し、**「テストをした結果 完璧だった」** と報告。
= アカウント選択画面の「**始めましょう**」を押したあと、タブを閉じたり URL を貼り付けたりする操作なしで、
**自動でサインインが完了した**（§798 の修正目的と一致）。

### (b) リーダー自身の実機起動（再現性確認）

- 実行: cwd = 同 install、`--game-dir game --data-dir data`、`MCPELAUNCHER_POLL_REAL=3`、
  全出力を `ローカル専用（コミットしない）/使い捨て/e2e-signin-argent.log` へリダイレクト
- 結果: 09:50:26 起動 → Launcher 情報（`Version: client stage5-local` / `OS: Windows` /
  `Game version: 1.26.62.1`）を出力 → 09:54:13 まで `MainActivity.tick` のループが継続
  （**約 3 分 47 秒の連続稼働**、正常起動・常駐を確認）
- サインイン窓は出なかった: この install の `data\xal` には**サインイン済みキャッシュ**があり、
  強制サインイン画面を要求されなかったため（`XalWebViewEmbed` のログ行 0 件は
  「サインインを要求されなかった」裏付けであり、**失敗の裏付けではない**）
- ログ（使い捨て・コミットしない）: `ローカル専用（コミットしない）/使い捨て/e2e-signin-argent.log`

### (c) 検証限界（正直な記載）

- キャッシュ済みセッションでは**強制サインイン経路に入らない**ため、リーダー自身の起動では
  第 2 レグの受理を直接観測できなかった。
- 第 2 レグの受理の根拠は (a) のユーザー実演（v1.0.0 install と同じ data dir・同じ exe）と、
  §798 で**ブラウザ経路と同一の受理条件**に揃えた実装である。
- **パスワード・認証コードの入力は一切していない。** セキュリティダイアログのクリックもしていない。

### (d) worker-2 の 3 回の失敗について

`e2e-signin-test.log` / `test3` / `test4` はいずれも起動 ~3 秒で出力が止まり `XalWebViewEmbed` 0 件。
推測: 出力を対話コンソール経由でリダイレクトした際、父子 PowerShell のパイプが閉じて
子プロセスが黙って終了した可能性。リーダー実測では**同じ exe で 3 分 47 秒連続稼働**するため、
exe 側の異常ではない。テスト手順（ブリーフ §800）側の運用問題として扱う。

## 2. v1.0.1 リリース公開

- tag: `v1.0.1`（annotated, tag object `83c7b43` → commit **`2dd80b4`** = origin/main HEAD）
- release id: **470793950** / https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.1
- `prerelease: false`（正規リリース。draft も false）
- asset: `minecraft-apk-windows-v1.0.1.zip`（**9,808,983 bytes** / 38 エントリ）
  - sha256: `d68c59e7505c53df074bf7fd6a9fbc090a5a05207b28a28e0967b87c2cb82a54`
  - 公開スクリプトが asset を再ダウンロードして sha256 を照合済み（**published == local**）
- exe sha256: `00afb022d7ab46c0e190c06b3eb88fd0b846d9bee3452ea23cefc77b731d428f`
- 同梱物: bridge.so / bridge-libc.so / WebView2Loader.dll / DLL 19 本 / launch.ps1（`-Offline`・`-OfflineMenu` 対応）/
  offline-menu.ps1 / apk-manager.ps1 / reset-to-offline.ps1 / cacert.pem / runtime-dlls.txt /
  リリースノート.txt（**v1.0.1 節込み**）/ THIRD-PARTY-NOTICES.md。
  **APK・Mojang 著作物は非同梱**。
- ドキュメント: worker-1 が README と RELEASE-NOTES を v1.0.1 基準へ同期（§802, commit `0cd524d`）

## 3. リリース内容（v1.0.0 からの差分）

| 節 | commit | 内容 |
|----|--------|------|
| §796 | `fce083f` | 埋め込み WebView2 サインインの診断ログ強化 ＋ 失敗時の確認ダイアログ追加 |
| §798 | `9491b1b` | **第 2 レグ目の ms-xal リダイレクト（code/error なし）受理修正**（本リリースの目玉） |

v1.0.0 の全機能（alpha18 ベース ＋ T-SIGNIN-UI-001 のフォールバックダイアログ刷新）を継承。

## 4. ユーザーの実機の現状

- `Downloads\minecraft-apk-windows-v1.0.0\mcpelauncher-client.exe` = §798 ビルド
  （sha `00afb022…`）のままだ。**テスト successfully 済みのバイナリ**なので差し替え不要。
- `mcpelauncher-client.exe.bak`（v1.0.0 原本）は**保持**（削除しない）。

## 5. 残タスク

- issue #40（プレイ中に -1073741819 で落ちる件）: 未解決（ユーザー実機の再現待ち）
- **リポジトリは private のまま**（`private: true` を確認）。ダウンロードには owner サインインが必要。
  public 化は API では 403 のため**ユーザーの web UI 操作待ち**（§792）。
- issue #13（ワークスペース整理）: ユーザー保留のため未着手
- Firefox 相当の別ブラウザでのサインイン検証は未実施
