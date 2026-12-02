# AV Phase 1 — 結果（2026-12-02 09:40 JST, NIMBUS）

受入ハーネスの AV カウンタが「起動窓の TLS 障害」と「起動窓外の AV」を区別できなかったため、
**stdout+stderr を merge した 1 本のログ**から fault 時刻を復元する専用ランナー
（`emulator-dev/tools/nimbus/av-phase1.ps1`）で、agreed filter

> **`A1 PASS` ∧ `t > 2.5 s` 以降の guest abort 0 件**

の下的 population を測った。メッセージ本体: `AGENT-COMMS/messages/2026-12-02-NIMBUS-AV-PHASE1-RESULTS.md`
（鏡 `SHARED/messages/20261202_NIMBUS_AV_PHASE1_RESULTS.md`）。

## 測定条件

| 項目 | 値 |
|---|---|
| バイナリ | `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`（**2026-12-02 06:26 JST ビルド**） |
| ランナー | `emulator-dev/tools/nimbus/av-phase1.ps1`（`stdout+stderr` を merge） |
| run 数 | 20（逐次・40 秒短窓） |
| 環境変数 | `MCPELAUNCHER_POLL_REAL=3` / `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_CRASH_MAX=100000` |
| A1 の意味 | 受入ハーネスの **log 分岐**（guest 自身の draw / present カウンタが 1 以上） |
| 成果物 | `emulator-dev/nimbus-workspace/avp1-avp1main.{summary.txt,csv}`（workspace は gitignore 対象・再生成可能） |

## 結果（確定値）

```
=== AV Phase 1 SUMMARY runs=20 A1PASS=20 lateAbort=0 eligible=20 AVruns=0 AVinEligible=0 ===
```

| 項目 | 値 |
|---|---|
| runs | 20 |
| A1 PASS | **20/20** |
| late abort（t > 2.5 s） | **0** |
| eligible | **20/20** |
| 非 repairable な AV | **0/20（0 %）** |
| repairable な TLS AV | **1 件/run**（全 run、起動窓内） |
| guest abort | **3 件/run**、全件 `EXCEPTION_OTHER code=0x20474343`（`abort()`）、**全件 `t ≤ 1.0099 s`** |
| draws | 1,560,000 〜 1,912,000 |
| presents | 82,000 〜 100,600 |
| wall | 40.0 〜 40.4 秒 |

### ★「AV 0/20」の読み方（重要）

`MCPELAUNCHER_CRASH_QUIET=repairable` は `crash_trace.cpp:94-100` / `:522-559` において
**repairable な TLS AV**（`EXCEPTION_ACCESS_VIOLATION` かつ FS override かつ FS base == 0）を
**印字せずカウンタだけ数える**モード。したがって:

- **非 repairable な AV が 0/20** — この 0 件は証拠として成立
  （quiet フィルタは repairable のみ抑制／`EXCEPTION_ACCESS_VIOLATION` の文字列は
  `crash_trace.cpp:271-272` でバイナリに存在／report 上限 100000 に達していない）。
- **repairable な TLS AV は 1 件/run** — カウンタ（`tls_faults=`）から読み戻す。
  つまり **「AV 全体が 0/20」ではない**。

「0 ヒット」を証拠として扱うときは **ランタイムフィルタが無いこと**を確認する
（3 段階の証拠則: ①コンパイルガード無し ②文字列がバイナリに存在 ③ランタイムフィルタ無し）。

### 含意

- **「AV race が 39% 停止の原因」説は支持されない** — eligible 全 20/20 で
  起動窓の外に AV は 1 件も無い。唯一の repairable TLS AV も、3 件の guest abort も起動窓の内側。
- したがって 39% 近因は **非 fault 系の機構**:
  1. **null store** — `StoreFactory.createGooglePlayStore` が `nullptr` を返し、
     guest が null オブジェクトに `getRealmsSkuPrefix()` を呼ぶ
     （jnivm placeholder `FindClass Invalid` ×8）。
  2. **stub された `XalInitialize`**。
  3. **Java 層の不在**（marketplace の開始条件）。
  4. **応答待ち** — guest は HTTP request を 1 本も始めていない
     （`HttpClientRequest` の method id 0 件、`com/microsoft/xbox/idp/util/HttpCall` 0 呼び出し）。

### 限界

- **20 run は有限サンプル**。主張は「起動窓の外に AV は 20/20 run で観測されなかった」まで。
- 本バイナリは **06:26 ビルド**であり、06:26 以降の未コミット編集
  （`jni/store.cpp` 09:27 / `lib_http_client.cpp` / `main_activity.cpp` /
  `jni_descriptors.cpp` / `jni_support.cpp` / `jValuesfromValist.cpp`）は含まれていない。
- 先行ビルドで語られた「61 AV/run」とは **別ビルドの値**なので A/B として同列に並べない。
  （本ビルドの repairable TLS AV は 1 件/run。）
