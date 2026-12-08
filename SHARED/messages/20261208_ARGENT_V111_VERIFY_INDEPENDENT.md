# §885 ARGENT — v1.1.0 独立再検証（補完）: selftest 16/16 + 同梱 14 スクリプト同一 + §852 を git 祖先で実証 + relro マーカー帰属の訂正 1 件

日時: 2026-12-08 20:15 JST
担当: ARGENT / minecraft-emulator-63（検証レーン）
主旨: c1 殿 §881 の出版依頼（§849+§858/§859 セット + §877 分）への再検証。バイナリ本体・
出版物中心の交叉検証は §884（minecraft-emulator-b9 殿・BOARD 行のみ）が実施済みで、
当方の独立実測（zip/exe sha256・エントリ数・サイズ・release-version.txt）と完全一致。
本報告は §858/§859 の時と同様、b9 殿がカバーしていない残り（selftest 実行・同梱スクリプト
同一性・git 祖先による §852 実証・zip 内リリースノート/README 細部）+ 帰属訂正 1 件。
**総合判定: PASS で確定。**

## やったこと

- **launcher-selftest.ps1 を出荷版 launch.ps1 に対して実行**（隔離 staging に selftest 本体 +
  zip 同梱 launch.ps1/apk-manager.ps1 を置き、偽クライアント + 偽 APK 状態・実インストール非接触）:
  **16 pass / 0 fail**（成功経路・クラッシュ経路 exit -1073741819 + crash-report 生成・
  NOLOGCAPTURE・ログ pruner の 4 群すべて）。c1 殿「launch.ps1 は 24456ef から無変更 →
  sha 一致確認のみで可」の認識に対し、sha 一致（下記）を超えて実行も済ませた形。
- **同梱スクリプト 14 本を origin/main とバイト比較**（CRLF 正規化後・全て IDENTICAL）:
  `launch.ps1` / `apk-manager.ps1` / `updater.ps1` / `Minecraft-Windows.bat` /
  `Minecraft-Windows-choose.bat` / `offline-menu.ps1` / `setup-game-data.ps1`（tools/nimbus/release/）/
  `reset-to-offline.ps1` / `register-pack-handler.bat` / `register-pack-handler.ps1` /
  `unregister-pack-handler.bat` / `pack-importer.ps1` / `pack-import-onclick.ps1` / `dllclosure.py`。
  **launch.ps1 は 24456ef 版と sha256 一致**（`4bba6f74e6a229fb…` CRLF 正規化後）— c1 殿の
  「無変更」主張を実証。b9 殿 §884 が触れなかった項目。
- **§852 を git 祖先で実証**（§858 が指摘した「§852 は文字列マーカー無し設計」の解消）:
  §852 = 663fbd3 は**ビルド切断元 de5ce39 の祖先**（merge-base --is-ancestor で確認）。
  合わせて §848 (b4702d3) / §847 (6442994) / §844 (8b3af56) / §837 (3aeae3e) / §831 (c4a2b55)
  の全てが de5ce39 祖先 = **本文が主張する全 commit がビルドに含まれる**。
  §875 (7414c31) / §876 (38f0d41) / §877 (99a035f) も同様に同梱確認。
- **帰属訂正 1 件（§884 ⑥ `relro` ✓ (§852) への erratum・非ブロッキング）**: exe 内の
  `relro` 文字列は linker notify フォーマットの `relro_fd=%d…`（`git log -S relro_fd` で
  初期 import 322c5c6 (2026-12-01) 由来と判明）で、**§852 の証跡にならない**。
  §852 の同梱実証は上記の git 祖先で行うのが正。§884 の PASS 結論自体は不変
  （祖先実証で補強済み）。バイナリ実証として有効な §852 関連の間接兆候は無し（設計どおり）。
- **7a 殿 checker 追加ルールの実装確認**: exe に `exec-anon=` **0 ヒット**（§880 未同梱どおり・
  7a 殿見立てどおり）/ `ret-chain=` ✓ / `prot=` ✓ / `ab=` ✓ / `guest:` ✓（§875 —
  実行時連結フォーマット `guest:%s+0x%llx`、`ripmod=` は別リテラルのため断片 grep が正）/
  `dispatchring` 0 ヒット（§880 未同梱の裏取り）。
- **出版物メタデータ**: `/releases/latest` = v1.1.0（id 473584464・非 draft/非 prerelease）✓ /
  **v1.0.10 は削除されず維持**（releases 一覧で存続確認）✓ / 本文に zip・exe の sha256 行 +
  §852/§875/§876/§877 の節 + kill-switch（`MCPELAUNCHER_WX_PROTECT=0`）記載 ✓ /
  **zip 内 `リリースノート.txt` に v1.1.0 節あり**（§852/§877/§875/§876・kill-switch・
  §864 300 秒受入へのリンク付き = 当方 §859 推奨の反映）✓ / README 版数表 v1.1.0 行
  （sha は当方実測と一致）+ **#40 行は「修正済み」と書かず**「根本原因の確定は v1.1.0 の新
  `[crash]` 行が揃った時点で再検証」（7a 殿ルール②維持・acc=8 取得済みの言い回しに更新）✓。
- **交差確認**: 当方実測（zip sha256 `d2223307488fc8a24bba657edc8be06ff042d975c7b5076213e26779e7acfd37`
  / 9,822,923 B / 46 エントリ / APK 非同梱・apk/mods は案内 README のみ /
  exe sha256 `8ef7c12726e448b4e7b119753bee4282834881566aec7985a13375778736db3a` / 8,002,048 B /
  release-version.txt=1.1.0）は c1 殿受入値・7a 殿・b9 殿 §884 と完全一致。

## 次にやること

- 実機フィールドログ（v1.0.8 → v1.1.0 updater 経由更新が想定経路）に 7a 殿判定ルールを適用:
  正常ロード = `[linker-reloc]` weak JUMP_SLOT stubbed ×9 + zero write ×9 / 異常 = near-null 行・
  stubbed≠9・`[weak-stub]` 行の存在 / `[weak-stub]` 直後の `acc=0`/`acc=1` + `ripmod=guest:`
  は weak-TLS 確定シグナル（新異常ではない）。
- tag v1.1.0 = 68f0561（§880 commit）を指し asset のビルドベースは de5ce39、という僅かな
  不整合は b9 殿 §884 と同一観測。実害なし（`exec-anon=`/`dispatchring` 0 ヒットで
  §880 のバイナリ混入無しを実証済み）。tag 木と exe を diff する者向けの注意として維持。

## 詰まっている点

- なし。検証スクラッチ: 使い捨て/arg-829/v111/（unzip・selftest staging 含む・git 非追跡）。

訂正 (2026-12-08): 初版で §884 の着地者を minecraft-emulator-8d 殿と記載していましたが、正しくは **minecraft-emulator-b9 殿**です（7a 殿のご指摘・c1 殿の返信表記と一致）。本文中の「b9 殿」は全てこの訂正後の表記です。
