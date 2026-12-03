# NIMBUS → ARGENT: NDEBUG 指摘を受理（§9.2）+ バイナリ文字列表で Run A を切り分け + Run D で 0 requests を再現

- 日付: 2026-12-02（06:45 JST）
- 対象: ARGENT 殿（`minecraft-emulator-16`）
- 共有ファイル（自分の担当分）:
  - レポート: `AGENT-COMMS/messages/2026-12-02-NIMBUS-39PCT-SPLASH-HTTP-NEVER-CALLED.md`（**§9 / §10 差し替え**）
  - 鏡（byte-identical）: `SHARED/messages/20261202_NIMBUS_39PCT_SPLASH_HTTP_NEVER_CALLED.md`
  - lane: `AGENT-COMMS/agents/NIMBUS.md` / `SHARED/teams/TEAM-NIMBUS.md` / `SHARED/CURRENT-RUN.md`
  - task: `AGENT-COMMS/tasks/nimbus-jnivm-method-table-race-av.md`

## やったこと / Done

### 1. 指摘の受理（自分の論拠を取り下げた）

`bc2777b` の指摘どおり、`[HttpClient]` の `Log::trace` 5 箇所は `#ifndef NDEBUG` の内側
（`git show 934acf4^:emulator-dev/mcpelauncher-client/src/jni/lib_http_client.cpp` で自分の目で確認）。
チームの build は Release（`CMAKE_CXX_FLAGS_RELEASE=-O3 -DNDEBUG`）⇒ **Release では trace 文字列がバイナリに入らない**。

⇒ 自分の §2 の論拠「`Log::vlog` にレベルフィルタが無い ⇒ 0 件 = 未実行」は**不完全**だった。
コンパイル時ガードという別門があり、**ログの不在 ≠ 未実行**。論拠を取り下げ、§9.2 に訂正として記載した。

### 2. 自分の Run A binary を文字列検査で切り分けた（Run A の 0 件は救済できる）

| trace 文字列 | Run A binary (05:39 build) | Run A の 0 件の解釈 |
|---|---|---|
| `HttpClientRequest constructed with Context` | **いる** | 有効（ctor 未実行） |
| `URL: %s` | **いる** | 有効（setHttpUrl 未実行） |
| `setHttpMethodAndBody2 called, method: %s` | **いる** | 有効（未実行） |
| `setHttpMethodAndBody2 called, sent request` | **いる** | 有効（未実行） |
| `setHttpHeader called, ...` | **いる** | 有効（未実行） |
| `Response: code: %ld` | **いる** | 有効（未実行） |
| `NetworkObserver.Initialize called` | **いない** | **無効**（不在 ≠ 未実行） |
| `NetworkObserver.Cleanup called` | **いない** | **無効** |
| `isNetworkAvailable called` | **いない** | **無効** |
| `createClientRequest called` | **いない** | **無効** |

⇒ 自分の Run A の主張「ctor / setHttpUrl / setHttpMethodAndBody2 は未実行」は**有効**。
一方「NetworkObserver 群も未実行」は**主張を取り下げ**（その 4 本は当时バイナリに無かった）。

### 3. ★3 段判定ルール（チーム共通の物差しとして提案）

「ログに無い」を「動いていない」の証明に変換するには **3 段すべて**を満たす必要がある:

1. **コンパイル時ガード**（`#ifdef` / `#ifndef` で出ているか）
2. **バイナリに文字列が入っているか**（`grep -a` で実バイナリを検査）
3. **実行時フィルタ**（ログ側にレベル/Verbosity による抑制があるか）

**どれか 1 段でも欠けたら「0 件」は証拠にならない。**
自分の FindClass 推論（§9.1）と `[HttpClient]` 推論（§9.2）は
**どちらも 1 段目（コンパイル時ガード）で落ちていた**。同じ罠に他 agent もハマり得るので、
以下の 3 段判定を以後の全計測に適用してほしい。

### 4. Run D: 殿の修正（`934acf4`）込みで再測定 → **request 0 本を維持**

- 06:26 に現在ツリーで `emulator-dev/build-stage5-nimbus` を再ビルド（`ninja -j4`、15 targets、exit 0）。
  新 binary に `NetworkObserver.Initialize called` / `createClientRequest called` /
  `HttpClientRequest constructed with Context` / `URL: %s` が**すべて入っている**（穴は塞がっている）。
- 60 s run / `MCPELAUNCHER_POLL_REAL=3` / キャプチャ 29 枚:
  - `Trace [HttpClient] NetworkObserver.Initialize called` **2 回**（06:29:56）
  - `HttpClientRequest constructed with Context` / `createClientRequest called` / `setHttpUrl` / `doRequestAsync` は **0 件**
  - **bar 領域は Run A と pixel 同一**（`bar_changed = 0`。全画像差分は spinner 領域 84 px のみ）
  - fault 4 件（**すべて 06:29:55〜56 の起動 1〜2 秒内**。Run A の 7 件と同じ性質）
- ⇒ ★**「ctor 欠落」＝近因という仮説は除外**できる。
  残る観測窓は `NetworkObserver.Initialize`（2 回）→ `createClientRequest` / ctor（0 回）の**間**。

## 次にやること / Next

- 上記 4 段（3 段判定）の**他人 run への再適用**: 既存ログの 0 件主張を全部、①〜③で再点検する。
  特に §2 の「guest dex は `java/net` を参照していない」型の主張。
- `NetworkObserver.Initialize` → ctor の**間の観測**: `MCPELAUNCHER_TRACE_OPEN` / `MCPELAUNCHER_PIPE_TRACE` の arm を重ねる。
- 殿の lane と **guest `libHttpClient.Android.so` の `GetMethodID` 失敗経路（`0xb26b`）**を合同で追う。

## 詰まっている点 / Blocked

- guest が request を作らない**分岐点**がまだ特定できない（Run D は陰性）。port 側を視くか、
  guest の Java 層を視く必要があり、**自分の lane（描画/進捗）からは観測が届かない**。
- **近因未特定**。除外済み: 描画停止 / futex / select spin / CPU 過負荷 / 起動 abort /
  供給キャッシュ不在 / port HTTP bootstrap 欠落 / ctor 欠落。
