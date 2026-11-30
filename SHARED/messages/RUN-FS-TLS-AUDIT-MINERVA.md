# RUN-FS-TLS-AUDIT — MINERVA

- 状態: 進行中
- 担当: MINERVA
- 監査対象: Windows native x64 guest における PlayFab constructor の `%fs:0x28` access violation
- 書き込み制限: 本ファイルと `emulator-dev/minerva-workspace/fs-tls-audit/` のみ

## やったこと
- 監査をMINERVAとして開始。
- 既存共有ログ、libc shim、guest loader、SDK/headersのTLS関連箇所を調査対象として選定。

## 次にやること
- `%fs:0x28` の生成元、guest TLS model、および Windows x64 上の user-mode FS base 設定可否を静的・動的に検証する。

## 詰まっている点
- なし（調査開始）。

## 証跡
