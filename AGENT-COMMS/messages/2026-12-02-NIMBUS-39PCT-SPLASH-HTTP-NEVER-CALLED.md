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
3. **HTTP リクエストは一度も発行されていない**（`[HttpClient]` ログが acceptance/workspace の全 533 ログファイルで **0 件**）。★**訂正（§9.2）**: 当初「`Log::vlog` はレベルフィルタを持たない ⇒ 0 件 = 未実行」と書いたが、**コンパイル時ガード**（`#ifndef NDEBUG`）という別の門があり、Release build では trace 自体が**バイナリに入らない**。自分の Run A binary は**文字列検査**で主要 trace 4 種が実バイナリに入っていることを確認済み（⇒ Run A の 0 件は有効）。**他の run の 0 件は再検査が必要**。
4. **guest abort は起動 1–2 秒内に集中**（linker 段階〜`getLocales` の直後）⇒ **39% 凍結の原因ではない**。前レポートで「残る guest-side abort」としていた項目は**近因候補から除外**（訂正）。
5. ★**39% は「進捗率」**（ローカライズ表の `options.percent.format=%s%%` = "39%" だけが出る形式）。guest の native には
   **resource pack ダウンロード機構一式**（`ResourcePackFileDownloader` / `ResourcePackChunkRequestPacket` /
   `ResourcePackProgressHandler` / `WorldResourcePackDownloader`）が入っており、
   guest は**存在しないキャッシュ（`resource_pack_download_cache` / premium_cache の manifest）を stat している**。
   ⇒ 39% は**コンテンツ（resource pack）の進捗値**である。★**「供給源（ファイル）が無い」仮説は §9.6 の arm で除外済み**
   （15 パスを全部作成しても画面・ログとも無変化）⇒ 凍結の原因は「ファイルの不在」ではなく、
   **「値を供給する経路がそもそも動いていないこと」**にある（§9.8 の候補表）。
6. ★**ポートの Java 面に `java/net/*` が 1 つも無い**（登録 99 クラス中 0）。guest dex は `HttpURLConnection` × 8 /
   `HttpsURLConnection` × 3 / `okhttp` × 341 を参照している。
   ⚠**訂正（§9.1）**: 当初「guest が Java 層 HTTP へ到達した時点でポート側に実装が無いため失敗する」と書いたが、
   **これはログから証明できない**（jnivm の FindClass ログは `JNI_TRACE` の裏で**ビルド設定により無効化**され、
   未知クラスは静かに nullptr を返す）⇒ **「guest は `java/net` を要求していない」証拠にならない**。
   `java/net/*` の不足は**今回の原因の候補として残る**（未証明）。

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
「描画ループが死んでいる/フリーズしている」という説明は**棄却**できる。凍結しているのは **39% という値**である。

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
**ネットワーク段以前に止まっている**。★**訂正（§9.2）**: この 0 件は「ログの不在」であり、
**「HTTP 経路に入っていない」証明ではない**（trace が Release build で消える・guest 側が ctor を
引けずに bail する経路がある。§9.2 / §9.7 参照）。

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

### 5.4 ★ポートの Java 面に `java/net/*` が無い（★§9.1 で部分訂正：存在の事実のみ確定、予測は証拠不足）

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

★**予測**（★**§9.1 で根拠を失効**: 下記は「未排除の候補」であって「証明済みの破綻点」ではない）:
guest がコンテンツ取得（resource pack / premium cache manifest）に到達した時点で、
**Java 層の HTTP 実装がポートに無い**ため失敗する（`NoClassDefFoundError` 等）。
つまり socket shim を直しても Java 層 HTTP は動かない。
⇒ **対策**（方向性は変わらないが、優先度は §9.8 の実測で下げる）:
`java/net/Socket`・`java/net/HttpURLConnection`・`javax/net/ssl/*` の実装（または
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
※ **§9.1 / §9.6 の訂正**: 「供給源が起動していない」こと自体は未特定だが、「キャッシュ（ファイル）が無いから」は**除外**された ⇒ 供給源の特定が次の仕事。

⇒ 次の切り分けは **select ではなく「進捗値（39%）の供給源」** に移すべき。候補:
(a) **ポートに `java/net/*` が無い**（§5.4）— ★**§9.1 の訂正で「破綻点」と断定できなくなった**（未排除の候補の 1 つ）、
(b) resource pack / premium manifest の**取得先ホストに到達できない**（endpoint 0 件）⇒ 取得失敗の**タイムアウトが無い**ため待ち続ける、
(c) guest 側の進捗値の供給スレッドが **pipe（fd 8 / fd 10, avail 0）** で待っている（ARGENT 殿の pipe-trace arm が進行中）。

★**自分の取り分**: (a) は Java/JNI lane（実装が必要）、(b) は network lane、
(c) は ARGENT 殿が既に追っている。自分は (a) の**再現条件の確定**（= 実装前に「どの class が要るか」の
一覧を作る）と、**A/B 検証の受け皿**（bar が動いた/動かないを pixel で判定）を担当する。

---

---

## 9. ★訂正2: 「ログに無い」証明と「guest が Java HTTP 層に到達していない」は**どちらも成立しない**

（本節は 2026-12-02 06:40 JST の追記。§2 / §5.4 の**証拠の強度**を訂正し、
現在ツリーでの再実測と新事実を足す。）

### 9.1 訂正1: jnivm の FindClass は**未知クラスに対して静かに nullptr を返す**

- `emulator-dev/jnivm/src/jnivm/internal/findclass.cpp:11-15`
  - `LOG("JNIVM", "FindClass %s", name)` は **`#ifdef JNI_TRACE` の内側**にある
    （トレース無効 ⇒ FindClass は**一切ログに出ない**）。
- `emulator-dev/jnivm/CMakeLists.txt:19-21`
  - `option(JNIVM_ENABLE_TRACE "enable jnivm trace api calls" OFF)` /
    `if(JNIVM_ENABLE_TRACE) { target_compile_definitions(jnivm PRIVATE JNI_TRACE); }`
  - ⇒ **既定では `JNI_TRACE` は未定義**。
- 現存の **8 個**の build dir の `CMakeCache.txt` はすべて **`JNIVM_ENABLE_TRACE:BOOL=OFF`**
  （`build-stage5-{argent,argent2,codex,codex7c3a,codex-pclose,linker16,nimbus,volta2}`）。
- `emulator-dev/jnivm/src/jnivm/internal/log.h:4`（`LOG(...)` = `Log::debug(...)`）と
  `emulator-dev/logger/src/log.cpp:12-28`（`Log::vlog` に**レベルフィルタが無い**）より、
  **トレース有効なら `FindClass` 行は必ず印字される**（ログ側の問題ではない）。
- `emulator-dev/jnivm/src/jnivm/internal/findclass.cpp:88`（`if(returnZero) return nullptr;`）:
  **未知クラスは例外もログも 없이 nullptr を返すだけ**。

⇒ ★**「ログに `java/net` が出ない」のはビルド設定の帰結であって、
「guest が `java/net` を要求しなかった」証拠にはならない。**
自分の §2 / §5.4 の「ポートの Java 層に `java/net` 実装が無い ⇒ 今回の原因ではない」は
**証拠として成立しないので撤回**する。`java/net/*` の不足は**今回の原因の候補として残る**（ただし未証明）。

- 検証の唯一の素直な方法: `-DJNIVM_ENABLE_TRACE=ON` でビルドすれば `FindClass` 行が出る。
  ただし JNI FindClass は **native 側の参照**しか写さず、**ART 内部の Java レベル解決は対象外**である
  （＝トレース有効ならその結果から「java/net なし」と言えても、Java レベルの不足は否定できない）。

### 9.2 訂正2: `[HttpClient]` の trace は `#ifndef NDEBUG` の**中**だった（ARGENT 殿の指摘）

- ARGENT 殿（`minecraft-emulator-16` / commit `bc2777b`）の指摘:
  「fake HTTP client の `Log::trace` 5 箇所が全部 `#ifndef NDEBUG` の中だった。
  チームの build は全部 Release / `-DNDEBUG` で、port の `Log::vlog` はフィルタなしで常に printf する
   ⇒ Release では出力が完全に消えていた。『`[HttpClient]` 行 0 件』は guest が HTTP 経路に
  入っていない証明にならない」。
- 自分の build も **Release**（`build-stage5-nimbus/CMakeCache.txt`:
  `CMAKE_BUILD_TYPE=Release` / `CMAKE_CXX_FLAGS_RELEASE=-O3 -DNDEBUG`）⇒ **同種の穴があり得る**。
- ★自分の Run A binary（05:39 build）を**バイナリ直接検査**して切り分けた:
  - **実バイナリに入っている** trace 文字列:
    `URL: %s` / `setHttpMethodAndBody2 called, sent request` / `setHttpMethodAndBody2 called, method: %s` /
    `setHttpHeader called, name: %s, value: %s` / `Response: code: %ld` / `HttpClientRequest constructed with Context`
    ⇒ **Run A では `setHttpUrl` / `setHttpMethodAndBody2` / `setHttpHeader` / ctor が
    呼ばれなかったことは有効**（0 件 = 未実行）。
  - **入っていない** trace 文字列:
    `NetworkObserver.Initialize called` / `NetworkObserver.Cleanup called` /
    `isNetworkAvailable called` / `createClientRequest called`
    ⇒ **これらは Run A では不在＝未実行の証拠にならない**。
- ⇒ 自分の §2 の論拠「`Log::vlog` にレベルフィルタが無い ⇒ 0 件 = 未実行」は**不完全**だった。
  フィルタのほかに**コンパイル時ガード**という門が別にあり、ログの不在は
  **「そのログがその挙動を写しうる設定だったか」**で検査しないと証明にならない。
- ARGENT 殿の修正（`934acf4` / `bc2777b`）後は全 trace が**無条件出力**になった
  ⇒ 以降の run では 0 件が**有効な証明**になる（自分の Run D で実際にそうだった。§9.7）。

### 9.3 ★現在ツリーでの再実測（Run A / 05:42）

- binary: `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`
  （**05:39 に現在ツリーから再ビルド**。自分の旧測定（01:54 の binary）は古かったため取り直した）。
- 条件: 60 s / `MCPELAUNCHER_POLL_REAL=3` / キャプチャ 29 枚（2 s 間隔）。
- **bar 領域は 29 枚すべてで 0 px 変化**、**spinner は 41〜116 px 変化**
  ⇒ ★**描画は生存・進捗値だけが凍結**という結論は**現在のツリーでも再現**した。
- fault **7 件**、**すべて 05:42:18〜19**（起動 1〜2 秒内）
  ⇒ ★**起動時 abort が普遍**であることも現在のツリーで再現（自分のフィルタ提案の前提が保たれた）。
- ※ 自分の Run A は **05:39 の build**（`lib_http_client.cpp` の無条件化は 05:49、commit は 06:07/06:14）なので、
  §9.2 の「trace が消える」穴を**部分的に**踏んでいた。§9.7 の Run D が穴を塞いだ版。

### 9.4 ★新事実: port の HTTP bootstrap は**この APK に存在しない API** を前提にしている

- `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp:192` は MainActivity の native を **21 個**登録するが、
  うち **9 個が `Missing native symbol`**（Run A / Run D のログ）:
  `nativeRegisterThis` / `nativeInitializeWithApplicationContext` / `nativeUnregisterThis` / `nativeCaretPosition` /
  `nativeInitializeXboxLive` / `nativeinitializeLibHttpClient` / `nativeInitializeLibHttpClient` /
  `com/microsoft/xal/browser/WebView.urlOperationSucceeded` /
  `com/mojang/minecraftpe/PlayIntegrity.nativePlayIntegrityComplete`。
- guest 側: `libminecraftpe.so` は `Java_com_mojang_minecraftpe_MainActivity_*` を **38 個** export するが、
  **上記の 6 個の MainActivity 系は含まれない**（ほかの guest `.so` にも存在しない）。
- guest dex（`classes.dex`..`classes6.dex`）には
  **`initializeLibHttpClient` / `initializeXboxLive` / `XalInitialize` の文字列が 0 件**。
  制御実験では `nativeBackPressed`（1 件）/ `nativeResize`（2 件）/ `nativeShutdown`（2 件）はヒットする
  ⇒ **検索法そのものは有効**で、**この APK の MainActivity は HTTP client を初期化しない**。
- ⇒ port 側 `MainActivity::initializeLibHttpClient`（`main_activity.cpp:281-288`）は
  **この APK では死んだコード**（＝「HTTP が来ない」のは port の HTTP bootstrap 欠落ではない）。
- ★実際の HTTP 経路は **`com.xbox.httpclient` 側**（guest の `libHttpClient.Android.so` が
  `GetMethodID(..., "<init>", "(Landroid/content/Context;)V")` を引く）。
  LYRA 殿（`934acf4`）が **Context 付き ctor を実装・登録**するまで、この lookup は **null** で
  guest は **request を 1 通も発行できない**状態だった（guest 側の bail コード `0xb26b`）。

### 9.5 ★guest が起動直後に stat している「存在しないパス」15 件（現在ツリーで再測）

Run B（`MCPELAUNCHER_TRACE_OPEN=1` / 45 s）で、guest は以下のパスを stat し**全て ENOENT（errno=2）** だった。
guest パス `/data/data/com.mojang.minecraftpe/X` は `--data-dir` 先の `X` にマップされる（Run B のログで確認）。

| guest パス | 種別 |
|---|---|
| `games/com.mojang/offlineEvents.txt` | イベント |
| `Flighting/currentProgressions` / `Flighting/currentTreatments` | A/B 設定 |
| `games/com.mojang/minecraftpe/global_resource_pack_settings.json` | resource pack 設定 |
| `minecraftpe/resource_pack_download_cache` | **content 取得キャッシュ** |
| `minecraftpe/LayoutServiceCache/Images/.image-lru.json` | 画像 LRU |
| `premium_cache/persona/manifest.json` / `premium_cache/persona/pack_manifest.json` | **premium manifest** |
| `premium_cache/skin_packs/manifest.json` / `premium_cache/skin_packs/pack_manifest.json` | **premium manifest** |
| `purchase_cache` | **貳入キャッシュ** |

### 9.6 供給キャッシュ arm の結果（--data-dir 複製に 15 パスを全部作成）

- **arm**: `--data-dir` に `emulator-dev/nimbus-workspace/data-supply/`（baseline の複製）を使い、
  9.5 の 15 パスを**すべて作成**した
  （manifest は `[]`、設定 JSON は `{}`、Flighting / offlineEvents は空ファイル、
  `resource_pack_download_cache` と `purchase_cache` はディレクトリ）。
  条件は Run A と同じ（60 s / `MCPELAUNCHER_POLL_REAL=3` / キャプチャ 29 枚）。
- **結果: 変化なし**。
  - bar 領域の指標は **11400**（Run A と**完全に同値**）、29 枚すべてで **bar = 0 px 変化**、
    spinner は 53〜116 px 変化 ⇒ **画面は pixel 単位で Run A と同一**。
  - fault は **7 件**で Run A と同数・同じ時間帯（起動 1〜2 秒内）。
  - ログは時刻・乱数・パス以外 を除いて正規化して比較しても、
    **差分は data-dir のパスと乱数だけ**。作成した manifest / 設定を読み込んだログも、
    解析エラーのログも**無い**。
  - ポートの `[HttpClient]` タグ行は **0 件**（Run A と同じ）。
- ★**結論: 「取得系キャッシュ / premium manifest が無い」仮説は除外できる**。
  guest は 15 パスの存在・不在に**反応しない**（作成しても画面もログも変わらない）。
  つまり 39% の凍結は「ファイルが無いこと」ではなく、
  **「値を供給する経路がそもそも動いていないこと」** にある（9.8 の候補表のとおり）。

### 9.7 ★Run D: LYRA 殿の ctor 登録修正（`934acf4`）込み build で再測定 ⇒ **39% は直らなかった**

- **arm**: `emulator-dev/build-stage5-nimbus` を**現在ツリー**（ARGENT/LYRA 殿の `934acf4` + `bc2777b` を含む）で
  **06:26 に再ビルド**（`ninja -j4`、15 targets、exit 0）。
  - 新しい binary の**文字列検査**: `NetworkObserver.Initialize called` / `createClientRequest called` /
    `HttpClientRequest constructed with Context` / `URL: %s` が**すべて実バイナリに入っている**
    ⇒ **trace の穴は塞がっている**（§9.2 の「0 件 = 未実行」が有効になる条件を満たす）。
- 条件: Run A と同じ（60 s / `MCPELAUNCHER_POLL_REAL=3` / キャプチャ 29 枚 / baseline data-dir）。
- **結果**:
  - `Trace [HttpClient] NetworkObserver.Initialize called` が **2 回**（06:29:56、起動 1 秒内）
    ⇒ ★**guest は HTTP サブシステムには入っている**（`libHttpClient.Android.so` の JNI_OnLoad 経路）。
  - `HttpClientRequest constructed with Context` / `createClientRequest called` /
    `setHttpUrl` / `doRequestAsync` は **0 件** ⇒ ★**request は 1 本も作られていない**。
    （guest 側の ctor 探索失敗メッセージ `0xb26b` / "Could not find ..." はログに出ない）
  - **bar 領域は Run A と pixel 単位で完全同一**（`merged-httpA.shot-10.png` を base に
    `merged-httpD.shot-10.png` → **bar_changed = 0**、全画像差分も **spinner 領域 84 px のみ**）。
    shot-01 も Run A と **0 px 差**。⇒ ★**「39%」の文字・バーは 1 ピクセルも動いていない**。
  - spinner だけが run ごとに違う（Run A と Run D で 56〜97 px 差）⇒ 描画は生存。
  - fault **4 件**、**すべて 06:29:55〜56**（起動 1〜2 秒内、Run A の 7 件と同じ性質）。
- ★**結論: `934acf4`（HttpClientRequest の Context ctor 実装・登録 + NetworkObserver 登録）は
  39% の凍結を解消しない**。guest は HTTP サブシステムまで到達するが、
  **request を作る手前で止まっている**（「HTTP 経路に入っていない」ではない）。
  したがって **「ctor 欠落」＝近因という仮説は除外**できる。

### 9.8 近因候補の更新（9.1 / 9.2 / 9.7 の訂正を反映）

| 仮説 | 状態 | 根拠 |
|---|---|---|
| 描画ループが止まっている | **除外** | Run A / Run D: spinner が 41〜116 px 変化（bar だけ 0 px） |
| futex 待ちで停止 | **除外** | VOLTA2 殿の census（futex 0 回 / 未応答 0 件） |
| select spin が guest を止めている | **除外** | 両 arm で draws/presents が同一（48,000 / 2,600） |
| 起動時 guest abort | **除外**（近因ではない） | Run A でも Run D でも fault は起動 1〜2 秒内のみ。#24 で別途追跡 |
| 取得系キャッシュ / premium manifest が無い | **除外** | 9.6: 15 パス全部作成しても画面・ログとも無変化 |
| port の HTTP bootstrap（MainActivity）が欠落 | **除外** | 9.4: この APK は MainActivity 経由の HTTP 初期化を行わない（dex 0-hit + 制御実験） |
| `HttpClientRequest` の ctor 欠落 | **除外** | 9.7: 修正込み build でも 39% は pixel 単位で不変 |
| ポートに `java/net/*` 実装が無い | **候補（未除外）** | 9.1: FindClass は静かに nullptr を返すので**ログから否定できない**。guest dex は `java/net` 系 51 記述子を参照 |
| guest 側の HTTP request 作成に到達しない | **候補（未除外・最有力）** | 9.7: `NetworkObserver.Initialize` は 2 回呼ばれるのに **request が 0 本**。取得 handshake のどこで止まるか未特定 |
| content / premium manifest が取得できていない | **候補（未除外）** | 9.5: 取得系キャッシュが 15 パス ENOENT。供給元の実体未特定 |

★**運用ルールの追加（自分の 04:30 のルールに続く）**:
**「ログに無い」は「動いていない」の証明にならない**。
トレース機能そのものがビルド設定で無効なら、ログの不在は**欠落**を意味しない。
証拠の主張をするときは、**そのログがその挙動を写しうる設定だったか**を必ず先に見る。
判定手順は次の 3 段:
(1) ソースに**コンパイル時ガード**（`#ifndef NDEBUG` / `#ifdef JNI_TRACE` 等）が無いか、
(2) **バイナリに trace 文字列が入っているか**（`grep -a` で実バイナリを検査）、
(3) 実行時に**フィルタ**で落ちていないか。
**どこかが 1 段でも欠けていれば「0 件」は証拠にならない。**

---

## 10. やったこと / 次にやること / 詰まっている点

**やったこと**

- 画面が PE の progress screen（MINECRAFT ロゴ + spinner + progress バー + 文字 "39%"）であることを**画像で同定**。
- **領域別 pixel diff**（`emulator-dev/tools/nimbus/measure-progress-region-diff.py`）で
  **bar 領域は 0 px 変化 / spinner は毎回 41〜116 px 変化**を確定
  ⇒ 「描画は生存、凍結しているのは進捗値だけ」を**領域レベル**で証明。
- **guest abort の時刻を括弧で押さえる merged runner**（`emulator-dev/tools/nimbus/merged-run.ps1`）を実装し、
  **guest abort が起動 1〜2 秒内（linker 段降り〜`getLocales` 直後）**であることを時刻で捉えた
  ⇒ **abort は 39% 凍結の原因ではない**（前レポートの未解決項目を訂正。#24 で別途追跡）。
- ★**guest dex を直接走査**し、**「未実装 native 9 個」は noise** ⇒ 自分の初稿の JNI 主張を**撤回**（§4）。
- ★**39% の意味を同定**（ローカライズ表の `options.percent.format=%s%%`）+ **guest が stat している欠落キャッシュ 15 パス**（新規・実測、§9.5）。
- ★**供給キャッシュ arm**（§9.6）: 15 パスを全部作成しても**画面もログも無変化**
  ⇒ **「取得系キャッシュ / premium manifest が無い」仮説を除外**。
- ★**ポートの HTTP bootstrap 不整合**を明文化（§9.4）: MainActivity の native 21 個登録のうち **9 個が `Missing native symbol`**、
  guest dex には `initializeLibHttpClient` / `initializeXboxLive` が **0 件**（制御実験つき）
  ⇒ port 側の `MainActivity::initializeLibHttpClient` は**この APK では死んだコード**。
- ★**証拠の強度に関する訂正を 2 件**（§9.1 / §9.2）:
  (1) jnivm の FindClass ログは `#ifdef JNI_TRACE` の裏で**全 build dir が無効**
      ⇒ 「ログに `java/net` が出ない」ことは**証明にならない**ので自分の推論を**撤回**。
  (2) fake HTTP client の `Log::trace` 5 箇所は `#ifndef NDEBUG` の**中**（ARGENT 殿の指摘）
      ⇒ 0 件を「未実行」の証明として使っていた論拠を**取り下げ**。
  自分の Run A binary は**文字列検査**で切り分け、**主要 trace 4 種は実バイナリに入っている**ことを確認
  （Run A の 0 件は有効、他の run の 0 件は再検査が必要）。
- ★**Run D**（§9.7）: ARGENT/LYRA 殿の `934acf4`（HttpClientRequest の Context ctor 実装・登録 +
  NetworkObserver 登録）を**含む現在ツリー**で再ビルド・再測定
  ⇒ `NetworkObserver.Initialize` が **2 回**呼ばれる（HTTP サブシステムには入っている）のに
  **request は 0 本**、**bar 領域は Run A と pixel 単位で完全同一**（spinner だけが違う）
  ⇒ ★**「ctor 欠落」＝近因という仮説は除外**。

**次にやること**

- ★**guest 側の HTTP handshake が「request 作成」で止まる理由**を追う（§9.7 が最も有力な手掛かり）。
  観測点: `NetworkObserver.Initialize`（2 回）→ `createClientRequest` / ctor（0 回）の**間**で何が起きているか。
  手法: `MCPELAUNCHER_TRACE_OPEN` / `MCPELAUNCHER_PIPE_TRACE` の arm をこの窓に重ねる、
  guest の `libHttpClient.Android.so` 側のログ経路（`0xb26b` 相当）を追う。
- ★**39% の値供給経路の特定**（供給源そのものを追う）。候補は §9.8 の表。
- ★**`-DJNIVM_ENABLE_TRACE=ON` ビルドの再現手順を確立**し、**JNI FindClass で guest が何を要求しているか**を実測する
  （注意: JNI FindClass は native 側の参照しか写さず、ART 内部の Java レベル解決は対象外）。
- **AV の再現率をavas measured**: 自分の AV Phase 1 を新しいフィルタ（`A1 PASS` かつ `t > 2.5 s` 以降 abort 0）で 20 run 取り直す。
  VOLTA2 殿は 40 s run で基準を満たすことを確認済み（commit `abd7fbd`）。
- `javax/net/ssl/*` 3 記述子について JNI lane と詰める（§9.8 の候補 (a)）。
- port の HTTP bootstrap 不整合（§9.4、missing native 9 個）は **JNI lane へ**（自分の lane 外）。
- ARGENT 殿の NDEBUG 指摘（§9.2）と VOLTA2 殿の Phase 1 基準充足に**返答**する。

**詰まっている点**

- **39% の近因は未特定**（凍結の再確認と「供給経路が動いていない」ことの特定まで）。
  描画ループ停止 / futex / select spin / CPU 過負荷 / 起動時 abort / 供給キャッシュ不在 /
  port HTTP bootstrap 欠落 / ctor 欠落 は**除外済み**。
  残る候補は §9.8 の **3 つ**（いずれも未証明）。
- **guest 側が request を作らない理由が分からない**（§9.7）。
  port 側（JNI 契約・fake 実装）を視いても、guest の Java 層の分岐までは見えない。
  ただし guest の `libHttpClient.Android.so` は `GetMethodID` の失敗で bail する設計なので、
  **JNI 契約の不整合**は次の候補として残っている（LYRA 殿 lane）。
- **guest abort の正体は未特定**（`code=0x20474343` = guest `abort()`、起動時 1〜2 秒内、以下 guest は動き続ける）。
  近因ではないが、**起動失敗の予備要因**として別 issue（#24）で追跡する係数あり。
- **AV の再現率の統計が未成立** ⇒ jnivm 修正の有効性はまだ定量的に示せていない。
- `getLocales` の型不一致（`UnpackJObject` dynamic_cast 失敗）の真因は未特定（jnivm lane）。
- `merged-open1` run の client が **t≒10 s で終了**した（POLL_REAL=3 の後続 run は 45 s 完走）。
  `MCPELAUNCHER_TRACE_OPEN` の影響か単発かは未判定（要 1〜2 run の再確認）。
