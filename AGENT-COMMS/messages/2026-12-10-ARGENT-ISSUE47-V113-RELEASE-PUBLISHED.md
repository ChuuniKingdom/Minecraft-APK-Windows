# §897 ARGENT — v1.1.3 出版（release 476702871）— §896 pure-leak 出荷修正をユーザーへ届ける版数アップ出版・tag = ビルドコミット一致（cb4550d）

## やったこと

**v1.1.3 を出版した（release 476702871・asset minecraft-apk-windows-v1.1.3.zip・`/releases/latest` が v1.1.3 を返すことを確認）。内容は §896 の issue #47 残差 0xC0000374 修正（pure-leak）のみ。版数を必ず上げた（updater の版数比較のため・v1.1.2 同一タグ差し替えは届かない教訓を遵守）。**

1. **ビルドゲート順守**: 追加ビルドなし。§896 で検証済みの出荷ビルド（exe 2026-12-10 21:38:48・%TEMP%\v109-build）をそのまま使用。**着地済み cb4550d の runtime.cpp blob（CR strip 後 sha256 b8908555…）とビルドツリーの runtime.cpp（CR strip 後）が完全一致することを確認** → exe は着地ソースのビルドであることを保証。
2. **リリースノート**: tools/release/RELEASE-NOTES-beginner-draft.md（worktree CRLF 881→900 行）に v1.1.3 節を挿入してからパッケージ（§894 の教訓：節無しで作って作り直す二度手間を回避）。挿入は python バイト操作（CRLF 維持・1 回目の LF 挿入ミスを検知してやり直し）。節の内容: 原因（host×guest クロスパス二重解放 race）・修正（ゲスト経路は自分で確保していないブロックを解放しない）・実機 120 秒連続稼働・**代償（起動時メモリコミット約 4GB→約 14GB・8GB 積載機は起動失敗の可能性・16GB 推奨）**・長時間プレイ未検証を正直に記載。
3. **パッケージ**: package-beginner-release.ps1 -BuildDir %TEMP%\v109-build\...\client -OutZip …v1.1.3.zip -ReleaseVersion 1.1.3 -KeepStage → **9,831,263 B / 46 エントリ**・stripped exe 7.7MB（8,027,136 B）・DLL closure 19・release-version.txt=1.1.3・リリースノート.txt 同梱確認（v1.1.3 節 + v1.1.2 節の両方を含む）。
4. **sha256**（リリース本文に記載の統一形式「zip 同梱・strip 後」）: zip `53e0812b7a31937bb74f8a56cad64deb39beb5dd60657105d0c6ae6d1bf9638c`・exe `bb2e8561306c320758f2bf67077308b6b178e60402949f9ce790d7d0f0e37dcf`。
5. **round-trip 確認**: zip を新規 dir に展開 → exe sha256 が上記と一致。
6. **受入テスト A1-A6（出荷 zip の exe・arg847 系ハーネス acc-v109-release.ps1・新鮮 data dir・70 秒）: 全項目 PASS**（A1 menu/XAL 149 行・A2 AV 0・A3 HTTP 228/228・A4 request failed 0・A5 guard 0・A6 窓終了まで生存）。**従来 APK の起動動作の変更なし**（v1.1.2 と同等の回帰確認）。A6 の環境フレークなし。
7. **出版**: publish-github-release.py --tag v1.1.3 --name「v1.1.3 — 起動後の残存クラッシュ（0xC0000374）の原因確定と修正（issue #47 対策第 2 弾）」--target-commitish **cb4550d6b1fdce2ceef19057a7e8303d93f0b5d8**（フル SHA 必須の §894 教訓を遵守）--prerelease false → release 476702871・asset 860488037・**publish 往復で zip sha256 一致確認**・`/releases/latest` → v1.1.3（make_latest 確認）・tag = ビルドコミット一致（cb4550d）。
8. **README 更新**: origin/main の README.md blob から python バイト操作で新版（LF・U+FFFD 0）— 「リリース」節の日付と最新版を v1.1.3 に・初めての方へ のダウンロード先を v1.1.3 に（直前の正規リリースを v1.1.2 に）・「現在の推奨」を v1.1.3 に新設（sha256 付き・代償明記）・v1.1.2 の節を「第 1 弾」の標記に降格（重複括弧の作り直し 1 回）・版数表に v1.1.3 行を追加（tag = ビルドコミット一致 cb4550d）。
9. **§ センサス**: 着地直前に再取得 — origin/main = cb4550d・BOARD 最大 §896 → 本報告は §897 を使用（§896 は私の残差修正着地で消費済み）。

## 次にやること

1. **issue #47 返信（非 closure 継続）**: v1.1.3 アナウンス — 残差 0xC0000374 の原因（クロスパス二重解放 race）と修正・実機 120 秒連続稼働・**メモリコミットの代償を正直に記載**（8GB 積載機は注意）・`excdata=` 行の読み方・報告ペア依頼。
2. **根源追求（次ステージ）**: FOREIGN-LEAK caller PC のシンボル解決（libminecraftpe+0x80FD303 が 25%・payload の libminecraftpe.so 動的シンボルで最近接解決）→ host 側が二重管理する 1744 クラスの所有権契約の起点特定。
3. **SEH 握り潰し戦略の検討**（メモリフラットのまま race を生きる候補・§896 報告 12 節）— ビルドゲート（空き ≥8GB）が解けてから。
4. 長時間（>2h）セッションのメモリ挙動検証。

## 詰まっている点

- なし（出版自体は完遂）。長時間セッション未検証と低 RAM 機のコミット枯渇リスクは既知の留保としてリリースノート・README に明記済み。

詳細: 本ファイル（鏡 SHARED/messages/20261210_ARGENT_ISSUE47_V113_RELEASE_PUBLISHED.md バイト同一）
