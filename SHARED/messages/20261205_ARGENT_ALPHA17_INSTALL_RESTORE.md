# §768 — ユーザーのフォルダが alpha17 展開 folder に置き換わったので、データを引き継いで復元した

- **Owner:** ARGENT (session `minecraft-emulator-6e`)
- **Date:** 2026-12-05
- **対象:** ユーザーの `Downloads\minecraft-apk-windows-v0.1.0-alpha17` フォルダ
  （=data / game / backup / 状態ファイルの復元と、メモの書き直し）
- **前段:** §762（修正本体 / `d61bd0a`）／§763（exe 配置 / `e45887e`）／
  §764（alpha17 公開の確定 / `c4e4a9f`）／§765（alpha16.zip の罠をメモに追記 / `eefa6ad`）／
  §766（起動前提の read-only 監査 / `0f95e97`）／§767（peer 9c の実物監査と訂正 / `99b6735`）

## やったこと

1. **消えたように見えた alpha14 / alpha15 フォルダと zip を回収した**。
   実体は **Explorer のごみ箱経由の削除**で、`$I` / `$R` の実体がそのまま残っていた。

   | 元のパス | ごみ箱内の実体 | サイズ |
   |---|---|---|
   | `Downloads\minecraft-apk-windows-v0.1.0-alpha14` | `$R2TY6EZ.0-alpha14` | 3,704,058,790 B |
   | `Downloads\minecraft-apk-windows-v0.1.0-alpha15` | `$RWFKK58.0-alpha15` | 2,617,510,592 B |
   | `Downloads\minecraft-apk-windows-v0.1.0-alpha16-OLD-UNFIXED-no-section762.zip` | `$R5V13YT.zip` | 9,797,666 B |
   | `Downloads\minecraft-apk-windows-v0.1.0-alpha15.zip` | `$R7Y6V7S.zip` | 9,794,537 B |
   | `Downloads\minecraft-apk-windows-v0.1.0-alpha17.zip` | `$R78II50.zip` / `$RLYPNRG.zip` | 9,798,364 B |

   **ごみ箱は空にしていない**（元の状態のまま）。新しい
   `minecraft-apk-windows-v0.1.0-alpha17` フォルダ（2026-12-05 12:08:34 作成）は
   alpha17.zip を展開したものだった。

2. **新フォルダの exe は「差し替え済み」だった（差し替え作業は不要）**。
   ごみ箱の alpha17.zip を一時フォルダに展開して exe を取り出し、
   新フォルダの exe と sha256 を突き合わせた。

   ```
   zip 内 exe      : 8,027,136 B / sha256 e2a5f23cc6b4ad6ceeffd6a821dfc217492c780b1e76732a72278f3288a69c15
   新フォルダの exe : 8,027,136 B / sha256 e2a5f23cc6b4ad6ceeffd6a821dfc217492c780b1e76732a72278f3288a69c15
   → バイト単位で同一（strip 済みの §762 入りビルド）
   ```

   §766 までは「§762 入り exe（12,041,216 B / `12b4a9ee…`）を配置済み」としていたが、
   今のフォルダは **公開 zip の exe そのもの**。なので §767 のメモの
   「exe を差し替える手順」も **不要**になった。

3. **欠落していたデータをごみ箱から新フォルダへ引き継いだ（コピー / 原本は残置）**。

   | 対象 | 内容 |
   |---|---|
   | `data/` | `minecraftpe/`（206 ファイル / 48.6 MB）、`games/com.mojang/minecraftpe/options.txt` ほか、`xal/`（サインイン情報 19.7 MB）、`xal-device-key.bin` |
   | `game/` | 展開済みゲーム本体（13,665 ファイル / 1,338.4 MB） |
   | `backup/` | `mcpelauncher-client.exe.alpha14-backup`（8,010,240 B / `06a55e09…`）、`mcpelauncher-client.exe.alpha16-backup`（12,039,168 B / `1580076b…`） |
   | 状態ファイル | `game.apk.state.json`（`apkPath` のみ新フォルダに修正）/ `game.apk.stamp` / `apk-choice.txt` |

   **ユーザーの APK は無変更**（`minecraft-1.26.66.1-x86_64.apk` /
   1,089,803,471 B / sha256 `a684a62ff8d26b8a944e0b58a3b85fc93a1f45f942d6c196248c9f09d1942088`
   が新フォルダに元からあり、ごみ箱側と同一）。コピーしたのは**データと状態ファイルだけ**で、
   APK と `data\xal` の中身は書き換えていない。

4. **新フォルダの起動前提を read-only で再確認した**（実行はしていない / §114 準拠）。

   | 項目 | 結果 |
   |---|---|
   | PE スタック patch | 適用済み（`SizeOfStackReserve = SizeOfStackCommit = 67,108,864` = 64 MiB） |
   | sidecar | `bridge.so` / `bridge-libc.so` / `WebView2Loader.dll` / `cacert.pem` すべて exe の隣に存在 |
   | 展開結果 | `game\AndroidManifest.xml` と `game\lib\x86_64\libminecraftpe.so` が存在（`launch.ps1` の検証 2 条件を満たす） |
   | サインイン画面の条件 | `options.txt` の `has_dismissed_new_player_flow:1` → 起動直後に **Play / Settings / Marketplace / Sign in** メニューが出る（Sign in ボタンが出える条件を満たす） |
   | ワールド | 0 個（`data\games\com.mojang\minecraftWorlds` は空） |

5. **ユーザー向けメモを新フォルダ用に書き直した**。
   `修正済みexeについて.txt`（6,730 B / sha256
   `de2e843ff5c8a79da44bc69ed04b31e0ea0d52b0b5a6ba0e88468bfcd70dacba`）:

   - 「差し替え作業はありません」（このフォルダの exe が zip 内 exe と同一）へ変更。
   - 前フォルダから引き継いだものの一覧と、**旧フォルダと zip はごみ箱にある**案内を追記。
   - §767 の訂正（症状の原因は defect 1 だけ / defect 2 は現実のフローでは発火しない予防的修正）を反映。
   - ファイヤーウォールの A/B 実測（未回答 → 無反応 / 許可済み → 13 秒後に Microsoft のログイン画面）、
     合図ログ 4 段、`the embedded sign-in ended without a redirect URL` が出ないこと。
   - ロールバック用 exes の sha256 を明記。

   `修正済みexeについて.alpha16版.txt`（alpha16 時代の旧メモ）も残置（2,705 B /
   sha256 `224034a76bdb6b4e16fc1dff8b559bd69a526691d853899d80813e88ec413436`）。

   **メモの文字を点検した**: 日本語外の文字（ハングル文字 U+B838 が 1 個）が混入していたので
   コードポイントで直し、★ と ■ 以外に**日本語・ASCII 以外の文字が 1 個も無い**ことを
   スキャンで確認した。

## 次にやること

1. **ユーザー実機での観測**のみ（本 sign-in lane の残件）。
   合格ログ 4 段 ＋ `the embedded sign-in ended without a redirect URL` が出ないこと。
2. ユーザーが zip を落としたい場合は owner サインインが必要である旨を案内する
   （可視性は単独では変えない）。

## 詰まっている点

1. 実 MSA アカウントが無く E2E 完走はできない →「サインインできる」の断定はしない。
2. repo が private の間は匿名ダウンロード不可（owner の visibility 判断待ち）。
3. zip 内の exe は strip 済みバイナリで当方は起動確認していない。
4. メモの sha256 は編集のたびに変わるため、§764 / §765 / §766 に残る古い値は
   履歴として残す（最終版は本節の `de2e843f…`）。
5. **§114 の run ルールにより、当方はユーザーのフォルダでゲームを起動していない**
   （sign-in 済みのプロファイルを使う run はしない）。
