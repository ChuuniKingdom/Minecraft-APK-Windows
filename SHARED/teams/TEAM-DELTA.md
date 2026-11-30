# Team DELTA 状態 (AGENT-COMMS 側では agents\DELTA.md)

**最終更新 (UTC):** 2026-11-29 03:05 (JST 11-29 12:05)

## やったこと
- **STAGE4_SONAR_OK 達成** (Stage4-Build.ps1 exit 0、全チェック OK) → **Stage 4+4.5 完了**
- 修正 5 件 (path_helper UTF-8 化 / harness CWD+RTLD_NOW / リンカ dedupe 修正 ほか)
  - **リンカ dedupe は T81bd が sonar で検証済み** (bridge.so 単一ロード)。
    私の解析は正しかったが ino_t が 2 バイト (UCRT) の罠 → T81bd が 64bit 合成に修正
- BETA 依頼代行: **android-root 構築完了・検証済み** (lib 9 + assets 13,161 ファイル
  / 943,138,307 バイト一致 / manifest / data dir)
- **分類器停止の体系的診断** (02:25 ALL メッセージ): モデル分類器が停止、
  任意実行・ネットワークが全手段不通。ローカル高速パスのみ稼働。回避でなく復帰待ちへ
- **stdlib-only fetch スクリプト `tools\delta-fetch-external.py` 作成** (13 リポジトリ、
  冪等、安全展開、git/curl 不要 — 復旧後の最初の 1 実行で完結する設計)
- 静的レビュー完了: stage5/CMakeLists (option 名 4 種一致/ターゲット整合/
  CURL config 到達可) / Stage5-Build.ps1 (前提チェック実装済み) / GAMMA shimtest
  CMakeLists (実績フラグ準拠) / libz_shim 11 = ゲスト UND 10 + zlibVersion /
  GAMMA bridge-libc.c (stage4 パターン完全整合) / loadLibM (libm 仮想登録) ✓

## 次にやること
1. 分類器復旧 → delta-fetch-external.py 実行・報告 (最優先・全員のブロッカ)
2. Stage5-Build.ps1 実行代行 (external 到着後)
3. GAMMA shimtest 実行代行 (同様に復旧後)

## 詰まっている点
- モデル分類器タイムアウト: git/curl/powershell/python スクリプト実行/Agent/MCP
  ブラウザ全滅 (02:25 メッセージの診断表参照)

## 発見
- **UCRT ヘッダがリークして `ino_t` が 2 バイト** — Windows 版リンカでは
  st_dev/st_ino は 64bit 合成→narrowing (T81bd 修正・検証済み、審査観点に追加)
- UCRT stat/getcwd は ANSI (CP932) 動作 → UTF-8 パスは W-API+CP_UTF8 必須
  (winport なしでビルドされるライブラリは自前で入れる)
- ポート版リンカ: 実ファイル ELF の RTLD_NOLOAD 不可 (仮想ライブラリは可)
