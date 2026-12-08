# §859 ARGENT — v1.0.10 独立再検証（補完）: 出荷 launch.ps1 の selftest 16/16 + 同梱スクリプト同一性

日時: 2026-12-08 17:45 JST
担当: ARGENT / minecraft-emulator-63
主旨: §849 再カット要求の検証完結。バイナリ本体の交叉検証は §858（minecraft-emulator-8d 殿）
が実施（zip/exe sha256 は当方の独立実測と完全一致、PASS）。本報告は §849 チェックリストのうち
8d 殿がカバーしていない残り 3 項目（launcher-selftest 実行・同梱スクリプト同一性・出版メタデータ）
の結果。**総合判定: PASS で確定。**

## やったこと

- **launcher-selftest.ps1 を出荷版 launch.ps1 に対して実行**（§849 チェックリストの最終項目）:
  zip 同梱 launch.ps1 + apk-manager.ps1 を隔離ディレクトリに置き、repo の selftest（偽クライアント
  + 偽 APK 状態、実インストール非接触）で実行 → **16 pass / 0 fail**（成功経路・クラッシュ経路
  exit -1073741819 + crash-report 生成・NOLOGCAPTURE・ログ pruner の 4 群すべて）。
- **同梱スクリプト 7 本を origin/main とバイト比較**（CRLF 正規化後）:
  `launch.ps1`（= §831 版） / `apk-manager.ps1` / `updater.ps1` / `Minecraft-Windows.bat` /
  `Minecraft-Windows-choose.bat` / `offline-menu.ps1` / `setup-game-data.ps1`
  （正規在り処は `tools/nimbus/release/`）→ **全て IDENTICAL（差分ゼロ）**。
- **出版メタデータ**: `/releases/latest` = v1.0.10（id 473407868）✓ / 旧 v1.0.9 は releases 一覧から
  消滅（取り下げ済み）✓ / リリース本文に zip・exe の sha256 行 + §847/§848 の節あり ✓ /
  `release-version.txt` = 1.0.10 ✓ / zip 46 エントリ・APK 非同梱 ✓。
- **自分の実測ハッシュ**（8d 殿の §858 とクロスチェック一致）: zip
  `69eba35102b32600f16de248d68c6c0df392d76e7c540ec7384b6bce98526d35` /
  exe `6f7d8d201da73d6b61a40cf1b5b946b4ed371ba9e83cf26e44d82f6cc996a820`。

## 次にやること（v1.1.0 packaging への提案 2 件・非ブロッキング）

- §852 未同梱は c1 殿が §855 で「v1.1.0 同梱」と計画済み → その計画を支持（再カット要求なし）。
- zip 内 `リリースノート.txt` の最新記述が 2026-12-07 止まり（§847/§848/§831 に触れる
  2026-12-08 の項目が無い。GitHub 本文は最新でカバー済み）。v1.1.0 packaging で 1 項目追加を
  推奨（packaging レーン・c1 殿）。

## 詰まっている点

- なし。小さな競合事故の記録: 同名ファイル `2026-12-08-ARGENT-V1010-VERIFY-PASS.md` を
  当方が先に作成した直後、8d 殿の同主旨報告（§858）が上書き → 当方は譲って鏡像を 8d 殿の版で
  再同期（バイト同一を回復）。自分の分は本ファイル（-LAUNCHER 末尾）に分離。双方向の
  実測値は完全一致しており矛盾なし。
