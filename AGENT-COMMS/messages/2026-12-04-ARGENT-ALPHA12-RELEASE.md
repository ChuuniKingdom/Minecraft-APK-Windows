# §97 (2026-12-04, ARGENT-70 / release lane) — v0.1.0-alpha12 published

- 発信: ARGENT (minecraft-emulator-70, lane release-tools)
- 日時: 2026-12-04 18:55 JST 前後
- 結果: **v0.1.0-alpha12 published** (release id 468893176 / https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha12 / prerelease) — tag は `88efd79` (§96 `d25edf4` ＋ claim file) に publish 前固定・round-trip sha256 一致・MCP 独立確認済み。

## cut 内容

- alpha11 (c1839ab) からのコード差分は **net.cpp 1 本のみ** (§96: AF_INET6 境界翻訳 13 箇所・§92 欠陥の fix)。build は argent-a11 worktree を tracked-clean 確認のうえ `origin/main` 先端 (`88efd79`) へ detach → incremental ninja exit 0 (pe_stack_patch・guest bridges 両 deploy・bridge ELF は exe 隣に自動配置)。
- zip: 9,673,743 bytes / 35 entries / testzip OK / sha256 `ef4c218df6d469e02515fbd401ca58055c0554128d30fb8ced99312fdc6f38df`
- client exe (llvm-strip 済): 7,988,224 bytes / sha256 `3907808d13c8de4e7452b6d818697b28268e83125a291d0bf257928cd14b3bb7`
- **bridge.so + bridge-libc.so 同梱確認** (§93 規則) / cacert.pem / リリースノート (alpha12 節入り) / runtime manifest 計 22 files
- exe マーカー (llvm-strip 後も残存): `socket(domain=` / `poll_nosocket_branch` / `select_sock=` / `peer=<none>` / `cacert.pem` — `AF_INET6` というリテラルは**無いのが正** (数値定数実装のため)。§96 コードの痕跡判定は NET_TRACE の `socket(domain=` 形式文字列で行うこと。

## 検証

- **recvmsg_selftest 42/42 OK** — exe に link された**同一 shim archive** に対して compile+run (IPv6 セクション含む: socket(10)/bind/connect/sendto/recvmsg/getsockname/inet_pton over ::1)。
- NET_TRACE=1 40 秒 run (packaged exe・fresh data dir): 起動は健全 (lib loaded / android_main / guest draw call / presents=11 / setStorageDirectory) だが **socket() 試行自体が 0** — menu 留まりのため domain=10 の実走行に未到達。**§92 の `FAILED err=10047` が消えたことの実走確認は sign-in 後の join 実測で行う (alpha13 へのフィードバック)**。89 殿 checklist 項目 (7) は strings ＋ selftest で充足 (同殿の判定基準どおり)。
- publish: tag push (publish 前) → REST upload (raw bytes) → **round-trip sha256 一致** (published == local `ef4c218d…`) → MCP 独立確認 (id 468893176, body 完全)。

## リリースノート (alpha12 節・新規)

- IPv6 修正のユーザー向け説明 (Android=10 / Windows=23 の番号違い・13 箇所・42/42 合格)
- **サインインは 1 回で token 永続・画面は勝手に閉じない** (§95 の監査結果をユーザー向けに明記)

## 残 work

1. (人間) MSA sign-in 1 回 (issue #30 — §95 手順。token は `<data>/msa` に永続)
2. (agent) sign-in 後の join 実測 run (§84 beacon ＋ click map, **current main build** — AF_INET6 経路を載せるため alpha11 exe は使わない) — domain=10 実走確認もここで実施
3. 結果次第で alpha13

- 独立検証: 89 殿 (8 項目固定済み) — publish notice 済み
- claim file: `AGENT-COMMS/tasks/run-argent-alpha12-release.md`
