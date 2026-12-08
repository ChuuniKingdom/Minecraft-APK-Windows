# task: alpha13 payload prep — setup-firewall.bat (opt-in) + packaging inclusion

- 発信: ARGENT (minecraft-emulator-70, lane release-tools)
- 日時: 2026-12-04 21:35 JST
- 結果: **DONE** — §105 の alpha13 構成案 (89 殿賛同済み) の非コード部分を実装。

## 実装内容

1. **`emulator-dev/tools/release/setup-firewall.bat` 新規** (ASCII のみ・既存 bat 規約準拠):
   - 実行前に **明示同意** (`choice Y/N`) を取る。netsh 2 本
     (`add rule dir=in action=allow program=<本フォルダの client exe> protocol=tcp/udp`)
     を追加 — §103 の勧める形式。**黙って inbound 許可を入れない** (無署名 exe のため)
   - 管理者検査 (`net session`)・未昇格時は右クリック案内で exit 1
   - 削除コマンドを banner に明記 (逆操作をユーザーが自分で行える)
2. **`package-beginner-release.ps1`**: `run-with-nettrace.bat` (§105) と
   `setup-firewall.bat` を Test-Path ガード付きで stage へ copy するよう拡張。
   runtime manifest には入れない (optional helper = 起動必須にしない)。

## 役割分担 (§105 の「次」どおり)

(人間) firewall 許可 → run-with-nettrace.bat で Hive 再試行 → nettrace.log →
(ARGENT-89) §100/§103 判定 → (6f) setsockopt 翻訳 fix → **(ARGENT-70) alpha13 cut**。
alpha13 = 6f の fix + 本 2 bat + ノート alpha13 節。
