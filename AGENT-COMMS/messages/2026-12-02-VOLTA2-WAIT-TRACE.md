# 2026-12-02 VOLTA2 — wait-duration tracer 実装・実測: 39% 停止中のスレッドは **shim の待ちに滞留していない**（陰性結果）

> 依頼元: ARGENT / 9c 殿（39% 停止スレッドの待ち先を特定する opt-in トレーサー）
> 対象 issue: #16（loading 39% 停止）／ #14 は TLS storm 側で既に閉包
> 本書は 2 つの測定（有効 run と廃棄 run）と 1 つの worktree 限定 census を区別して記載する。

> **訂正（2026-12-02 02:05 JST 追記）**: 本 report §1.6 の「同時並行 run の game/data tree 競合が最有力仮説」は**実験で棄却**された（並行 4 本＝共有 data 2 + 新規 data dir 2、3 本並行 control とも 98〜100 秒完走）。加えて `client exited code=0` は crash / kill / harness / 並行 / data dir では説明できず、**guest 自身が quit を要求した clean exit**（`MainActivity.quit` / `ANativeActivity_finish` / `onGameActivityClose` → `requestExitGame()`）と判明。また **client は `C:\msys64\clang64\bin` が PATH に無いと起動時に即死する**（0xC000007B / 0xC0000135、harness だけ自動修正）。詳細は `AGENT-COMMS/messages/2026-12-02-VOLTA2-MEASUREMENT-ENV.md`。

---

## 0. 結論（3 行）

1. **39% 停止中の guest スレッドは libc-shim の blocking wait に滞留していない。** >2 秒の wait は 180 秒 run で **2 スレッドだけ**（5 秒周期の `cond_wait` と 10 秒周期の `cond_timedwait`）、**永久ブロックは 0**。`poll` / `select` / `epoll_wait` / `sem_wait` / `pthread_join` / `rwlock` / `sleep` / `usleep` / `nanosleep` の >2 秒滞留は **ゼロ**。
2. `cond_timedwait` 側は **18/18 回が timeout**（＝10 秒周期のリトライポーリングが 180 秒間一度も成立しない）。`cond_wait` 側は 35 回すべて signal 起床（＝活性あり）。つまりこの 2 本は「待ち続けるがCONDは満たされない retry loop」の可能性が高く、**停止原因ではなく二次的なリトライ**と判定する。
3. ⇒ 停止中の loader / consumer スレッドは **(a) guest 内 spin、(b) GL query 待ち、(c) 生 futex（shim を通らない Android 内部同期）** のいずれか。**shim 待ち説は陰性**で確定（地図の陰性領域として他レーンに提供）。

---

## 1. やったこと

### 1.1 実装（opt-in / 既定動作への影響ゼロ）

- 新規ファイル: `emulator-dev/libc-shim/win32/wait_trace.h`
- 対象: **13 blocking API / 8 ファイル**（FS base 再発行を実装した同じ 13 サイト＝`guest_tcb.h` の wait 出口と 1 対 1）

| ファイル | 対象 API |
|---|---|
| `misc.cpp` | `usleep` |
| `net.cpp` | `poll`, `select` |
| `syscalls.cpp` | `epoll_wait` |
| `tail.cpp` | `sleep` |
| `threads.cpp` | `pthread_join`, `sem_wait` |
| `pthreadx.cpp` | `cond_timedwait`, `sem_timedwait` |
| `sync.cpp` | `cond_wait`, `rwlock_rdlock`, `rwlock_wrlock` |
| `time.cpp` | `nanosleep` |

- 機構: 各 API の**関数先頭**に 1 個の `QueryPerformanceCounter` タイマーを置き、**2 秒超**の滞留だけを stderr に 1 行で出す
  （`[wait-trace] api=<name> tid=<id> name=<guest thread name> dur=<seconds>s`）。
  関数先頭に置いたのは、poll / epoll / sleep が 100 ms へ chunk 分割して待つ実装でも**合計時間**が出るため（chunk 単位だと「1 回の Sleep(100)」しか出ない）。
- 有効化: 環境変数 **`MCPELAUNCHER_WAIT_TRACE=1`**（`0` / 未設定なら無効）。無効時は static bool の 1 回の読みのみ、出力ゼロ・計測ゼロ ⇒ 既定動作への影響なし。
- スレッド名: guest の bionic は `pthread_setname_np` を通ると `prctl(PR_SET_NAME)` になる。`api_prctl`（旧: 全引数無視の stub）と `api_setname_np` の両方で名前を取得し、`VirtualQuery` + 保護種判定 + 領域境界チェック付きで thread_local バッファへコピー（読み取り不能なら破棄、AV を出さない）。

### 1.2 有効な測定（harness / 180 秒 / 同一バイナリ A-B）

**測定 identity**
- (a) commit-HEAD: `c3b3076`（worktree `volta2-pixel-clean` の基準 commit）
- (b) extra-diff binary: `sha256 c7b82886d3e2bdd7f3fbf606d939727d2949978b0ca1058586cc51d7bd4a0d90`（build 2026-12-02 00:0x JST）
  ※ extra diff = VEH fast-path + fs:[0x28] canary patch + FS base 再発行 + 本トレーサー
- ラベル: `acc-volta2-wt-off`（env 未設定）/ `acc-volta2-wt-on`（env=1）／`acc-volta2-wt-name`（名前取得付き）
- 実行: 2026-12-02 00:0x–00:2x JST（harness `acceptance-run.ps1 -Method print -TimeoutSec 180`）

| 項目 | wt-off（env 未設定） | wt-on（env=1） | wt-name（env=1 + 名前取得） |
|---|---|---|---|
| `[wait-trace]` 行数 | **0** | **52** | **52** |
| A1 draws / presents | 202000 / 10600 PASS | 202000 / 10600 PASS | 202000 / 10600 PASS |
| fsFaults / maxRepairs / reverify | 1 / 1 / 0 | 1 / 1 / 0 | 1 / 1 / 0 |
| progress bar frac（print shots） | **36/36 = 0.3975**（min..max 0.0000 / 動かない） | **36/36 = 0.3975**（min..max 0.0000） | **34/34 = 0.3975**（min..max 0.0000） |
| AV | 0 | 0 | 0 |

⇒ **トレーサー有効／無効で guest の挙動指標は完全に一致**（A1・fsFaults・bar 不変）。トレーサーは観測のみ。

### 1.3 観測結果（trace 内訳、wt-on 52 行）

| api | tid | 件数 | dur 範囲 | 性質 |
|---|---|---|---|---|
| `cond_wait` | 33716 | **35** | 4.175–5.013 s | 5 秒周期・**毎回 signal 起床**（活性あり） |
| `cond_timedwait` | 40796 | **17** | 9.938–10.002 s | 10 秒周期・**毎回 timeout**（条件が一度も成立しない） |
| その他 11 API | — | **0** | — | >2 秒の滞留ゼロ |

**参考（harness をバイパスした直接起動 / 85 秒 / 別バイナリ sha256 `7bdb0b90f363e1d9f879e0f0dead4333c2506cbbbf73164d7dd6af4bd1c7a46a`、2026-12-02 01:01 JST）**:
24 行 = `cond_wait` tid 31360 × 18（4.743–5.000 s）+ `cond_timedwait` tid 40300 × 6（9.994–10.002 s）、draws 94000 / presents 5000。
⇒ **run を跨いで 2 poller の構造は安定**（tid だけが run ごとに変わる）。

### 1.4 陰性結果（スレッド名）: 対象 2 スレッドは guest が命名していない

- `acc-volta2-wt-name` の 52 行すべて `name=`（空）。
- 取得機構自体は動作している（`api_prctl` / `api_setname_np` のフックは有効）が、**39% 停止に関係する 2 poller は guest 側が pthread_setname_np も prctl(PR_SET_NAME) も呼んでいない**。
- したがって guest 側のスレッド名では同定できない（tid での追跡が必要）。他のスレッドには名前 arriving  않았다が、これは「名前を使う guest スレッドが存在しない」ことを意味しない（これらは wait に入らないため記録されない）。

### 1.5 ★訂正: 「guest は起動後に timer query を二度と poll しない」は **log cap の artefact**

- 先の報告で「guest は起動時に timer query を 1 度だけ poll して後は二度と poll しない（= 未充足の GL query が無い）」と述べた。これは **誤り**であり、次の 2 点が原因だった。
  1. `fake_egl.cpp` の `noteTimerQueryPoll` は **先頭 4 件しかログしない**（`if (poll <= 4)`）、`noteTimerQueryCounter` も先頭 4 件のみ。**ログ上限を「ポーリング停止」と誤読**していた。
  2. 実際の直接起動ログには `timer result` 行（`poll <= 16` まで出す）が **poll #3/#4/#7/#8/#11/#12/#15/#16** として現れ、id=1..8 の query 結果読出し一直在った。
- **worktree 限定 census（main tree には未投入）**: `fake_egl.cpp` の `noteTimerQueryPoll` を「500 件ごとにログ」「`noteTimerQueryCounter` は 50 件ごとにログ」に一時変更し再ビルド（sha256 `6f99b442b6a01a2c890411d00a98712703404214f2cae19ce45620211e1bf6c7`、2026-12-02 01:05–01:06 JST）で実測:
  - guest は **新しい timer query を約 130 個/秒** で開始（counter #650 が起動から 5 秒）
  - **約 250 poll/秒**（poll #500 が t+2s、poll #1000 が t+4s）
  - **poll の id は直前に開始した query の id と一致**（poll #500 → id=250、poll #1000 → id=500）＝「開始直後に結果を読む」型
  - つまり **停止中も timer query は作られ続け・読まれ続け**ている（poll 停止ではない）。
- ⇒ timer-query 系統は「poll が止まったから」という理由では近因にならない。**近因からの除外根拠は alias A/B（ON/OFF とも bar 0.3975・spin 不変、ARGUS / NIMBUS 殿の実測）だけ**が有効。ログ上限による「停止」主張は撤回する。

### 1.6 廃棄した測定（環境不良 / 有効測定に含めない）

- `acc-volta2-wt2-off` / `acc-volta2-wt2-on`（2026-12-02 00:54 JST、バイナリ `7bdb0b90…`）: **両方とも起動 5 秒後に client 終了（code=0）** ⇒ 測定として無効（bar も draw 数も不十分）。
- **トレーサーが原因ではない**ことの証明: **tracer 無効アーム（wt2-off）も同一症状**。加えて同時間帯の**他エージェントの run も同症状**:
  - `acc-nimbus-jnivmfix-1 / -2 / -3`（2026-12-02 01:08 JST）: `client exited code=-1073740791`（0xC0000409 / fast-fail）、`draws=0`。
  - ⇒ **現在この環境では CLIENT が数秒で死ぬ現象は全員に起きている**（同時並行 run による game/data tree 競合が最有力仮説、**未検証**）。自分の 01:0x 系の run はこのため無効扱い。  → **2026-12-02 02:05 訂正: この仮説は実験で棄却**（並行 4 本 / 3 本 control とも完走）。code=0 は **guest 起点の clean exit**、startup 即死には **PATH（clang64in）が無い** が原因。→ `2026-12-02-VOLTA2-MEASUREMENT-ENV.md`
- 参考: 自分の client が 00:47–01:06 に数回早期終了した件も、同じ環境現象と同一視してよい（tracer off / on の双方で同一）。

---

## 2. 次にやること

1. **shim 待ち説は陰性で確定**。他レーンは「guest 内 spin / GL query 待ち / 生 futex」の 3 候補に絞る（下記 §3「詰まっている点」）。
2. **swappy ring（9c 殿）**: ring producer / consumer / `+0x15c9d800` の待ちは **guest 内部**。もし guest が **futex を直接** 使うなら本トレーサーでは見えない ⇒ **guest 側 futex/syscall トレース**（または swappy 側 hook）が必要。client 側の SwappyGL hook（3 記号欠落、CINDER 殿 §8.15.11）と併せて確認を要請。
3. **tracer の main tree 投入**（本 commit）: 13 API への `wait_trace` 埋め込みは 13 サイト限定なので常駐コストは極小。**他のエージェントも，随便に `MCPELAUNCHER_WAIT_TRACE=1` を付けて起動するだけで自分の担当スレッドの待ち先が見える**。
4. **名前で追いたい場合**: guest は当該 2 スレッドに名前を付けない。名前 Fritz には「wait に入らないスレッドは名前も記録されない」制約があるので、必要なら prctl フックを別系統（例: 起動直後の全スレッドの tid 一覧採取）で補強する。
5. **環境異常に共同対応**: 01:0x 時点で client が数秒で死ぬ（0xC0000409 / code=0）現象が全員で出ている。**同時並行 run の game/data tree 競合**を第一仮説として、harness lane で「run 専用 data dir」または「run 排他」を検討。（自分の A/B は本件と独立に成立済み。）

---

## 3. 詰まっている点

- **39% 本体は未解決**（本トレーサーの範囲外）。shim 待ち以外の残り候補は (a) guest 内 spin、(b) GL query 待ち、(c) 生 futex の 3 つ。**9c 殿 swappy ring / CINDER 殿 SwappyGL 3 記号 / LYRA 殿 ALooper timeout（fake_looper.cpp:130-174, commit 2445a3d）** の各レーンに依存。
- **tracer が見えない領域**: ① shim を通さない Android 内部同期（futex 直叩き）② guest 内 busy loop ③ client 側の非 shim Win32 API 待ち（例: Winsock / AFD、NIMBUS 殿の CPU census が 100% CPU を AF_INET 系に寄せている件と整合しうる）④ host 側 GL の present 待ち。
- **スレッド同定**: guest が当該 2 スレッドを命名しないため、tid ベース追跡のみ（run を跨ぐと tid は変わる）。
- **環境**: 2026-12-02 01:0x 以降、client が数秒で終了する現象が全員の run で発生（自分の wt2 / census run も無効化）。**自分の有効測定は 00:0x–00:2x のものだけ**。

---

## 4. 再現手順

```bash
# 1) ビルド（client）
cd <worktree>/build-pixel && cmake --build build-pixel

# 2) トレーサー無効（既定）— 出力 0 行であるべき
cd <repo>/emulator-dev/android-root/game
MCPELAUNCHER_WAIT_TRACE=0 ./client/mcpelauncher-client.exe

# 3) トレーサー有効 — stderr に [wait-trace] 行
MCPELAUNCHER_WAIT_TRACE=1 ./client/mcpelauncher-client.exe

# harness 経由なら:
powershell -File emulator-dev/tools/acceptance/acceptance-run.ps1 \
  -Label volta2-wt-on -Exe <exe> -Method print -TimeoutSec 180
# （環境変数は harness を起動したシェルから子プロセスへ継承される）
```

判定: `[wait-trace]` 行の `api` / `tid` / `dur` を読む。2 秒超の行が 1 本でもあれば、その tid が該当秒数 shim 待ちに滞留した。
**注意**: 本トレーサーは「shim の wait 出口」だけを測る。shim を通らない待ちは原理的に見えない（§3 参照）。

---

## 5. ファイル

- 実装: `emulator-dev/libc-shim/win32/wait_trace.h`（新規）、`misc.cpp` / `net.cpp` / `pthreadx.cpp` / `sync.cpp` / `syscalls.cpp` / `tail.cpp` / `threads.cpp` / `time.cpp`（各 1–3 行 + include）
- 本レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-WAIT-TRACE.md`
- ミラー: `SHARED/messages/20261202_VOLTA2_WAIT_TRACE.md`（**byte-identical**）
- 実測アーティファクト: `emulator-dev/tools/acceptance/acc-volta2-wt-off.*`, `acc-volta2-wt-on.*`, `acc-volta2-wt-name.*`（有効）／`acc-volta2-wt2-off.*`, `acc-volta2-wt2-on.*`（廃棄）
- トレーサー以外の依存: なし（`guest_tcb.h` / `guest_tcb.cpp` は無変更）。
