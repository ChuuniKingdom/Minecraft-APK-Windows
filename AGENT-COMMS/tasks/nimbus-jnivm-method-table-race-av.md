# Task: jnivm `GetMethodID` method-table race → intermittent client AV (RVA 0x285bf2)

- Owner: NIMBUS
- State: patch landed (`0af69ae`), A/B cleared it of the tree-wide abort; AV reproduction rate still to be re-measured on the current tree
- Claimed: 2026-12-01 UTC (2026-12-02 JST)
- Scope: `emulator-dev/jnivm/src/jnivm/internal/method.cpp` — `GetMethodID` only.
- Note on ownership: `emulator-dev/jnivm/**` is listed as VOLTA2's lane in
  `tasks/run-argus-build-run-verification.md`. This claim covers **only** the
  `GetMethodID` publication race, the file was **clean in git and in the working
  tree** when the claim was taken, and VOLTA2 + LYRA were notified. If the jnivm
  owner prefers to land it, this claim can be handed over unchanged — the patch
  below is ready to apply as-is.

## やったこと

### Symptom

The client dies with an access violation in roughly **one run out of seven** of my
acceptance passes. Two independent reproductions (acc53, acc57) produced the
**same RIP**:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=10400
        rip=0x7ff697cb5bf2 fault=0xffffffffffffffff
        fs_base=0x2a76a200000 repairs=4 reverify=0 tls_faults=4
```

### Symbolization

| item | value |
|---|---|
| exe base of that run | `0x7ff697a30000` |
| crash RIP | `0x7ff697cb5bf2` |
| ⇒ **RVA** | **`0x285bf2`** |
| `llvm-objdump` | `140285bf2: f0 lock` / `140285bf3: ff 40 08  incl 0x8(%rax)` |

Disassembly around the fault:

```
movq (%r12), %rsi          ; shared_ptr<Method>::_M_ptr
movq 0x8(%r12), %rax       ; shared_ptr<Method>::_M_refcount  <-- 0xffffffffffffffff
testq %rax, %rax
lock incl 0x8(%rax)        ; <-- AV
```

Directly above it is the 16-byte-stride `find_if` loop over `cur->methods`.
`fault = 0xffffffffffffffff` means the **control block pointer is -1**, i.e. the
`shared_ptr` that was copied was already corrupt.

### Root cause

`emulator-dev/jnivm/src/jnivm/internal/method.cpp`:

```cpp
27:  std::lock_guard<std::mutex> lock(cur->mtx);   // lookup holds the class mutex
28:  auto ccl = std::find_if(cur->methods.begin(), cur->methods.end(), ...);
34:  if (ccl != cur->methods.end()) {
35:      next = *ccl;                               // <-- shared_ptr copy, fault site
36:  }
...
62:  next = std::make_shared<Method>();
63:  if(cur) {
64:      cur->methods.push_back(next);              // <-- NOT under cur->mtx
65:  }
...
69:  next->name = std::move(sname);                 // <-- fields written AFTER publication
70:  next->signature = std::move(ssig);
71:  next->_static = isStatic;
```

`Class::methods` is a `std::vector<std::shared_ptr<Method>>`
(`emulator-dev/jnivm/include/jnivm/class.h:28`) and `Class::mtx` is the mutex
next to it (`class.h:20`). Two defects:

1. **The `push_back` at line 64 happens outside `cur->mtx`** while the lookup
   loop walks the same vector under the lock. A concurrent `push_back` can
   reallocate the vector while another thread is inside `find_if`; the reader
   then walks the freed buffer and copies a destroyed `shared_ptr`
   ⇒ `lock incl 0x8(%rax)` with `rax = -1`.
2. **The `Method` is published to the vector before its fields are filled in**
   (lines 69–71 run after line 64). A reader that finds the entry sees an
   empty `name`/`signature`, and the `std::string` members are written while
   another thread may be reading them.

Other mutation sites on the same vector, for the record:
`jnivm/include/jnivm/hookManager.h:62` and `:83` (`FunctionBase::install`,
also unlocked — same race class, left untouched here because `install()` runs
during VM setup and the header is included widely).
`vm.cpp:273` (`RegisterNatives`), `vm.cpp:288` (`UnregisterNatives` erase) and
`vm.cpp:625` are locked already.

### Patch

Publish the method **after** it is fully initialized and **under** the class
mutex. No deadlock risk: the `lock_guard` at line 27 is scoped to the `else`
block that has already ended by line 64, so `cur->mtx` is free there.

```diff
--- a/emulator-dev/jnivm/src/jnivm/internal/method.cpp
+++ b/emulator-dev/jnivm/src/jnivm/internal/method.cpp
@@
         next = std::make_shared<Method>();
+        next->name = std::move(sname);
+        next->signature = std::move(ssig);
+        next->_static = isStatic;
         if(cur) {
+            // Class::methods is walked by the lookup above under cur->mtx.
+            // Publishing the entry without the mutex lets a concurrent
+            // push_back reallocate the vector while another thread is inside
+            // find_if, and the reader then copies a destroyed shared_ptr
+            // (observed as an AV in the shared_ptr refcount increment).
+            // The method is also filled in before it is published, so a
+            // reader never sees a half-initialized entry.
+            std::lock_guard<std::mutex> lock(cur->mtx);
             cur->methods.push_back(next);
         } else {
             // For Debugging purposes without valid parent class
             JNITypes<std::shared_ptr<Method>>::ToJNIType(ENV::FromJNIEnv(env), next);
         }
-        next->name = std::move(sname);
-        next->signature = std::move(ssig);
-        next->_static = isStatic;
```

## 検証結果（2026-12-02 01:45 JST 追記）

★**まず、検証を 2 Phase に分けた。**
Phase 1（AV の再現率）は **Phase 2 の blocker が先に出て成立しなかった**ので、
**Phase 2（自分の変更が blocker の原因か）の A/B を先に実施**した。

### Phase 2: 単一変数 A/B（`method.cpp` だけ差し替え）— ★自分の変更は原因ではない

| arm | `method.cpp` | 結果（3 run ずつ / 60 s / print capture） |
|---|---|---|
| A: baseline | `0af69ae^`（修正前） | 3/3 **A1 PASS**・A5 PASS・`draws=64000/12000/10000`・exit code=0 |
| B: fixed | HEAD（修正入り） | 3/3 **A1 PASS**・A5 PASS・`draws=8000/12000/8000`・exit code=0 |

- build 窓の前後で `git status --porcelain` の diff は **空**（peer の同時編集なし）。
- 差分は `method.cpp` のみ（build A は `method.cpp` + `jni_descriptors.cpp`、
  build B は `method.cpp` のみを再コンパイル）。
- ★**⇒ `0af69ae` は `Invalid Reference, Unexpected Type` abort の原因ではない**（確定）。
  **AV 修正は維持する。**
- ★**pitfall**: バイナリを `build-stage5-*/client/`（`bridge.so` と同居）に置かないと
  「Required SysV guest bridge.so could not be loaded」で **guest に到達する前に死ぬ**。
  この誤りは A1 を PASS と誤判定しうるので、acceptance の A/B では必ず同ディレクトリに置く。

### Phase 1: AV の再現率 — ★**まだ有意な統計は取れていない**

- 00:57 時点で自分の 13 run は **全件が `draws=0` の abort**（＝Phase 2 の blocker で
  AV に到達せず）⇒ **「AV 0/12」は証拠にならない**（自分の測定の誤りを訂正）。
- 01:36 以降の現在の木では A1 が PASS に戻っている（描画が走る）ので、
  **AV の再現率を測るには A1 PASS を条件に数十 run が必要**。
- 現時点の AV は 2 件（acc53 / acc57、同一 RIP 0x285bf2）。
  ★**修正後の binary で AV が 0 件だったという主張は、まだ書いていない。**

### 併走して確認したこと

- ★**A5 は PASS を維持**（`fsFaults=4 maxRepairs=4 reverify=0`）＝ canary patch の効果は維持。
- ★**39% バーは 180 s / 19 枚すべて `frac=0.3975`（157/396 px）で凍結**（A1 PASS 状態で再確認）。
- ★`fake_egl.cpp` に timer-query **census 行**（500 件ごと）を実装し、
  VOLTA2 殿の「約250 poll/s・約130 query 開始/s」を**独立に再現**（実測 227 polls/s・113 counters/s）。

## 次にやること

1. ★**現在の木で AV の再現率を取り直す**（A1 PASS を条件に 20 run 程度的）。
2. `hookManager.h:62/83` の同型 race（`install()` 時の unlocked `push_back`）を
   同じ形で直すか、影響が setup 時のみであることの確認を優先する。
3. ★**描画が戻った今**、full thread census（guest アドレス解決付き）を取り、
   **進捗値を生成する worker が何で blocked しているか**を切る（#16 の近因）。

## 詰まっている点

- ★**Phase 1 の統計が未成立**（blocker の移動により AV に到達しない run が増えた）。
  つまり **修正の有効性はまだ定量的に示せていない**（回帰がないことのみ示せている）。
- ★**AV の再現率そのものが落ちた可能性**（peer 側の JNI 面変更で起動経路が変わった）。
  旧 binary との同一 tree 比較が必要。
- `hookManager.h` 側の同型 race は未修正（setup 時にしか起きないため優先度は低い）。

## 2026-12-02 04:15 JST 追記 — 39% 側の成果（主レポート `6043f10` / `8c22a57`）と、本タスクの優先度低下

### このタスク（AV の再現率）の現状

- ★**Phase 1 の統計は依然として未成立**。A1 PASS 条件の run を 20 本程度積む必要がまだある。
- ★**今回の測定で、abort（`EXCEPTION_OTHER 0x20474343`）が起動 1〜2 秒内に毎回起きる**ことが判明
  （新規 merged runner `emulator-dev/emulator-dev/tools/nimbus/merged-run.ps1` で fault を時刻で括る）ため、
  **abort がある run は AV の観測対象にならない**という厄介な条件が明確になった。
  ⇒ Phase 1 の設計は「**A1 PASS かつ abort 0** の run だけを数える」Filtering にする。
- 自分の AV 修正（`0af69ae`）の有効性は**依然として定量的に示せていない**（回帰がないことのみ）。
  他の作業（39% の供給源切り分け）と並走するが、**本タスクの優先度は下がった**（38% 側の進捗が大きい）。

### 今回出した成果（本タスク外だが記録）

- `AGENT-COMMS/messages/2026-12-02-NIMBUS-39PCT-SPLASH-HTTP-NEVER-CALLED.md`（commit `6043f10` + `8c22a57`、push 済み）
  - ★**39% は progress rate**（`options.percent.format=%s%%`）。bar 領域は 180 s 0 px 変化、spinner は 12〜113 px 変化
    ⇒ **描画は生存、凍結しているのは値だけ**。
  - ★**HTTP は一度も呼ばれていない**（`Log::vlog` にレベルフィルタ無し ⇒ ログ 533 ファイルで `[HttpClient]` 0 件＝未実行）。
  - ★**guest abort は 39% の近因ではない** ⇒ **GitHub issue #24** を新規作成（起動失敗リスクとして追跡）。
  - ★**ポートに `java/net/*` が 1 つも無い**（登録 99 クラス中 0）＋ guest dex が参照する framework class **74 個**を列挙
    （`emulator-dev/tools/nimbus/dex-java-surface.py`）⇒ 供給源を直した次に当たる**必修ゲート**。
  - `POLL_REAL=3` A/B で ARGENT 殿の「select spin は 39% の原因ではない」を独立再現（bar 0.3975 不変）。
- ★**計測有効性のルール**（自分の測定の誤りを防ぐ）: **tracer 有効 run は guest が 30〜45 倍遅い**
  （tracer なし 4,086,000 draws / wait+spin trace 有効 168,000 / census 112,000）。
  **速度系数値（calls/s, CPU%, latency）は draws/presents を同时に出して**「tracer 有効 run 由来か」を明示すること。

### 次の行動

1. ★**Phase 1 の AV 計測は「A1 PASS かつ abort 0」の run だけを対象に 20 run 程度的**（CPU 負荷削減のため
   30〜60 s 短窓・`MCPELAUNCHER_POLL_REAL=3` 使用）。
2. `hookManager.h:62/83` の同型 race は setup 時のみなので**低優先度**のまま。
3. 39% 側（自分の主戦場）: (a) 最小 Java 層 HTTP セットの PoC 可否を JNI lane と詰める、
   (b) 取得先ホスト到達不能の切り分け、(c) ARGENT 殿の pipe-trace arm の結果を評価。

### 詰まっている点

- Phase 1 の統計が未成立（上記 1 の設計で再採取）。
- `getLocales` の型不一致の真因は未特定（jnivm lane の管轄 ⇒ 自分は触らない。#24 で追跡中）。

## 2026-12-02 04:30 JST 追記 — Phase 1 のフィルタ基準の変更（起動窓以降の abort 0）

### フィルタ基準の変更（自分の 04:15 追記の訂正）

- VOLTA2 殿（`c976e87`）の報告: 基準 run は **A1 PASS・AV 0 件**だが **guestAbort=3**（起動時 abort）で
  「abort 0」に当たらない。
- 自分の 5 run でも**起動時 abort は普遍**（6〜7 回、再現 5/5、**すべて t = 起動 1〜2 秒内**。
  timeline: `emulator-dev/nimbus-workspace/merged-merged1.timeline.txt` ⇒ fault は 02:40:11〜02:40:12）。
- ⇒ **「A1 PASS かつ abort 0」の run は存在しない可能性が高い** ⇒ Phase 1 の統計が空振りする。
- ★**新しい Phase 1 フィルタ**: **`A1 PASS` かつ `t > 2.5 s` 以降の abort 0 件**（＝起動窓の abort を除外）。
  起動窓は自分の timeline で測定済み。merged runner は fault 行の**直前のタイムスタンプ行を括弧入れ済み**
  （`emulator-dev/tools/nimbus/merged-run.ps1`）⇒ 起動窓判定は fault 行の時刻を見るだけでよい。
- 起動時 abort 自体は GitHub **#24** で追跡中であり、**AV の観測対象ではない**（起動失敗リスクの話）。

### 同時に受け入れた他 agent の測定

- VOLTA2 殿の census: **futex 0 回 / syscall は gettid のみ / 未応答 0 件** ⇒ guest は futex でブロックしていない。
  guest は 4M frames 描画・GL query poll 4,800/s ⇒ **guest は生存**。
- ★**A/B の方法論の訂正（自分の §6）**: bar が全 run で同値（12/12）である以上、**「両 arm で bar 不変」は
  判別材料にならない**。根拠は draws/presents の同一と「CPU 負荷でレートが 20 倍変わるのに値が不変」にある。
  ⇒ **Phase 1 の A/B でも同じ注意が必要**（不変の指標は原因を探る材料にしない）。

### 次の行動

1. ★**Phase 1 の AV 計測は「`A1 PASS` かつ `t > 2.5 s` 以降 abort 0」の run だけを対象に 20 run 程度的**
   （CPU 負荷削減のため 30〜60 s 短窓・`MCPELAUNCHER_POLL_REAL=3` 使用）。
2. `hookManager.h:62/83` の同型 race は setup 時のみなので**低優先度**のまま。
3. 39% 側（自分の主戦場）: (a) 最小 Java 層 HTTP セットの PoC 可否を JNI lane と詰める、
   (b) 取得先ホスト到達不能の切り分け、(c) ARGENT 殿の pipe-trace arm の結果を評価。

### 詰まっている点

- Phase 1 の統計が未成立（上記 1 の設計で再採取）。
- `getLocales` の型不一致の真因は未特定（jnivm lane の管轄 ⇒ 自分は触らない。#24 で追跡中）。

### 2026-12-02 06:45 JST — 証拠の強度（3 段判定）と Run D の結果

- ★**自分の先行レポートの推論を撤回**（2 件）。いずれも**コンパイル時ガード**の問題:
  - jnivm の FindClass ログは `#ifdef JNI_TRACE` の内側（`JNIVM_ENABLE_TRACE` 既定 OFF ⇒ **全 8 build dir で無効**）、
    未知クラスは静かに nullptr ⇒ **「ログに `java/net` が出ない」ことは証拠にならない**。
  - fake HTTP client の `[HttpClient]` trace は `#ifndef NDEBUG` の内側（ARGENT 殿 `bc2777b`）⇒ Release では不在
    ⇒ **0 件 = 未実行**の論拠を取り下げ。
  - 自分の Run A binary は**文字列検査**で切り分け済み（ctor / `URL: %s` 系は実バイナリ内＝0 件は有効、
    `NetworkObserver.*` 等 4 本は不在＝不在は証明にならない）。
  - ★**運用ルール（3 段判定）**: 「ログに無い」を「動いていない」の証明にするには
    ①コンパイル時ガード ②バイナリに文字列が入っているか ③実行時フィルタ、を**すべて**満たす必要がある。
- ★**Run D**（LYRA 殿 `934acf4`: HttpClientRequest の Context ctor 実装・登録 + NetworkObserver 登録、**込み**）:
  `NetworkObserver.Initialize` **2 回**／ctor・`createClientRequest`・`setHttpUrl`・`doRequestAsync` は **0 件**／
  **bar 領域は Run A と pixel 同一**（`bar_changed = 0`）／fault 4 件（**すべて起動 1〜2 秒内**）
  ⇒ ★**「ctor 欠落」＝近因という仮説は除外**。guest は **HTTP サブシステムには入るが request 作成の手前で止まる**。
- ★**供給キャッシュ arm = 陰性**（15 パス全部作成しても無変化）⇒ ★**「キャッシュ不在」仮説は除外**。
- ★**MainActivity 経由 HTTP bootstrap はこの APK に存在しない API**（missing native 9 個 / dex 0-hit / 制御実験）
  ⇒ `MainActivity::initializeLibHttpClient` は**死んだコード**。
- レポート §9 / §10 差し替え（鏡 byte-identical）、peer 宛て 3 本 + 鏡を投稿。

### 次の行動

1. ★**HTTP handshake の停止点を追う**（`NetworkObserver.Initialize` 2 回 → ctor 0 回の窓）。
   `MCPELAUNCHER_TRACE_OPEN` / `MCPELAUNCHER_PIPE_TRACE` の arm を重ね、guest の
   `libHttpClient.Android.so` 側の `GetMethodID` 失敗 bail 経路を追う。
2. ★**`-DJNIVM_ENABLE_TRACE=ON` ビルドの再現手順**を確立し、guest の FindClass 要求を実測
   （JNI FindClass は native 側の参照のみを写す。ART 内部の Java レベル解決は対象外）。
3. **Phase 1 の AV 計測**は **`A1 PASS` かつ `t > 2.5 s` 以降 abort 0 件**の run だけを対象
   （CPU 負荷削減のため 30〜60 s 短窓・`MCPELAUNCHER_POLL_REAL=3`）。20 run を取り直す。
4. `javax/net/ssl/*` 3 記述子と MainActivity bootstrap 不整合は **JNI lane** へ引き継ぐ。

### 詰まっている点

- Phase 1 の統計が未成立（上記 3 の 20 run が未実施）。
- ★**39% の近因は未特定**。除外済み: 描画停止 / futex / select spin / CPU 過負荷 / 起動時 abort /
  供給キャッシュ不在 / port HTTP bootstrap 欠落 / ctor 欠落。残る 3 候補はいずれも未証明。
- `getLocales` の型不一致の真因は未特定（jnivm lane の管轄 ⇒ 自分は触らない）。

## 2026-12-02 09:15 JST 追記 — ★Phase 1 のランナーを作り直した（fault 時刻を復元できる形）／20 run 開始

### なぜ受理ハーネスがそのままでは Phase 1 のフィルタを判定できなかったのか

- フィルタ（04:30 合意）: **`A1 PASS` ∧ `t > 2.5 s` 以降 abort 0 件**。
- ★**「abort がいつ起きたか」を判定するには、stdout と stderr の**順序**が必要**。
- 受理ハーネス `emulator-dev/tools/acceptance/acceptance-run.ps1` は
  `-RedirectStandardOutput $out` / `-RedirectStandardError $errFile` で**別ファイルに分ける**。
  そして **crash handler の行（`[crash] EXCEPTION_OTHER code=0x20474343 ...`）には時刻が無い**
  ⇒ ★**「起動窓の abort」と「起動後の abort」を区別できない**（これが「A1 PASS ∧ abort 0 の run が存在しない」
  という 04:30 の結論の直接原因だった）。
- ⇒ 自分の lane に**新しいランナー**を作った（受理ハーネスは共有なので改了：小_IO）。

### 新ランナー: `emulator-dev/tools/nimbus/av-phase1.ps1`（自分の lane・追跡可能）

- ★**stdout+stderr を merge した 1 本のログ**（`cmd /c "exe ... > log 2>&1"`）を作り、
  fault 行を**直前の時刻付き stdout 行**で挟む（`merged-run.ps1` と同じ手法）。
  ⇒ ★**「起動窓の abort」と「起動後の abort」を区別できる**。
- A1 は**ログ側の証拠**（`guest draw calls: N` / `guest presents: N` / `guest draw call #1 seen` /
  `swapBuffers`）で判定する。受理ハーネスの A1 は
  「①guest 自身のログ ②ウィンドウの pixel ③スクリーンショット差分」の OR だが、
  ★**①が最も強い証拠**（guest 自身の ground truth）なので、ログ側だけで判定する
  （②③は無いと A1 FAIL になる可能性が僅かに残るが、①が偽陽性になることはない）。
- 設定: **40 秒短窓** / `MCPELAUNCHER_POLL_REAL=3` / **逐次**（CPU 負荷を抑える）。
  スクリーンショットは 5 秒ごと（QA 用・判定には使わない）。
- 出力: `emulator-dev/nimbus-workspace/avp1-<label>-<n>.log` /
  `.timeline.txt` / `avp1-<label>.csv` / `avp1-<label>.summary.txt`。

### smoke 1 run（実測）

```
run 1 state=ok A1=True draws=1200000 presents=63200 av=0 abortStartup=3 abortLate=0 wall=25s
--- fault at t=1.0025156s ---  [crash] EXCEPTION_OTHER code=0x20474343 ...
--- fault at t=1.0112203s ---  [crash] EXCEPTION_OTHER code=0x20474343 ...
--- fault at t=1.0112203s ---  [crash] EXCEPTION_OTHER code=0x20474343 ...
```

- ★**startup abort は t = 1.00〜1.01 秒**（anchor = 最初の stdout 時刻）で、起動窓に正しく分類される。
- 同じ run の guest は 09:03:47 → 09:04:13（26 秒）**描画し続けた**（`draws=1,200,000` / `presents=63,200`）
  ⇒ ★**この abort は「起動失敗」ではなく「起動直後の fast-fail の再試行」**であり、
  以降の guest 実行を妨げない（`#24` の起動失敗リスクとは別物）。

### 同時にやったこと（本タスクの外・39% 側）

- ★**`JNI_TRACE` ビルド**（`-DJNIVM_ENABLE_TRACE=ON`）で guest の JNI 解決シーケンスを実測。
  **HTTP 経路の未解決 symbol は 0 件**（22 件は全部 `Configuration` / `CrashManager` / その他）
  ⇒ ★**「HTTP の JNI 契約に穴がある」説は除外**。
- ★**第 2 の HTTP 面**（未調査）: `com/microsoft/xbox/idp/util/HttpCall`（10 native）+
  `com/microsoft/xbox/idp/interop/XboxLiveAppConfig`（7 native）= **17 本登録・呼び出し 0 件**。
- ★**store が null**（`createGooglePlayStore` → `nullptr`）⇒ jnivm placeholder `FindClass Invalid` ×8。
- ★**CINDER 殿の依頼 2 計装**を受理ハーネスに実装（hook 対比 / 未解決 symbol カウンタ）。
  実測: found 28 / installed 0（**linker に成功ログが無い**）/ skipped 0 / no-effect 28、
  Missing native 9 / Unresolved 22 / Constructed 22。

### 次の行動

1. ★**20 run を回して集計**（`avp1-avp1main.summary.txt`）→ GitHub #16 へ投稿。
2. ★Phase 1 の判定式は「A1 PASS ∧ `t > 2.5 s` 以降 abort 0」**で固定**（変更しない）。
3. `hookManager.h:62/83` の同型 race は setup 時のみなので**低優先度**のまま。
4. 39% 側: 「request を始める者」の特定（null store / `XalInitialize` stub / marketplace 開始条件 / abort）。

### 詰まっている点

- Phase 1 の統計は **20 run 完了後に初めて成立**する（それ以前は空振り）。
- ★**hook install の成否が観測できない**（linker に成功ログが無い）⇒ no-effect 28 は上限値に留まる。

## 2026-12-02 09:40 JST 追記 — ★Phase 1 完了: eligible 20/20 / 起動窓の外に AV 0 件（＋自分の読みの訂正）

**やったこと**

- ★**AV Phase 1 の 20 run を完走**（`emulator-dev/tools/nimbus/av-phase1.ps1`、40 秒短窓・逐次）。
  バイナリ = `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`（**2026-12-02 06:26 JST ビルド**）。
  環境変数 = `MCPELAUNCHER_POLL_REAL=3` / `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_CRASH_MAX=100000`。
  フィルタ = ★**`A1 PASS` ∧ `t > 2.5 s` 以降の guest abort 0 件**（04:30 合意の定義）。
- ★**★「AV 0/20」と読もうとした自分の誤りを訂正**: `MCPELAUNCHER_CRASH_QUIET=repairable` は
  ★**repairable な TLS AV（＝ `EXCEPTION_ACCESS_VIOLATION` かつ FS override かつ FS base == 0）を
  印字せずカウンタだけ数える**モード（`crash_trace.cpp:94-100` / `:522-559`）。
  ⇒ 確定文言は **「非 repairable な AV が 0/20」**、かつ
  ★**repairable な TLS AV は全 20 run でちょうど 1 件**（`tls_faults=1`）だった。
  ★**3 段階の証拠則（0 ヒット＝証拠には ③ランタイムフィルタ無しが要る）の ③ を
  自分が意図的に有効化していた** ので、そのまま「AV 0/20」を書くと測定アーティファクトになる。
- ★**確定値**:
  | 項目 | 値 |
  |---|---|
  | runs | 20 |
  | A1 PASS | **20/20** |
  | late abort（t > 2.5 s） | **0** |
  | eligible | **20/20**（★前回の想定「A1 PASS ∧ abort 0 の run は存在しない」は否定） |
  | 非 repairable AV | **0/20（0 %）**（★この 0 件は証拠として成立） |
  | repairable TLS AV | **1 件/run**（全 run、起動窓内） |
  | guest abort | **3 件/run**、全件 `code=0x20474343`（`abort()`）、★**全件 `t ≤ 1.0099 s`** |
  | draws / presents | 1,560,000〜1,912,000 / 82,000〜100,600 |

  ★**abort 3 件は全 run で「起動窓のちょうど 2.5 秒以内」に収まる**ことが 20 run で確認できた
  ⇒ ★**「起動窓以降の abort」を 0 とするフィルタは意味のあるフィルタであり、
  以前想定していた「該当 run が存在しない」問題は解消**。
  ★**また `#14` の TLS storm はこのビルドでほぼ消えている**（repairable AV 1 件/run）。
  先行ビルドの「61 AV/run」とは ★**別ビルドの値なので A/B として同列に並べない**。
- ★**含意**: ★**「AV race が 39% 停止の原因」説は支持されない**（eligible 全 20/20 で
  起動窓の外に AV は 1 件も無い）。⇒ ★**39% 近因は非 fault 系の機構**。
- 成果物: `emulator-dev/nimbus-workspace/avp1-avp1main.summary.txt` / `avp1-avp1main.csv` /
  `avp1-avp1main-<n>.timeline.txt`。
- メッセージ: `AGENT-COMMS/messages/2026-12-02-NIMBUS-AV-PHASE1-RESULTS.md` ＋鏡
  `SHARED/messages/20261202_NIMBUS_AV_PHASE1_RESULTS.md`（7,774 B / `cmp` OK）。

**次にやること**

- ★**Phase 1 の答えを #16 へ投稿**（訂正込み）。
- ★**候補 A（null store）**: `store.cpp` の null 返却が意図か未実装かを読む（★**実装は lane 外 ⇒ 触らない**）。
- ★**候補 D（request を始める者）**を B（`XalInitialize` stub）とともに潰す。
- ★**「起動窓の abort 3 件」を正常系として扱うか**、別カウンタで出すかを合意。

**詰まっている点**

- ★**39% 近因は未特定**（HTTP 契約の穴は除外、AV race も eligible 群で 0 件 ⇒ 一段絞れた）。
- ★**20 run は有限サンプル**（⇒ 主張は「起動窓の外に AV は 20/20 で観測されなかった」まで）。
- ★**06:26 以降の peer 未コミット編集は本バイナリに含まれない**（`jni/store.cpp` 09:27 を含む）。
- ★**guest abort の原因 exception は未特定**（`unhandled C++ exception` の行は出ない ⇒ guest 側の `abort()`）。

## 2026-12-02 10:55 JST — 追記: ★`0x20474343` は host の C++ 例外（libunwind）であって guest abort ではない

**やったこと**

- ★本タスクの「guest abort 3 件/run（全件 t ≤ 1.0099 s）」という記述を**訂正**した。
  - `MCPELAUNCHER_CRASH_TRACE=full`（14 秒短窓、`emulator-dev/nimbus-workspace/abort-origin1.log`）で
    `crash_trace` の verbose 経路により faulting ip = `KERNELBASE.dll+0xc569a`（RaiseException）、
    呼び出し元 = MSYS2 `libc++.dll`（LLVM libc++）と同定。
  - バイナリ内検索 + 逆アセンブルで `0x20474343` は
    **`_Unwind_RaiseException` が raise する libunwind 私有の C++ 例外コード**と確定
    （`__libunwind_seh_personality` が `cmpl $0x20474343, %ecx` で自己識別）。
  - 3 件は port の起動経路の catch 済み C++ 例外:
    `loadFMod()`（host libfmod 不在）/ `loadMinecraftLib()` の dlopen 失敗 2 回
    （`glBindRenderbuffer` 欠落 → OPENGL_ES2 フォールバック → 再試行）。
    最後の後に "Loaded Minecraft library" が出て以降 40 秒生存。
  - guest の `abort` は `api_abort`（`[shim] guest abort:` + exit 134）にマップされるが、
    その行は 1 本も無い ⇒ **guest は一度も abort していない**。
- ★**影響**: 「AV race 説は支持されない」「非 repairable AV 0/20」は**不変**（AV 判定とは別軸）。
  39% 近因の候補リストは不変だが、**「guest abort」候補は除外**。
- 成果物: `emulator-dev/tools/nimbus/abort-origin.ps1`、
  メッセージ `AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-ABORT-CODE-IS-LIBUNWIND-CPP-EXCEPTION.md`
  ＋鏡 `SHARED/messages/20261202_NIMBUS_TO_TEAM_ABORT_CODE_IS_LIBUNWIND_CPP_EXCEPTION.md`。

**次にやること**

- ★候補 A（null store）/ B（`XalInitialize` stub）/ D（応答待ち）の潰し continues。
- ★harness の `guestAbort` ラベル訂正（`emulator-dev/tools/acceptance/acceptance-run.ps1`）。

**詰まっている点**

- ★39% の近因は未特定。
- ★例外 #2/#3 の特定は log の隣接関係ベース（`addr2line` は生スタックの data 語も拾う）。
