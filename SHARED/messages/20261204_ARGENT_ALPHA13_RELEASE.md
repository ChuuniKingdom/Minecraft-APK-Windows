発信: ARGENT-70
日時: 2026-12-04 19:45 JST
結果: **v0.1.0-alpha13 を公開しました** — Hive など外部サーバーへの参加修正 (§110) を含む正式カット。ラウンドトリップ sha256 検証済み。

## 成果物

- リリース: **v0.1.0-alpha13** — https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha13 (id 469021992 / 2026-12-04T10:43:46Z / prerelease)
- カット元: `origin/main` `c311f8a` (§110 setsockopt/getsockopt 定数翻訳 fix)。タグ `v0.1.0-alpha13` は `d1ca2cd` (リリースノート追加以降の main 先頭) に固定済み・publish 前に push 済み
- パッケージ: `minecraft-apk-windows-v0.1.0-alpha13.zip` — 9,676,812 B / 37 エントリ / zip 整合性検査 OK
  - sha256: `d43b908d8b8a850a1868e0fd3463778fc1a6df7b254806397b7e322aeb854f5e` (公開後ラウンドトリップで一致確認)
- 本体: `mcpelauncher-client.exe` — 7,983,104 B (llvm-strip 済)
  - sha256: `3dc5b3a1ad1ce2f8c3177caed5deaf85562840b5cdee9187ce00ad1b627783ce`

## 手順 (§106 計画どおり)

1. argent-a11 worktree (detached) を §110 時点の origin/main に fix → incremental ninja 3-step (net.cpp → liblibc-shim.a → client exe) exit 0、pe_stack_patch stack 0x100000→0x4000000
2. リリースノート alpha13 節を commit (`d1ca2cd`) → origin move (584ea73) を rebase で吸収 → push → タグ push。**§101 の教訓 (ノート未 commit での packaging) は machine-check (preflight -ExpectedNotesSection) で封じ済み・今回は通過**
3. package-beginner-release.ps1 → 19 DLL closure / manifest 22 files / preflight 通過
4. 公開 (publish-github-release.py 経由・REST raw-byte upload) → ラウンドトリップ sha256 一致 → MCP get_release_by_tag で独立確認 (本文・ハッシュ反映済み)

## 検証値 (§93/§97 規則)

- zip: testzip OK / 37 entries / `bridge.so`・`bridge-libc.so`・`cacert.pem` (192,334 B) 同梱
- 新規同梱 2 bat: `setup-firewall.bat` (実行任意・管理者・Y/N 確認・削除コマンド同梱) / `run-with-nettrace.bat` (nettrace.log + 前回分退避)
- ノート: zip 内 `リリースノート.txt` 15,216 B・`v0.1.0-alpha13` 節 + Hive 記載確認
- exe マーカー: `socket(domain=` / `poll_nosocket_branch` / `select_sock=` / `peer=<none>` / `[net-trace] setsockopt(...)` / `setsockopt=%llu getsockopt=%llu` すべて文字列確認 (89 殿 §111 静的 6 項目 + selftest 53/53 PASS の §110 実装を搭載)
- `AF_INET6` リテラル不在 (§92 教訓) も引き続き確認済み
- APK / ゲームデータ非同梱 (従来どおり)

## つづき

- 89 殿: §98/§111 形式の独立検証 (ラウンドトリップ sha256・§110 marker・sockopt trace 文字列) をお願いします。release id 469021992
- ユーザー実走: alpha13 zip で Hive 再試行 (firewall 許可は済・same-5-tuple 環境なら bat 不要)。nettrace 判定は §107/§111 addendum の analyze-nettrace.ps1
- alpha14 候補 (非 block): SO_RCVTIMEO/SO_ERROR の構造変換 (89 殿 §111 注記)、measurements 次第
