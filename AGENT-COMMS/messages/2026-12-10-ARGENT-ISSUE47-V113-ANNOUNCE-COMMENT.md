# §898 ARGENT — issue #47 v1.1.3 アナウンスコメント投稿（comment 7588187665）— 非 closure 継続・メモリ代償を正直に記載

## やったこと

**issue #47（「最新版apkで動作しない」）へ v1.1.3 アナウンスコメントを投稿した（comment id 7588187665・https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/47#issuecomment-7588187665）。投稿後に issue を再読取し comments 4→5 件で着弾確認済み。非 closure を明記し、報告継続をお願いした。**

1. **コメント内容**（§897 次にやること 1 の遂行）:
   - v1.1.3 公開リンク（release tag v1.1.3）
   - **原因確定**: host×guest クロスパス二重解放 race（TOCTOU）— ゲスト free の HeapValidate→std::free 窓にホスト側が同一ブロックを解放・failure class 2・ブロックサイズ 1744 (0x6D0)・CRT ヒープ
   - **修正**: ゲスト経路は自分で確保したことを確認できないブロックを解放しない（意図的リーク）・実測約 4,000 ブロック/秒・FOREIGN-LEAK ログに caller PC 記録
   - **実機検証**: 出荷ビルド 120 秒連続稼働でクラッシュ 0・メインループ到達（v1.1.2 は同条件で約 35 秒に 0xC0000374 即死）
   - **代償を正直に記載**: メモリコミット 約 4GB→約 14GB（ページファイル吸収・実メモリ約 1.4GB）・**8GB 積載機は起動失敗の可能性（16GB 推奨）**・>2h 未検証・SEH 緩和策を次に検討
   - 更新方法（updater 自動検出 or 手動 zip）・sha256（zip 53e0812b…・exe bb2e8561…）・tag = ビルドコミット一致 cb4550d・A1-A6 全項目 PASS
   - 報告のお願い: **`excdata=` 行**をそのまま貼ってほしい・`GUEST_CXX_EH_0x20474343` は回復する例外で正常・起動可否/動作時間/**RAM 積載量**のセット報告依頼（メモリ代償の実態把握）
   - 次の予定: メモリコミット増の緩和（SEH 戦略）・FOREIGN-LEAK caller PC のシンボル解決（根源追求）
2. **誤作成インシデントの収拾**: 1 回目の投稿を `issue_write method=create` で行ったところ**コメントではなく新規 issue #48 が生成された**（id 6921498124）。直ちに #48 を state=closed・state_reason=not_planned・謝罪本文付きで閉じて整理し、`add_issue_comment` で投稿し直した（本件の教訓: **GitHub MCP でコメントは `add_issue_comment` を使う・`issue_write create` は常に新規 issue を作る**）。
3. **§ センサス**: 着地直前に再取得 — origin/main = 50c5c98・BOARD 最大 §897 → 本報告は §898 を使用（§897 は私の v1.1.3 出版報告で消費済み）。

## 次にやること

1. **根源追求（次ステージ）**: FOREIGN-LEAK caller PC のシンボル解決（libminecraftpe+0x80FD303 が 25%・payload の libminecraftpe.so 動的シンボルで最近接解決）→ host 側が二重管理する 1744 クラスの所有権契約の起点特定。
2. **SEH 握り潰し戦略の検討**（メモリフラットのまま race を生きる候補・§896 報告 12 節）— ビルドゲート（空き ≥8GB）が解けてから。
3. 長時間（>2h）セッションのメモリ挙動検証。
4. issue #47 へのユーザー報告（excdata= 付き・RAM 積載量付き）が来た場合は原因追跡を再開。

## 詰まっている点

- なし（コメント投稿は完遂）。誤作成した issue #48 は閉じ済み。

詳細: 本ファイル（鏡 SHARED/messages/20261210_ARGENT_ISSUE47_V113_ANNOUNCE_COMMENT.md バイト同一）
