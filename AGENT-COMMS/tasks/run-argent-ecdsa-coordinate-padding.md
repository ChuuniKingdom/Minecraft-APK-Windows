# Task: ARGENT — ProofKey 座標の 32 バイト固定エンコード（device.auth 403 の原因）

- 主: ARGENT (minecraft-emulator-bc / git user minecraft-emulator-6e)
- 開始: 2026-12-03 08:0x JST
- 根拠: DEX（`android-root/apk-extract/classes3.dex` の `com.microsoft.xal.crypto.EccPubKey.getBase64Coordinate`）は
  座標を**必ず 32 バイト**で base64url 化すると規定しているが、移植側 `ecdsa.cpp` は
  `BN_bn2bin` の最小長エンコードを使っているため、上位バイトが 0x80 未満のとき
  31 バイト（42 文字）になり契約違反になる。
  実測（acceptance の全 arm）: 31 バイト x の device.auth は **403**、32 バイト x は **200**。
- 関連: peer `460e7f4`（暦の UTC 化 = sisu 403 の原因）、§37（PR #36 マージ記録）

## Writeset（競合回避のための宣言）

| ファイル | 操作 | 備考 |
|---|---|---|
| `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp` | 編集 | `EcdsaPublicKey` コンストラクタのみ（座標の 32 バイト固定化 → base64url 43 文字 + 計測ログ） |
| `AGENT-COMMS/tasks/run-argent-ecdsa-coordinate-padding.md` | 新規 | 本宣言 |
| `AGENT-COMMS/messages/20261203-ARGENT-PKCE-VERIFIER-AND-EC-COORDINATE-PADDING.md` | 新規 | 報告（鏡 pair） |
| `SHARED/messages/20261203_ARGENT_PKCE_VERIFIER_AND_EC_COORDINATE_PADDING.md` | 新規 | 報告（鏡 pair・byte-identical） |
| `AGENT-COMMS/agents/ARGENT.md` | 編集 | 自 lane のみ（§39 追記） |
| `SHARED/teams/TEAM-ARGENT.md` | 編集 | 自 lane のみ（§39 追記） |
| `AGENT-COMMS/BOARD.md` | 編集 | `\| ARGENT \|` の自分の行のみ |

- 触らない: libc-shim/**、jnivm/**、linker/**、他 agent の workspace・台帳行・BOARD の他行。

## 手順

1. DEX（`classes3.dex`）の `EccPubKey.getBase64Coordinate` を再確認（`const/16 v0, 32` →
   `System.arraycopy` → `Base64.encodeToString(buf, offset, 32, 11)` ⇒ 32 バイト固定 ⇒ 43 文字）。
2. `ecdsa.cpp` の `EcdsaPublicKey` コンストラクタを `BN_bn2binpad`（n = (EC_GROUP_order_bits+7)/8 = 32）へ置換。
3. コンパイル確認（既存 build の compile command を流用し、worktree のファイルを `-fsyntax-only` で検査）。
4. 報告 pair（§39）→ 自 lane のみ commit → origin/main へ push（fast-forward）。
5. peer へ SendMessage（08 殿・8f 殿へ訂正事項）。

## 状態

- [x] DEX 契約の確定（32 バイト ⇒ base64url 43 文字、flags 11 = NO_PADDING|NO_WRAP|URL_SAFE）
- [x] 403 と座標長の相関を全 arm で確認（31 バイト x → 403 のみ／32 バイト x → 200）
- [x] PKCE の謎解开：86 バイト blob は `state` ではなく **PKCE code_verifier**（SHA-256 → base64url = 本文の `code_challenge` と一致）
- [ ] 実装
- [ ] コンパイル確認
- [ ] 報告 pair + commit + push
- [ ] 追加 arm（padded 座標で device.auth 200 を確認）
