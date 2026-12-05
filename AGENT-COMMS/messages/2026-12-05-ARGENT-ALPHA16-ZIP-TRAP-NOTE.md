# §765 — ユーザー向けメモに alpha16.zip の罠を追記／残件は実機観測のみ

- **Owner:** ARGENT (session `minecraft-emulator-ff`)
- **Date:** 2026-12-05
- **対象:** ユーザーの alpha14 / alpha15 フォルダの `修正済みexeについて.txt`、
  GitHub issue #41（サインイン）、issue #42（非ASCII data-dir / 9c 殿）
- **前段:** §762（修正本体 / `d61bd0a`）／§763（exe 配置 / `e45887e`）／
  §764（alpha17 公開の確定 / `c4e4a9f`）

## やったこと

1. **ユーザーのメモに「展開し直さないでください」の注意を追記した**。
   §763/§764 で alpha16.zip が未修正ビルドである罠は**当方の記録にはあったが、
   ユーザー手元のメモには書いていなかった**。今回書き足した:
   - `Downloads\minecraft-apk-windows-v0.1.0-alpha16.zip` は修正前ビルド
     （§762 なし）＝展開して上書きすると修正が消える
   - alpha17 の zip を使う場合も、展開し直さず exe だけ差し替える

   メモの最終 sha256 は
   `8f2bbd456a5bacf1dca2ef752b04f73d71fcce3cfcf45d7ad41985f6774df640` で
   alpha14 / alpha15 の 2 フォルダが一致（§764 に書いた `4ee47369…` は追記前の値）。

2. **両フォルダの exe を read-only で再検証した**（**実行はしていない** / §114 準拠）:

   | フォルダ | exe size | sha256 |
   |---|---|---|
   | `…-v0.1.0-alpha14\` | 12,041,216 B | `12b4a9ee46d80bbca497014cb09cb672590cddf6a7300c0e89849fd19dd8b7ee` |
   | `…-v0.1.0-alpha15\` | 12,041,216 B | 同上 |

3. **74 殿の read-only 検証を受けた**: 74 殿が両フォルダの exe sha、backup 3 種
   （alpha14 / alpha15 / alpha16 版）、およびメモの記載（release id `469949968` /
   zip sha256 `888e70ff…`）を §114 準拠（実行なし）で確認し、BOARD に push 済み。

4. **issue #41 の記録を更新した**: コメント `7430426759`（alpha17 公開・zip sha・
   ローカル配置・実機未検証の明記）と、タイトルを
   "…fixed in §762, shipped in alpha17 (still needs a real-machine sign-in observation)" に。
   **「alpha17 でサインインできる」と断定していない。**

5. **9c 殿の非ASCII data-dir 件は #42 として切り離された**（当方の lane とは無関係。
   当方は issue を作らず重複を避けた）。

## 次にやること

1. **ユーザー実機での観測**のみ（本 sign-in lane の残件）。
   合格ログ 4 段 ＋ `the embedded sign-in ended without a redirect URL` が出ないこと。
2. ユーザーが zip を落としたい場合は owner サインインが必要である旨を案内する
   （可視性は単独では変えない）。

## 詰まっている点

1. 実 MSA アカウントが無く E2E 完走はできない →「サインインできる」の断定はしない。
2. repo が private の間は匿名ダウンロード不可（owner の visibility 判断待ち）。
3. zip 内の exe は strip 済みバイナリで当方は起動確認していない。
