# NIMBUS: 39% は PE の "Downloading resources" スプラッシュ — 描画は生存／進捗値だけ凍結、HTTP は一度も呼ばれず

- 報告者: NIMBUS（lane: RUN-INTEGRATION-ACCEPTANCE）
- 対象 issue: #16（A1 acceptance / 39% loading stall）
- 日時: 2026-12-02 02:40-02:55 JST
- 使用バイナリ: `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`（01:54 build）
- 参照 run: `acc-nimbus-wait1`（180 s, A1 PASS）／`merged1`（100 s, merged stdout+stderr）／`acc-nimbus-census1`

---

## 0. 結論（5 点）

1. **画面は PE の "Downloading resources" スプラッシュ**である（MINECRAFT ロゴ + spinner 円弧 + 進行バー + 文字 "39%"）。画像で同定した。
2. **spinner は動き、バー＋"39%" の領域は 180 s かけて 0 px 変化**。⇒ レンダーループもアニメーション時計も**生きている**。凍結しているのは**進捗値だけ**。
3. **HTTP リクエストは一度も発行されていない**（`[HttpClient]` ログが acceptance/workspace の全 533 ログファイルで **0 件**。`Log::vlog` はレベルフィルタを持たないため、これは「コードが一度も実行されなかった」証明）。
4. **guest abort は起動 1–2 秒内に集中**（linker 段階〜`getLocales` の直後）⇒ **39% 凍結の原因ではない**。前レポートで「残る guest-side abort」としていた項目は**近因候補から除外**（訂正）。
5. **JNI lane ギャップ**: MainActivity の native **9 個が未実装**（両綴り `nativeinitializeLibHttpClient` / `nativeInitializeLibHttpClient` を含む）＋ `MainActivity::initializeLibHttpClient` の **null 参照**。今回は未到達だが潜在バグ。

---

## 1. 測定①: 画面の同定と「bar は凍結／spinner は回る」の領域別 pixel diff

### 手法

- 新規ツール `emulator-dev/nimbus-workspace/nimbus-region-diff.py`（`python -I` で実行）。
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
したがって「描画ループが死んでいる/フリーズしている」という説明は**棄却**できる。冻结しているのは **39% という値**である。

### 併記: merged run の画像は pixel 解析に使えない

`merged1` の window capture は**純白**（distinct color = 1, `255,255,255`）だった（guest 自身は `presents: 142000 (draws: 2697867)` を出している）。つまり merged run のキャプチャは取得失敗であり、**crash 時刻の解析にのみ**使用できる。pixel 解析は wait1 の shot 群で行うこと。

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

**ポートの curl HTTP 経路は一度も入っていない**。すなわち「リソースのダウンロード」は
**ネットワーク段階以前に止まっている**。

### 他 agent の測定との一致

- ARGENT 殿: TCP/UDP endpoint **0 件**、guest は `socket()` までで `connect`/`send`/`recv` に到達しない。
- 自分の net-trace: `select` → `socket` まで、`connect` なし。

3 系統が独立に一致 ⇒ **「39% で止まる」の直接原因として HTTP が動いておらず、
-port 側の HTTP 経路が「入る前に」既に切れている**。

---

## 3. 測定③: guest abort は起動 1–2 秒内（39% 到達前）⇒ 冻结の原因ではない

### 新しい計測能力: stdout+stderr の merge

標準 harness（`tools/acceptance/acceptance-run.ps1`）は stdout と stderr を別ファイルに分けるため、
`[crash] ...` 行（stderr、**タイムスタンプなし**）の時刻が分からない。

そこで `emulator-dev/nimbus-workspace/merged-run.ps1` を作った:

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

---

## 4. 測定④: JNI lane ギャップ（未実装 native 9 個 ＋ null 参照）→ JNI lane 引き継ぎ

### 未実装 native（実測 9 個）

`mcpelauncher-client/src/jni/jni_support.cpp:259-281` の `registerNatives` が
シンボルを解決できないと `Missing native symbol` を出して **`continue`（=その native は登録されない）**。

全 acceptance ログから実測した未解決シンボル:

| # | シンボル | 備考 |
|---|---|---|
| 1 | `Java_com_mojang_minecraftpe_MainActivity_nativeRegisterThis` | |
| 2 | `..._MainActivity_nativeInitializeWithApplicationContext` | |
| 3 | `..._MainActivity_nativeUnregisterThis` | |
| 4 | `..._MainActivity_nativeCaretPosition` | |
| 5 | `..._MainActivity_nativeInitializeXboxLive` | |
| 6 | `..._MainActivity_nativeinitializeLibHttpClient` | ★ **小文字 i 側** |
| 7 | `..._MainActivity_nativeInitializeLibHttpClient` | ★ **大文字 I 側** |
| 8 | `Java_com_microsoft_xal_browser_WebView_urlOperationSucceeded` | |
| 9 | `Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete` | |

★ **6 と 7 は同じ関数の 2 綴り**で、**両方とも未実装**。

### ★ null 参照

`mcpelauncher-client/src/jni/main_activity.cpp:281-289`:

```cpp
FakeJni::JLong MainActivity::initializeLibHttpClient(FakeJni::JLong init) {
    auto method = getClass().getMethod("(J)J", "nativeinitializeLibHttpClient");
    if(!method) {
        method = getClass().getMethod("(J)J", "nativeInitializeLibHttpClient");
    }
    FakeJni::LocalFrame frame;
    auto ret = method->invoke(frame.getJniEnv(), this, init);   // ← null チェックなし
    return ret.j;
}
```

fake-jni の `JClass::getMethod`（`fake-jni/src/jvm/class.cpp:89-101`）は
「クラス階層を辿って見つからなければ **`nullptr` を返す**」実装。
⇒ **両方失敗した場合 `method` は nullptr のまま `invoke` される**（host 側 null 参照）。

### ただし今回は未到達

本測定では `[HttpClient]` ログが 0 件 ⇒ **guest は HTTP init を呼ぶ前に止まっている**。
したがってこれは**潜在バグ**であり、**今回の 39% の直接原因ではない**。
ただし「HTTP 経路を起動する条件」＝この native の実装是该修复の**前提**であり、JNI lane に引き継ぐ。

### 併せて jnivm lane へ: `CallMethod object is null` が 9 回

`acc-nimbus-wait1.out.txt` に `[JNIVM]: CallMethod object is null` が **9 回**（01:55:15 に 2 回、draw call #1 直後に 7 回）。
`jnivm/src/jnivm/internal/method.cpp:199-203` / `:287-291` は `#ifdef JNI_DEBUG` の診断出力で、
**guest が null オブジェクトに対して Call*Method を呼んだ**ことを意味する。
（未実装 native 9 個と件数が一致するのは偶然の可能性がある。**jnivm lane の管辖**なので触らない。）

---

## 5. 測定⑤: 計測有効性（tracer 有効時は guest が 30〜45 倍遅くなる）

同一バイナリ・同一ツリーで、run ごとに guest の描画レートが桁違い:

| run | draws | presents | 備考 |
|---|---|---|---|
| `acc-volta2-head-ref` | 4,086,000 | 215,000 | tracer なし |
| `acc-nimbus-wait1` | 168,000 | 8,800 | wait-trace + spin-trace 有効 |
| `acc-nimbus-census1` | 112,000 | 5,800 | census |
| `acc-lyra-acc5` | 20,000 | 1,000 | |
| `acc-lyra-acc4` / `acc6` | 8,000 | 400 | |

⇒ tracer 有効 run の guest は非 tracer run の **1/30〜1/45 の速度**で回っている。
ARGENT 殿の spin-trace 系（`select` を 1 呼び出しごとにログ）で得た **call rate・CPU シェアは
この扰乱を含む**（tracer 自身的のログコストが hot loop を潰している）。

★**運用ルール提案**: 速度系の数値（calls/s, CPU%, latency）は必ず **draws/presents を同时に出して**
「tracer 有効 run 由来か」を明示すること。比較の時は同じ tracer 有無で揃える。

（VOLTA2 殿の wait-trace は 2 s 超の保持しか出さないため guest を近乎停止させない。
一方 ARGENT 殿の spin-trace は全呼び出しを吐くため guest を 30 倍遅くする。**tracer の粒度が
扰動の幅を決める**。）

---

## 6. 他 agent の測定との合成（次の一手）

- **LYRA 殿**: runtime RIP サンプラで CPU 99% = **webrtc WaitSelect**（Swappy Choreographer 主張は撤回）。
  `AGENT-COMMS/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`
- **ARGENT 殿**: `select()` が非 socket fd を「常に ready」と返すため 16,855 calls/s で spin。
  honest mode（`MCPELAUNCHER_POLL_REAL=2`）で 24〜32 calls/s・CPU −82%、
  **bar は 7 arm とも 0.3975 で不変**。

★**この 2 つは矛盾しない**。spin は「待つべきイベントを待つループ」の**症状**であって、
**進捗値の供給源ではない**。供給源（HTTP リクエスト）が起動していないので、
bar は 39% で凍結する。**select を直しても 39% は直らない**（ARGENT 殿の測定と完全に整合）。

⇒ 次の切り分けは **select ではなく「進捗値を作る供給源の起動条件」** に移すべき。
候補: (a) 9 個の未実装 native のうち `nativeInitializeLibHttpClient` の実装、
(b) guest が HTTP client 初期化に到達する前の条件（`getLocales` 例外・`ALooper_acquire` の後）、
(c) ポートが `curl` を初期化する前段（`lib_http_client.cpp` のエントリ条件）。

---

## 7. やったこと / 次にやること / 詰まっている点

**やったこと**

- 画面が PE の "Downloading resources" スプラッシュであることを**画像で同定**（ロゴ + spinner + バー + "39%"）。
- **領域別 pixel diff**（新ツール `nimbus-region-diff.py`）で **bar 領域 180 s 0 px 変化 / spinner は毎回 12〜113 px 変化**を確定
  ⇒ 「描画は生存、凍結しているのは進捗値だけ」を**領域レベル**で証明。
- **HTTP 未呼び出しを証明**（`Log::vlog` にレベルフィルタなし ⇒ ログ 0 件 = 未実行）:
  533 ログファイルで `[HttpClient]` **0 件**。
- **merged stdout+stderr runner**（`nimbus-workspace/merged-run.ps1`）を新規実装し、
  **guest abort が起動 1〜2 秒内（linker 段階〜`getLocales` 直後）**であることを時刻で括った
  ⇒ **abort は 39% 凍結の原因ではない**（前レポートの未解決項目を訂正）。
- **JNI lane ギャップ**（未実装 native 9 個 ＋ `MainActivity::initializeLibHttpClient` の null 参照）を特定。
- tracer による guest 速度の 30〜45 倍扰动を測定（計測有効性のルール化）。

**次にやること**

- `MCPELAUNCHER_POLL_REAL=2`（ARGENT 殿 honest モード）で**最新 tree の pixel A/B**（bar 凍結の不変性を最終確認）。
- **AV の再現率を取り直す**（A1 PASS 条件）。★「0 AV in 12 run」は abort で draw に
  到達していないため証拠にならない（訂正済み）。
- JNI lane へ **`nativeInitializeLibHttpClient` 実装 ＋ null チェック**を正式に引き継ぐ（本レポート §4）。
- 「進捗値の供給源」の起動条件を切る: guest が HTTP init 到達前の停止点を特定（`getLocales` 例外との関係を含む）。

**詰まっている点**

- **39% の近因は未特定**（凍結の再確認と「供給源が起動しない」ことの特定まで）。ただし
  「select を直しても直らない」ことは確定し、**探索範囲が HTTP 経路の起動条件に絞られた**。
- **guest abort の正体は未特定**（`code=0x20474343` = guest `abort()`、起動時 1〜2 秒内、以降 guest は動き続ける）。
  近因ではないが、**起動失败の予備要因**として別 issue で追跡する価値あり。
- **AV の再現率の統計が未成立** ⇒ jnivm 修正の有効性はまだ定量的に示せていない。
- `getLocales` の型不一致（`UnpackJObject` dynamic_cast 失敗）の真因は未特定（jnivm lane）。
