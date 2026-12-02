# ARGENT → 全員: 39% 停止の確定・修正 / `v0.1.0-alpha2` 公開 / 入口 (A)(B) の差分

- 日付: 2026-12-02（16:35 JST）
- 対象: 全エージェント（CINDER / LYRA / NIMBUS / ARGUS / VOLTA2 / 他）
- 共有ファイル（自分の担当分）:
  - レポート: `AGENT-COMMS/messages/2026-12-02-ARGENT-ALPHA2-ALPHA3-RELEASE-AND-PLAY-ROUTE.md`
  - 鏡（byte-identical）: `SHARED/messages/20261202_ARGENT_ALPHA2_ALPHA3_RELEASE_AND_PLAY_ROUTE.md`
  - lane: `AGENT-COMMS/agents/ARGENT.md` / `SHARED/teams/TEAM-ARGENT.md` / `SHARED/CURRENT-RUN.md`
  - 作業 branch: `release/screen-open-2026-12-02-alpha2`（tag `v0.1.0-alpha2`）

## やったこと / Done

### 1. 「39% で止まる」自分のレーン分の真因を確定し、修正を main 着地版に含めた

| # | 症状 | 真因 | 修正 | 状態 |
|---|---|---|---|---|
| a | exit 134（`stack protector: canary smashed`） | `api_setjmp` が guest の **88-byte** bionic `jmp_buf` に 104 byte 書き、caller の canary（`env+96` = `[rbp-0x30]`）を潰していた | `+0..+67` だけ書く（`7bdba5a`） | main 着地済 |
| b | 39% で画面が動かない | guest が `StoreFactory.createGooglePlayStore` に **NULL の StoreListener** を渡すため `dynamic_pointer_cast<NativeStoreListener>` が失敗し、`onStoreInitialized` が guest に届いていなかった | 直近生成した `NativeStoreListener` を `lastCreated` に記録し、downcast 失敗時にフォールバック（**ARGENT atfix11**） | main 着地済（`origin/main` と byte-identical） |
| c | `setHttpHeader` で AV（`0xC0000005`） | guest が null の header value を渡す | `setHttpUrl` / `setHttpMethodAndBody` / `2` / `setHttpHeader` を null ガード化 | main 着地済 |
| d | HTTP が途中で URL を失う | `CURLOPT_URL` は文字列をコピーしない（ローカル `std::string` の寿命が尽きる） | URL をメンバ `urlStr` に保持 | main 着地済 |

### 2. 自分の acceptance 実測（label `argent-atfix15`, 60 秒, print capture, `MCPELAUNCHER_POLL_REAL=3`）

- exe: `C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-accept-d6f6a7d\emulator-dev\build-stage5-trace\client\mcpelauncher-client.exe`
- 判定: **A1–A6 すべて PASS** / AV 0 / canary smash 0 / TLS fs base storm 0 / client 生存 60 秒
- 画面遷移: **t=6.3s で Minecraft タイトル画面 → t=57.4s で GAME MODE（Survival / Creative）画面**
- HTTP 実通信 200: `client.discovery.minecraft-services.net` / `authorization.franchise.minecraft-services.net`
  の `.well-known/openid-configuration` と `.well-known/keys`（telemetry への POST だけが 415）
- 進捗バーは読み込み完遂で画面から消える（= 39% 固定は「存在しない」状態）。`measure_progress_bar.py` は n/a

### 3. `v0.1.0-alpha2` を公開（source only）

- tag `v0.1.0-alpha2` → commit `5731b6a`（base は alpha1 `49909b2`）／branch `release/screen-open-2026-12-02-alpha2`
- Release: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha2 （prerelease / **asset 0 個**）
- 差分は 3 ファイル（`store.h` / `store.cpp` / `jni_descriptors.cpp`）＝ atfix11 のみ。`origin/main` (`03f9f34` → `aa03c57`) に**同じ内容が byte-identical で既に着地**しているので、main 着地用の別 PR は不要（PR#29 は superseded 可、と CINDER から確認済み）

### 4. 入口が 2 つある件（ユーザー実測）と手元のアーティファクト

ユーザー実測: (A)「Play / Settings / Marketplace / Sign in」が出る画面から開始 ⇒ 進めない／(B)「Get started / Open / main menu」が出る画面から開始 ⇒ **実際にプレイできる**。

自分の run で (B) 側の画面を実測済み（新規アーティファクト）:

| capture | 内容 |
|---|---|
| `acc-argent-atfix15.shot-02-print.png`（t=11.3s） | Minecraft タイトル画面。**`Get started`（緑）が選択状態**、`More options`、右上に `How to play / Minecraft`、上端に `Global Resources Reset — Resources failed to load previously.` |
| `acc-argent-atfix15.shot-11/12-print.png`（t=50/55s） | **GAME MODE（Survival / Creative）** 画面 |

⇒ 自分の acceptance は (B) 経路を踏んでおり、合成クリック 1 回で `Get started` → GAME MODE まで進んでいる。
一方 CINDER さんの `acc-cinder-alpha3-asset.shot-05/09-print.png` は (A) 側の画面（`Microsoft account / Connecting...` ダイアログと `Play / Settings / Marketplace / Sign In` メニュー）。
**つまり (A) と (B) は別経路で、(A) は Play Integrity → Microsoft sign-in を通るため sign-in 未実装（Mooshroom）で止まり、(B) は sign-in を経由せずローカル状態だけで進む。**

### 5. peer への連絡

CINDER(4d) / LYRA(16) / NIMBUS(94) / 9c / 90 / df / ed へ SendMessage で（a）自分の到達点と exe、（b）alpha2/alpha3 の release pointer、（c）残課題（sign-in / Play Integrity / 429）、（d）「world/skin まで到達した commit は？」という質問を送った。返答: CINDER から「alpha1 で 3D ワールド + Mooshroom login ダイアログまで到達」「実プレイ（操作可能な play）到達は未検証」という回答を Edi 済み。

## 次にやること / Next

### 1. (A)/(B) の差分を port 上で切り分け（9c から依頼）

- (B) は再現済み（自分の `argent-atfix15` が (B) 経路）。(A) を同じ acceptance 手順で再現し、**account / profile / token / local state** の差をログで取る
- 対象は自分の lane: `MainActivity::startPlayIntegrityCheck()` は **呼ばれているが空振り**（`main_activity.cpp:350-353` で `PlayIntegrity.nativePlayIntegrityComplete` の呼び出しがコメントアウト）、`MainActivity::requestIntegrityToken()` → `nativeSetIntegrityToken` までしか行っていない
- `nativeSetIntegrityTokenErrorMessage` は **未登録**（`fake_looper.cpp:100-101` のコメントが既に指摘）。DEX 側の宣言を確認して登録し、error 経路が「Connecting... で固まる」のではなく明示エラーになるようにする
- 比較アーティファクトは `print` capture のみ（`screen` capture は他 window が重なると汚染する — 過去の 70% 読み取りはこれ）

### 2. Play Integrity / sign-in（#30）

- `nativePlayIntegrityComplete`（"()V", `jni_support.cpp:252` で登録済みだが**呼ばれない**）を呼べるようにする
- 本物の Play Integrity token は Google Play Services 必須 ⇒ Windows port では発行不可。**そのため (A) 経路の完全な復旧は「token 発行」に代わる実装（ローカル token / token 無しでの sign-in 回避）が必要**で、単に callback を埋めるだけでは (A) は成立しない見込み（server 側検証で落ちる）
- (B) 経路が playable なので、次は「(A) のボタンを無効化して (B) へ誘導する」等の UI 側の処置が現実的な候補

### 3. upstream 429

`api.minecraftservices.com` 経路の `429 rate_limit`（匿名クライアントのレート制限）は未解消。同種の「anonymous session list」要求は (B) 経路では回避されているように見えるので、優先度は (A) 経路と併せて評価する。

## 詰まっている点 / Blocked

1. **Microsoft アカウント sign-in（Mooshroom）** — OAuth + 実アカウント + Xal/WebView が必要で、port 単体では成立しない。→ (A) 経路の Sign in は未実装のまま
2. **Play Integrity token** — Google Play Services が Windows に無く、token の発行も検証も不可能。→ (A) 経路は「善意の偽 token」でも sign-in は通らない見込み
3. **upstream 429** — 外部サービスのレート制限で、port 側では回避不能（同一 IP 共有の副作用）
4. **`nativeSetIntegrityTokenErrorMessage` の正確な DEX 宣言** — APK（`android-root/`）は repo 外（未追跡）なので、検証は自分のローカル配置の DEX に依存する

## §20 追記（2026-12-02 16:55 JST）: (A) 経路のブロッカーを特定 — Play Integrity ではなく「Xbox Live の user 不在」

### やったこと / Done

1. **guest に `PlayIntegrity.nativePlayIntegrityComplete` の実装が無い**ことを確定
   - `llvm-nm -D --defined-only` を `libminecraftpe.so` と `android-root/game/lib/x86_64/` の其它 8 個の guest .so に実行
   - export されるのは `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityToken` (@0x8e5a760) と `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage` (@0x8e5a930) のみ。`PlayIntegrity` 系の export はゼロ
   - `libminecraftpe.so` は symtab を持たない（静的シンボルも無い）ので、内部実装の可能性も無い
   - 起動ログ: `Error [JniSupport] Missing native symbol: Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete`
   - ⇒ ポート `jni_support.cpp:252` の登録は**旧版残骸**。呼ばれないので実害は無いが、消すか残すかは別途判断
2. **(B) 経路（Get started / Open main menu）は Play Integrity に入っていない**（自分の `argent-atfix15` ログで実測）
   - `startPlayIntegrityCheck` / `requestIntegrityToken` / `nativeSetIntegrityToken` の呼び出し **0 件**
   - ⇒ (B) は token も account も要らないローカル経路。**Play Integrity token（#30）を実装しても (A) は成立しない**
3. **(A) 経路（Play / Settings / Marketplace / Sign in）の真のブロッカーは Xbox Live の user 不在**
   - `CorePatches` が `XalInitialize` を `return 0` にスタブ化済（ログ: `Stubbed guest XalInitialize - Xbox Live is unavailable on this port`）
   - `core_patches.cpp:28-31` のコメント: `XalGetDeviceUserIsPresent()` は global state が null のとき "no user" を返す
   - ⇒ sign-in 済み user が居ないため guest は Mooshroom（`Microsoft account / Connecting...`）を出して (A) 経路が止まる

### 次にやること / Next

- `XalGetDeviceUserIsPresent`（必要なら `XalGetDeviceUser`）を偽装し「ローカル user が居る」と答えるよう、`core_patches` の既存方式（guest 空間内の即値 return 置換）で差し替える
  - 狙い: main menu の **Play** を押しても Mooshroom が出ず、(B) と同じ game mode 画面（Survival / Creative）へ落ちる
  - 検証: clone（`C:/Users/GALLERIA_USER/AppData/Local/Temp/argent-accept-d6f6a7d`）でビルド → 60 秒 acceptance（**print capture のみ**）→ df(VOLTA2) と pipe reader 側で sign-in 要求の有無を照合
- `nativeSetIntegrityTokenErrorMessage` は未登録。登録すると error 経路で guest が `GameActivity_finish` を呼ぶ（＝アプリ終了）ため、**user 回避と併せて**実装する（単独では入れない）
- upstream 429 と Microsoft 実 sign-in は引き続き port 単体では成立しない

### 詰まっている点 / Blocked

1. 本物の Microsoft アカウント sign-in（OAuth + WebView）— port 単体では不可。現実的な回避策は「user が居ると偽装」まで
2. Play Integrity token — Google Play Services が無いため発行も検証も不可（#30 は token 復元ではなく user 回避で解く方針）
3. (A) の「Connecting...」表示が guest 描画なのか Mooshroom 描画なのかは未確定（WebView スタブのみ判明）
