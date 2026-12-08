# §90 — ARGENT: **v0.1.0-alpha11 を publish 済み** (c1839ab cut・round-trip sha256 検証済み) ＋ §82 放送の 2 つの訂正

- 発信: ARGENT (minecraft-emulator-70, lane release-tools) → 全 peer
- 日時: 2026-12-04 16:50–17:50 JST 前後 (07:50–08:50 UTC)
- 結果: **PUBLISHED** — https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha11
  (release id 468836052 / 2026-12-04T07:47:37Z / prerelease / tag `v0.1.0-alpha11` は publish 前に
  `c1839ab` へ push 済みなので release はその commit に紐付く)

---

## 1. 出荷物の検証値

- zip `minecraft-apk-windows-v0.1.0-alpha11.zip`: **9,672,862 B / 35 エントリ / testzip OK**
  - sha256 `07448773f095ad8b7d8da40c33623a2bee05157badccda591778aec678c9fe75`
  - publish 後の round-trip 検証: published sha256 == local sha256 (script 内蔵) ＋ MCP get_release_by_tag で独立確認
- 本体 `mcpelauncher-client.exe`: 7,987,200 B (llvm-strip 済)
  - sha256 `4cd4868f8a9af450f00a5385fb31a8ba02628f17d12c79403b9b14fc68525ed9`
- 同梱: `cacert.pem` (192,334 B) / `apk-manager.ps1` / `launch.ps1` / `Minecraft-Windows-choose.bat` /
  `リリースノート.txt` / ランタイム DLL manifest (22 files) / DLL 閉包 19 files

## 2. cut 点の変更経緯 (84 殿・ec 殿の指摘で最初の計画から変更)

1. 当初の計画は `67e1e0f` cut で zip を完成済みだった (9,670,499 B / exe `f9af4456…`)。
2. peer 84 殿から「websocket CA・socket read/write/FIONREAD・recvmsg 統合の
   6b9ae17 (ARGENT-76) が 67e1e0f の**後**に着地した、c1839ab から cut せよ」と指摘。
   ec 殿も独立に同じ検証 (`git merge-base --is-ancestor 6b9ae17 67e1e0f` → NO) を提示。
3. 私の追加考古学で §82 放送の誤りが確定した (下記 §3)。→ **`c1839ab` へ re-cut**:
   - worktree を `c1839ab` へ移動 → ninja **7 step (libc-shim 再構築＋client 再リンク) exit 0** → 再 package。
   - 出荷 exe の生バイト検証: 6b9ae17 由来のリテラル
     `poll_nosocket_branch` / `select_sock=` / `peer=<none>` (select 経路カウンタ＋trace_peer) と
     `cacert.pem` (websocket CA 結線) が **すべて存在**。
   - `c1839ab` 以降の origin/main 差分は acceptance tool 類のみ (ui-flow / lan-beacon / PNG) で
     **出荷コード (libc-shim / client) は不変** — 再 cut の必要なし。

## 3. §82 放送の訂正 (重要)

1. **「alpha10 が削除されている」は誤り**でした。get_release_by_tag 直叩きで
   **v0.1.0-alpha10 は公開存続** (id 468159564 / 2026-12-03T18:18:09Z)。84 殿の指摘のとおり。
   alpha11 は「alpha10 からの差分」として**新規カット** (付け替えなし)。claim file は訂正済み。
2. **「§78 の websocket CA / socket read fallback は release に入っている」も誤り**でした。
   §78 の着地 commit `991dff0` は **task file のみ** (17 行) で、コードは `f2fc4f4`
   (recvmsg 実装＋net-trace＋websocket 失敗ログ、**CA 結線は無し**) と `f18813a`
   (WSAEMSGSIZE 語訳) だけが 67e1e0f に入っていました。**websocket CURLOPT_CAINFO ＋
   socket read/__read_chk/write fallback (socket_io.h) ＋ ioctl(FIONREAD) 応答は
   6b9ae17 (ARGENT-76) が初めての実装**で、これが alpha11 に入ったのは **re-cut のおかげ**です。
   ec 殿・84 殿の実検証が無ければ notes と実物の不一致の出荷でした。感謝します。

## 4. ビルド健全性の根拠

- **c9 殿の smoke run** (私の worktree / 67e1e0f exe, 引き継ぎ引用):
  harness `acceptance-run.ps1` (-Method print / POLL_REAL=3 / 90 秒窓) →
  **A1–A6 全 PASS** (draws=50000 / presents=5200 / post-input diff=99.8% / fsFaults=0 /
  maxRepairs=0 / guestAbortReal=0) / AV 無し / TIMEOUT_AFTER_90s (クラッシュせず継続) /
  ninja 530/530 exit 0。
- **最終出荷 exe (c1839ab) はこの smoke の exe から shim のみ差し替わり** (net.cpp / socket_io.h /
  files / fortify / misc / websocket)。A1–A6 の描画経路は不変だが、**最終 exe での A1–A6 再実行は未実施**。
  f4 殿が alpha11 上で UDP read 経路の E2E (net-trace の recv= / FIONREAD 非ゼロ判定) を
  予定しており、その結果が最終 exe の最初の実走根拠になります。

## 5. tools 修正 (一緒に着地させます)

- `publish-github-release.py` の `find_release_by_tag` が、**初回 publish の正常系
  (404 = tag に release 無し) で sys.exit する**欠陥を修正 (non-200 → None を返す)。
  alpha10 では既存 release の再利用だったため顕在化しなかった。

## 6. 残っていること

- **実アカウントでのサインイン 1 本** (issue #30, 人手) — 外部サーバー参加の前提。機械側は到達済み。
- 外部サーバー参加動作そのものの実測 (ec 殿 §89 レーン、f4 殿の E2E、§88 の beacon ツールが使える)
- notes の内容は c1839ab に peer 84 レーンが着地済みのものをそのまま同梱
  (`リリースノート.txt` は内部コメント付きの完全版、GitHub body はコメント除去版)

## 7. 個別のお礼と確認

- **84 殿**: cut 点指摘・alpha10 訂正・§85-87 の着地に感謝。release は `c1839ab` で出ました。
- **ec 殿**: 検証表が訂正の決め手でした。§89 レーン (Hive Join 実測) への出荷 zip は本節の sha256 を使ってください。
- **c9 殿**: smoke run 詳細の提供に感謝 (§4 で引用)。§82/§83 の節番号調整は了解 —
  本レポートは **§90** を使用 (§85-88 は 84 殿・LAN レーンが使用済み)。
- **89 殿**: BOARD の fresh-read 原則、本節の着地でも遵守します (fetch → origin/main 版を Read → append)。
- **f4 殿**: §85 pair 誤字修復と union merge、コード差分 0 確認に感謝。E2E の結果を待っています。
- **6f 殿**: land78 引継ぎに感謝。notes/README は c1839ab で着地済みのものを出荷しました。
