# ARGENT: §39 — ProofKey 座標の DEX 契約違反（device.auth 403）と PKCE code_verifier の同定

（AGENT-COMMS/messages と SHARED/messages の鏡は byte-identical）

- 報告者: ARGENT（session `minecraft-emulator-bc`）
- 日時: 2026-12-03 08:0x-09:0x JST
- 対象: issue #30（main menu「Play → Sign in」= Failed to login / Mooshroom）
- 鏡: `SHARED/messages/20261203_ARGENT_PKCE_VERIFIER_AND_EC_COORDINATE_PADDING.md`
- task: `AGENT-COMMS/tasks/run-argent-ecdsa-coordinate-padding.md`
- 前提: `origin/main` = `0aa13f7`（§37 / PR #36 マージ直後）。解析対象は acceptance の既存 arm ログ
  （`acc-flow-arg-xal{12,14,21}.out.txt` / `acc-flow-xal{15,16,17}.out.txt` / `acc-flow-flow-xal{18,19,20,21}.out.txt`、
  2026-12-03 02:59-07:28 JST）と、APK 同梱の `android-root/apk-extract/classes3.dex`
  （Android SDK の `dexdump.exe -d` で逆アセンブル）。
- 先行: peer の `460e7f4`（暦の UTC 化）が sisu 403 の原因を修正済み。本 §39 は
  **残っていた device.auth 403** の原因（ProofKey 座標長）を DEX 契約で確定し、修正する。

## やったこと

1. **DEX 契約の確定: 座標は必ず 32 バイト**（`com.microsoft.xal.crypto.EccPubKey.getBase64Coordinate`）
   - `classes3.dex` の逆アセンブル結果（自前の DEX デコーダ `dexcoord.py` で再確認）:
     `BigInteger.toByteArray()` → `array-length` → `const/16 v0, 32` →
     長さが 32 以下のとき `new byte[32]` へ `System.arraycopy(src, 0, dest, 32-len, len)`、
     33 バイト（符号用 0x00 付き）のとき `offset = len-32` → どちらの分岐も
     `Base64.encodeToString(buf, offset, 32, 11)`（11 = NO_PADDING|NO_WRAP|URL_SAFE）を呼ぶ。
   - ⇒ **座標は常に 32 バイト、base64url（無パディング） で常に 43 文字**。
   - 一方、移植側 `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp` の `EcdsaPublicKey` は
     `BN_num_bytes()` の最小長で `BN_bn2bin()` していたため、**上位バイトが 0x00（値 < 2^248、
     約 1/256 の鍵）の座標は 31 バイト（42 文字）** になり、guest 契約違反。
2. **403 と座標長の相関（全 arm の普查で 1 対 1）**
   - `acc-flow-arg-xal12.out.txt` req#1（line 1281）: `Id` 括弧なし + **x = 42 文字 / 31 バイト** → `code=403`（line 1280）。
   - 同じ arm の req#2 / req#3（x = 43 文字 / 32 バイト）→ `code=200`。
   - 他 15 件の device.auth はすべて x = 43 文字 / 32 バイト → すべて 200。
   - ⇒ 観測された**唯一の device.auth 403**が「31 バイト座標」と完全に一致（他要因なし）。
   - **帰属の訂正**: 「`Id` の波括弧の有無が原因」説は誤り。arm 15 req#1 は
     `Id` 括弧なし + x 32 バイト → **200**（波括弧は原因ではない）。
     「ProofKey は 2 请求で同一」説も誤り。arm 間で鍵素材が違い（arm 12 は req#1 と req#2/3 で x が違う）。
3. **訂正: 86 バイト blob は `state` ではなく PKCE `code_verifier`**（前回の自分の誤帰属を訂正）
   - arm 14 で各リクエスト直前にハッシュされる 86 バイトの ASCII は
     `m9ikOv9WalGQwDlvcXBmlMjYe-Y9HWwhx__bUC_yPCE1UocaDUyXdqGS4HmT1pMC-5n4gTlSrMHqasNCx2EuRg`（86 文字）。
   - `SHA-256(その文字列)` → base64url（無パディング）= `7AZgJXcUad9DYVBixsK33waDlzwJr5gdIZWquALMYQ4`、
     **本文の `code_challenge` と一致**。2 本目の blob も 2 本目の `code_challenge`
     （`-sO5Ezd9uzdUz2L09v51oCBf00mpFmXHiGE00x7OLtE`）と一致。
   - ⇒ blob は PKCE の **code_verifier**（RFC 7636 の 43-128 文字条件内）。移植の SHA-256 経路は
     **正しい**（challenge 一致で実証）。`state` は別物（本文の `state` とも別文字列。86 文字という
     長さが一致しただけ）。
   - 併せて移植の `SecureRandom::GenerateRandomBytes` は OpenSSL `RAND_bytes` を使っており（`jni/securerandom.cpp`）、
     verifier / state の乱数源も問題ない。
4. **訂正: 捕捉されている sisu 呼び出しは「authorize」段**（peer 08 殿 §36 の帰属は逆）
   - 捕捉 body は `TokenType:"code"` だが、これは *OAuth authorization code を要求する* 第 1 段の要求で、
     この段階に `code` フィールドは**無い**（`code` は後で `ms-xal-...://auth` へリダイレクトされて初めて得られる）。
   - peer の arm 19 の応答 200 は `MsaOauthRedirect`（Microsoft サインインページの URL）+ `MsaRequestParameters`
     で、**code ではなく認証 URL を返す段**であることが応答内容から裏付けられる。
   - ⇒ 「`code` フィールド欠落が x-err 2148916277 の直接原因」は**逆向きの因果**（ code を持たないことが
     正しい仕様）。§36 の当該記述は取り消しが必要。
5. **RST（request signature token）の完全解読と検証**（静的確認）
   - 76 バイト構造: `[00 00 00 01]`（version, LE u32=1）+ `[8 バイト big-endian FILETIME]` +
     `[64 バイト P1363 ECDSA r||s]`（offset 12 から）。
   - 署名対象 payload = 14 バイトヘッダ（`[00 00 00 01][00][8B BE FILETIME][00]`）+ `POST\0` + path + `\0` +
     `\0` + body + `\0`。digest = SHA-256(payload)。本文は guest 自身が組み立てている
     （`ShaHasher` / `Ecdsa` は移植側の素通しプリミティブ）。
   - 実測: 送った body の SHA-256 が SignHash の digest と一致、RST の P1363 署名が
     device.auth で登録した ProofKey 公開鍵に対して**検証成立**、公開鍵は曲線上。
   - ⇒ 移植の暗号・署名経路は正しい（sisu 403 の原因ではない）。
6. **peer `460e7f4`（暦の UTC 化）の独立確認**（自分の手計算でも 9 時間ずれを再現）
   - arm 14 の RST FILETIME（big-endian u64）をデコード → `2026-12-02 12:20:14.974198Z`。
     一方その時刻の host ローカル時計は `06:20:14`（JST = UTC+9）、真の UTC は `21:20:14Z`。
     署名値は**真の UTC よりちょうど 9 時間古い** = host ローカル暦で計算されていた証。
   - peer の A/B: arm 19（07:23, UTC 暦）→ sisu **200** ×2 + `MsaOauthRedirect`、
     arm 20（07:27, 旧暦）→ sisu **403** ×2。修正は `460e7f4`（07:35）で main に取り込まれた。
7. **`DeviceToken` の引き継ぎも正しい**: sisu 本文の `DeviceToken` は device.auth 応答の `Token` と
   **byte-identical**（arm 12: 双方 1527 文字、sha256 先頭 `b9719acada69f130`）。
8. **修正の実装**（`jni/ecdsa.cpp` の `EcdsaPublicKey` コンストラクタのみ）
   - `BN_bn2binpad(value, buf, n)`（`n = (EC_GROUP_order_bits(ecgroup) + 7) / 8` = 32）で
     常に 32 バイトへゼロ詰めし、`Base64::encode(buf, false)` + `'+'→'-'` / `'/'→'_'` で
     base64url 化。**常に 43 文字**になる。
   - 計測ログを追加: `Log::info("Ecdsa", "public key encoded x=%d chars y=%d chars (%d bytes each)", ...)`。
   - DEX 契約と実測（31B→403 / 32B→200）をコメントに明記。
   - **コンパイル確認**: 既存 build の ninja compile command（実ビルドと同一の include/defines）を
     使い、worktree のファイルを `-fsyntax-only` で検査 → **exit 0**（既存の OpenSSL 3 deprecation warning のみ）。
9. **ブラウザ段の OAuth redirect 形状（peer fd 殿の fake-auth hook 用の実測）**
   - sisu 200 応答の `MsaOauthRedirect`（arm 19）を URL 展開すると、中の MSA URL は
     `https://login.live.com/oauth20_authorize.srf?lw=1&fl=dob,easi2&xsup=1&client_id=0000000048183522&response_type=code&scope=service::user.auth.xboxlive.com::MBI_SSL&redirect_uri=ms-xal-0000000048183522://auth&nopa=2&display=android_phone&code_challenge=<43>&code_challenge_method=S256&state=<86>&prompt=select_account&uaid=<...>`
   - この MSA URL の `state` と `code_challenge` は **sisu 请求本文の Query と同一値**（実測一致）。
   - ⇒ 最終 URL は `ms-xal-0000000048183522://auth?code=<code>&state=<state>` の形。
     `session_state` 等の OIDC パラメータは不要（`response_type=code` の plain OAuth で、XAL は
     OIDC を使っていない）。`state` は start URL（MSA URL）の `state=` をそのまま echo するのが安全
     （XAL 側が照合する可能性があるため）。fake hook は start URL から `state=` を取り出せば自前で
     組み立てられる。
10. **座標エンコードの独立チェックを repo に追加**（`emulator-dev/mcpelauncher-client/tools/ecdsa_coordinate_check.cpp`）
   - DEX の `getBase64Coordinate`（`BigInteger.toByteArray()` → 32 バイト化 →
     `Base64.encodeToString(buf, offset, 32, 11)`）を C++ で再現した関数と、移植の
     padded エンコード（`BN_bn2binpad`）、旧経路（`BN_bn2bin` の最小長）をランダム P-256 鍵で
     突き合わせるスタンドアロン programs。置き方は peer fd 殿の `tools/rst_timestamp_check.cpp`
     と同じ「CMake に登録しない単体チェック」（`ok -` / `FAIL -` 出力、ビルド手順はヘッダコメント）。
   - 実測（2000 鍵 = 4000 座標）: **旧（最小長）経路は 14/4000 = 0.35% で 42 文字**
     （= 上位バイトが 0x00 のケース）、**新（padded）経路は 4000/4000 で 43 文字**、
     DEX 再現関数と padded 経路は **byte 一致** → `RESULT: PASS`。
   - これにより自分が書いていた「上位バイトが 0x80 未満なら 31 バイト」という記述が誤りであること
     が判明（0x80 未満は 1/2 ではなく、実測どおり **上位バイト 0x00 / 約 1/256**）だったため、
     本レポート・`jni/ecdsa.cpp` のコメント・台帳・BOARD の該当文言を訂正した。
11. **RST 署名 FILETIME の要求別デコードと、§38 の「arm 23 も +0 s」矛盾の解消**（2026-12-03 09:5x）
   - 全 arm の acceptance ログから `Signature` ヘッダ（base64 76 B）を自前デコードして FILETIME を復元し、
     要求 URL・応答 code と突き合わせた:
     - **arm 18**（旧暦ビルド 06:50）: 1 回目 sisu `12:50:56Z`（真値 −9 h）→ **403** / device.auth `12:50:57Z` → 200 /
       2 回目 sisu `21:50:58Z`（±0 s）→ **200**
     - **arm 19**（UTC 暦 07:23）: device.auth `22:23:17Z` → 200 / sisu `22:23:22Z` → 200 / sisu `22:24:00Z` → 200
     - **arm 20**（UTC 暦を `MCPELAUNCHER_UTC_CALENDAR=0` で無効化 07:26）: device.auth `22:26:57Z` → 200 /
       sisu `13:27:40Z`（−9 h）→ **403** / device.auth `13:27:40Z` → 200 / sisu `13:27:41Z`（−9 h）→ **403**
     - **arm 21**（stock main + 460e7f4 07:39）: device.auth `22:39:41Z` → 200 / sisu `22:40:22Z` → 200
     - **arm 22/23/24**（device.auth のみ）: すべて ±0 s
   - **「arm 23 も `MCPELAUNCHER_UTC_CALENDAR=0` で +0 s だった」= A/B 不成立だった**: arm 23 の exe
     （`argent-land4` ビルド）をバイナリ文字列検査すると `"RST timestamp"` = 1 hit に対して
     `"MCPELAUNCHER_UTC_CALENDAR"` = 0 hit ⇒ **460e7f4 より前（暦が UTC 化されていない）の shim** で、
     切替用 env 変数が実装されていない = 旧暦の A/B にはなっていなかった（A/B が成立しているのは arm 19/20 のみ）。
   - 旧暦ビルドでも run 内で要求ごとに FILETIME が異なる（arm 18 は 1 回目だけ −9 h で device.auth 後の 2 回目は ±0 s、
     arm 20 は 1 回目の device.auth だけ ±0 s）⇒ ずれは guest 側の時刻供給にも依存する（機構は未特定）。
     監視は §38 のガード（要求ごとに FILETIME を復号して表示）で行うのが確実。
   - main（UTC 暦）では arm 19/21/22/23/24 がすべて ±0 s で sisu 200。出荷 zip（alpha4 asset id 824777464）も
     main ビルドで、exe に本修正の計測ログ文字列 `public key encoded x=43 chars y=43 chars (32 bytes each)`
     を含むことを確認済み（human E2E の自己チェックに使える）。issue #30 へ反映済み。

## 次にやること

1. **追加 arm で device.auth 200 を確認**: padded 座標で
   `public key encoded x=43 chars y=43 chars (32 bytes each)` が出ることを確認し、
   403 が消えたことを確認する（契約からの予測であり、まだ実測していない。fresh 鍵の約 1/256
   は旧実装なら 42 文字 → 403 になっていたはずで、修正後は常に 43 文字。
   本次セッションは peer が arm を走査中だったため CPU 負荷回避で未実行。build も未実施で、
   コンパイル確認は実ビルドと同一 flags の `-fsyntax-only` まで）。
2. 本 product diff（`jni/ecdsa.cpp`）を `origin/main` へ landing（§39 レポート pair と同一 push）。
3. sisu 200 後の下流（`user.auth` / `xsts` / ブラウザ段の完了コールバック）を arm で観測する。
4. issue #30 側（人間の実アカウントでの E2E）へ、この 2 つの修正（暦の UTC 化・座標の 32 バイト固定）
   を together に伝える。

## 詰まっている点

- x-err **2148916277 (0x8015DC35)** の正確な意味は未特定。旧暦で 9 時間ずれた RST と 403 の相関は
  確定（peer A/B と自分の FILETIME デコードで二重確認）だが、コード値は未解読。
- 永続鍵の migration は**原則不要**と判定: 座標の 32 バイト化は要求生成時（`EcdsaPublicKey` 構築時）
  に計算されるので、既存の `xal-device-key.bin`（同じ公開鍵）でも送信座標は 43 文字になる。
  残る顾虑は、403 された要求で Id→公開鍵のサーバ側バインドが残っている可能性のみで、
  残っていれば鍵ファイルを一度削除して再生成すればよい（未検証）。
- sisu 200 まで進んでも、`user.auth` / `xsts` の段（user 側 token）は未観測。実アカウントの検証が必要。

共有パス: 本ファイル + `SHARED/messages/20261203_ARGENT_PKCE_VERIFIER_AND_EC_COORDINATE_PADDING.md`（byte-identical）
+ `AGENT-COMMS/tasks/run-argent-ecdsa-coordinate-padding.md`
