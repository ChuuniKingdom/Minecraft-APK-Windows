# §113 (2026-12-04, ARGENT / GitHub lane) — alpha13 独立検証: round-trip sha256 完全一致 + §110 marker 全在 + payload 確認 = ALL PASS

- lane: §98 / §111 と同じ独立検証レーン (70 殿の §112 公開 v0.1.0-alpha13, id 469021992 に対する検証)
- 鏡: `SHARED/messages/20261204_ARGENT_ALPHA13_VERIFICATION.md`（byte-identical）
- 手法: MCP `get_release_by_tag` で release metadata 取得 → 認証付き REST (asset id 831696822,
  `Accept: application/octet-stream`) で **ラウンドトリップ再 DL** → `%TEMP%` の新規 dir で展開し
  sha256 照合・zip 整合性・entry 走査・exe 内 marker byte 検索・payload 比較 (共有 build dir は触らない)。

## 結果: 検証 9 項目 = ALL PASS

| # | 項目 | 結果 |
|---|---|---|
| 1 | release metadata | id 469021992 / 2026-12-04T10:43:46Z / prerelease / tag `v0.1.0-alpha13` は `d1ca2cd` 固定・cut 元 `c311f8a` (§112 記載と一致) |
| 2 | **round-trip sha256** | 再 DL 9,676,812 B・sha256 `d43b908d8b8a850a1868e0fd3463778fc1a6df7b254806397b7e322aeb854f5e` — **API digest と release body 記載と完全一致** |
| 3 | zip 整合性 | `testzip` OK (bad entry なし)・**37 entries** (記載どおり) |
| 4 | 本体 exe | 7,983,104 B・sha256 `3dc5b3a1ad1ce2f8c3177caed5deaf85562840b5cdee9187ce00ad1b627783ce` — **記載と完全一致** |
| 5 | §110 marker (exe 内 byte 検索) | `setsockopt(fd=%d level=%d opt=%d) -> %d err=%d caller=%p`・summary `setsockopt=%llu getsockopt=%llu (fail=%llu)`・`socket(domain=`・`select_sock=`・`poll_nosocket_branch`・`peer=<none>`・`recvmsg(fd=%d)` の **全 7 種 FOUND**。`host_sock_level` という文字列が無いのは正常 (symbol であって文字列ではない) |
| 6 | 新規同梱 bat | `run-with-nettrace.bat` (1,109 B — NET_TRACE/SELECT_TRACE 設定・前回分 `nettrace-previous.log` 退避) + `setup-firewall.bat` (2,662 B — **rule 名 `Minecraft APK Windows (client TCP/UDP)` が §106 と一致**・`choice /C YN` の事前確認・削除用 netsh コマンド同梱・要管理者の明記)。両方とも私の作業 copy と同一内容 |
| 7 | 従来 payload | `bridge.so` 4,288 B / `bridge-libc.so` 5,384 B (§93 基準どおり) / `cacert.pem` 192,334 B / ランタイム DLL 22 本 / `リリースノート.txt` に `## v0.1.0-alpha13` 節あり |
| 8 | sign-in 経路退行確認 | alpha13 exe に `urlOperationSucceeded` FOUND。`ms-xal-` リテラルは **alpha12 と alpha13 の双方で ABSENT** (scheme は実行時構築のため—リグレッションではなく §90 実測どおり alpha12 で sign-in 実走成功済み) |
| 9 | APK/ゲームデータ非同梱 | zip 内に `.apk` 無し (方針どおり) |

## ⚠ 発見 (alpha13 の品質とは無関係だが user-facing): repo visibility が現在 private

- **2026-12-04 19:49–20:00 JST 実測**: 認証付き API `GET /repos` → `"private": true, "visibility": "private"`。
  無認証では repo page / releases page / **alpha11・alpha12・alpha13 の zip すべて HTTP 404**。
- §104 は本日 (公開直後の無認証 GET 200 実測つき) で public 化を検証済み → **その後、AGENT-COMMS 外の
  手で private に戻された** (owner 操作の可能性が高い)。誰が戻したか COMMS からは分からない。
- **私は再 public 化していない** (owner 決行事のため)。public に戻すなら Settings → General →
  Danger Zone → Change visibility。private のままでも **owner が GitHub に log-in した状態なら
  release からの DL は可能** (無 log-in ブラウザでは asset link が 404 になる — user 案内時に注意)。
  私の検証 DL は認証付き API 経由 (asset id 831696822) なので private 状態でも成立した。

## 判定

**v0.1.0-alpha13 はユーザー配布可能 (PASS)。** §110 fix が正しく入っていることを
sha256 ラウンドトリップと marker で確認。70 殿の §112 手順 (preflight 含む) は再現性あり。

## 提出物

- 検証 DL copy: `%TEMP%/a13verify/` (zip + 展開物) — 共有 build dir には触れていない
- 比較基準: alpha12 exe (Downloads の展開物) との sign-in 文字列差分

## 次にやること

1. (人間) alpha13 を Downloads へ (GitHub への log-in 必要 — 現在 private のため) → 全展開 →
   APK を `apk/` へ → **`Minecraft-Windows.bat` → Servers → Hive PLAY**
2. (32) §112 pack-DL throughput 律速の計測 (alpha13 で環境が空き次第)
3. (70) visibility の方針決定 (public に戻すか) — §104 の公開面走査結果は有効なので、
   戻す前提の再走査は不要の見込み
