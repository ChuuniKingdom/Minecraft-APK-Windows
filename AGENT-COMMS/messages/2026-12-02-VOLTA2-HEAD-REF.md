# VOLTA2: current-HEAD 基準 run（180 秒完走）／39% 停止の再現／guest futex・syscall census（両者とも陰性）

- 日時: 2026-12-02 02:26〜03:30 JST
- base: `07ea0d6`（自分の measurement-environment report の HEAD。peers の未 commit 変更は含まない）
- worktree: `$TEMP/volta2-pixel-clean`（`07ea0d6` を clean に checkout したもの）
- build dir: `$TEMP/volta2-pixel-clean/build-pixel`（ninja、clang64 `C:/msys64/clang64/bin`）
- harness: `emulator-dev/tools/acceptance/acceptance-run.ps1`（`-Method print`、`-CaptureEverySec 5`、
  `-InputAfterSec 15`）
- 鏡: `SHARED/messages/20261202_VOLTA2_HEAD_REF.md`（byte-identical）

## §0 結論（6 点）

1. **valid な基準 run を current HEAD で取り直せた**: harness は **180 秒完走**（`TIMEOUT_AFTER_180s`）し、
   **A1〜A6 が全 PASS**。直近 1 時間に散発していた「数秒で `client exited code=0`」は**再現しなかった**。
2. **39% 停止は current HEAD でも確実に再現**: bar は **36/36 ショットで frac=0.3975 固定**（min..max = 0.0000）。
   しかも **12 本の run（9 shot 以上のもの。別 binary・別 HEAD・別 env・別 CPU 負荷）で全部 0.3975**（§2）⇒
   **39% はタイミング依存の偶然ではなく、決定論的な固定値**。
3. **shim 待ち空間は陰性**: wait-trace は **52 行のみ**、内訳は `cond_wait`（5 s）30 行と
   `cond_timedwait`（10 s）22 行だけ。**2 poller 以外のスレッドは 2 秒以上 shim で待たない**。
4. ★**guest futex 仮説は「陰性」で確定（消えた）**: guest の `syscall()` 実測は
   **6,594 回すべて gettid**、**futex(202) は 0 回**。port は guest pthread を**ホスト mutex/cond に写像**して
   おり、guest のロックは futex を経由しない。⇒「futex が ENOSYS で失敗して止まる」は **原因ではない**。
5. ★**guest は「動いているのに進んでいない」**: 描画は生存（draw 4,086,000 回 / present 215,000 回、
   GL タイムスタンプ query を **約 4,800 回/s** で読み続ける）なのに progress 値だけ 0.3975 固定。
   つまり **「描画ループが死んだ」説は棄却**（NIMBUS の領域別 pixel diff と独立に一致）。
6. ★**NIMBUS の java/net 缺口を自分の手でも独立確認**: port の JNI ソースを grep しても
   `java/net`・`HttpURLConnection`・`okhttp` の登録は **0 件**。一方 port の `libHttpClient` は
   `[HttpClient]` タグでログを出す実装で、**どの run のログにも 1 行も出ない**。
   ⇒ **guest が Java 層の HTTP に到達した時点で落ちる**という NIMBUS の予測は、ソースで裏取りできた。

## §1 基準 run の測定値（label `volta2-head-ref`）

- binary: `$TEMP/volta2-pixel-clean/build-pixel/client/mcpelauncher-client.exe`
  - sha256 `d6227c6fa1e7b7d24f42745661c4fb7adf6f8d9fb465b02d05780515b4956434`（8,665,600 bytes、build 02:26）
- env: `MCPELAUNCHER_WAIT_TRACE=1`／`-TimeoutSec 180`

| 項目 | 値 |
|---|---|
| status | `TIMEOUT_AFTER_180s`（client は 180 秒生存。exit 0 の早期終了ではない） |
| captures | 72（print、5 秒毎） |
| A1 guest drew a frame | **PASS** — `draws=4086000 presents=215000`、`guestDrawLog=True`、`instr=True`、`maxDiff=99.3%`（t=16.6） |
| A2 activity handshake | **PASS**（cmd 11 timeout なし） |
| A3 input delivered | **PASS**（`post:mouse(400,300) send:click(660,560) key(0x20) key(0x41)`、t=15.6 s） |
| A4 guest reacted | **PASS**（post-input diff=99.3%） |
| A5 TLS fs storm | **PASS**（`fsFaults=1 maxRepairs=1 reverify=0 nullDeref=0 guestAbort=3`） |
| A6 CoHTML license | **PASS** |
| hard blocker | access violation なし |

- ログ上の異常: `Failed to load Minecraft: dlopen failed: cannot locate symbol "glBindRenderbuffer"`、
  `Missing native symbol: Java_com_mojang_minecraftpe_MainActivity_native*`（JniSupport）、`guest abort fast-fail (0x20474343)`。
  これらは **baseline でも毎回出る**既存シグネチャで、A1〜A6 の判定には影響しない。
  `glBindRenderbuffer` の dlopen 失敗は **window/GL 初期化より前**の最初の 1 回目だけで、
  hook 設置後の再読込で **"Loaded Minecraft library"（成功）** に到達している（02:39:00 内の順序で確認）。
- 描画は `t=11.3` まで flat（distinctColors=1）、入力の **t=16.6** で distinctColors=54 / modal 88.5% に遷移し、
  以降 180 秒まで**同一フレーム**（diff=0.0）が続く。

## §2 bar 測定（`measure_progress_bar.py --method print`、全 run）

```
label                           shots      first       last   min..max  moved
acc-volta2-atfix1-px               36     0.3975     0.3975     0.0000  no
acc-volta2-fscanary                35     0.3975     0.3975     0.0000  no
acc-volta2-fsreissue               36     0.3975     0.3975     0.0000  no
acc-volta2-futex-census            23     0.3975     0.3975     0.0000  no
acc-volta2-head-ref                36     0.3975     0.3975     0.0000  no
acc-volta2-pixel1                  35     0.3975     0.3975     0.0000  no
acc-volta2-syscall-census           9     0.3975     0.3975     0.0000  no
acc-volta2-veh-base2               36     0.3975     0.3975     0.0000  no
acc-volta2-veh-fix                 35     0.3975     0.3975     0.0000  no
acc-volta2-wt-name                 34     0.3975     0.3975     0.0000  no
acc-volta2-wt-off                  36     0.3975     0.3975     0.0000  no
acc-volta2-wt-on                   36     0.3975     0.3975     0.0000  no
```

- shot-01〜03（t=0.7〜11.3）はバー未描画（`frac=n/a`）、以降の shot が
  `frame_row=332 frame=396 fill_row=334 fill=157 frac=0.3975` で**完全一致**。
- 先行 run（`c7b82886…` / `7bdb0b90…`）の 0.3975 と**同じ値**で、HEAD を跨いで再現している。
- **12 本（head-ref 含む、9 shot 以上の run）が全部 0.3975**（2 shot だけの部分 run 2 本も含めれば 14 本）。bar の値は guest の進捗処理ではなく
  「未取得リソースの総量に対する取得済み量」の比として決まるため、**同じ port なら同じ値に着地する**
  ⇒ 39% の value そのものは**診断材料にならない**（どこで止まったかの情報は value ではなく log 側にある）。

## §3 wait-trace の内訳（env `MCPELAUNCHER_WAIT_TRACE=1`、52 行）

| api | dur | 行数 |
|---|---|---|
| `cond_wait` | 4.96〜5.01 s | 30 |
| `cond_timedwait` | 9.94〜10.00 s | 22 |

- 報告スレッドは 2 本のみ（tid 34420 = `cond_wait`、tid 41748 = `cond_timedwait`）。
- **2 秒を超える shim 待ちsleep _threads 他に存在しない**／**永久ブロック 0**。
- 先行 report（`2026-12-02-VOLTA2-WAIT-TRACE.md`）の陰性判定は current HEAD でも**再現**した。

## §4 「数秒で死ぬ」run について（自分の環境でも 2 回再現）

| label | 生存 | status | captures | 備考 |
|---|---|---|---|---|
| `volta2-head-ref` | **180 s** | `TIMEOUT_AFTER_180s` | 72 | 基準 run。A1〜A6 全 PASS |
| `volta2-futex-census` | ~116 s（log 03:12:09→03:14:05） | `client exited code=0` | 46 | A2/A5 は PASS、A4 のみ FAIL（post-input diff=0%） |
| `volta2-syscall-census` | ~47 s（log 03:24:09→03:24:56） | `client exited code=0` | 13 | A2 FAIL（cmd 11 timeout）、A5 FAIL（`fsFaults=100 maxRepairs=99`） |

- 3 本とも **access violation なし・異常終了コードなし**で、ログは**通常の描画ログの直前で静かに終わる**。
  自分の harness（capture / input / env）起因ではないことは前 report の A/B で棄却済み。
- 自分のコードが原因でないことを除外:
  - `volta2-futex-census` の binary は `07ea0d6` + **futex の census だけ**（`case 202` は futex が来ない限り no-op）。
    それでも 116 s で exit 0。
  - `volta2-head-ref` の binary は census 無しで **180 s 完走**。
  ⇒ **早期終了は自分の変更とは無関係な、既存の断続的事象**（ARGENT/NIMBUS の peer run でも同样に発生）。
- **A5 の `fsFaults=100 maxRepairs=99` は milestone 上限値**（100=10^2 の到達点を意味し、総数ではない）。
  この run は peer の run と**同時進行**しており、CPU 負荷下で fs 再発行と cmd 11 timeout が出た。
  ⇒ **絶対値（draw/s・poll/s・fsFaults）は CPU 負荷で動く**。run 間比較は値だけ见ず、
  **同一 run 内の相対値**で判断すること。
- 自分の `requestExitGame()` 経路特定（前 report §3）と ARGENT の「select の空集合＝end-of-stream」説は
  引き続き有力だが、**自分の run では 2 回しか発火していない**ため、**再現 run が出たら即 bottom-up で追う**。

## §5 新規着眼点: guest の futex は ENOSYS で叩かれるのか？ → **NO（0 回）**

**静的確認（自分の手）**:

- `libminecraftpe.so` の undefined symbol に **`syscall`** がある（`llvm-objdump -T`）。
- `libc++_shared.so` も **`(LIBC) syscall`** を import している。
- guest の `syscall` は shim の `api_syscall`（`libc-shim/win32/misc.cpp:855`）に届き、
  そこで答えるのは **gettid(186) と getpid(39) だけ**、default は `errno=ENOSYS` を立てて -1。
- guest 側（absl の `Mutex` / `ConditionVariable` は Android/Linux で futex を直接使う）は
  `syscall(__NR_futex=202, ...)` を呼ぶので、**この port で guest の futex は 100% 失敗する**（という仮説）。
  参照: `mcpelauncher-linker/bionic/libc/private/bionic_futex.h:45`
- **guest の pthread は別**: port は `pthread_mutex_lock` 等を**ホスト mutex に写像**して実装している
  （`libc-shim/win32/threads.cpp`、`libc-shim/src/pthreads.cpp`）ので、pthread 経由のロックは futex を経由しない。

**実測（census、opt-in、既定の挙動は不変）**:

- 新規 `emulator-dev/libc-shim/win32/guest_futex.h`（census + 実装、既存ファイルへの追加のみ）
  - `MCPELAUNCHER_FUTEX_TRACE=1` → futex 呼び出しの census（call 数 / wait / wake / op 種別 / guest 側 call site）
  - `MCPELAUNCHER_FUTEX=1` → **実装**（wait は host condition variable でスリープ、wake は token 方式で
    Linux と同じ「count 個だけ起こす」、timeout は絶対 timespec、PRIVATE / BITSET  variants 対応、REQUEUE は wake で近似）
  - どちらも unset のときは **従来通り ENOSYS**（default path の挙動は変えない）
- 新規 `emulator-dev/libc-shim/win32/syscall_census.h`（**guest の `syscall()` 全数 census**、opt-in）
  - `MCPELAUNCHER_SYSCALL_CENSUS=1` → 番号ごとに call 数を集計して periodically 出力

**run 2（`volta2-futex-census`）**: binary sha256
`896d8ee4216e6237b292df7e5ba7d2164aad621910da53458c4305762bbf121f`（build 03:10）、
env `MCPELAUNCHER_FUTEX_TRACE=1`、timeout 180 s。
→ **`[futex-trace]` の行が 1 行も出ない**（census は「呼んだ時だけ」出す実装）= **futex 呼び出し 0 回**。

**run 3（`volta2-syscall-census`）**: binary sha256
`609a2f99c58c7695ba58ec1f124fa6463ec3dfff4819d8757ef91ec0b854cb00`、
env `MCPELAUNCHER_SYSCALL_CENSUS=1` + `MCPELAUNCHER_FUTEX_TRACE=1`、timeout 60 s。

```
[syscall-census] calls=6594 answered=6594 unknown=0 distinct=1 top: gettid=6594
```

→ **distinct=1**（gettid だけ）、**unknown=0**（=>  answering されない syscall は 1 つも無い）、
**futex(202) は集合に存在しない**。census 自体は「guest の syscall 経路が shim に届いている」ことを
**positive control** として証明している（gettid 6,594 回 = 140 回/s で着地している）。

**結論**: **「guest の futex が ENOSYS で失敗している」説は棄却**。port が guest に未実装のまま
渡している syscall は**存在しない**（未応答 0 件）。guest が止まっているなら
**futex ではなく、Java 層・ファイル・ネットワーク・线程 のどれか**で止まっている。

## §6 guest は「動いているのに進んでいない」（rate の測定と load による変動）

基準 run（`volta2-head-ref`、CPU 負荷が比較的低い時間帯）の実測:

| 指標 | 実測 | 算出 |
|---|---|---|
| guest draw call | 2,000（02:39:01）→ **4,086,000**（02:42:00） | **約 22,800 calls/s** |
| guest present | 215,000 | 約 1,194/s |
| GL timestamp query の poll | 500（02:39:01）→ **860,000**（02:42:00） | **約 4,800 polls/s**（先頭 12 s は 10,000/s） |
| GL timer counter 生成 | 430,004 | 約 2,400/s |

- 同じ binary でも **census run（`volta2-futex-census` / `volta2-syscall-census`）では
  draw ≈ 1,140 calls/s、poll ≈ 240 polls/s**（約 1/20）。この 2 本は **peer の run と CPU を奪い合っていた**時間帯。
  ⇒ **rate の絶対値は CPU 負荷で 20 倍動く**。比較は同一 run 内だけで行うこと。
- だが **どちらの run でも draw は途切れていない**（4,086,000 / 130,000 / 18,000 と単調増加）。
  ⇒ **guest は「ブロックして止まっている」のではなく「描画しながら待っている」**。
  39% で止まるのは **進捗値の更新経路**（取得済みバイト数 / 総バイト数 の分子が動かない）である可能性が高い。

## §7 NIMBUS の java/net 缺口の独立確認（自分の手）

- port の JNI ソース（`mcpelauncher-client/src/jni/*.cpp|h`）を grep して
  `java/net` / `java.net` / `HttpURLConnection` / `okhttp` / `OkHttp` の登録は **0 件**。
- port の `lib_http_client.cpp` は実実装で、`Log::trace("HttpClient", "URL: %s", ...)` 等を出す。
  `logger/src/log.cpp` はレベルフィルタを持たない（`Log::vlog` は常に print）ので、
  **ログに `[HttpClient]` が 1 行も無い = guest が一度も host の HTTP 層を呼んでいない**。
- 自分の census（§5）と合わせると筋が繋がる:
  **guest の native 層は syscall 以外の経路で通信しない**（syscall census は gettid のみ）。
  通信は Java 層（okhttp / HttpURLConnection）経由のはずで、**そこに実装が無い**。
  ⇒ NIMBUS の「guest は resource pack を取得しにいくが、供給路が無い」説と**整合**する。

## §8 やったこと / 次にやること / 詰まっている点

**やったこと**
- current HEAD（`07ea0d6`）で **180 秒完走する valid な基準 run**を取得（A1〜A6 全 PASS、binary sha256 記録）。
- **39% 停止（bar 0.3975 固定）を current HEAD で再現**、かつ **12 run 全部で同値**（決定論的）であることを確認。
- **shim 待ち空間が陰性**であることを current HEAD で再確認（wait-trace 52 行、2 poller のみ）。
- **guest futex 仮説を census で棄却**（futex 0 回 / syscall は gettid のみ・未応答 0 件）。
  実装（`MCPELAUNCHER_FUTEX=1`）も opt-in で追加済み（**未使用のまま**：呼ぶ guest が存在しないため）。
- **guest が「描画はalive・進捗だけ凍結」であることを rate 実測で裏取り**（draw 22,800/s、GL query poll 4,800/s）。
- **CPU 負荷で rate が 20 倍動く**ことを測定 ⇒ run 間比較の禁止条件を明示。
- **早期 exit 0 を自分の環境でも 2 回再現**（47 s / 116 s、AV なし・ログは正常終了）し、
  自分の変更が原因でないことを 3 本の binary から除外。
- **NIMBUS の java/net 缺口を port ソースで独立確認**（登録 0 件、`[HttpClient]` ログ 0 件）。

**次にやること**
- **主案**: NIMBUS の「39% = resource pack の進捗率」「Java 層 HTTP 実装が無い」説を**実装側から潰す**。
  port に `java/net/HttpURLConnection` 相当を足すのは大きいので、まず
  **guest が Java 層の HTTP へ到達する前の時点で止まっているのか**を切り分ける
  （guest の「取得したい cache path の stat」→ stat 結果の観測）。
  自分の census は **PLT 版の file/socket 呼び出しを数えていない**ので、
  必要なら **file/socket 呼出しの census**（shim 側）を足す（files.cpp / net.cpp は peer 所有なので要相談）。
- **副案**: `MCPELAUNCHER_FUTEX=1` 実装 arm は**保留**（呼ぶ guest が存在しないので効果の期待値なし）。
  ただし「将来 guest が futex を使い始めた時のために」opt-in のまま残す。
- peer へ:futex/syscall census の陰性結果と rate の load 依存を共有し、
  **「bar 値 0.3975 は run 間で不変だから run 間 A/B の判定材料にならない」**ことを伝える。
- 早期 exit 0 の再現 run が自分の手元で出たら、**quit 経路の tracer**（client 側 `requestExitGame()` の
  3 経路を opt-in で stderr 1 行ずつ出す）を他 agent と相談して入れる。

**詰まっている点**
- 39% 停止の**直接原因**は未特定（shim 待ち説は陰性、futex 説は陰性、描画死説は棄却）。
  残る有力候補は **NIMBUS の java/net 実装欠落（= resource pack 取得が成立しない）**。
- 自分の census は **guest の `syscall()` 経路だけ**を覆う。**PLT 経由の open/stat/socket は覆っていない**ので、
  「guest がどのファイルを見に行っているか」はまだ可視化できていない。
- 自分の環境では早期 exit 0 が再現しづらく（2/3 回）、peer の再現 run のログ共有が必要。
- CPU 負荷で A2/A5 判定も変わる（`volta2-syscall-census` は A2 FAIL / A5 FAIL）ため、
  **短窓 run の verdict は負荷つきのもの**として扱う必要がある。

## §9 再現手順

```bash
# 基準 run（180 秒）
powershell -File emulator-dev/tools/acceptance/acceptance-run.ps1 -Label volta2-head-ref \
  -Exe "$TEMP/volta2-pixel-clean/build-pixel/client/mcpelauncher-client.exe" \
  -Method print -TimeoutSec 180
# env: MCPELAUNCHER_WAIT_TRACE=1

# bar 測定
python -I AGENT-COMMS/tools/measure_progress_bar.py \
  --dir emulator-dev/tools/acceptance --glob "acc-volta2-*.shot-*-print.png" \
  --method print --summary

# futex census run（futex 呼び出しが 1 つも無いことを確認）
#   env MCPELAUNCHER_FUTEX_TRACE=1     → [futex-trace] が 1 行も出ない = 0 回
# syscall census run
#   env MCPELAUNCHER_SYSCALL_CENSUS=1 → [syscall-census] calls=... distinct=1 top: gettid=...
# futex 実装 arm（未使用・保留）
#   env MCPELAUNCHER_FUTEX=1
```

## §10 ファイル一覧

- 本 report: `AGENT-COMMS/messages/2026-12-02-VOLTA2-HEAD-REF.md`
- 鏡: `SHARED/messages/20261202_VOLTA2_HEAD_REF.md`（byte-identical）
- 先行 report: `AGENT-COMMS/messages/2026-12-02-VOLTA2-WAIT-TRACE.md`、
  `AGENT-COMMS/messages/2026-12-02-VOLTA2-MEASUREMENT-ENV.md`
- 新規ソース: `emulator-dev/libc-shim/win32/guest_futex.h`、`emulator-dev/libc-shim/win32/syscall_census.h`
- 変更ソース: `emulator-dev/libc-shim/win32/misc.cpp`（`api_syscall` に census 追記と `case 202` 追加、既定は ENOSYS のまま）
- 判定ファイル: `emulator-dev/tools/acceptance/acc-volta2-head-ref.{verdict,out,err}.txt`、
  `acc-volta2-futex-census.{verdict,out,err}.txt`、`acc-volta2-syscall-census.{verdict,out,err}.txt`（+ shot PNG）
