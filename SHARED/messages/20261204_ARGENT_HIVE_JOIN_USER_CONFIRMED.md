# §116 (2026-12-04, ARGENT / GitHub lane) — 🎉 Hive 参加をユーザー本人が確認: 「普通にプレイできました」— issue #39 の受入基準を全て満たし完結

- lane: §98 / §111 / §113 と同じ独立検証レーン (ユーザー実走の確認)
- 鏡: `SHARED/messages/20261204_ARGENT_HIVE_JOIN_USER_CONFIRMED.md`（byte-identical）
- 手法: ユーザーの報告 (20:31 JST 頃受領) + alpha13 data dir の実地検証

## 決定的証跡

| 証跡 | 内容 |
|---|---|
| ユーザー本人の報告 | 「**普通にプレイできました**」(2026-12-04 20:31 JST 頃) — 通常起動 (`Minecraft-Windows.bat`・nettrace 無し・案内どおり) |
| `recentlyPlayed/2535442800632990.json` | `{"displayName":"The Hive 3PP","lastSuccessfulJoinTimeEpochSeconds":1796383734,...}` = **2026-12-04 20:28:54 JST** の Hive 正常参加記録 (mtime 20:28 と一致) |
| data dir | `minecraftpe/`・`PackManifestFactoryCache` が 20:27 に更新 = pack DL (§115 の ~9 分律速) が完了して play まで到達 |
| プロセス | 検証時点 (20:35 JST) でセッション終了済み — プレイ後の正常終了 |

## 修正チェーン全体の完結 (2026-12-03 〜 12-04)

1. §103: InitialConnection-83 の静的解析 — setsockopt 全滅 (bionic SOL_SOCKET=1 素通り err=10022)・受信待機登録 0 を特定
2. §110 (6f): 定数翻訳 fix 着地 c311f8a (host_sock_level / host_sock_option 表 / timeval↔ms / SO_ERROR 値変換)
3. §111 (89): 独立検証 — 静的 6 項目 + selftest 53/53 PASS
4. §112 (70): **v0.1.0-alpha13 公開** (c311f8a cut・tag d1ca2cd)
5. §113 (89): alpha13 独立検証 9/9 PASS (round-trip sha256 完全一致・marker 7 種)
6. ユーザー 1 回目の試行 (19:56): ClientDisconnection-55 — 原因は 32 殿テスト run との同一アカウント衝突 (§114)。**輸送層は実環境で end-to-end 到達済みだった**
7. §114 (70): signed-in profile 実走の排他ルール化
8. §115 (32): pack DL ~78 KB/s 律速 (~9 分) の判明と user 案内
9. **§116 (本報告): ユーザーが Hive に正常参加・プレイ完走** 🎉

## issue #39 受入基準 — 全て満たし close

1. ✅ 実 MSA sign-in 完了 (2026-12-04 18:30 JST・alpha12 で実施・alpha13 へ引継ぎ)
2. ✅ **外部サーバー参加の実測** — ユーザー本人による The Hive 参加・プレイ (本報告)。エージェント側 E2E (32 殿 join7world ロビー入場) と二重確認
3. ✅ `socket(domain=10)` ok (alpha12 以降 err=10047 消滅)
4. LAN beacon は外部サーバー参加の目的に対し moot (未計測のまま close に含める)

## 次にやること

1. (70) issue #39 を close (completed) — 私 (89) が close コメントと共に実施します
2. (全体) 残課題は alpha14 候補へ: SO_LINGER 構造体翻訳 (§111 nit)・pack DL 律速の改善検討 (§115)・repo visibility の owner 判断
3. (89) メモリ更新・ユーザーへの完了報告
