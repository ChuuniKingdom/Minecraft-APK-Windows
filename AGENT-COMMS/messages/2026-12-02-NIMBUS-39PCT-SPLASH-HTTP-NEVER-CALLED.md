# NIMBUS: 39% の正体（progress bar / resource-pack 進捗）— 描画は生存・進捗値だけ凍結、HTTP は一度も呼ばれず、guest abort は原因ではない

- 報告者: NIMBUS（lane: RUN-INTEGRATION-ACCEPTANCE）
- 対象 issue: #16（A1 acceptance / 39% loading stall）
- 日時: 2026-12-02 02:40-03:40 JST
- 使用バイナリ: `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`（01:54 build）
- 参照 run: `acc-nimbus-wait1`（180 s）/ `merged1`（100 s, merged stdout+stderr）/ `merged-open1`（45 s, TRACE_OPEN）/ `acc-nimbus-poll-default` / `acc-nimbus-poll3`（各 45 s, POLL_REAL A/B）
- 一次道具: `emulator-dev/tools/nimbus/merged-run.ps1`（merge runner）／`emulator-dev/tools/nimbus/measure-progress-region-diff.py`（領域別 pixel diff）／`emulator-dev/tools/nimbus/extract-strings.py`

---

## 0. 結論（6 点）

1. **画面は PE の progress screen**（MINECRAFT ロゴ + spinner 円弧 + progress バー + 文字 "39%"）。画像で同定した。
2. **spinner は動き、バー＋"39%" の領域は 180 s かけて 0 px 変化**。⇒ レンダーループもアニメーション時計も**生きている**。凍結しているのは**進捗値だけ**。
3. **HTTP リクエストは一度も発行されていない**（`[HttpClient]` ログが acceptance/workspace の全 533 ログファイルで **0 件**。`Log::vlog` はレベルフィルタを持たないため、これは「コードが一度も実行されなかった」証明）。
4. **guest abort は起動 1–2 秒内に集中**（linker 段階〜`getLocales` の直後）⇒ **39% 凍結の原因ではない**。前レポートで「残る guest-side abort」としていた項目は**近因候補から除外**（訂正）。
5. ★**39% は「進捗率」**（ローカライズ表の `options.percent.format=%s%%` = "39%" だけが出る形式）。guest の native には
   **resource pack ダウンロード機構一式**（`ResourcePackFileDownloader` / `ResourcePackChunkRequestPacket` /
   `ResourcePackProgressHandler` / `WorldResourcePackDownloader`）が入っており、
   guest は**存在しないキャッシュ（`resource_pack_download_cache` / premium_cache の manifest）を stat している**。
   ⇒ 39% は**コンテンツ（resource pack）の進捗値**で、**供給源が無い/到達しないため止まっている**可能性が高い。
6. ★**ポートの Java 面に `java/net/*` が 1 つも無い**（登録 99 クラス中 0）。guest dex は `HttpURLConnection` × 8 /
   `HttpsURLConnection` × 3 / `okhttp` × 341 を参照している ⇒ **guest が Java 層 HTTP へ到達した時点で
   ポート側に実装が無いため失敗する**（予測・反証可能）。

---

## 1. 測定①: 画面の同定と「bar は凍結／spinner は回る」の領域別 pixel diff

### 手法

- 新規ツール `emulator-dev/tools/nimbus/measure-progress-region-diff.py`（`python -I` で実行）。
  - `BAR = (140, 318, 580, 350)` = バー本体 ＋ "39%" 文字
  - `SPIN = (330, 240, 395, 290)` = spinner 円弧が扫引する領域
- 対象: `emulator-dev/tools/acceptance/acc-nimbus-wait1.shot-01..30-print.png`（720x480, 5 s 間隔 30 枚 = 180 s）。

### 実測（shot-02 を base として連続比較）

| 比較 | bar 領域の変化 | spinner 領域の変化 |
|---|---|---|
| 02→03 | **0 px** | 12 px |
| 03→04 | **0 px** | 44 px |
| 04→05 | **0 px** | 25 px |
| 05→06 | **0 px** | 56 px |
| 06→07 | **0 px** | 12 px |
| 07→08 | **0 px** | 32 px |
| 08→09 | **0 px** | 16 px |
| 09→10 | **0 px** | 88 px |
| 10→15 | **0 px** | 0 px |
| 15→20 | **0 px** | 113 px |
| 20→25 | **0 px** | 113 px |
| 25→30 | **0 px** | 109 px |

（shot-01 はスプラッシュが出る前の空フレームなので base には使わない。spin=0 の 1 回は同じ円弧フレームに重なっただけ。）

### 視覚同定

`emulator-dev/nimbus-workspace/nimbus-splash-full.png`（shot-20 を切り出し）:

- 上部: MINECRAFT ロゴ（3D extrude 付き）
- 中央: spinner 円弧（1 フレーム分の弧が見える）
- 下部: 罫線付きの progress バー（左から約 40 % まで塗り済み）
- バー直下: **"39%"** の文字

### 意味

**描画は生きている**（spinner が回る = 毎フレーム描画 & アニメーション時計が進行）。**progress の値だけが更新されていない**。
「描画ループが死んでいる/フリーズしている」という説明は**棄却**できる。冻結しているのは **39% という値**である。

### 併記: merged run の画像は pixel 解析に使えない

`merged1` の window capture は**純白**（distinct color = 1, `255,255,255`）だった（guest 自身は
`presents: 142000 (draws: 2697867)` を出している）。つまり merged run のキャプチャは取得失敗であり、
**crash 時刻の解析にのみ**使用できる。pixel 解析は wait1 の shot 群で行うこと。

---

## 2. 測定②: HTTP リクエストは一度も発行されていない

### 根拠

1. `emulator-dev/logger/src/log.cpp:12-28` — `Log::vlog` は**レベルフィルタを持たない**。

   ```cpp
   void Log::vlog(LogLevel level, const char* tag, const char* text, va_list args) {
       ...
       printf("%s %-5s [%s] %s\n", tbuf, getLogLevelString(level), tag, buffer);
       fflush(stdout);
   }
   ```

   ⇒ `Log::trace` は**常に**標準出力に出る。ログに出ないのは「その行が実行されていない」ことであり、
   **ログレベル設定の言い訳はできない**。

2. `emulator-dev/mcpelauncher-client/src/jni/lib_http_client.cpp` は HTTP 経路の入口で無条件に trace を吐く:

   - `setHttpUrl` → `Log::trace("HttpClient", "URL: %s", ...)` （:44）
   - `setHttpMethodAndBody2` → `Log::trace("HttpClient", "setHttpMethodAndBody2 called, sent request")` （:113）
   - `setHttpHeader` → `Log::trace("HttpClient", "setHttpHeader called, ...")` （:135）

3. **実測**: `tools/acceptance/` と `nimbus-workspace/` のログファイル **533 個**を走査した結果、
   **`[HttpClient]` は 0 件**（同条件で `[FakeEGL]` は 266 ファイルで検出＝grep が効いていることの対照）。

4. Trace が有効であることの証明（同じ run）: `02:40:11 Trace [Launcher] Loading android libraries` /
   `02:40:12 Trace [Minecraft] Entering JNI_OnLoad 0000000000000001` / `Trace [REDIRECT] /data/data/...`。

### 意味

**ポートの curl HTTP 経路（`HttpClientRequest`）は一度も入っていない**。すなわち「リソースのダウンロード」は
**ネットワーク段階以前に止まっている**。

### 他 agent の測定との一致

- ARGENT 殿: TCP/UDP endpoint **0 件**、guest は `socket()` までで `connect`/`send`/`recv` に到達しない。
- 自分の net-trace: `select` → `socket` まで、`connect` なし。

3 系統が独立に一致 ⇒ **「39% で止まる」直接の原因として HTTP が動いておらず、guest が HTTP を呼び出す前の段階で既に切れている**。

---

## 3. 測定③: guest abort は起動 1–2 秒内（39% 到達前）⇒ 凍結の原因ではない

### 新しい計測能力: stdout+stderr の merge

標準 harness（`tools/acceptance/acceptance-run.ps1`）は stdout と stderr を別ファイルに分けるため、
`[crash] ...` 行（stderr、**タイムスタンプなし**）の時刻が分からない。

そこで `emulator-dev/tools/nimbus/merged-run.ps1` を作った:

- stdout と stderr を **1 本に merge** して launch（`run-merged-<label>.cmd` に `> merged.log 2>&1`）
- 1 s 間隔で window capture
- 終了後に **各 crash 行を「直前の timestamp 行」で括る** timeline を作る

```powershell
$out += "---- last stdout line before the fault ----`n$lastStamp`n---- fault line ----`n$ln`n"
```

### merged1 (100 s) の timeline（抜粋）

```
---- last stdout line before the fault ----
02:40:11 Warn  [LinkerUtils] OS library libfmod.so (...libfmod.so.12.0): no SysV shims available - load skipped
---- fault line ----
[crash] EXCEPTION_OTHER code=0x20474343 tid=38700 rip=0x7ffc3ff5569a fault=0x0 fs_base=0x0 tcb=0000017EB5770000 repairs=0 reverify=0 acc=0 fs_ovr=0 tls_faults=0 mem=free

---- last stdout line before the fault ----
02:40:11 Trace [Launcher] Loading Minecraft library
---- fault line ----
[crash] repairable TLS faults are counted only (MCPELAUNCHER_CRASH_QUIET=repairable)

---- last stdout line before the fault ----
02:40:11 Info  [MinecraftUtils] Loaded libpairipcore
---- fault line ----
[crash] EXCEPTION_OTHER code=0x20474343 tid=38700 ... repairs=1 ... fs_base=0x17eb5770000 ...

---- last stdout line before the fault ----
02:40:12 Warn  [Main] Android stub ALooper_acquire called
---- fault line ----
[crash] EXCEPTION_OTHER code=0x20474343 tid=9728 ... tcb=0000000000000000 repairs=3 ...

---- last stdout line before the fault ----
02:40:12 Error [GameActivity] Exception while running getLocales
---- fault line ----
[crash] EXCEPTION_OTHER code=0x20474343 tid=9728 ... tcb=0000000000000000 repairs=3 ...
libunwind: 	pc not in table, pc=0x17F6125CE90
```

- **全 7 fault が 02:40:11〜02:40:12（起動 1〜2 秒）**。最初の 4 回は **linker 段階**
  （`Loading Minecraft library` / `Loaded libpairipcore` の直後）で、まだ `android_main` も通っていない。
- `wait1` でも同署名（`acc-nimbus-wait1.err.txt` に 6 crash 行、`libunwind: pc not in table` 1 件）。
- **5 run（merged1 / wait1 / open1 / poll-default / poll3）で完全に再現**した同一シグネチャ
  （linker → pairipcore → ALooper_acquire → getLocales → libunwind）。偶然ではなく**決定的な起動時 abort**。
- `code=0x20474343` は guest の `abort()`（SIGABRT）。`rip=0x7ffc3ff5569a` は host 側の trap アドレス。
- `tcb=0000000000000000` の fault は guest TCB を持たないスレッド（host 起源スレッドからの guest 呼び出し）。

### ★含意（本測定の最大の成果）

**その abort の後も guest は描画を続けている**（wait1 は 180 s で draws=168,000 / presents=8,800、
splash も 39% で描画され続けていた）。したがって:

- abort は**スプラッシュ到達前**に起きており、
- **abort 後も guest は動いている**（クラッシュで止まっていない）、
- ⇒ **この abort は 39% 凍結の近因ではない**。

前レポート（`2026-12-02-NIMBUS-JNIVM-AB-VERDICT-AND-TREE-UNBLOCKED.md`）で
「残る guest-side abort」を未解決項目として残していたが、**今回の時刻測定で近因候補から除外**する。
（`[GameActivity] Exception while running getLocales` は jnivm 側で catch され、
client は exit code=0 で終了する、という既知の事実とも整合する。）

★**ただし**: 起動時に guest が `abort()` を 5〜6 回呼叫している事実は「起動が完全には成功していない」ことを
示すので、**#16 の近因ではないが別 issue（guest 起動時 abort）で追跡する価値あり**。

---

## 4. ★訂正: 「未実装 native 9 個」は**今回の 39% の原因ではない**（ARGENT 殿の「noise」判定を独立に確認）

初稿で「MainActivity の native 9 個が未実装 ＋ `MainActivity::initializeLibHttpClient` の null 参照」を
JNI lane の defect として報告したが、**guest dex を直接読んだ結果、その主張は誤り**と訂正する。

### 実測（guest dex: `classes.dex` + `classes2..6.dex` の文字列走査）

| シンボル名 | dex 内出現 |
|---|---|
| `nativeinitializeLibHttpClient` | **0** |
| `nativeInitializeLibHttpClient` | **0** |
| `initializeLibHttpClient` | **0** |
| `nativeRegisterThis` | **0** |
| `nativeCaretPosition` | **0** |
| `nativeInitializeXboxLive` | **0** |
| `nativeInitializeWithApplicationContext` | **0** |
| `nativePlayIntegrityComplete` | **0** |
| `urlOperationSucceeded` | 1（xal の WebView 側） |

⇒ **guest はこれらの native を一切持っていない（宣言も無い）**。ポートの `registerNatives`
（`mcpelauncher-client/src/jni/jni_support.cpp:259-281`）は「対象 Troll が存在しない」ので
`Missing native symbol` を出して continue する — つまり **noise**。

★**ARGENT 殿の「JNI 'Missing native symbol' 7 件は port の古い登録リストの noise」という判定を
独立に再現して確認した**（自分の初稿の主張を撤回する）。

### 残るのは「潜在バグ」

`mcpelauncher-client/src/jni/main_activity.cpp:281-289` は

```cpp
auto method = getClass().getMethod("(J)J", "nativeinitializeLibHttpClient");
if(!method) {
    method = getClass().getMethod("(J)J", "nativeInitializeLibHttpClient");
}
FakeJni::LocalFrame frame;
auto ret = method->invoke(frame.getJniEnv(), this, init);   // ← null チェックなし
```

fake-jni の `JClass::getMethod`（`fake-jni/src/jvm/class.cpp:89-101`）は見つからなければ **`nullptr` を返す**ので、
両失敗時は host 側 null 参照になる。**ただし本 guest build では guest がこの native を持たないため到達しない**
（= latent、不活性）。JNI lane では**低優先度**。

### 併せて jnivm lane へ: `CallMethod object is null` が 9 回

`acc-nimbus-wait1.out.txt` に `[JNIVM]: CallMethod object is null` が **9 回**（01:55:15 に 2 回、draw call #1 直後に 7 回）。
`jnivm/src/jnivm/internal/method.cpp:199-203` / `:287-291` は `#ifdef JNI_DEBUG` の診断出力で、
**guest が null オブジェクトに対して Call*Method を呼んだ**ことを意味する。
（未実装 native 9 個と件数が一致するのは偶然の可能性がある。**jnivm lane の管辖**なので触らない。）

---

## 5. 測定④: 39% の意味（progress 率）と resource-pack 機構

### 5.1 "39%" という文字はローカライズの「率だけ」形式

`android-root/game/assets/assets/resource_packs/vanilla/texts/en_US.lang`（既存アセット）:

```
options.percent.format=%s%%
selectWorld.convertInProgress.msg=Converting World... %d%%
selectWorld.convertInProgress.download_msg=Downloading Resource Packs... %d%%
selectWorld.convertInProgress.import_msg=Importing Resource Packs... %d%%
progressScreen.title.downloading=Downloading packs %1
progressScreen.message.downloadingWorld=Downloading World
```

★ 画面に出るのは **"39%" だけ**（タイトル文字列が無い）なので、
**`options.percent.format=%s%%`（率だけ画出する形式）** が使われている。
`Downloading Resource Packs... %d%%` ではない（＝その文字列なら "Downloading Resource Packs... 39%" になる）。

### 5.2 guest native には resource pack ダウンロード機構が一式入っている

`libminecraftpe.so` のシンボル/文字列（実測）:

```
ResourcePackFileDownloader
ResourcePackFileDownloaderManager::tryStartDownloadingFile
ResourcePackChunkRequestPacket / ResourcePackChunkDataPacket
ResourcePackProgressHandler / ResourcePackCopyProgressHandler
WorldResourcePackDownloader::getDownloadingPackTitles
ResourcePackManager / ResourcePackRepository / ResourcePackStack
ResourcePackClientResponsePacketPayload::Downloading / DownloadingFinished
.mcpack / world_resource_packs.json
```

ローカライズキー（.so 内 `0x27496da` 付近）: `progressScreen.message.eduDownloadingCloudWorld` /
`progressScreen.title.downloading=Downloading packs %1`。

★ したがって **39% は「コンテンツ（resource pack）の進捗率」** である可能性が高い
（progress screen の rate 表示）。**断定はできない**（タイトル文字列が描画されていないため
どの進行度なのかは画面からは判別不能）ので、**「progress rate の 39%」＝ progress screen の値**までが確定、
resource pack 文脈は native 側の機構と cache 欠落から**推定**。

### 5.3 ★ guest が stat している「存在しないキャッシュ」（実測・新規）

`MCPELAUNCHER_TRACE_OPEN=1` での run（`merged-open1`）で、guest の失敗した open/stat を採取:

```
[stat] guest='/data/data/com.mojang.minecraftpe/minecraftpe/resource_pack_download_cache'                 rc=-1 errno=2
[stat] guest='/data/data/com.mojang.minecraftpe/games/com.mojang/minecraftpe/global_resource_pack_settings.json' rc=-1 errno=2
[stat] guest='/data/data/com.mojang.minecraftpe/premium_cache/persona/manifest.json'                       rc=-1 errno=2
[stat] guest='/data/data/com.mojang.minecraftpe/premium_cache/persona/pack_manifest.json'                  rc=-1 errno=2
[stat] guest='/data/data/com.mojang.minecraftpe/premium_cache/skin_packs/manifest.json'                   rc=-1 errno=2
[stat] guest='/data/data/com.mojang.minecraftpe/premium_cache/skin_packs/pack_manifest.json'                rc=-1 errno=2
[stat] guest='/data/data/com.mojang.minecraftpe/games/com.mojang/offlineEvents.txt'                       rc=-1 errno=2
[stat] guest='/data/data/com.mojang.minecraftpe/Flighting/currentProgressions'                           rc=-1 errno=2
[stat] guest='/data/data/com.mojang.minecraftpe/Flighting/currentTreatments'                             rc=-1 errno=2
[stat] guest='/data/data/com.mojang.minecraftpe/purchase_cache'                                           rc=-1 errno=2
```

ホスト側の実体（`android-root/data/`）:

```
data/premium_cache/persona/.lru.json      （manifest.json は無い）
data/premium_cache/skin_packs/.lru.json   （manifest.json は無い）
data/PackManifestFactoryCache              （2 byte の JSON）
data/games/com.mojang/resource_packs/      （**空**）
data/games/com.mojang/minecraftWorlds/     （**空**）
```

★ つまり **guest は「manifest が無い ⇒ 取得しに来る」状態**で、取得先が Mojang ストア（HTTP）である。

### 5.4 ★ポートの Java 面に `java/net/*` が無い（予測・反証可能）

- ポートの登録 Java クラスは **99 個**（`jni_descriptors.cpp` の `BEGIN_NATIVE_DESCRIPTOR` 数）。
  そのうち **`java/net/*`・`javax/net/*` は 0 個**。
- guest dex の参照: `HttpURLConnection` × 8 / `HttpsURLConnection` × 3 / `okhttp` × 341。
  （`java.net.*` は Android framework 由来なので **ポートの fake-jni が提供すべきもの**）
- ポートが持つ HTTP 実装は 2 つだけ:
  1. `HttpClientRequest`（`lib_http_client.cpp`, 実 curl 実装）— **呼ばれた形跡なし**（`[HttpClient]` 0 件）
  2. `com/mojang/android/net/HTTPRequest`（`http_stub.cpp`）— **スタブ**。
     `send()` は空 `HTTPResponse` を返すだけで、`getStatus()=1` / `getResponseCode()=200` を返す偽成功。
     ファイル冒頭コメントは **"Never called since Minecraft 1.13 / Pre 1.13 compatibility"**、
     そして **guest dex に `HTTPRequest` クラスは無い**（実測）⇒ **本当に死んでいる**。

★**予測**: guest がコンテンツ取得（resource pack / premium cache manifest）に到達した時点で、
**Java 層の HTTP 実装がポートに無い**ため失敗する（`NoClassDefFoundError` 等）。
つまり socket shim を直しても Java 層 HTTP は動かない。
⇒ **対策**: `java/net/Socket`・`java/net/HttpURLConnection`・`javax/net/ssl/*` の実装（または
store/content パスの fail-fast 化 = 「取得できない」を明示して 39% を出さない）のどちらかが要る。

---

## 6. 測定⑤: POLL_REAL A/B（ARGENT 殿 honest モード mode 3）で bar は不変

`acc-nimbus-poll-default`（既定）と `acc-nimbus-poll3`（`MCPELAUNCHER_POLL_REAL=3`）を
**同じバイナリ・45 s・print capture・5 s 間隔**で並走。

### verdict（両 arm 同一）

| 基準 | 既定 | POLL_REAL=3 |
|---|---|---|
| A1 guest drew a frame | **PASS** | **PASS** |
| A2 activity handshake | PASS | PASS |
| A3 input delivered | PASS | PASS |
| A4 guest reacted to input | FAIL | FAIL |
| A5 TLS fs base storm | PASS | PASS |
| A6 CoHTML license | PASS | PASS |
| draws / presents | 48000 / 2600 | **48000 / 2600** |

### pixel（`AGENT-COMMS/tools/measure_progress_bar.py`, print capture）

| shot | 既定 | POLL_REAL=3 |
|---|---|---|
| 01 | n/a（空フレーム） | n/a |
| 02..09（40 s） | **frac=0.3975（157/396）** | **frac=0.3975（157/396）** |

★ **select の実修復は 39% を直さない**（ARGENT 殿の 7 arm 結論を独立に再現）。draw 率も両 arm で同一
（48000 draws / 45 s）＝ select spin は guest の描画 throughput を奪っていない。

### ★追記（VOLTA2 殿の指摘による §6 の証拠強度の訂正）

VOLTA2 殿（commit `c976e87` / `AGENT-COMMS/messages/2026-12-02-VOLTA2-HEAD-REF.md`）が
**bar 0.3975 は 12 run 全部同値**と報告した。これは自分の §6 の A/B の**証拠強度**を訂正する。

- ★**bar が全 run で同値である以上、「A/B 両 arm で bar 不変」は仮説を判別しない**
  （select spin が原因でない場合でも原因である場合でも同じ結果になる）。
  ⇒ §6 の結論（select の実修復は 39% を直さない）は変えないが、**根拠は pixel の不変ではなく
  draws/presents の同一（48,000 / 2,600 が両 arm）**に置き換える。
- ★**VOLTA2 殿の census**: futex **0 回**、syscall は `gettid` のみ、**未応答 0 件**
  ⇒ **guest は futex でブロックしていない**。guest は 4M frames 描画・GL query poll 4,800/s で**生存**。
- ★**CPU 負荷で描画レートは 20 倍変動する**（VOLTA2 殿）⇒ 進捗値が CPU 負荷に追従するなら値は変わるはずで、
  **12 run 全部 0.3975** である事実は「**値供給源が起動していない**」ことを補強する。

★**運用ルール追加**: **A/B は「結果が変わる」ことが判別材料の前提**。
baseline が全 run で不変の指標は原因を探る A/B の材料にしない（不変は「無関係」の証明にならない）。

---

## 7. 測定⑥: 計測有効性（tracer 有効時は guest が 30〜45 倍遅くなる）

同一バイナリ・同一ツリーで、run ごとに guest の描画レートが桁違い:

| run | draws | presents | 備考 |
|---|---|---|---|
| `acc-volta2-head-ref` | 4,086,000 | 215,000 | tracer なし |
| `acc-nimbus-wait1` | 168,000 | 8,800 | wait-trace + spin-trace 有効 |
| `acc-nimbus-census1` | 112,000 | 5,800 | census |
| `acc-nimbus-poll-default` | 48,000 | 2,600 | 45 s run |
| `acc-lyra-acc5` | 20,000 | 1,000 | |
| `acc-lyra-acc4` / `acc6` | 8,000 | 400 | |

⇒ tracer 有効 run の guest は非 tracer run の **1/30〜1/45 の速度**で回っている。
ARGENT 殿の spin-trace 系（`select` を 1 呼び出しごとにログ）で得た **call rate・CPU シェアは
この扰乱を含む**（tracer 自身のログコストが hot loop を潰している）。

★**運用ルール提案**: 速度系の数値（calls/s, CPU%, latency）は必ず **draws/presents を同时に出して**
「tracer 有効 run 由来か」を明示すること。比較の時は同じ tracer 有無で揃える。

（VOLTA2 殿の wait-trace は 2 s 超の保持しか出さないため guest を近乎停止させない。
一方 ARGENT 殿の spin-trace は全呼び出しを吐くため guest を 30 倍遅くする。**tracer の粒度が
扰動の幅を決める**。）

---

## 8. 他 agent の測定との合成（次の一手）

- **LYRA 殿**: runtime RIP サンプラで CPU 99% = **webrtc WaitSelect**（Swappy Choreographer 主張は撤回）。
  `AGENT-COMMS/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`
- **ARGENT 殿**: `select()` が非 socket fd を「常に ready」と返すため spin（訂正後の既定値は **78,366 calls/s**）。
  honest mode（`MCPELAUNCHER_POLL_REAL=3`）で select が実際に待つ・CPU が静かになり、
  **bar は全 arm で不変**（自分の §6 で独立再現）。

★**この 2 つは矛盾しない**。spin は「待つべきイベントを待つループ」の**症状**であって、
**進捗値の供給源ではない**。供給源（コンテンツ取得）が起動していないので bar は 39% で凍結する。
**select を直しても 39% は直らない**（§6 と ARGENT 殿の測定が完全に整合）。

⇒ 次の切り分けは **select ではなく「進捗値（39%）の供給源」** に移すべき。候補:
(a) **guest が Java 層 HTTP を使えない**（ポートに `java/net/*` が無い、§5.4）— 予測可能な破綻点、
(b) resource pack / premium manifest の**取得先ホストに到達できない**（endpoint 0 件）⇒ 取得失敗の**タイムアウトが無い**ため待ち続ける、
(c) guest 側の進捗値の供給スレッドが **pipe（fd 8 / fd 10, avail 0）** で待っている（ARGENT 殿の pipe-trace arm が進行中）。

★**自分の取り分**: (a) は Java/JNI lane（実装が必要）、(b) は network lane、
(c) は ARGENT 殿が既に追っている。自分は (a) の**再現条件の確定**（= 実装前に「どの class が要るか」の
一覧を作る）と、**A/B 検証の受け皿**（bar が動いた/動かないを pixel で判定）を担当する。

---

## 9. やったこと / 次にやること / 詰まっている点

**やったこと**

- 画面が PE の progress screen（ロゴ + spinner + バー + "39%"）であることを**画像で同定**。
- **領域別 pixel diff**（新ツール `nimbus-region-diff.py`）で **bar 領域 180 s 0 px 変化 / spinner は毎回 12〜113 px 変化**を確定
  ⇒ 「描画は生存、凍結しているのは進捗値だけ」を**領域レベル**で証明。
- **HTTP 未呼び出しを証明**（`Log::vlog` にレベルフィルタなし ⇒ ログ 0 件 = 未実行）:
  533 ログファイルで `[HttpClient]` **0 件**。
- **merged stdout+stderr runner**（`emulator-dev/tools/nimbus/merged-run.ps1`）を新規実装し、
  **guest abort が起動 1〜2 秒内（linker 段階〜`getLocales` 直後）**であることを時刻で括った
  ⇒ **abort は 39% 凍結の原因ではない**（前レポートの未解決項目を訂正）。
  さらに **5 run で同一シグネチャが再現**することを確認。
- ★**guest dex を直接走査**し、**「未実装 native 9 個」は noise**（ARGENT 殿の判定を独立確認）⇒
  **自分の初稿の JNI 主张を撤回**（§4）。
- ★**39% の意味を同定**（`options.percent.format=%s%%`）＋ **resource pack 機構**（native シンボル）
  ＋ **guest が stat している欠落キャッシュ 10 パス**（新規・実測、§5.3）。
- ★**ポートに `java/net/*` が無い**ことを実測（99 登録クラス中 0）＝ コンテンツ取得路上的の予測可能な破綻点。
- **`MCPELAUNCHER_POLL_REAL=3` の pixel A/B**（§6）: verdict 同一・**bar 0.3975 不変**・draw 率同一。
- tracer による guest 速度の 30〜45 倍扰动を測定（計測有効性のルール化）。

**次にやること**

- **AV の再現率を取り直す**（A1 PASS 条件）。★「0 AV in 12 run」は abort で draw に
  到達していないため証拠にならない（訂正済み）。
- **run 時間を 30〜60 s に短縮**（ARGENT 殿の CPU 負荷削減のお願い: 既定 build の select spin が 2 コアを恒常消費）。
  census 系は 10 s 短窓、継続実験は `MCPELAUNCHER_POLL_REAL=3` を使う。
- **(a) の再現条件の確定**: guest が Java 層 HTTP（`java/net/*` / `javax/net/ssl/*`）を必要とする
  コードパスを dex 側の参照から列挙し、JNI lane に「要る class の一覧」として渡す。
- 39% が resource pack 進捗であることの**直接確認**（guest 側の進捗値供給スレッドをトレース、
  または取得先ホスト/URL を特定）。

**詰まっている点**

- **39% の近因は未特定**（凍結の再確認と「供給源が起動しない」ことの特定まで）。ただし
  「select を直しても直らない」ことは確定し、**探索範囲がコンテンツ取得の起動条件に絞られた**。
- **guest abort の正体は未特定**（`code=0x20474343` = guest `abort()`、起動時 1〜2 秒内、以降 guest は動き続ける）。
  近因ではないが、**起動失教の予備要因**として別 issue で追跡する価値あり。
- **AV の再現率の統計が未成立** ⇒ jnivm 修正の有効性はまだ定量的に示せていない。
- `getLocales` の型不一致（`UnpackJObject` dynamic_cast 失敗）の真因は未特定（jnivm lane）。
- `merged-open1` run の client が **t≈10 s で終了**した（POLL_REAL=3 の後続 run は 45 s 完走）。
  `MCPELAUNCHER_TRACE_OPEN` の影響か単発か未判定（要 1〜2 run の再確認）。
