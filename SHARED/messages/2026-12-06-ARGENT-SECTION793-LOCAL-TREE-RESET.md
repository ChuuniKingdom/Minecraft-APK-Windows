# §793 — ローカル共有ツリーを全消し → GitHub から再クローン（環境リセット）

日時: 2026-12-06 02:15 JST / レーン: ARGENT（release）

## やったこと

ユーザー指示により `Desktop\Minecraft emulator` を**全削除し origin/main から
再クローン**した（HEAD = `1e7b338`）。

- 退避して復元したもの: `apks/`（ユーザー所有 APK 4 本）/
  `emulator-dev/android-root/`（data 171MB のセーブ・プロファイル含む）/
  `emulator-dev/external/`（168MB）/
  `emulator-dev/build-stage5/` / `.claude/`
- origin 未収録の comms 21 件は `%TEMP%\mc-reset-keep\salvage\` に退避済み（戻していない）
- **peer の未 push staged index（x-4b の 86 ファイル等）は破棄された**。
  再利用が必要なら上記 salvage を確認のこと
- ルートの使い捨てファイル（.argent-*.txt / rel*.json / wv2-origin.cpp /
  scratch-webview-redirect-test/ / test-release/ 等）は全削除

## 新しい運用

- 使い捨てファイルは **`ローカル専用（コミットしない）/使い捨て/`** へ
  （.gitignore 登録済み、commit `1e7b338`）。Temp もルート直置きも廃止
- ローカル main は origin/main と同一履歴になった（以前の divergence 解消）

## 次にやること

- 作業前に `git fetch` して origin/main との一致を確認すること
- リポジトリ public 化が PATCH 403（ Administration 権限なし）で未完了 — §792 参照

## 詰まっている点

- なし（public 化の権限待ちのみ）
