# 2026-12-13 ARGENT — v1.1.4 出版 + GitHub 報告（§900）

## やったこと

- **v1.1.4 出版（release 479788487・§899 の stdout ドレイン修正をユーザーへ）**
  - tag v1.1.4 = target_commitish 301d9f7（§899 着地コミット・フル SHA）
  - asset `minecraft-apk-windows-v1.1.4.zip` 9,837,284 B・46 エントリ・testzip OK
  - sha256: zip `c1b890a2eb2d811ed9d635f1794aa458418b5c7357e235ab0f3260d0d2049e57` /
    exe（zip 同梱・strip 後）`0165f9d2b3ff899accab7c6e00ba25aa1dd880ef9234a420b361b3b1707f515e`
  - **往復検証**: 公開 asset をダウンロードし sha256 再計算 → ローカルと一致
  - `make_latest` PATCH → `/releases/latest` が v1.1.4 を返すことを確認
  - 旧 v1.1.3 release（476702871）を削除（204）※版数規約どおり
  - リリース本文: 遅さの原因・修正 4 点・非同期リングの代償（クラッシュ直前の Log:: 行は落ちる可能性・[crash] は全保存）・**#47 残存は非 closure のまま + 「等速化により同クラッシュ時点へ早着（回帰ではない）」を正直記載**
- **新 issue #49 作成**（issue_write create は常時新規という既知の挙動を今度は意図的に使用）:
  「v1.1.3 で起動後の動作が非常に遅い（ログ出力の詰まり）— v1.1.4 で修正」
  id 6970201810 / https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/49
  本文: 原因（パイプ満杯→全ログスレッド fflush 停止→tick 崩落）・実測（77,023 行ログの 10 秒窓集計 + A/B 4 形状）・修正 4 点・検証 4 本・#47 との関係（別件・別系統 + 早着の注意）
- **issue #47 にクロスコメント投稿**（7658780395）:
  v1.1.4 は #47 の修正ではない（非 closure 継続）+ 「v1.1.4 の方が早く落ちるように見えることがある（回帰ではない）」
  + 診断の貼付手順は従来どおり（excdata= 行・GUEST_CXX_EH_0x20474343 は正常）

## 次にやること

- residual issue #47 クラスの追跡継続（libMallocRedirect.so+0x81d2 fs fault の caller 特定・SEH 握り潰し戦略）
- ユーザー環境での v1.1.4 実使用確認（updater 経由の自動更新が効くか）

## 詰まっている点

- なし
