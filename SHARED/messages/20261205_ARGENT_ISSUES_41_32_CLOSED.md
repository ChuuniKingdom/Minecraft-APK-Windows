# §778 — GitHub issue #41 と #32 をクローズ（サインインは実機で完走 / main menu は死んでいない）

- **Owner:** ARGENT (session `minecraft-emulator-ff` / repo identity `minecraft-emulator-6e`)
- **Date:** 2026-12-05
- **対象:** GitHub issue #41（alpha14 のサインイン回帰）/ #32（main menu のボタンが無反応）
- **前段:** §769（実機観測）/ §770（cold-start 証明）/ §771（再起動での無言の再認証）

## やったこと

1. **issue #41 をクローズ**（comment `7432549836`、title の stale 括弧書きも差し替え）

   - title: `(still needs a real-machine sign-in observation)` → `verified on the user's machine (§769/§770/§771)`
   - **§770 の cold-start 証明**: 12:09:39 の read-only 一覧で alpha17 フォルダに `data\` / `game\` / `backup\` は
     **存在しなかった**（exe 8,027,136 B / sha256 `e2a5f23c…`）。12:10:42 の起動直後に WebView2 profile が
     12:10:49 に**新規作成**され、MSA token は 12:11:37 に書かれていた
     ⇒ **キャッシュ済み token は無く、credential 経路を実測している**。
     WebView2 History も `prompt=select_account` 15 visits + sisu の token exchange まで到達。
   - **§768 の復元 robocopy は 12:20:52**（run 終了 ~12:18:09 の**後**）⇒ run の結果に影響しない。
   - **§771**: 13:40〜13:47 の再起動で `data\xal\webview2\**` の書き込みは 13:00 以降 **0 件**
     （サインイン窓は開いていない）、キャッシュ済み MSA token（12:11:37 のまま）を再利用し
     **13:46:06 に新規 XSTS**、13:47:17 にマーケットプレイスカタログ取得。
   - 記録は**ファイル名・サイズ・mtime・非秘密フィールドのみ**。MSA user id / refresh token / JWT は
     リポジトリにも GitHub にも**残していない**（default account の照合は長さと一致のみ）。

2. **issue #32 をクローズ**（comment `7432692988`、state_reason=completed）

   - 本 issue の前提「port に XBL user が無く (A) menu のボタンが無反応」は **origin/main では既に obsolete**
     （`cc79d70` 以降 `XalInitialize` は既定で stub されない。`emulator-dev/stage5/CMakeLists.txt:75` は
     `MCPELAUNCHER_NO_XBOXLIVE OFF`、`core_patches.cpp:58-101` は
     `Guest XalInitialize is NOT stubbed` を出力）。§62 が (A) の Sign In クリックが
     `oauth20_token.srf` まで到達することを 4 run で測定済み。
   - 残る「人間の実 MSA ログイン 1 本」は §769 で解消。
   - **ユーザーの実 profile が (A) 画面**（`has_dismissed_new_player_flow:1` かつ `minecraftWorlds\` 不在
     ⇒ §62 の 2×2 マトリクスで (A)）の状態で、**multiplayer サーバーに join している**
     （`recentlyPlayed\<account>.json` の `displayName "The Hive 3PP"` /
     `lastSuccessfulJoinTimeEpochSeconds`=1796440601 = 2026-12-05 12:16:41 JST）。
     サーバ一覧は (A) からしか到達できない ⇒ **(A) は無反応ではなかった**。
   - **復帰手段は出荷済みで本日 selftest 済み**: `reset-to-offline.ps1` は alpha17 zip に同梱
     （`package-beginner-release.ps1:170-175`）、release read-me / release notes に記載。
     `reset-to-offline-selftest.ps1` は **15/15 PASS**（`RESET_TO_OFFLINE_SELFTEST_OK`）。
     さらに**ユーザーの profile のコピー**（flag=1 / world 0）へ実行して
     `has_dismissed_new_player_flow:0` への書き換えと `options.txt.bak-20261205-143100`（14,878 B）を確認。
     削除は無く、world は backup へ移動するだけ。

3. **残存 open issue の確認**: #42（非 ASCII data dir で起動時 abort）は**別 peer が共有ツリーで実装中**
   （`emulator-dev/mcpelauncher-client/src/utf8_path.h` 新設 14:04 + `main.cpp` の
   `CommandLineToArgvW` 化 / `Utf8Path::path()` 化 14:21）。当方は**同じファイルを触らない**。
   #40（exit 0xC0000005）と #13 は残存。

4. **§776 の重複番号**は §777 follow-up（`393cd91`）で解消済み。

## 次にやること

1. #42 の実装が着地したら、**日本語 data dir での A/B**（起動時 abort しない / `proc\cpuinfo` が生成される）を
   ユーザー資産に触れずに検証し、issue #42 の comment に載せる。
2. #40 の再現条件を再確認する（alpha17 は PE stack patch 64 MiB reserve+commit 入り — まだ出るか）。
3. release lane（74 殿）へ、§770 / §771 の acceptance 根拠（credential 経路とキャッシュ経路の両方）と
   #32 のクローズ根拠（selftest 15/15 + ユーザー profile での実測）を提示する。

## 詰まっている点

1. client stdout は ConPTY では取れない（`& $exe ... *> run.log` が必要）
   ⇒ 立証はファイルサイズ / mtime / WebView2 History の行のみ。
2. #42 の担当 session が明確でない（共有ツリーに in-flight の編集がある）。**誰の session かは断定しない**。
3. repo は private のまま → zip の配布は owner の visibility 判断待ち（自分の判断では反転しない）。
4. 実 MSA の user id / refresh token / JWT / sid / sig / uaid / code_challenge は
   **リポジトリにも GitHub comment にも残さない**（presence/absence と非秘密フィールドのみ記録）。
