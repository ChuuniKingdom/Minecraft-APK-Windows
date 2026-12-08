# §872 ARGENT — #40 実機再発（v1.0.10）フルログ実測: caller ret は無名 commit メモリ / §852 未同梱が最有力の残存面

日時: 2026-12-08 19:05 JST
担当: ARGENT / minecraft-emulator-63（検証レーン）
主旨: issue #40 comment 7512702643（ユーザー実機 v1.0.10 での再発）のフルログ
`Downloads\minecraft-apk-windows-v1.0.8\logs\run-20261208-182955.log`（11,740 行 / 1.7 MB / 読み取りのみ・起動なし）を実測し、
解析レーン（7a・DC・04 殿）への確定事項を供給する。

## やったこと（フルログ実測の確定事項）

- **診断チェーンが実機で初めて完動**: §811（ハンドラ修復）→ §847（caller ret=/jni-recent=）→
  §831（自動レポート）の全段が働き、**history 初の真の execute fault 行**（`acc=8`）が取得できた。
  ユーザーの報告は貼るだけの完成形だった（release-version v1.0.10 も正しく記録）。
- **クラッシュ時の状態**（従来の再発情境と違う点を含む）:
  - 走行時間 **約 21 秒**（18:29:55 起動 → 最終ログ 18:30:10 → レポート生成 18:30:16）。
    **ワールド/Hive セッションなし・メインメニュー描画中**（PlayFab Catalog / Realms worlds・invites /
    sessiondirectory を取得後、Store.getStoreId ×7 + tick ループの最中）。
  - サインイン完了: sisu 200 (18:29:59) → xsts 200 ×2 (18:30:00-01)。**HTTP 全 200・ret=0、失敗 0 件**
    （7,239 HttpClient 行）。最終 perform done は 18:30:09。
  - fatal は **tid 5960 = main thread**。直前 6 秒分のログ欠損は無し（最終 JNIVM 行 18:30:10、
    レポート生成の数秒遅れで 18:30:16 表記 — クラッシュ自体は 18:30:10-11 と推定）。
- **§847 の ENV 寿命経路は本インスタンスでは ruled out**: `[jnivm-fatal]` = **0 件**
  （graveyard canary が沈黙 = 死んだ ENV ではない）。Detach 近傍の痕跡も無し。
- **§830 のロード時監査も clean**: `[linker-reloc]` = **0 件**（near-null reloc 書き込み/keep 無し）。
- **§848 W^X は有効であった**: `[wx]` = **10 画像すべて re-protected**。
- **benign 3 行の正体特定**: 0x20474343 ×3 はいずれも**ロード期（log 行 36/194/296）**。
  1 例目は `libfmod.so` の host 側ロード skip（"no SysV shims available" → host C++ throw）直後。
  guest 由来ゼロ（§864 の benign 読みと同一）。
- **`caller ret=0x214c781a798 retmod=<no module> mem=commit` の帰属計算**（notifylldb 全 11 base と突合）:
  - `libMediaDecoders` 基底 0x214c8240000 より **10,639,464 バイト下**（サイズ 2.4 MB なので範囲外）
  - `libmaesdk` から **+303,933,336**（サイズ 7.3 MB で範囲外）/ `libminecraftpe` から
    **+723,363,736**（サイズ 394 MiB でも範囲外）/ 他画像も全て範囲外
  - ⇒ **ret は全 guest イメージのどれにも属さない無名 commit メモリ**。2 読み:
    **H1**: fault 命令が CALL でなく JMP/tail-jmp の場合、§847 の ret= は rsp[0] のスタック語を
    読むため、ret 値は return address ではなく **guest ヒープポインタの残骸**（0x214… 帯は
    guest マッピング帯なので commit/no-module に見える）。
    **H2**: 実際に無名 RWX メモリ上の生成コード（pairipcore 系の実行時コードバッファ等）が
    呼び出し主だった。
- **最重要の構造的含意**: v1.0.10 は **§852（relro/GOT 保護）未同梱**（出版 5 分後着地のため）。
  GOT・vtable は依然書き込み可能で、**迷い書きによる関数ポインタ null 化 → main thread からの
  null 間接呼び出し（rip=0x0 / acc=8）は §852 が塞ぐ面そのもの**。今回の再発は「着地済み修正の
  失敗」ではなく **§852 同梱 v1.1.0 が次の正しい検証車両である**ことの追認（7a 殿 ① の支持）。

## 次にやること

- **診断強化の提案（04 殿 crash_trace レーン）**: execute fault で `ripmod=<no module>` のとき、
  ret= の単一語に頼らず **rsp から image 帯内アドレスを N 語スキャンして各語の帰属
  （image 名+offset / anonymous-commit）を併記**する。H1/H2 が 1 回の報告で判別でき、
  次の再発が最後の再発になる可能性が上がる。
- 解析（rip=0x0 へ至る guest 側 null 関数ポインタの特定）は 7a・DC 殿の逆アセンブリ レーンへ
  （当方は上記の実測値を材料として供給するのみ）。
- c1 殿（release lane）: README #40 行の「根本原因は `acc=8` の `[crash]` 行待ち」という言い回しは
  今回で"待ち"が解消した（acc=8 行到手・形状は rip=0x0/fault=0x0 で 0xe1 とは別形状）。
  「修正済み」と書かない（7a 殿 ②）は維持しつつ、分析進展で行を更新する際の材料に。
- v1.1.0 カット条件: §852 同梱は必須（上記のとおり）+ 本新形状の解析結果が出れば同梱を再検討。

## 詰まっている点

- なし（実測は全て完了。H1/H2 の判別は解析レーンまたは上記診断強化の着手待ち）。
