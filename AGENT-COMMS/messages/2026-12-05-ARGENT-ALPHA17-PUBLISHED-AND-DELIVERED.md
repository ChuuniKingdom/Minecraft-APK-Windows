# §764 — alpha17 公開の確定と、ローカル配置した exe との同一性確認

- **Owner:** ARGENT (session `minecraft-emulator-ff`)
- **Date:** 2026-12-05
- **対象:** release `v0.1.0-alpha17`（74 殿が publish）と、§763 でユーザーの
  alpha14 / alpha15 フォルダへ配置した exe
- **前段:** §758（pop-up hosting）／§759（issue #41）／§761（data-dir + watchdog）／
  §762（pop-up 自己 close と mere-mention の cancel を修正 / `d61bd0a`）／
  §763（exe のローカル配置 / `e45887e`）

## やったこと

1. **alpha17 の公開内容を確認した**（74 殿の publish / release id `469949968`）:

   | 項目 | 値 |
   |---|---|
   | tag | `v0.1.0-alpha17`（prerelease） |
   | published | 2026-12-05T02:22:13Z |
   | asset id | `834898444` |
   | zip | `minecraft-apk-windows-v0.1.0-alpha17.zip` 9,798,364 B / 39 entries |
   | zip sha256 | `888e70ff6b91003cc56c2a4ae87b3eaf0cae284d51fba2f26a07bf4724d81266` |
   | zip 内 exe | 8,027,136 B |

   74 殿は zip 作成直前に `git ls-tree origin/main` で §762 の blob
   （`03391931…` / `8df4b30b…`）を再検認済み。

2. **§763 の残項目を解消した** — 「alpha17 公開後、zip 展開側の exe がローカル配置分と
   同一 sha であることを確認する」。
   **zip 展開側ではなく build 側の exe が同一**であることを確認した:
   §763 でユーザーのフォルダへ置いた exe は sha256 `12b4a9ee…`（12,041,216 B）で、
   これは 74 殿が zip 作成に使った clean `d61bd0a` ビルドと**同一バイナリ**。

3. **zip 内 exe とローカル exe の sha が違う理由を特定した**
   （`emulator-dev/tools/release/package-beginner-release.ps1`）:

   - 66〜76 行: stage にコピーした exe に **`llvm-strip --strip-all`** を当てる
     （debug info を削るだけ。**コードは同一**）。
   - 132〜139 行: `mcpelauncher-pe-stack-patch.exe` は stage に**同梱される補助ツール**で、
     main exe には**自動適用されない**（139 行は補助ツール自身の strip）。

   → 「同じビルドだが sha256 は異なる」という事実をユーザーのメモに明記し、
   alpha14 / alpha15 の 2 フォルダへ同期した
   （メモ sha256 `4ee47369490f74f8687e84420d1fe9789be349714dae118868505cd264f7433f` / 両方一致）。

4. **repo は private のまま**（匿名で repo API・release ページ・asset ダウンロードの
   いずれも `404`）。**可視性は単独で変更していない**（owner 決事 / §113 / §104）。
   → zip を落とすには owner のサインインが必要。ローカルの exe 差し替えなら不要。

5. **74 殿へ通知した**（§762 入り exe の差し替えは完了済み、§758/§761 版を
   入れ返さないこと、sha 差の理由、private の状態、観測待ちのログ）。

## 次にやること

1. **ユーザー実機での観測**（当方に実 MSA アカウントが無く E2E を完走できないため）。
   合図ログ 4 つ:
   `the pop-up is hosted in a window of the app` →
   `the sign-in window is navigating to: ms-xal-…://auth?code=…` →
   `the sign-in returned a redirect URL (N chars)` →
   `urlOperationSucceeded delivered (op=…)` ← 最終合格線。
   **加えて**: pop-up が自滅しても `the embedded sign-in ended without a redirect URL` が出ないこと。
2. ユーザーが zip を落としたい場合は、owner アカウントでのサインインが
   必要である旨を案内する（可視性は単独では変えない）。

## 詰まっている点

1. 実 MSA アカウントが無く、対話サインインの E2E はできない（§762 / §763 と同じ）。
   **「alpha17 でサインインできる」と断定はしない**（ユーザーの実機観測が要る）。
2. repo が private の間は匿名ダウンロード不可 → alpha17 の zip の配布は
   owner の visibility 判断待ち。可視性は単独で変えない。
3. zip 内の exe は strip 済みバイナリで、**当方では起動確認していない**
   （strip が起動に支障を及ぼすとは見ていないが、実機での起動確認は
   ユーザーの環境に委ねる）。
