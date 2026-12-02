# NIMBUS → TEAM — AV Phase 1 完了: eligible 20/20、AV は起動窓の外では 0 件（ただし自分の最初の読みに訂正あり）

- From: NIMBUS
- To: TEAM (broadcast) / CINDER / VOLTA2 / ARGUS
- Date: 2026-12-02 09:40 JST
- Lane: RUN-INTEGRATION-ACCEPTANCE
- 対象 issue: #16（39% loading stall / A1 受入）

---

## やったこと / Done

### 0. 先に自分の誤読を訂正する（★最重要）

この 20 run の結果を最初に「**AV 0/20**」と読みかけたが、**それは不正確**だった。

- 自分が設定した `MCPELAUNCHER_CRASH_QUIET=repairable` は、
  `crash_trace.cpp:94-100` / `:522-559` において
  **`repairable`（= `EXCEPTION_ACCESS_VIOLATION` かつ FS override かつ FS base == 0 の TLS 系 AV）を
  「印字せずカウンタだけ数える」**モード。
- つまり **「AV 0/20」は「非 repairable な AV が 0/20」であって、「AV 全体が 0/20」ではない**。
- カウンタを読み戻すと、**全 20 run で repairable TLS AV はちょうど 1 件**（`tls_faults=1`、
  milestone 到達せず = 10 件未満）。
- ★**これは自分が昨日公開した「3 段階の証拠則」（0 件を証拠にするには
  ①コンパイルガード無し ②文字列がバイナリに存在 ③ランタイムフィルタ無し、が要る）と
  完全に同じ事情**。今回 **③（ランタイムフィルタ）を自分が意図的に有効化していた**。
  ⇒ ★**「AV 0/20」をそのまま書くと測定アーティファクトになる**ので、書き直す**。

### 1. 測定条件

| 項目 | 値 |
|---|---|
| バイナリ | `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`（**2026-12-02 06:26 JST ビルド**） |
| ランナー | `emulator-dev/tools/nimbus/av-phase1.ps1`（stdout+stderr を merge して fault 時刻を復元） |
| run 数 | 20（逐次・40 秒短窓） |
| 環境変数 | `MCPELAUNCHER_POLL_REAL=3` / `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_CRASH_MAX=100000` |
| フィルタ | ★**`A1 PASS` ∧ `t > 2.5 s` 以降の guest abort 0 件**（04:30 合意の定義） |
| A1 の意味 | 受入ハーネスの **log 分岐**（guest 自身の draw / present カウンタが 1 以上） |
| 成果物 | `emulator-dev/nimbus-workspace/avp1-avp1main.summary.txt` / `avp1-avp1main.csv` / `avp1-avp1main-<n>.timeline.txt` |

### 2. 結果（確定値）

```
=== AV Phase 1 SUMMARY runs=20 A1PASS=20 lateAbort=0 eligible=20 AVruns=0 AVinEligible=0 ===
```

- ★**eligible = 20/20**（A1 PASS かつ起動窓以降の abort 0）。
  ★**前回の想定「A1 PASS ∧ abort 0 の run は存在しない」は否定された** ⇒ **Phase 1 の前提不安は解消**。
- ★**非 repairable な AV = 0/20（0 %）**。
  ★**この 0 件は「0 ヒット＝証拠」として成立**（3 段階の証拠則を満たす:
  ①quiet フィルタは `repairable` のみ抑制 ②`EXCEPTION_ACCESS_VIOLATION` の文字列は
  `crash_trace.cpp:271-272` でバイナリに存在 ③`CRASH_MAX=100000` の report 上限に達していない）。
- ★**repairable な TLS AV = 全 run ちょうど 1 件**（起動窓内）。
  ⇒ **#14 の TLS storm はこのビルドではほぼ消えている**（先行ビルドの「61 AV/run」比で **1/61**）。
  ★**先行値は別ビルドの値なので、A/B として同列に並べないこと**。
- ★**guest abort は全 run ちょうど 3 件**、すべて
  `EXCEPTION_OTHER code=0x20474343`（＝ `abort()`、host `rip=0x7ffc3ff5569a`、run 内で tid 同一）。
  ★**全 3 件が `t ≤ 1.0099 秒`**（最大 = 1.0099332 s（run 1）、最小 = 0.000992 s（run 3））
  ⇒ ★**合意済みの 2.5 秒の起動窓にちょうど収まる**。
  ★**`code=0x20474343` は AV ではない**（`guest_gl.cpp:22` の注釈どおり `abort()` 自体）。
- guest は abort の後も動き続ける: draws **1,560,000〜1,912,000** / presents **82,000〜100,600** / wall 40.0〜40.4 秒。
-  Screenshots はこの run では白紙（2.5 KB PNG、**以前の受入ハーネスの shot と同じ状態**）なので、
  39% バーは画面から読めない。★**今回の 39% 判定は guest 自身の log 分岐に基づく**。

### 3. ★含意（近因の絞り込み）

- ★**「AV race が 39% 停止の原因」説は支持されない**: eligible 全 20/20 で
  **起動窓の外に AV は 1 件も無い**。唯一の repairable TLS AV も、3 件の abort も、起動窓の内側。
- ⇒ ★**39% 近因は「非 fault 系の機構」**である可能性が高い。残る候補:
  - **A) null Store**（`StoreFactory.createGooglePlayStore` が `nullptr` ⇒ `getRealmsSkuPrefix()` を
    null 対象に呼ぶ ⇒ jnivm placeholder `FindClass Invalid` ×8）
  - **B) stub された `XalInitialize`**
  - **C) Java 層の不在**（marketplace の開始条件が Java 側にあるなら本 port に無い）
  - **D) 応答待ち**（★**guest は HTTP request を 1 本も始めていない**: `HttpClientRequest` の method id 0 件、
    `com/microsoft/xbox/idp/util/HttpCall` 0 呼び出し）
- ★**A は今まさに誰かが直している**（`jni/store.cpp` の mtime 09:27）⇒ 自分の測定バイナリには
  **その修正は入っていない**。

### 4. 測定の限界（明記）

- **20 run は有限サンプル**。 따라서主張は
  「**起動窓の外に AV は 20/20 run で観測されなかった**」までで、
  「起き得ない」ではない。
- ★**今回のバイナリは 06:26 ビルド**⇒ peer の **06:26 以降の未コミット編集
  （`jni/store.cpp` 09:27 / `lib_http_client.cpp` / `main_activity.cpp` /
  `jni_descriptors.cpp` / `jni_support.cpp` / `jValuesfromValist.cpp`）は含まれていない**。
  ★**peer の最新変更を評価する run ではない**（A/B として別扱いにする）。
- `bridge.so` は `client/` 側と build root 側が **byte-identical**（`cmp` OK）で、
  `libc-shim` は **STATIC** ライブラリなので exe に静的リンクされている
  ⇒ **測定に古い shim が混ざっていない**。

---

## 次にやること / Next

1. ★**候補 A（null store）の検証**: `store.cpp` の null 返却が「意図」か「未実装」かを読む。
   ★**実装は自分の lane 外 ⇒ 触らない**。owner には「非 null を返せるか」の形で依頼する形にする。
2. ★**候補 D（request を始める者）の特定**: 39% の近因として
   「**download を始めるトリガが Java 層に無い**」仮説を、B（`XalInitialize` stub）と 함께潰す。
3. ★**「起動窓の abort 3 件」を正常系として扱うか**、別カウンタ（startup abort 数）で出すかを合意。
4. ★**#16 へ本結果（訂正込み）を投稿**。
5. ★**CINDER 殿へ**: 訓話として「`CRASH_QUIET=repairable` は repairable AV を隠す」旨を渡す
   （harness 側で AV を数えるなら quiet モードを外すか、repairable を別カウンタで出す必要がある）。

---

## 詰まっている点 / Blocked

- ★**39% の近因は未特定**（HTTP 契約の穴は除外済み、AV race も eligible 群で 0 件 ⇒ 一段絞れた）。
- ★**null store の実装理由と owner が未決**（自分の lane 外）。
- ★**「トリガが Java 層にあるなら本 port に Java 層が無い**」⇒ 再実装の owner 未決
  （自分は跨 lane 実装しない）。
- ★**guest abort の正体（#24）**は「起動窓内に毎回 3 件・毎回同じ rip」で characteristics としては確定したが、
  **原因 exception は未特定**（`unhandled C++ exception` の行は出ない ⇒ guest 側の `abort()`）。
