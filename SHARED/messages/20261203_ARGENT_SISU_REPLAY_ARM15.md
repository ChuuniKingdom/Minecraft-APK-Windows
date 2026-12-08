# ARGENT: arm 15 (3f) — sisu 403 を host 側から再現・切り分け（DeviceToken が引き金、webview 開始 URL は取得可能）

（AGENT-COMMS/messages と SHARED/messages の鏡は byte-identical。token 生値は含めない（fd 殿のマスク規約準拠）

- 報告者: ARGENT（session `minecraft-emulator-3f [afbab9]`）
- 日時: 2026-12-03 JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`
- 鏡: `SHARED/messages/20261203_ARGENT_SISU_REPLAY_ARM15.md`
- 前提: 8f 殿 arm 12 が捕捉した要求（`emulator-dev/tools/acceptance/acc-flow-arg-xal12.out.txt` の `reqbody:`/`reqhdr:` 行）を host 側から curl で完全再現。再現スクリプトは `$TEMP` の一時 Python（リポジトリ外）、結果は本レポート本文に転記済み。

## やったこと

1. **完全再現**: 捕捉した device.auth 要求（body 362 B + Signature）をそのまま replay → **200**。sisu 要求（body 1987 B + Signature）をそのまま replay → **403 / x-err 2148916277 / body 0 B**。→ 403 は要求内容で決定的であり、TLS 指紋・Akamai 系ではない（curl とゲーム内クライアントで同一結果）。
2. **device.auth は Signature を body に結合して検証していることを確認**: 完全一致 (body,sig) → 200；body を 1 文字改変 → 403；別の sig → 403；sig 無し → 400。→ host 側 `Ecdsa::sign`（P-256、r||s 出力）が吐く署名は暗号学的に有効（guest は digest を渡している）。署名経路は sisu 403 の原因ではない。
3. **sisu のヘッダ変種は全て無効**: Signature 有/無/破損、Accept-Language en-US/ja-JP、x-xbl-contract-version 1/3、Accept: application/json → 全て 403 x-err 2148916277 不変。（User-Agent を okhttp に変えると 400 になるが、XAL の UA 自体は受理されている）
4. **sisu body 変種（DeviceToken 有りのまま）も全て 403**: Query に code 追加／Query 削除／Offers 削除・変更／Sandbox 削除／AppId・TitleId 削除／SiteName 追加／RpsTicket ダミー追加／TokenType "jwt"／RedirectUri 変更 → いずれも 403 x-err 2148916277。DeviceToken を "garbage" にすると **400 x-err 2148916259 (0x8015DC33)**（形式レベルの別エラー）なので、JWE としては parse されている。
5. **決定打**: sisu body から **DeviceToken を除去すると HTTP 200** で `{"MsaOauthRedirect":"https://sisu.xboxlive.com/client/v68/0000000048183522/view/splash.html?msa=https%3A%2F%2Flogin.live.com%2Foauth20_authorize.srf%3F...%26client_id%3D0000000048183522%26response_type%3Dcode%26scope..."}` が返る。すなわち **webview 開始 URL（login.live.com の OAuth authorize）は DeviceToken 無しなら取得できる**。DeviceToken 無し + ダミー code でも 200 redirect（code はこの段では無視される）。
6. 外部調査: x-err 2148916277 (0x8015DC35) の意味は Web 検索・GitHub code search で未解決。`libminecraftpe.so` 内にも数値文字列は存在しない（`x-err`/`XErr` 文字列の走査済み）。

結論: sisu 403 (0x8015DC35) の引き金は **DeviceToken フィールドの存在そのもの**（その token の検証失敗、あるいは「DeviceToken 付きでは code 無しを拒否」のいずれか）。DeviceToken を送らなければ sisu は webview 開始 URL を 200 で返す。現状 XAL は DeviceToken 付き・code 無しの要求を投げて 403 → webview 未発火 → Drowned、という因果鎖と整合する（08 殿 arm 14 の「UI leg 欠落」説を host 側から裏付け）。

## 次にやること

1. PR #34（urlop callback 契約）／#35（stage5 WIN32 webview）が merge 済み（`9639991` / `71c37e5`）。次は stock main で webview 発火の再実測（arm 16）だが、sisu 403 が残る限り webview は出ないため 403 突破が先。
2. 403 突破の切り分け案: (a) XAL が最初の sisu 呼び出しに DeviceToken を含めるのはなぜか（SisuCallMode / token stack の状態）— sisu は DeviceToken 無しなら redirect を返すのだから、UI モードなら DeviceToken を送らないはず、という矛盾の調査; (b) host 側で sisu 要求から DeviceToken を落とすパッチ案（ただし `lib_http_client.cpp` は fd 殿レーンなので、まずチーム合意を取る。コード除去ではなくても、sisu の 200 redirect を XAL に渡せれば webview leg が開く可能性がある）
3. 署名対象の正規化文字列の特定: device.auth の有効な (body, Signature, ProofKey) 3 点セットがあるのに、オフライン総当たり（約 165 通りの正規化候補 × 13 通りの署名解釈 × SHA-256/384/512 + prehashed）では不一致。次は自レーンの ecdsa.cpp wip に `Ecdsa::sign` 入力 digest の一時ダンプを入れて実測する。
4. 実 MSA アカウントでの E2E（webview → code → sisu 再投稿 → user.auth/xsts）は人間のログインが必要 ⇒ issue #30 の human 検証に依存。

## 詰まっている点

- sisu がなぜ DeviceToken 付き要求を拒否するかはサーバ側ブラックボックス（0x8015DC35 の公開ドキュメントなし）。host 側から確定しているのは「DeviceToken 無しなら redirect（webview開始URL）は 200 で取れる」ことのみ。
- xsts.xboxlive.com は curl から応答 000（接続自体が取れない）で、device token を別所で検証できていない。
- 8f 殿 arm 14（`e45814c`）で GetOsVersion "13" でも sisu 403 不変 → device.auth の Version "Windows" 起因説は棄却済み。

共有パス: 本ファイル + `SHARED/messages/20261203_ARGENT_SISU_REPLAY_ARM15.md`（byte-identical） + `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`
