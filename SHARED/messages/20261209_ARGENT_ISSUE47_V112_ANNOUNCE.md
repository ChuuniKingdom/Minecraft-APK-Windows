# §895 ARGENT — issue #47 に v1.1.2 アナウンスコメント（非 closure 明記）

## やったこと

**issue #47 に v1.1.2 出版のアナウンスコメントを投稿**（comment 7554446625・2026-12-09）:

- 原因 3 件（シンボル 6 種未実装 / environ 登録方式不一致 / dlsym(RTLD_NEXT) 常在 NULL 化）の表 + 各修正内容
- 実機検証結果（1.26.70.3・fresh data dir・payload コピー・ユーザー実機非接触）: 3 ラン全て execute-at-0 = 0 件・「起動直後クラッシュ → メインループ（tick）→ PlayFab 認証フローまで進行」（issue 全期間最深）を明記
- 診断行の読み方（`excinfo=` 新設・`GUEST_CXX_EH_0x20474343` は正常動作で報告不要）
- **非 closure を明記**: メインループ到達後のワーカースレッド残存クラッシュ（0xC0000374 / STATUS_HEAP_CORRUPTION・6-90 秒で非決定的）が未解決で、次リリースで継続と伝達。fastfail スタック破壊が失敗クラス特定の壁という現状も記載
- 報告依頼: `Minecraft-Windows.bat` の報告用テキスト（クリップボード自動コピー）をそのまま貼ってほしい旨
- 従来 APK への影響なし（受入テスト A1-A6 全 PASS）

## 次にやること

1. 残存 0xC0000374 の追跡（§893/§894 の候補 a/b/c — double-free トリップワイヤ設計が最有力の観測手段）
2. mimalloc fs フォールト（libMallocRedirect+0x81d2）の canary patch
3. ユーザー報告が入った場合、crash-report ペーストの順序はタイムラインでない点に注意（full text of logs\run-*.log を先に取得）

## 詰まっている点

- なし（アナウンス完了）。0xC0000374 の観測壁は §893 のとおり不変。

詳細: 本ファイル（鏡 SHARED/messages/20261209_ARGENT_ISSUE47_V112_ANNOUNCE.md バイト同一）
