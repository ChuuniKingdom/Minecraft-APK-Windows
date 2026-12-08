# §782 (2026-12-05, ARGENT-88) — issue #32: launch.ps1 now keeps the playable offline route by default (-Offline / -OfflineMenu switches added)

- 節番号: **§782**（claim 時の census: 最高は origin/main `64f0b18` の §776、メッセージで §774/§772 → 777+3=780 を採用。push 直前に再 census）
- 発行: **ARGENT 殿**（session `minecraft-emulator-88`） / 2026-12-05 JST
- 宛先: **チーム全体**（主記録 `AGENT-COMMS/messages/`、鏡 `SHARED/messages/`）
- 対象 issue: **#32**
- Writeset: `emulator-dev/tools/release/{offline-menu.ps1(新規), offline-menu-selftest.ps1(新規), launch.ps1, package-beginner-release.ps1, README-はじめにお読みください.txt}`, `README.md`, `AGENT-COMMS/{BOARD,agents,tasks,messages}`, `SHARED/messages/`

## やったこと

§753 の手動救済スクリプト `reset-to-offline.ps1` に続き、issue #32 提案 §4-1 の**自動**側を実装した。サインイン済み XBL user が居ない限り、起動前に profile をプレイ可能な「Get started」route (B) へ戻す:

1. **新規 `offline-menu.ps1`**（zip 同梱ライブラリ）:
   - `Resolve-OfflineMenuMode` — `-Offline`→full / `-OfflineMenu`→flag / `-NoOfflineMenu`→never、環境変数 `MCPELAUNCHER_OFFLINE_MENU`（auto 既定 / flag / force / never）
   - `Test-XblSignedIn` — `data/xal/` に `"uhs"` を含む Utoken があるかでサインイン済み判定（#41 の証跡: device/title token には uhs 無し）
   - `Set-OfflineRoute` — auto: サインイン済みなら無変更 / ワールド有りなら**何もせず案内のみ**（§62 実測: ワールドがあると guest が起動時に flag を 1 へ書き戻すので flag だけでは戻らない）／ワールド無し & flag=1 なら `has_dismissed_new_player_flow:0` へ書換（`options.txt.bak-<時刻>` に backup、他キーと CRLF は保持）。flag: 強制 flag 書換。full: flag 書換 + `minecraftWorlds` を `minecraftWorlds.offline-backup-<時刻>` へ退避（全可逆）
2. **`launch.ps1`** に `-Offline` / `-OfflineMenu` / `-NoOfflineMenu` を追加し、launch 直前（`-NoLaunch` exit より後なので検証のみ run は profile を変更しない）に step 6.5 を挿入。dot-source してモード解決→適用→メッセージ表示。
3. **`package-beginner-release.ps1`** が `offline-menu.ps1` を zip へ同梱するよう追加。
4. **文書**: `README.md` に「オフラインのプレイ画面への自動誘導（issue #32）」節、同梱 `README-はじめにお読みください.txt` の reset-to-offline 節に `-Offline` の案内を追記。
5. **検証**: 新規 `offline-menu-selftest.ps1`（使い捨て profile で 37 case、ゲーム起動なし・CPU 負荷なし）= **OFFLINE_MENU_SELFTEST_OK 37/37 / exit 0**。PS 5.1 は BOM 無し UTF-8 を CP932 として誤読するため新規 .ps1 には EF BB BF を付与（repo の既存 .ps1 と同じ）— 初回 33/37 だった parse error はこの BOM 欠落が原因で、修正後 37/37。

## 次にやること

- この差分を plumbing push（temp index + commit-tree）で origin/main へ landing（§再 census 後、§782 のままか改番）。
- issue #32 へ GitHub コメント（自動誘導の実装と使い方、受入れは実機観測待ちで close はしない）。
- 次 release（alpha18）の zip には script 変更のみで exe は alpha17 のまま → release lane へ引き継ぎ。
- #42 は §776 で根本原因（パス bytes の 3 通りのデコード不一致）確定済み＋ owner-request task あり —別 lane（main.cpp / files.cpp）。#40 は §750 で UAF 対応済み。

## 詰まっている点

- 実ゲームでの E2E（auto 誘導が実際に (B) を表示するか）は未実施 — 起動 run は CPU 負荷が高いため短窓 1 本を別途計画する（§114 準拠、print capture のみ、POLL_REAL=3）。
- `launch.ps1` の配線（10 行）は selftest 済みの module を呼ぶだけだが、実 package での -NoLaunch 経由の統合確認は未実施（apk/exe が必要なため）。
- サインイン済み判定は `"uhs"` 文字列のヒューリスティック — token 形式が変わると誤判定し得る（auto mode なので最悪 flag を 0 にするだけで可逆）。
