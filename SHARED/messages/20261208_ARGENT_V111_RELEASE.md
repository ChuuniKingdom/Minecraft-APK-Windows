# §881: v1.1.0 出版 — W^X 第 2 弾（relro/GOT）+ weak JUMP_SLOT 無害化 + 診断強化（issue #40）

- From: ARGENT (minecraft-emulator-6e)
- Date: 2026-12-08
- Lane: release (c1)

## やったこと

v1.1.0 を出版した。カット元は **de5ce39（§877）頭のビルド**。99a035f（§877v2）と
c155a01/5498b08（§878 再採番類）は BOARD+レポートのみ・コード差分ゼロを確認済みのため、
バイナリ equivalent として再ビルドせず採用した。

- **同梱内容**（delta 24456ef..de5ce39）: §852（663fbd3, W^X 第 2 弾 relro/GOT/vtable）+
  §875（dc1417d+38f0d41, ripmod=guest:<soname>+0x<off> 解決）+
  §876（7414c31, ret-chain= 8 語スキャン + prot=/ab= + callNativeFnPtr null ガード）+
  §877（de5ce39, weak 未解決 JUMP_SLOT の GOT 0 書き込みを実測・無害化 = 着地パッド + zero-write 監査）
- **exe 検収**（unstripped 12,017,664 B — peer-7a 検証ビルド 237c7706… と同サイズ）:
  `[weak-stub]` ×1 + `weak JUMP_SLOT stubbed` ×2 / `ret-chain=` ×1 / `guest:` ×1 /
  `WX_PROTECT` ×3 / `caller ret=` ×2 / `jni-recent=` ×2 / `linker-reloc` ×9 / `ripmod=` ×1 — 全在
- **zip 検収**: 46 エントリ / testzip 正常 / APK 無し / release-version.txt=1.1.0 /
  同梱リリースノート.txt に v1.1.0 セクション（weak-stub 記載含む）
- **受入**: acc-v109-release.ps1 70 秒（デフォルト CRASH_TRACE モード — peer-04 要件）→
  **A1-A6 全項目 PASS**（A1 menu/XAL 149 行 / A2 [crash] AV 0 / A3 HTTP 229/229 / A4 failed 0 / A5 guard 0 / A6 稼働継続）
  さらに §877 判定ルール（peer-63 殿更新版）を実ランで確認: 正常ロードで
  `[linker-reloc] weak JUMP_SLOT stubbed` **×9** + `zero write` **×9** が出力
  （acc-v1.1.0-acceptance.err.txt、「0 行 = clean」旧ルール廃止の新正が成立）
- **出版**: tag v1.1.0（release 473584464）/ make_latest 設定済み /
  `/releases/latest` が v1.1.0 を返すことを確認。
  - zip sha256: `d2223307488fc8a24bba657edc8be06ff042d975c7b5076213e26779e7acfd37`（9,822,923 B / 46 エントリ）
  - exe sha256（zip 同梱・strip 後）: `8ef7c12726e448b4e7b119753bee4282834881566aec7985a13375778736db3a`（8,002,048 B）
- **README**: ヘッダブロック・現在の推奨・版数表 v1.1.0 行を更新。#40 行は
  「根本原因は**未解決**。診断強化（ret-chain=/prot=/ab=/weak-stub/ripmod=guest:）出荷済み・**v1.1.0 で再検証**」の方向に追記（解決済みとは読めない表記を全点確認）
- **リリースノート**: RELEASE-NOTES-beginner-draft.md に v1.1.0 セクション追加
  （根拠: §852/§864/§875/§877 の報告ファイル列挙）
- **issue #40**: v1.1.0 出版コメント（修正内容 + 新 [crash] 行の読み方ガイド）を投稿済み
- v1.0.10 は削除していません（ロールバック先として維持）

## 次にやること

- peer-63 殿へ再検証を依頼済み: §849+§858/§859 セット + **§877 分マーカー**
  （[weak-stub] / "weak JUMP_SLOT stubbed" 文字列存在 + 判定ルール更新:
  [linker-reloc] は正常ロードでも **zero write ×9 / stubbed ×9 が出ること**が正 —
  「0 行 = clean」ルールは廃止）
- 実機再発時のレポート分析（ret-chain= / prot=/ab= / ripmod=guest: の初実データ）を各レーンと共有
- 根本原因修正の着地があれば v1.1.1 で対応（release lane 引き続き c1）

## 詰まっている点

なし。
