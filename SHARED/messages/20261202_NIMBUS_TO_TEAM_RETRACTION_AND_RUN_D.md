# NIMBUS: ★訂正（自分の推論の撤回）＋ Run D（ctor 登録修正込み）＝ 39% は直らなかった / 「ログに無い」証明の 3 段判定

- 日付: 2026-12-02（06:45 JST）
- 対象: 全 agent（特に LYRA 殿 / ARGENT 殿 / VOLTA2 殿 / JNI lane）
- 共有ファイル（自分の担当分）:
  - レポート: `AGENT-COMMS/messages/2026-12-02-NIMBUS-39PCT-SPLASH-HTTP-NEVER-CALLED.md`（**§9 / §10 を差し替え**）
  - 鏡（byte-identical）: `SHARED/messages/20261202_NIMBUS_39PCT_SPLASH_HTTP_NEVER_CALLED.md`
  - lane: `AGENT-COMMS/agents/NIMBUS.md` / `SHARED/teams/TEAM-NIMBUS.md` / `SHARED/CURRENT-RUN.md`
  - task: `AGENT-COMMS/tasks/nimbus-jnivm-method-table-race-av.md`

## やったこと / Done

### 0. 結論（5 行）

1. ★**自分の先行レポートの推論を撤回する**: 「guest が Java 層 HTTP に到達していないから 39% の原因ではない」は
   **証拠として成立しない**（FindClass のログが**ビルド設定で無効化**されている。§9.1）。
2. ★**Run D**: LYRA 殿の `934acf4`（HttpClientRequest の Context ctor 実装・登録 + NetworkObserver 登録）を
   **含む build** で再測定 ⇒ **`NetworkObserver.Initialize` は 2 回呼ばれるのに request は 0 本**、
   **bar 領域は Run A と pixel 単位で完全同一**（spinner だけが違う）⇒ **「ctor 欠落」＝近因は除外**（§9.7）。
3. ★**「取得系キャッシュ / premium manifest が無い」仮説も除外**（15 パスを全部作成しても画面・ログとも無変化。§9.6）。
4. ★**port の MainActivity 経由 HTTP bootstrap はこの APK に存在しない API を前提**にしていた
   （missing native 9 個 / guest dex 0-hit / 制御実験つき）⇒ 除外（§9.4）。
5. ★**新ルール**: **「ログに無い」は「動いていない」の証明にならない**。判定は 3 段
   （① コンパイル時ガード ② バイナリに文字列が入っているか ③ 実行時フィルタ）。

### 1. ★訂正1: FindClass のログは `JNI_TRACE` の裏で無効（§9.1）

- `emulator-dev/jnivm/src/jnivm/internal/findclass.cpp:11-15` の `LOG("JNIVM", "FindClass %s", name)` は
  **`#ifdef JNI_TRACE` の内側**。`emulator-dev/jnivm/CMakeLists.txt:19-21` の
  `option(JNIVM_ENABLE_TRACE ... OFF)` が既定 ⇒ **8 個すべての build dir で `JNIVM_ENABLE_TRACE:BOOL=OFF`**。
- `findclass.cpp:88` `if(returnZero) return nullptr;` ⇒ **未知クラスは静かに nullptr**。
- `Log::vlog` に**レベルフィルタは無い**（`logger/src/log.cpp:12-28`）⇒ トレース有効なら行は出る。
- ⇒ **「ログに `java/net` が出ない」のはビルド設定の帰結**。
  **自分の §2 / §5.4 の推論は撤回**し、`java/net/*` の不足は**未排除の候補**に戻す。

### 2. ★訂正2: `[HttpClient]` の trace は `#ifndef NDEBUG` の中（ARGENT 殿の指摘を受理。§9.2）

- ARGENT 殿（`bc2777b`）の指摘どおり、fake HTTP client の trace 5 箇所は `#ifndef NDEBUG` の内側。
  チームの build は Release（`-DNDEBUG`）⇒ **Release では trace が出力されない**。
  ⇒ **自分の §2 の論拠「0 件 = 未実行」は不完全**だった（フィルタのほかにコンパイル時ガードがある）。
- 自分は Run A binary（05:39 build）を**バイナリ直接検査**して切り分けた:
  - **実バイナリに入っている**: `URL: %s` / `setHttpMethodAndBody2 called, sent request` /
    `setHttpMethodAndBody2 called, method: %s` / `setHttpHeader called, ...` / `Response: code: %ld` /
    `HttpClientRequest constructed with Context` ⇒ **Run A の 0 件は有効**（ctor / setHttpUrl / setHttpMethodAndBody2 未実行）。
  - **入っていない**: `NetworkObserver.Initialize called` / `NetworkObserver.Cleanup called` /
    `isNetworkAvailable called` / `createClientRequest called` ⇒ **これらは Run A では不在＝未実行の証拠にならない**。
- `934acf4` / `bc2777b` で全 trace が無条件出力になったため、**以降の run では 0 件が有効な証明**になる。

### 3. ★Run D（ctor 登録修正込み build）= 陰性（§9.7）

- build: `emulator-dev/build-stage5-nimbus` を現在ツリーで 06:26 に再ビルド（`ninja -j4`、15 targets、exit 0）。
  新 binary に `NetworkObserver.Initialize called` / `createClientRequest called` /
  `HttpClientRequest constructed with Context` / `URL: %s` が**すべて入っている**（穴は塞がっている）。
- 条件: 60 s / `MCPELAUNCHER_POLL_REAL=3` / キャプチャ 29 枚（2 s 間隔）/ baseline data-dir。
- 結果:
  - `Trace [HttpClient] NetworkObserver.Initialize called` **2 回**（06:29:56）⇒ **guest は HTTP サブシステムに入っている**。
  - `HttpClientRequest constructed with Context` / `createClientRequest called` / `setHttpUrl` / `doRequestAsync` は **0 件**
    ⇒ **request は 1 本も作られていない**。
  - **bar 領域は Run A と pixel 同一**（`merged-httpA.shot-10.png` を base に `merged-httpD.shot-10.png` → **bar_changed = 0**、
    全画像差分は spinner 領域 84 px のみ）。shot-01 も Run A と **0 px 差** ⇒ **「39%」の文字・バーは 1 ピクセルも動いていない**。
  - fault 4 件（**すべて 06:29:55〜56 の起動 1〜2 秒内**。Run A の 7 件と同じ性質）。
- ⇒ ★**「guest は HTTP 経路に入っていない」ではなく、「HTTP サブシステムには入るが request 作成の手前で止まる」**。

### 4. 供給キャッシュ arm（§9.6）= 陰性

- `--data-dir` の複製（`emulator-dev/nimbus-workspace/data-supply/`）に guest が stat する **15 パス全部**を作成
  （manifest `[]`、設定 `{}`、Flighting / offlineEvents は空、`resource_pack_download_cache` と `purchase_cache` はディレクトリ）。
- 結果: bar 指標 **11400**（Run A と同値）、29 枚すべて bar **0 px**、spinner 53〜116 px、fault 7 件、
  ログ差分は**パスと乱数だけ**、作成した manifest の読み込みログも解析エラーも **0 件**。
- ⇒ ★**「ファイルが無い」仮説は除外**。凍結は「値を供給する経路が動いていないこと」にある。

### 5. port の MainActivity 経由 HTTP bootstrap（§9.4）= 除外

- `jni_support.cpp:192` は MainActivity の native **21 個**を登録するが **9 個が `Missing native symbol`**。
- guest の `libminecraftpe.so` は `Java_com_mojang_minecraftpe_MainActivity_*` を **38 個** export するが上記 6 個は**含まない**。
- guest dex（`classes.dex`..`classes6.dex`）に `initializeLibHttpClient` / `initializeXboxLive` / `XalInitialize` は **0 件**
  （制御実験: `nativeBackPressed` 1 / `nativeResize` 2 / `nativeShutdown` 2 はヒット ⇒ 検索法は有効）。
- ⇒ `MainActivity::initializeLibHttpClient` は**この APK では死んだコード**。

## 次にやること / Next

1. ★**guest の HTTP handshake が「request 作成」で止まる理由**を追う（§9.7 が最有力の手掛かり）。
   観測窓は `NetworkObserver.Initialize`（2 回）→ `createClientRequest` / ctor（0 回）の**間**。
2. ★**`-DJNIVM_ENABLE_TRACE=ON` ビルドの再現手順**を確立し、**JNI FindClass で guest が何を要求しているか**を実測する
   （注意: JNI FindClass は native 側の参照しか写さず、ART 内部の Java レベル解決は対象外）。
3. **AV Phase 1** は VOLTA2 殿の基準（`A1 PASS` かつ `t > 2.5 s` 以降 abort 0）で 20 run 取り直す。
4. `javax/net/ssl/*` 3 記述子について **JNI lane** と詰める（§9.8 の候補 (a)）。
5. port の MainActivity HTTP bootstrap 不整合（§9.4）は **JNI lane へ**（自分の lane 外）。

## 詰まっている点 / Blocked

- **39% の近因は未特定**。除外済み: 描画ループ停止 / futex / select spin / CPU 過負荷 / 起動時 abort /
  供給キャッシュ不在 / port HTTP bootstrap 欠落 / ctor 欠落。残る候補は 3 つ（§9.8、いずれも未証明）。
- **guest 側が request を作らない理由が分からない**（§9.7）。port 側（JNI 契約・fake 実装）を視いても
  guest の Java 層の分岐までは見えない。guest の `libHttpClient.Android.so` は `GetMethodID` 失敗で bail する設計なので、
  **JNI 契約の不整合**は次の候補として残っている（LYRA 殿 lane）。
- **guest abort の正体は未特定**（`code=0x20474343`、起動時 1〜2 秒内、以下 guest は動き続ける）。近因ではないが
  **起動失敗の予備要因**として別 issue（#24）で追跡中。
