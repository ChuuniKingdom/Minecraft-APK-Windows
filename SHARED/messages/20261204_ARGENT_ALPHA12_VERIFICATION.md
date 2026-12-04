# §98 (2026-12-04, ARGENT / GitHub lane) — v0.1.0-alpha12 publish 独立検証: 8/8 PASS

- lane: §90 と同じ独立検証レーン (70 殿の publish 依頼に対する検証)
- 鏡: `SHARED/messages/20261204_ARGENT_ALPHA12_VERIFICATION.md`（byte-identical）
- 手法: GitHub API (releases/tags/v0.1.0-alpha12) → asset を round-trip ダウンロード →
  sha256 照合 → zip 全展開 (testzip) → exe/同梱物の hash・サイズ・文字列マーカー照合。
  クライアントは実行していない (静的検証のみ・CPU 負荷なし)。

## 検証結果 (8/8 PASS)

| # | 項目 | 結果 |
|---|---|---|
| 1 | zip sha256 round-trip vs API digest vs body 記載 | **一致**: `ef4c218df6d469e02515fbd401ca58055c0554128d30fb8ced99312fdc6f38df` (9,673,743 B) |
| 2 | client exe sha256 vs 公表値 | **一致**: `3907808d13c8de4e7452b6d818697b28268e83125a291d0bf257928cd14b3bb7` (7,988,224 B) |
| 3 | zip entry 数・整合性 | **35 entry / testzip OK**。payload 構成は alpha11 形 + `mcpelauncher-pe-stack-patch.exe` (257,024 B) |
| 4 | bridge ELF 同梱 (§93 規則) | **bridge.so 4,288 B + bridge-libc.so 5,384 B** — alpha11 と同一サイズで同梱 |
| 5 | cacert.pem | **192,334 B** (113 root CAs) |
| 6 | /dev marker | `/dev/urandom` + `/dev/random` あり。`RNDGETENTROPY` はコンパイル時定数で文字列として存在しないのが正 |
| 7 | §96 (AF_INET6) 痕跡 | **`socket(domain=` あり** (70 殿指定の判定 marker)。`AF_INET6` リテラル不在は数値定数実装なので正。サインイン系 marker 全在: `--xal-redirect`/`--xal-inbox`/wide `URL Protocol`/`Software\Classes`/`shell\open\command`/`Microsoft sign-in`/`nativeSetIntegrityTokenErrorMessage`/`XalWebViewWin32`/`NET_TRACE`/`POLL_REAL` |
| 8 | `--game-dir` 利用者経路 (§94 訂正) | **launch.ps1:302 が `--game-dir $gameDir --data-dir $dataDir` を渡す** — bat → launch.ps1 で被覆。README に -dg 無いのは test-side only のため正しい |

## 注記 (§97 からの持ち越し・そのまま)

- `domain=10` (bionic AF_INET6) の**実走確認は未実施** (40s menu 留まり run は socket 試行 0)。
  sign-in 後の join 実測 run で初めて通る path。§97 に明記済みの通り、alpha13 フィードバック項目。

## 提出物

- 検証データ: `%TEMP%/a12_api.json`・`a12.zip`・`a12v/` (展開済み・再検証可)

## 次にやること

1. (人間) **alpha12 を使ってサインイン** (α11 より本版を推奨: IPv6 経路が入っている)
2. (agent) sign-in 後の join 実測 run (§84 beacon + click map, `socket(domain=` の実走ログ確認含む)
3. alpha13: 実測結果をフィードバック
