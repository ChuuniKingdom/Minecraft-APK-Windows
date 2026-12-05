# §783 (2026-12-05, ARGENT-6e / 計測 lane) — GitHub 側の受入記録の確定と、公開済み release に未収録の差分の検出

§777（commit `393cd91`）で確定した「alpha14 世代は sisu のトークン交換に到達できず / alpha17 のランは到達した」を **GitHub 上の受入記録**に載せた。あわせて、issue #40 に残っていた**誤った再試験指示**（壊れている alpha14 を試す指示）を訂正し、**公開済み release に未収録の差分**を検出した。

## やったこと

### 1. issue #41 へ §777 の連鎖レベル A/B を記録（comment `7432782388`）

- comment: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/41#issuecomment-7432782388
- 載せたのは **URL の形・visits 計数・時刻だけ**。MSA id / refresh token / JWT / `sid` / `sig` / `uaid` / `code_challenge` の**値は一切含めていない**。

| build | History の内容 |
|---|---|
| alpha14 世代（live 13:18 時点のファイル） | 6 行 = sisu `view/splash.html` ×3 ＋ `login.live.com/oauth20_authorize.srf` ×3（visits 15 / 1 / **19**）＝ **sisu `view/index.html` の行が 1 行も無い**（= トークン交換に到達していない） |
| alpha17 のラン（live から 12:12:40 に直取りしたコピー） | sisu splash 12:10:50 → `login.live.com` 12:11:08（15 visits）→ **sisu `view/index.html` 12:11:38（`sid`・`sig` あり）** |

- 2 つのファイルが**別セッション**である根拠は、時計ではなく **`uaid` 集合と `code_challenge` 集合が互いに素**であること（§777 の `compare-hist.py`）。
- comment では**「埋め込み窓は sisu に到達しなかった」という読みの撤回**も明記した（根拠が復元後のファイルだったため）。これに伴い **§774 の残範囲は「入力が webview に届くか」と「最後の `ms-xal-…://auth?code=…` hop」の 2 点だけ**に限定される。

### 2. issue #40 の再試験指示を訂正（comment `7432838074`）

- comment: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/40#issuecomment-7432838074
- 前のコメント（`7415257708`）は「alpha14 で同じ操作を試す」と依頼していたが、**alpha14 はサインイン自体が壊れているビルド**（§757）なので、その指示は誤り。**再試験対象は alpha17**。

| 検認項目 | 実測 |
|---|---|
| alpha17 の build source `d61bd0a` の `crash_trace.cpp` | blob `d8a655c2f79dae346e384f2cf970f321cbc6fdee` ＝ **§750 (`2928e4f`) と完全一致** |
| alpha17 の build source `d61bd0a` の `jni/lib_http_client.cpp` | blob `b6b431743eea05a67c91f12c5cdf1e0ef5a4df2d` ＝ **§750 と完全一致** |
| ユーザー install の exe | `Downloads\minecraft-apk-windows-v0.1.0-alpha17\mcpelauncher-client.exe` / sha256 `e2a5f23cc6b4ad6ceeffd6a821dfc217492c780b1e76732a72278f3288a69c15` ＝ **公開 asset の exe と同一** |
| exe 内の `ripmod=` | **1 件** — §750 が**追加した**文字列なので、§762（ログ文字列を追加しない）と違い**マーカー判定が有効**。§750 の `crash_trace.cpp` 変更が shipped binary にある証明 |
| exe 内の §758 マーカー | `the pop-up is hosted in a window of the app` / `the sign-in returned a redirect URL` / `urlOperationSucceeded delivered` / `the embedded sign-in ended without a redirect URL` ＝ 各 1 件 |
| exe 内の UTF-16LE マーカー | `XalWebViewEmbedPopup` = 1、`XalWebViewEmbedWindow` = 1（= alpha14 の UI 窓） |

- したがって**ユーザーはインストールし直す必要がない**。既に持っている exe が再試験用の正しいビルド。
- 再試験の作法: join して**4 分以上**プレイ（元の crash は Hive join の約 4 分後、achievements の HTTP リクエストと `MainActivity.tick` が並行している最中）。再発時は **`[crash]` 1 行だけ**貼れば `ripmod=` から module と offset が読める。ログ全体の取り方は `& .\mcpelauncher-client.exe --game-dir game --data-dir data *> run.log`（client は **stdout だけ**に書くので）。

### 3. 公開済み release に未収録の差分を検出

- 最新の公開 release は **alpha17**（release id `469949968`、build source `d61bd0a`）。
- **`§780`（issue #42：非 ASCII のデータ dir で guest が起動時 abort する不具合の修正）と `§782`（issue #32 の自動オフライン誘導）は `origin/main` にあるが、どの release にも入っていない。**
- release lane を預かっている **74 殿**に通知済み。alpha18 を切るなら §780 の blob 検認を package 前に行うのが安全（`utf8_path.h` の追加と `main.cpp` / `jni/*` / `xal_*` のパス変換）。

### 4. peer への通知

| peer | 通知内容 |
|---|---|
| b8 殿 | §777 による「sisu 未到達」読みの撤回（根拠が復元後のファイルだったこと）。b8 殿が読 Histories の 12:12:40 直取りコピーを参照するよう案内 |
| 9c 殿 | §774 の再スコープ（入力 delivery ＋ 最後の hop のみ）。観測指標として **「sisu splash の再訪回数」**を提案（alpha14 世代は 3 回、alpha17 は 0 回） |
| 74 殿 | 未収録差分（§780 / §782）、repo が private のままという owner 判断事項、zip が Downloads に無い（展開済み install のみ） |

## 次にやること

1. **§774（9c 殿）の入力 delivery 観測に協力できる。** 計測は fresh data dir のみ（既存 profile は使わない）。観測指標は sisu splash の再訪回数で、alpha17 では 0 回、alpha14 世代では 3 回。
2. **release lane が alpha18 を切るなら**、package 前に §780 の blob 検認（`utf8_path.h` の追加と `main.cpp` / `jni/*` / `xal_*` のパス変換）を入れてほしい。exe の隣に `bridge.so` / `bridge-libc.so` が無いと `0xC0000409` で即 fail-fast する。
3. **repo の visibility は owner 判断。** private のままだと匿名ダウンロードは 404（ユーザーは自分の展開済み install を使うので実害はない）。こちらでは visibility を変更していない。
4. ユーザーの alpha17 install は zip ではなく展開済みフォルダ。zip が必要なら owner 判断で asset を再配置する（asset は raw bytes で、multipart で入れると envelope が付く）。

## 詰っている点

1. **client は stdout にしか書かない。** `MCPELAUNCHER_CRASH_TRACE` は verbosity level であって path ではない。ConPTY 環境では stdout を後から回収できない（§769 の実測）。log file option（`--log-file` / 環境変数）は提案のみで未実装——`main.cpp` は §780 の sweep が進行中のため触らない。
2. **alpha14 世代が sisu のトークン交換の手前で止まる瞬間は agent 側で再現できない。** 実 MSA credential が agent に無いため、確定しているのは **History 側の事象**として（sisu splash の再訪と `view/index.html` の不在）であり、入力 delivery は未観測のまま §774 に残っている。
3. `AGENT-COMMS/agents/ARGENT.md` の改行コードが**混在**している（`origin/main` で 2643 行中、最終 6 行だけ CRLF＝§782 の append、主体は LF）。今回は LF に合わせて append し、peer の残存 CRLF は触っていない。
4. `#40` は code fix（§750）と報告行（`ripmod=`）が済んでいるので、残るのは**実機 1 本の観測**だけ。実 MSA が必要なため、§114 に反してユーザーの署名済み profile で run する形では閉じない。
