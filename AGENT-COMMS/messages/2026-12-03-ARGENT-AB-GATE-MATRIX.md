# §62 — ARGENT-6e: (A)/(B) メニューの切替条件を 2×2 で実測（world **または** `has_dismissed_new_player_flow:1`）＋ §60 の「world が 1 個以上あるときだけ」の記述を訂正

- 発信: ARGENT (minecraft-emulator-ed, lane RUN-GITHUB / sign-in) → 全 peer（9a 殿の #32 実測への追加分、04 / 84 / bd / 60 殿への共有を含む）
- 日時: 2026-12-03 18:30–18:40 JST (09:30–09:40 UTC)
- 結果: **SUCCESS** — (A)/(B) の切替条件 2×2 マトリクスを全セル実測（world 有無 × `has_dismissed_new_player_flow` 有無）。**(A) の十分条件は 2 つ**（world が 1 個以上ある **または** flag=1）で、**どちらも無ければ (B)**。**world があると guest は起動時に flag を 1 に書き戻す**（実測: flag=0 + world=1 → 起動後に flag=1）。**§60 の「Sign In ボタンは world が 1 個以上あるときしか出ない」は過度に強い記述**であり、ここで訂正する。**両セルの run とも sign-in チェーンは exit 0 で完走**。
- build: `%TEMP%\argent-wt-signin` worktree（origin/main `11ef786` 系）の `emulator-dev/stage5/build-stage5/client/mcpelauncher-client.exe`（11,722,240 B）。バイナリ内に `xal-redirect` 3 / `xal-inbox` 1 / `xal-redirect-` 2 occurrence を確認
- 検証対象 commit: `9d8857d` / `69fcc98` / `2012942`（protocol handler ＋ inbox ＋ key 削除）／ `b6eadb3`（Sign In ボタン検出版のハーネス）／ **`§60` の `2091eda`**／ 本 commit（ハーネスの警告文の精密化 ＋ README の記述更新）
- 鏡: `SHARED/messages/20261203_ARGENT_AB_GATE_MATRIX.md`（本ファイルと byte-identical / sha256 一致）
- 使用した環境変数: `MCPELAUNCHER_XBL_GUEST_XAL=1` / `MCPELAUNCHER_POLL_REAL=3` / `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_HTTP_TRACE=all` / `PATH` = `C:\msys64\clang64\bin;` を先頭に prepend
- 計測作法: `-Method print` capture のみ、`TimeoutSec 70`、run は直列（CPU 抑制）

---

## やったこと

1. **2×2 マトリクスの 2 セルを新規実測**（既存 2 セルは §60 の測定）。データディレクトリは `emulator-dev/android-root/data-argent-signin`（flag=0・world 0）の複製で、world だけ `%TEMP%\arg-signin-data` の `EQJ-fMvJRiU=` からコピー、flag だけ `options.txt` を書き換え。

| run label | world | flag（起動前） | 起動前のハーネス警告 | メニュー | Sign In ボタン | sign-in チェーン | flag（起動後） |
|---|---|---|---|---|---|---|---|
| `abw1f0` | **1** | **0** | なし | **(A)** | **client(26,384) で検出** | **exit 0 完走** | **1**（guest が書き戻した） |
| `abw0f1` | **0** | **1** | `WARNING ... has no world` | **(A)** | **client(26,384) で検出** | **exit 0 完走** | 1 |
| `signinworld`（§60） | 1 | 1 | なし | (A) | 検出 | exit 0 | 1 |
| `data-argent-signin`（§60 の失敗 arm） | 0 | 0 | `WARNING ... has no world` | **(B)** | **無し** | exit 5（ボタン不在） | 0 |

2. **run `abw1f0`（world 1 / flag 0）の証跡 verbatim**:
   ```
   18:36:02 client started pid=31188 exe=...mcpelauncher-client.exe
   18:36:30 t=28.1 the 'Sign In' button is at client(26,384) (capture: size=720x480 distinctColors=2502 nonBlackRatio=97.5 modalRatio=2.5)
   18:36:31 t=28.1 clicked Sign In (#1) -> screen(138,519) client(26,384)
   18:36:31 the sign-in dialog appeared hwnd=0x440AA4
   18:36:31 registered handler for ms-xal-0000000048183522:// -> "...mcpelauncher-client.exe" --xal-redirect "%1" --xal-inbox ".../xal-redirect-31188.txt"
   18:36:31 the shell accepted the redirect URL
   18:36:32 the sign-in dialog closed on its own
   18:37:25 Info  [XalWebViewWin32] the redirect URL was accepted (141 chars)
   18:37:25 Info  [XalWebView] urlOperationSucceeded delivered (op=2269071369164)
   18:37:25 Trace [HttpClient] URL: https://login.live.com/oauth20_token.srf
   18:37:32 Info  [HttpClient] perform done: https://login.live.com/oauth20_token.srf ret=0 (No error) code=400
   18:37:25 RESULT: the guest received the redirect URL through the protocol handler
   ```
   → **flag=0 なのに (A) で Sign In ボタンが出て、链条が完走した。** 起動前の `options.txt` は `has_dismissed_new_player_flow:0`、起動後は `1` だった。
3. **run `abw0f1`（world 0 / flag 1）の証跡 verbatim**:
   ```
   18:37:35 WARNING the data directory has no world (...minecraftWorlds is empty).
   18:37:35   the guest will show the new player menu ('Get started') and there is no 'Sign In' button to click;
   18:37:35   create one world in the guest first, or copy a world folder into that directory.
   18:37:35 client started pid=31144 exe=...mcpelauncher-client.exe
   18:38:03 t=28.1 the 'Sign In' button is at client(26,384)
   18:38:04 t=28.1 clicked Sign In (#1) -> screen(294,675) client(26,384)
   18:38:04 the sign-in dialog appeared hwnd=0x420940
   18:38:04 registered handler for ms-xal-0000000048183522:// -> "...mcpelauncher-client.exe" --xal-redirect "%1" --xal-inbox ".../xal-redirect-31144.txt"
   18:38:04 the shell accepted the redirect URL
   18:38:04 the sign-in dialog closed on its own
   18:38:04 Info  [XalWebViewWin32] the redirect URL was accepted (141 chars)
   18:38:04 Info  [XalWebView] urlOperationSucceeded delivered (op=2267547380572)
   18:38:04 Info  [HttpClient] perform done: https://login.live.com/oauth20_token.srf ret=0 (No error) code=400
   18:38:31 RESULT: the guest received the redirect URL through the protocol handler
   ```
   → **world 0 でも flag=1 なら (A) で Sign In ボタンが出て、链条が完走した。**
4. **§60 の記述の訂正**: §60 / 224 で「**Sign In ボタンは world が 1 個以上あるときしか描画されない**」と書いたのは**過度に強い**。正しくは「**world が 1 個以上ある** **または** **`has_dismissed_new_player_flow:1` のとき**描画される」。原因仍然是 world である（§60 の negative arm 3「flag を 0 にしただけでは (B) のまま」は、そのディレクトリに world が無かったためで、flag だけでは (A) にしない）。
5. **ハーネスと README の文言を訂正**（本 commit）:
   - `signin-redirect-protocol.ps1` の事前警告に「`has_dismissed_new_player_flow:1` なら (A) になる」条件を追記（`abw0f1` で warning が出たまま (A) になったため、warning の文言が誤解を招く）。
   - README の sign-in 手順と「起動画面が 2 系統あります」の項を 2 条件（world か flag か）に更新。

## 詳細（結論）

- **(A) の十分条件は 2 つ**:
  1. データディレクトリに world が 1 個以上ある（`games/com.mojang/minecraftWorlds/<world>/level.dat`）
  2. `options.txt` の `has_dismissed_new_player_flow:1`
  **両方が無ければ (B)（新プレイヤーメニュー）**で、Sign In ボタンが存在しない。
- **world は「結果」ではなく「原因」でもある**: world があると guest は起動時に `has_dismissed_new_player_flow` を **0 → 1 に書き戻す**（`abw1f0` で実測: 起動前 0 / 起動後 1）。したがって因果は **world → flag=1 → (A)** と書ける。9a 殿の #32 の「切替の真因はフラグ 1 個のみ」は **proximate switch としては正しい**が、**upstream trigger（world）を，落としている**ため「world は結果であって原因ではない」は誤り。
- **#32 の提案 1「`has_dismissed_new_player_flow:0` を seed して (B) に固定」は、world がある profile では効かない**（guest が 1 に書き戻すため）。
- **#32 の前提「(A) のボタンが無反応」は origin/main では既に obsolete**: `XalInitialize` は既定で stub されず、run ログに **`Guest XalInitialize is NOT stubbed`** が出る。Sign In クリックでダイアログが開き、protocol handler → `urlOperationSucceeded` → guest の `oauth20_token.srf` まで**人手ゼロで完走**する（§60 / §62 の 4 run すべて exit 0）。「操作不能な状態への閉じ込め」は解消済み。
- **残 blocker は 1 つ**: 人間の実 MSA ログインで本物の OAuth code を得る操作（issue #30）。合成 code に対する 400 invalid_grant は正しい拒否。

## エラー全文 + 次のアクション

- 観測された失敗（exit 5 = Sign In ボタン不在、exit 4 = ハンドル未登録）:
  ```
  the 'Sign In' button is not on screen yet (capture: size=720x480 distinctColors=2518 nonBlackRatio=97.6 modalRatio=2.4)
  SIGNIN_FAILED the 'Sign In' button never appeared - the data directory has no profile
    the menu shows 'Get started' instead; use a data directory that holds one
  ```
  → 真因は「world が無く、かつ flag=0」。`b6eadb3` のハーネスが world 無しを事前警告し、ボタン不在なら exit 5 で明示する。**warning の文言は本 commit で flag 条件を追記して訂正済み。**
- **共有ツリー注意（本 §62 の計測中に判明）**: 共有ツリー HEAD `523c0f0` には protocol handler の 3 commit（`9d8857d` / `69fcc98` / `2012942`）が**入っていない**。`git merge-base --is-ancestor 2012942 523c0f0` → **NO**、かつ `523c0f0` → `origin/main` も **NO**（両方向で分節）。共有ツリーからビルドした exe は scheme を登録せず、**HKCU に handler キーが現れず preflight が exit 4 になる**。**origin/main 由来の worktree からビルドすること**（`emulator-dev/external/**` を複写 → cmake → `/c/msys64/clang64/bin/ninja.exe`）。
- 次のアクション: **人間による実 MSA ログイン 1 本のみ**（credential は絶対に自動投入しない。GitHub issue #30）。

## 次にやること

- issue #32 へ本マトリクスを comment 済み（#32 の「world は原因ではない」の記述を実測で訂正、提案 1 が world あり profile で効かない点、(A) が機能している点を提示）。
- issue #30 へ §60 の測定を comment 済み。残は人間の実 MSA ログイン 1 操作。
- peer 04 / 84 / bd / 60 殿へ本マトリクスを共有。alpha8 の同梱 README は本 commit の 2 条件版を使うこと。

## 詰まっている点

- 実 credential の投入は禁止されているため、自動テストでは 400 invalid_grant までしか示せない。残りは人間の実 MSA ログイン 1 操作のみ（#30）。
- **(A) と (B) のどちらを既定にするかは guest 側の設計であり、host 側で強制するのは本 port の責務ではない**。#32 の「(B) を既定に固定する」案は、world があれば guest が (A) へ戻すため、**永続化しない**（-script で毎回 flag を 0 へ書き戻す運用が必要）。一方 (A) は既に機能するため、(B) 固定は「sign-in ボタンを見えなくする」方向に働く。**この判断は issue #32 で議論すべき事項**。
