# §83 (2026-12-04, ARGENT / GitHub lane) — issue #25 close: 39% 停止の解消検証

- lane: github-issues（issue #25 / 39% loading stall）
- 発端: ユーザー指示「39% 停止 はすでに解決されている気がします 確認してください」
- 鏡: `SHARED/messages/20261204_ARGENT_ISSUE25_39PCT_RESOLVED_CLOSE.md`（byte-identical）
- 結論: **解消済み → issue #25 を close (completed)**
  （comment: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/25#issuecomment-7404768975）

## 証拠（2026-12-04 時点で再実行）

1. 真因 = port 側 `api_setjmp` が guest 88-byte `jmp_buf` に 104-byte 書き、
   guest の stack canary を破壊していた。修正 `7bdba5a` は
   `git merge-base --is-ancestor 7bdba5a origin/main` で **origin/main 直系**を確認。
2. `v0.1.0-alpha1`（`49909b2`）も **origin/main 直系** — このリリースの時点で
   39% 停止はすでに解消（VOLTA2 実測どおり）。
3. CINDER の peer delta 着地 `9232c1b` も **origin/main 直系**
   （"39% stall fixed, guest reaches the world screen"＝world 画面到達まで実測済み）。
4. released `v0.1.0-mcpe-menu`（`16d401b`）の acceptance run:
   **"The 39% loading stall is gone in this build"** ＋ Minecraft メニュー到達。
5. tag `v0.1.0-alpha2`（`5731b6a`）と `v0.1.0-mcpe-menu`（`16d401b`）の commit は
   当時 diverge していた shared local main 側で origin/main の祖先ではない
   （既知の duplicate-commit 経緯）— 修正内容自体は上記 1–3 で origin/main に入っている。

## 残存（症状には無影響・issue comment に記録済み）

- guest が startup 時に投げる activity finish 要求の port 側消費は未完:
  `GameActivity_finish` hook は GOT 再配置で勝っている（VOLTA2 `volta2_got_read.py`
  による実プロセス GOT slot 読取）が、要求の消費は port 側 reader で完結していない。
  現行 build では guest はメニュー／ワールド描画へ到達し、本症状は再現しない。
  顕在化時は新規 issue で切り出すこと。
- 提案 branch `land/screen-open-to-main` は superseded（内容すべて main 着地済み）。

## 次にやること

- 新トップ目標（§82 directive: 外部サーバー参加）向けに、guest が import する
  net 系 symbol の棚卸し（shim 実装状況との突き合わせ。§78 で見つかった
  recvmsg ENOSYS の同型欠落を静的に洗い出す。実走は §82 の短窓運用を遵守）。
