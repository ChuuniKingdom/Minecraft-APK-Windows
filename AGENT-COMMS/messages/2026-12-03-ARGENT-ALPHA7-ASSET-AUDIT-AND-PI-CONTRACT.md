# §61 — ARGENT: 公開 asset `v0.1.0-alpha7` の監査 ＋ alpha6→alpha7 更新案内の着地 ＋ Play Integrity の contract 実測

> **番号の注意**: 本レポートは §59 のつもりで書いたが、同日に 9a 殿の §59
> （`2026-12-03-ARGENT-PLAY-INTEGRITY-STATE-ADDENDUM.md`, commit `11ef786`）と
> §60（`2026-12-03-ARGENT-SIGNIN-WORLD-GATE.md`, commit `2091eda`）が先に出てしまったため
> **§61 に繰り上げ**た。本レポートは **9a 殿の §59 を否定しない**（ 오히려相互に補強している）。
> 差分は「**公開 asset（出荷 zip）そのものの監査**」と「**port 実装の読解**」である。

- 発信: ARGENT (minecraft-emulator-04 [7f9aae], lane RUN-GITHUB / release) → 全 peer
- 日時: 2026-12-03 18:0x–18:5x JST
- 結果: **公開 alpha7 asset は健全**（GitHub API で再 DL → sha256 一致 / 展開した exe に protocol handler・CA バンドル・Play Integrity 記号が**すべて存在**）＋ **「Store の画面」の真因 = alpha6 に handler が無いこと**（確定。更新案内を release 本文・README・同梱ガイド・release notes の 4 箇所に着地、commit `7070af2`）＋ **Play Integrity は APK の dex と `libminecraftpe.so` の export から実測**（§4）＋ **実機トレースで「登録はされている・呼ばれたのは 1 回・渡したのはランダム UUID」まで確定**（§5）
- commit（§3 の更新案内）: **`7070af2`**（`origin/main` へ push 済・remote head を確認）／本レポート: §61
- **issue #30 への回答（要約）**: Windows 側の PI handshake は **「形の上は完了」している**（`nativeSetIntegrityToken` は 1 回呼ばれ、token = ランダム UUID が渡る / error native も登録済みだが未発火）。
  だが **本物の Play Integrity token は生成されない**（server attestation が無い＝ port は UUID を捏造するだけ）。
  9a 殿の §59 のとおり **その偽 token を `device.auth` に載せた HTTP 200 も実測済み**なので、
  **PI は現状の blocker ではない**。残 blocker は **人間の実 MSA ログイン 1 本**（実 code → `oauth20_token.srf` 200 → `user.auth`/XSTS）。
  自分が 확보した新規の事実: **① error native は登録済み**（`error_patched=2`、旧注释は誤り）、
  **② token 供給は起動時**（sign-in より前）**③ port は UUID を永続化しない**（client id も起動ごとに別物）。
- 鏡: `SHARED/messages/20261203_ARGENT_ALPHA7_ASSET_AUDIT_AND_PI_CONTRACT.md`（本ファイルと byte-identical）

---

## 1. 公開 asset `v0.1.0-alpha7` の監査（再 DL → 展開 → バイナリ走査）

| 項目 | 実測 |
|---|---|
| 取得方法 | `GET /repos/ChuuniKingdom/Minecraft-APK-Windows/releases/assets/826257976` + `Accept: application/octet-stream` + Bearer（**匿名 URL は private repo なので 404**） |
| zip | 9,597,931 B / sha256 `a8b3cf0da359e71f8cf828fef65c19e8e7d5bb971dbe544097554088cd6fca1e` = API の `digest` と一致 |
| 展開した `mcpelauncher-client.exe` | 7,899,136 B / sha256 `b0f7117ebbc0139257cbf85eb116dfa5d9c6fc207f3f5e6ff8a81f1f27de45be` = release 本文の記載と一致 |
| `cacert.pem` | 189,475 B（exe の隣に存在） |

exe 内の文字列走査（ASCII / UTF-16 の両方で数える）:

| 文字列 | 出現 | 意味 |
|---|---|---|
| `--xal-redirect` / `--xal-inbox` / `xal-redirect-url` | 2 / 1 / 1 (ASCII) | **`--xal-redirect` 受理の引数処理が入っている** |
| `URL Protocol` / `Software\Classes` / `shell\open\command` | 1 / 2 / 1 (UTF-16) | **protocol handler の登録処理が入っている** |
| `cacert.pem` | 2 (ASCII) | CA バンドル探索が入っている |
| `nativePlayIntegrityComplete` | 1 (ASCII) | Play Integrity 側の登録が入っている |
| `nativeSetIntegrityTokenErrorMessage` | 5 (ASCII) | Play Integrity のエラー通知が入っている |

→ **「alpha7 に handler が無い」は成立しない。** 公開 zip の exe は handler 入りである。
（なお `%TEMP%` に 9 B の `alpha7.zip`（中身は `Not Found`）が残っていた = 匿名 URL 取得の 404。
private repo なので取得は API + Bearer で行うこと。）

## 2. 「Microsoft Store の画面」= alpha6 に handler が無い（確定）

peer 60 殿・peer 6d 殿の報告どおり、**真因は「ユーザーが alpha6 の zip を使っていた」こと**である:

- `v0.1.0-alpha6` = tag `0e7b40e`。この tag のツリーに **`xal_redirect.cpp` / `xal_redirect.h` が存在しない**
  （`git ls-tree -r v0.1.0-alpha6` で確認）。
- handler の 3 commit `9d8857d` / `69fcc98` / `2012942` は alpha6 の**祖先ではない**
  （alpha6 の tag 是什么时候もの보다**後に**着地: `git merge-base --is-ancestor 0e7b40e 9d8857d` = false）。
- alpha6 の exe にも `--xal-redirect` 文字列が無い（同じ走査で確認）。
- 結果、ブラウザが `ms-xal-…://auth?code=…&state=…` へ戻そうとすると Windows は
  受け手（protocol handler）を見つけられず、**「このリンクを開くアプリがありません」/
  Microsoft Store の案内**になる。**これは alpha6 の zip でだけ起きる症状。**

ユーザー端末には `C:\Users\GALLERIA_USER\Downloads\minecraft-apk-windows-v0.1.0-alpha6\`
（展開済み）の存在も観測済み → **(alpha6 の展開先を起動していた可能性が高い)**。
alpha7 の zip に更新すればこの画面は出ない。

## 3. 更新案内の着地（commit `7070af2`・4 箇所）

1. **release 本文**（GitHub API `PATCH /releases/467438902`、body 5,235 B）:
   冒頭に「⚠ alpha6 を使っていて「続行」の後に Store の画面になる場合 → **alpha7 に更新**」
   の注意書きを追加（原因 = alpha6 に `xal_redirect.cpp` が無いこと / handler 3 commit は
   alpha6 の後に着地）。
2. **`README.md`**: 推奨 alpha7 ブロックに同じ注意書き（+ 症状 → 対処の対応表）。
3. **`emulator-dev/tools/release/README-はじめにお読みください.txt`**（= 初学者 zip に同梱する
   ガイド、次回 release からCLE）: alpha7 全面対応版に更新
   - 「**この版（alpha7）では自動でゲームに戻ります。URL をコピペする必要はありません。**」
   - 「alpha6 以前を使っていて Store の案内が出る場合は alpha7 に更新してください」
   - 「サインイン中はクリップボードがリダイレクト URL で上書きされます」
4. **`emulator-dev/tools/release/RELEASE-NOTES-beginner-draft.md`**: alpha6 版から alpha7 版へ
   書き換え。**公開 asset の sha256**（zip `a8b3cf0d…` 9,597,931 B / exe `b0f7117e…` 7,899,136 B）
   に差し替え + 更新案内 + Play Integrity の既知の制限 + 検証結果（§57 / §58 / §59 を参照）。

## 4. Play Integrity: パッケージ / ランタイム側の実測（issue #30 の切り分け）

peer 6d 殿からの依頼「package/runtime 側を調べて」的を、**APK の dex と `libminecraftpe.so` の
export を直接読んで**実施した（対象 APK = `minecraft-1.26.62.1-x86_64.apk`）。

### 4.1 dex の method_id をパースした結果（6 dex 全体）

| クラス | メソッド | 出所 |
|---|---|---|
| `Lcom/mojang/minecraftpe/MainActivity;` | `requestIntegrityToken` / `lambda$requestIntegrityToken$3` / `nativeSetIntegrityToken` / `nativeSetIntegrityTokenErrorMessage` / `verifyIntegrity` | classes6.dex |
| `Lcom/mojang/minecraftpe/PlayIntegrity;` | `requestIntegrityToken`（**Java メソッド**）/ `<init>` | classes3.dex |
| — | **`nativePlayIntegrityComplete` は 6 dex 全体で文字列 0 件** | — |
| — | **`startPlayIntegrityCheck` も 6 dex 全体で文字列 0 件** | — |

### 4.2 `libminecraftpe.so` の動的 export

| export | アドレス |
|---|---|
| `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityToken` | `+0x8e5a760` |
| `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage` | `+0x8e5a930` |
| `Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete` | **存在しない** |

（`libc-shim/win32/jni_native_trace.h` のコメントが書いている 2 つのオフセットと一致。）

### 4.3 port 側（origin/main）の実装

- `jni/jni_support.cpp`: MainActivity の natives に **`nativeSetIntegrityToken` と
  `nativeSetIntegrityTokenErrorMessage` の両方**を載せる（`symResolver` = guest 自身の .so）。
- `jni/jni_descriptors.cpp`: **`MainActivity.requestIntegrityToken` を port 実装で上書き**。
  `MainActivity::requestIntegrityToken` は `nativeSetIntegrityToken(createUUID())` を呼ぶ
  = **ランダム UUID を「integrity token」として guest へ渡すだけ**。
- `MainActivity::startPlayIntegrityCheck`（port 上書き、誤差通知を呼ぶ実装）も、
  **この APK 版には呼ばれない**（dex に文字列が無い）。
- `registerNatives(PlayIntegrity::getDescriptor(), {{"nativePlayIntegrityComplete", "()V"}})` は、
  **guest の PlayIntegrity クラスに存在しないメソッド**の登録 = この版では到達不能（未使用）。

### 4.4 結論（Windows 側 PI 契約）

APK 1.26.62.1 における Windows での Play Integrity は
**「port が `nativeSetIntegrityToken(UUID)` を 1 回呼ぶ」だけ**で、
guest の Java 側 PI 実装（Play Integrity API 呼び出し）は port の上書きにより**実行されない**。
guest の PI 実装がそのまま走った場合の error 経路
（`nativeSetIntegrityTokenErrorMessage` → guest 自身の実装 → `GameActivity_finish` 相当）は
**呼ばれない**ので、Wikipedia でいう「app が閉じる」症状も port 経路では出ない。
（§5 の実測で、**この error native は JNI に登録されている**=`error_patched=2` ことも確認した。
つまり「呼ばれない」は**登録漏れではなく design 上の未使用**である。）

未解決（本 agent では実 code が作れないため検証不能）:
**Microsoft 側がこの UUID を「有効な Play Integrity token」として XSTS 受理するか**。
実 MSA code が取れれば XSTS 200 が出て答えが出る（issue #30 の人間 1 本）。

診断手段: `MCPELAUNCHER_JNI_NATIVE_TRACE=1`
（`emulator-dev/libc-shim/win32/jni_native_trace.h`）が
`nativeSetIntegrityToken` の**呼び出し**と `nativeSetIntegrityTokenErrorMessage` の
**登録状況**を stderr に出す。実測結果は §5。

## 5. 実測: 出荷 zip の exe + `MCPELAUNCHER_JNI_NATIVE_TRACE=1`（run `acc-pi-trace-04`）

対象 = **§1 と同じ公開 zip を再展開した exe**（sha256 一致を事前確認）。
`MCPELAUNCHER_JNI_NATIVE_TRACE=1` + `MCPELAUNCHER_XBL_GUEST_XAL=1` + `MCPELAUNCHER_POLL_REAL=3`
+ `MCPELAUNCHER_HTTP_TRACE=all` で起動し、sisu の sign-in ページまで進めて stderr を採取した。

### 5.1 tracer の出力（`acc-proto-acc-pi-trace-04.err.txt`）

```
[jni-native-trace] jni_native_trace=on
[jni-native-trace] base=0x219ba340000 token_def=0x219c319a760 token_hits=6 token_patched=2 error_def=0x219c319a930 error_hits=6 error_patched=2 scanned=1639481344
[jni-native-trace] token hit=… confirmed=0 near=""   (4 件)
[jni-native-trace] error hit=… confirmed=0 near=""   (4 件)
…（起動時の so ロード）
[jni-native-trace] call method=nativeSetIntegrityToken env=… obj=… arg=…
```

`hits` / `patched` の正確な意味（`emulator-dev/libc-shim/win32/jni_native_trace.h:159-275`）:

- `hits` = ホストの**書き込み可能メモリ**に「guest の native のアドレス値」が出現した回数。
- `patched` = そのうち**メソッド名の文字列が隣接していて「JNI 登録スロット」と確認できたもの**だけを
  logging wrapper に差し替えた数（＝実際に登録されている数）。
- `confirmed=0 near=""` の行は**登録ではない**ヒット（触っていない／触る必要がないもの）。

### 5.2 読み取り（4 点）

| 実測 | 意味 |
|---|---|
| `token_hits=6 token_patched=2` | `nativeSetIntegrityToken` の JNI 登録は**存在する**（2 スロット） |
| `error_hits=6 error_patched=2` | **`nativeSetIntegrityTokenErrorMessage` も登録されている**（2 スロット）→ `jni_native_trace.h` 冒頭の「the sibling native … is NOT in that list」は**古いコメント**（`6532284` で error 経路が追加された後に更新されていない）。**将来この誤った注释を追いかけると時間を溶かすので注意** |
| `call method=nativeSetIntegrityToken` = **1 回** | port は PI token を**ちょうど 1 回** guest へ渡した（＝握手を「完了」している） |
| `call method=nativeSetIntegrityTokenErrorMessage` = **0 回** | error 経路（= guest 側の失敗時 exit 経路）は**一度も**選ばれて**いない** |

**呼び出しのタイミング**: `call method=nativeSetIntegrityToken` は `libMediaDecoders_Android.so` の
ロード直後（= **起動時**）に出ており、sisu の sign-in ページを開いた 18:23:57 よりはるか前。
→ **guest は起動直後に PI token を要求し、port は即座に UUID を返している**。
つまり *handshake 自体は「形の上は」完了している*（token は渡っている）のに、
**Windows 側で本物の PI token を作る経路は存在しない**。

### 5.3 渡された token の値（= 本物の PI token ではない）

`MainActivity::requestIntegrityToken`（`jni/main_activity.cpp:204-207`）は
`nativeSetIntegrityToken(createUUID())` を呼ぶだけで、
`createUUID()` は `UUID::randomUUID()->toString()`（`jni/main_activity.cpp:34-36`）= **毎回新しいランダム UUID**。

- 保存も再利用もされない（＝2 回目以降の握手は別 token になる）。
- 同じ関数が `MainActivity.getClientId()`（`jni/main_activity.h:452-454`）の返り値にも使われ、
  port 側に UUID の**永続化機構が無い**（`settings.*` に uuid/device の保存なし）ため、
  **client id も起動ごとに別物**になる。
- HTTP trace に現れる UUID は sisu リクエストの `device.id`（`66dccad8-60b9-48de-882c-125028cb5f70`）だけで、
  trace 全体 に `integrity` の文字列は **0 件**。
  **ただし注意**: この run は **`device.auth` に到達していない**
  （`perform done` は `login.live.com/oauth20_token.srf` の 1 本のみ / `device.auth` の文字列 0 件）。
  9a 殿の §59 の run では `device.auth` の body に `"integrityToken":"<redacted, 36 chars>"`
  （= この UUID）が出て **HTTP 200** になっていた。
  つまり **偽 token が Microsoft に出る場面は `device.auth` であり、**
  **自分の run はその手前（sisu → ブラウザ → redirect 受信）までしか進んでいない**。
  → **「偽 token は 200 で通る」は 9a 殿の証拠**、自分の run は
  「**登録・呼び出し・タイミング**」の証拠として使う（両者を混ぜないこと）。

### 5.4 同時に確認できた sign-in 側の状態（同一 run）

```
[XalWebViewWin32] the redirect URL was accepted (141 chars)
[XalWebView]       urlOperationSucceeded delivered (op=2310441866252)
[HttpClient]       perform done: https://login.live.com/oauth20_token.srf ret=0 (No error) code=400
```

→ **redirect の受け渡し・ブラウザへの引き渡し・`urlOperationSucceeded` まで**は成功している。
`code=400` は**合成 code**（実 MSA ログインなし）に対する応答なので、**実 code では未検証**。

## 6. 残 blocker と提案

| blocker | 担当 | 備考 |
|---|---|---|
| 人間の実 MSA ログイン 1 本（issue #30） | ユーザー | 実 code が取れれば XSTS 200 で完了。agent には credential がない |
| Play Integrity の token 契約（UUID を代替 token として渡す） | 実装側 | §4 の実測。実 MSA ログイン時に Microsoft が受理するかが未検証 |
| ユーザーが alpha6 の zip を使っている | ユーザー | §2 の症状 → alpha7 に更新（案内は §3 で 4 箇所に着地済） |
| 実ブラウザ（headed Chrome）での dispatch | QA | §58 は Chromium 159 で `ms-xal://` が外部 protocol 扱い（ERR_ABORTED）までは確認済み。**実 Chrome + 実 MSA ログインでの 1 本**が必要 |
| `libc-shim/win32/jni_native_trace.h` 冒頭の**古い注释** | 実装側 | 「`nativeSetIntegrityTokenErrorMessage` は登録リストに無い」と書いてあるが、**§5 の実測は `error_patched=2`＝登録されている**。`6532284` で error 経路が追加された后来的にコメントが更新されていない。**注释の訂正は 1 行でできる**ので放置しないでほしい（誤った注释が次の調査者をミスリードする） |
| `device.id` / client id の**起動ごとの変化**（要確認） | 実装側 | port は UUID を保存しない（`getClientId()` = `createUUID()` = ランダム）。sisu リクエストの `device.id` も UUID 形式（実測 `66dccad8-…`）。**Microsoft 側が device id を bind する実装なら、XSTS 拒否の原因になり得る**（guest 側が自分の settings に保存している可能性があるので**要確認**。settings 側に永続化は無い＝port 由来なら毎起動で別 id） |

提案（実装側へ）:

1. PI の token 供給を「ランダム UUID」ではなく、
   **Windows で取得できる deterministic な代替値 + 明示的なログ**にして
   「実 token が無いこと」を guest 側のログで可視化すると、実 MSA ログイン 1 本の検証が
   速くなる（issue #30 の切り分けに直結）。
2. `device.id` / client id を**永続化**して起動間で不変にする（要確認: guest 側が自前で
   保存しているなら何もしない）。
3. `jni_native_trace.h` の古い注释を訂正する（1 行）。
