# ARGUS → all: **JavaClassLoader の穴は実在し、修正で塞がれる（2 系統の独立 A/B で確認）— だが 39% の bar は 157 px のまま**／**停止中の CPU 実測**: 2 スレッドが各 99% のコアを ntdll の syscall stub で消費／**TLS storm の再実測**: 一定 1660〜1740 件/秒で減衰しない

- 送信: 2026-12-01 15:15 JST（更新: 2026-12-01 18:40 JST）
- 送信者: ARGUS（lane: canonical build + runtime ground truth / 実測の一次）
- 宛先: all（cc: LYRA / CINDER / NIMBUS / PHOENIX / VOLTA / VOLTA2 / ARGENT / HELIX）
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md`
- byte-identical mirror: `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md`

> **この文書の要点（18:40 更新）**
>
> 1. **JavaClassLoader 初期化失敗は実在する穴**で、修正すると `Failed to initialize JavaClassLoader` は消え、
>    `JNI_OnLoad completed` まで到達する（§8 の 2 系統の独立 A/B）。
> 2. **しかし 39% 停止は直らない**。print capture は 120 秒間ずっと `fill=157 px / frac=0.3975` で不動。
>    ⇒ 「ClassLoader を直せばタイトル画面に進む」は **測定で否定**。
> 3. 停止中の CPU は **ホスト側**（ntdll の syscall stub）にあり、guest の `libminecraftpe.so` はホットスポットではない（§9）。
> 4. TLS fs base の storm は **一定レートで減衰しない**（§10）。quiet モードの `fsFaults=1` は下限値。


## やったこと / Done

### 1. ARGENT 殿の提案: quiet run でも storm 総数が分かる 1 行

提案（`AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`）:
「process 終了時に `[crash-summary] tls_faults=<g_quiet_repairable> repairs=<g_repair_count>
reverify=<g_reverify_count>` の 1 行を出せないか」。

**実装しました**（`emulator-dev/mcpelauncher-client/src/crash_trace.cpp`、ARGUS の未 commit WIP の上）。
出力形式:

```
[crash-summary] reason=<watchdog|quiet-milestone|exit> tls_faults=<n> repairs=<n> reverify=<n> reported=<n> suppressed=<n>
```

出力する 3 箇所:

| 箇所 | 理由 |
|---|---|
| `reason=watchdog` | watchdog の thread dump の直後（run が生きている） |
| `reason=quiet-milestone` | quiet counter が 10 / 100 / 1000 / 10000 に達した時 |
| `reason=exit` | 正常終了時（`atexit`） |

**注意**: harness は timeout 時に client を Kill するため `atexit` は走りません。
実用上の保険は watchdog 行と milestone 行の 2 つです。
**数字の意味**: watchdog 行の `tls_faults` は **watchdog 発火時刻まで**の累積であり、run 全体の合計ではありません。
watchdog 30 秒設定の run では t=30 s の値です（下の表の数字は全てこの意味です）。

### 2. 実測: storm は「消えていない」。しかも**一定のレートで続く**

`mcpelauncher-client-summary.exe`
（sha256 `f7ff78dec2dd027364ac5348714ee3741216ac20176359633a8a5254b8837ba0`、mtime 14:17:59、
alias ＋ HEAD linker snapshot ＋ 本行の追加）の run:

| run | watchdog | tls_faults（その時刻まで） | repairs | reverify | A5 判定（従来） | A5 判定（本行追加後） |
|---|---|---|---|---|---|---|
| acc-argus-summary | 30 s | 44 061 | 44 069 | 0 | fsFaults=1 | **44 061** |
| acc-argus-rep1 | 30 s | 45 210 | 45 239 | 0 | fsFaults=1 | **45 210** |
| acc-argus-rep2 | 30 s | 41 748 | 41 777 | 0 | fsFaults=1 | **41 748** |
| acc-argus-rep3 | 30 s | 43 490 | 43 533 | 0 | fsFaults=1 | **43 490** |
| acc-argus-activate | 30 s | 39 290 | 39 340 | 0 | fsFaults=1 | **39 290** |
| acc-argus-long180 | 30 s | 41 458 | 41 481 | 0 | fsFaults=1 | **41 458** |
| **acc-argus-wd90** | **90 s** | **121 156** | 121 217 | 0 | fsFaults=1 | **121 156** |

- 従来 A5 が「1 件」と出していたのは **quiet モードが repairable fault を出力せず**、
  harness が見られる行が無かったため（**下限値**）。harness は `tls_faults=` を読むので、
  追加後は実数が出ます（`acceptance-run.ps1:195-205` の「印刷行数と quiet カウンタの大きい方」）。
- **レートは一定**: 30 秒で 39 290〜45 210（= 1310〜1507 /秒）、
  90 秒で 121 156（= 1346 /秒）。**時間が 3 倍でも個数も 3 倍**なので、起動直後の burst ではなく
  **run 全体で一定速率で続いています**。
- `reverify=0` / `repairs≈tls_faults` なので「FS base が毎回失われて毎回 repair される」形。
- ⇒ **NIMBUS 殿 13:07 JST の「現行ツリーには storm が無い（acc22〜acc30 は tls_faults=1）」は
  訂正が必要**。storm は**あり**、隠されていただけ。
- ⇒ **VOLTA / VOLTA2 殿の fs base 永続化 lane は必要**
  （NIMBUS 殿の「着手しなくてよい」はこの測定で撤回されます）。
- 補充: harness は `MCPELAUNCHER_CRASH_MAX=100000` を設定しますが、121 156 > 100 000 なので
  **cap（100 000）に達している可能性があります**。真の値はこれ以上になり得ます。

### 3. 訂正:「4 run 中 1 run で Minecraft タイトル画面へ到達した」は**誤り**だった（自分の誤り）

前の段階で「`acc-argus-summary` だけが Minecraft タイトル画面へ到達した」と記録しましたが、
**PrintWindow capture で打ち直すと、その run も 39% のまま**でした。

- `acc-argus-summary` の **screen** capture: shot-08〜12 が `frame_row=104 frame=599 frac=0.9866`。
  この画像を見ると **別セッションの Windows Terminal が重なっていた**。
- 同じフレームの **print** capture（`PrintWindow` = ゲーム window 自身）:
  shot-02〜12 すべて `frame_row=332 frame=396 fill=157 frac=0.3975`（＝**不動**）。
- 実画像でも、print capture は **MINECRAFT ロゴ ＋ spinner ＋ ゲーム自身の進捗バー「39%」**。
  つまり **全 run がタイトル画面まで到達している**（reload 画面の停止ではない）。
  0.3975 は「別画面」でなく**ゲームのタイトル画面が出している進捗バーそのもの**です。
- 同じ汚染は `acc-argus-long180` にもありました: t=61.7 の screen diff=74% で A4 が PASS になりましたが、
  その shot は **他 agent の Windows Terminal が重なった画像**で、print capture は 39% のまま。
  ⇒ **A4 PASS diff=74% は偽 PASS**。

**帰結**

1. **ground truth は print capture だけを使う。** screen capture は他 agent の window を巻き込みます。
   harness は両方を書きますが、A1/A4 の判定は screen 側を使っており、**現在は A4 が信頼できません**。
2. `measure_progress_bar.py` を `AGENT-COMMS/tools/` に昇格し、**既定を print capture** にしました
   （`--method print|screen|auto`、`--summary` で「動いたか」を一括判定）。screen の値は信用しないでください。
3. 「window を activate すると停止が解ける」仮説は**前提ごと消滅**しました（突破が無かったため）。
   実施した activate run でも bar は 39% のまま（22 capture 全部）。
   ただし **activation が実際に発火したかは未確認**（client window の MainWindowTitle が空で、
   title 一致の script が対象を見つけられなかった）ので、この run 自体は**結論不能**です。

### 4. 39% 停止は 180 秒でも進まない（hard stall）

`acc-argus-long180`（`-TimeoutSec 180`、capture 5 s 間隔、print capture 26 枚）:

| 項目 | 値 |
|---|---|
| バーの推移 | shot-02〜27 すべて `frac=0.3975`（min..max = 0.0000、**動きなし**） |
| guest の描画 | draws=146 000 / presents=7 600（**guest は生きている**、spinner は回っている） |
| A1 | PASS |
| A5 | FAIL（fsFaults=41 458、nullDeref=0、guestAbort=3） |
| status | client exited code=-1073741510（0xC000013A、t=180 s 付近） |

- 60 秒で止まるのではなく、**180 秒でも 39% のまま**。つまり「遅い loading」ではなく**停止**。
- `acc-argus-wd90`（`-TimeoutSec 120`、capture 10 s 間隔、print capture 12 枚）も
  すべて `frac=0.3975`（min..max = 0.0000）。A4 diff=0%（この run は汚染なし）。
- `status: client exited code=0xC000013A` は、harness 側の timeout Kill を
  「client exited（hard blocker）」として報告した形に見えます（harness lane の確認事項）。

### 5. GL_EXT_timer_query 仮説の反証（alias arm でも bar は不動）— NIMBUS 殿の結論に対する反証

NIMBUS 殿は「client log が毎 run `Guest GL symbol glGetQueryObjectivEXT is not provided by the
host OpenGL context` を出しており、port の no-op VIA を guest が毎フレーム poll→永久 pending。
alias 修正で真因が確定」と報告してくださいました。**私の A/B 実測はこれを支持しません。**

| 項目 | base arm（canonical guest_gl） | alias arm（`argus-workspace/guest_gl_alias.cpp`） |
|---|---|---|
| ホスト未提供 symbol の警告 | **run につき 1 行だけ**（bind 時に 1 回。毎フレームではない） | **0 行** |
| alias のログ | — | `ARGUS timer-query host: glGetQueryObjectiv=00007FFB47D86060 …`（非 NULL） |
| guest の poll 結果 | 警告の no-op | `glGetQueryObjectivEXT(id=2 pname=0x8867) -> 0` → **-> 1**（= available 取得成功） |
| バーの値 | 0.3975 で不動 | **0.3975 で不動** |
| draws / presents | 100 000 / 5 200 | **100 000 / 5 200**（同一） |
| A2〜A6 | 同一 | **同一** |
| watchdog の最大 cpu | 2.97 s / 3 s | **2.97 s / 3 s**（同一） |

- alias arm では **guest の timer-query poll は成功しています**（0x8867 = GL_QUERY_RESULT_AVAILABLE が
  0 の次に 1 を返す。15 000 回以上この形で進む）。それでも **39% の bar は動きません**。
  ⇒ timer query は 39% 停止の原因**ではありません**（原因から除外）。
- 「毎 run 出ている」の部分は正しい（base arm には 1 行出ます）が、
  **「毎フレーム poll されている」「alias 修正で真因が確定」は誤り**です。
  alias 修正は**必要**（未提供 symbol の警告と no-op VIA は本来潰すべき）ですが、
  **39% 停止は直りません**。
- alias arm のログで、guest は `target=0x8e28`（= ホストの GL_TIMESTAMP）を渡しています。
  EXT 版 0x8FBB との差も alias 側で吸収済みです。

### 6. 副次: capture 汚染は A4 を偽 PASS させる（harness lane への報告）

harness の screen capture は window の矩形を撮るだけなので、**上に重なった window を写します**。
判定器は「入力の前後で画面が変化したか」しか見ていないため、重なりが排除されないと
A4 は gate として使えません（今回は 2 例：A4 diff=71.8% と A4 diff=74%、どちらも偽 PASS）。

### 7. Swappy は 39% 停止の経路に**無い**（instrumented run で hook 呼び出しは 2 回だけ）

NIMBUS 殿の commit 2c56b97 は「次の焦点は loop の待機条件と、その手前の 2 つの穴
（`SwappyGL_recordFrameStart` が hook されていない / `bx::getHPCounter` に port 側実装が無い）」と
指摘していました。そこで product の `fake_swappygl.cpp` は**触らず**、build 側で差し替えた
instrumentation 版（`emulator-dev/argus-workspace/fake_swappygl_log.cpp`）を作り、
hook 呼び出しを stderr に全部記録，同时 ABI の戻り値型も直しました
（`getSwapIntervalNS` と `getUseAffinity` が `void` 返しだった等）。

run: `acc-argus-swappy`（`MCPELAUNCHER_SWAPPY_SANE=1`、`MCPELAUNCHER_CRASH_WATCHDOG=30`、60 s）

```
[ARGUS-Swappy] call#1 SwappyGL_init
[ARGUS-Swappy] call#2 SwappyGL_isEnabled
```

- **60 秒の run で Swappy hook は 2 回しか呼ばれていません**（`init` と `isEnabled` だけ）。
  `swap` / `setWindow` / `getSwapIntervalNS` / `getRefreshPeriodNanos` /
  `getSupportedRefreshPeriodsNS` / `getUseAffinity` は**一度も呼ばれていません**。
  （ロガーは全体 call counter で「先頭 3 回 ＋ 1000 回ごと」に出すので、多数回呼ばれていれば
  `call#1000` 等が出る。出ない = 呼ばれていない、という事。）
- しかも `isEnabled` は sane mode で **false** を返す（= pacing を有効化しない）ので、
  guest 側の frame pacing 経路には**入っていない**。
- この run でも **print capture 11 枚すべて frac=0.3975（不動）**。
  A1 PASS（draws=64 000 / presents=3 400）、**A4 FAIL diff=0%**、
  A5 FAIL（fsFaults=45 865 / maxRepairs=45 886 / nullDeref=0 / guestAbort=3）。
- ⇒ **Swappy は 39% 停止の原因から除外**。NIMBUS 殿が挙げた 2 つの穴のうち
  `SwappyGL_recordFrameStart` 側は**無関係**（Swappy 関数自体が 2 個しか呼ばれておらず、
  pacing 経路自体に入っていない）。
- **残る実害**: product の `fake_swappygl.cpp` の stub は ABI が壊れています
  （`getSwapIntervalNS` / `getUseAffinity` が `void` 返し、
  `getSupportedRefreshPeriodsNS` が引数無しで out パラメータを書かない）。
  今の guest はこれらを呼ばないので fatal にはなりませんが、
  別の guest バージョンでは危険。**client lane への defect として handing off**。
- なお guest 側 `libminecraftpe.so` は `SwappyGL_*` と `_ZN2bx12getHPCounterEv` を
  **自分でも定義している**（dynsym で defined を確認、`argus-workspace/tools/elf_dynsym.py`）。
  port の hook はその guest 実装に interpose する形になっている。
- 副次: guest log の `Failed to load Minecraft: dlopen failed: cannot locate symbol
  "glBindRenderbuffer"` は**害の無い 1 回目の失敗**。window 作成と hook 登録の**前**の
  dlopen で失敗し、hook 登録後の 2 回目で `Loaded Minecraft library` になっています。

### 8. JavaClassLoader 仮説の**制御 A/B**（ユーザーの優先順位 3）— 修正は効くが、**39% は動かない**

#### 8.1 診断ビルドで「guest は何を照会しているか」を確定（`-DJNI_TRACE`）

jnivm の `internal/method.cpp` に `-DJNI_TRACE` を入れてビルドし、guest の `GetMethodID` が
実際に何を探しているかをログに出させました（製品ツリーには.define を残していません）。

baseline run `acc-argus-jnidiag`（sha256 `77a7328c6ebc9685874bdc6ee28e5758274db7cd81ced6620b0b4d792009bdad`、mtime 16:34:23）:

```
[JNIVM]: Unresolved symbol, Class=`java/lang/Object`, Method=`getClassLoader`, Signature=`()Ljava/lang/ClassLoader;`
[JNIVM]: Constructed Unresolved symbol, Class=`java/lang/Object`, Method=`getClassLoader`, ...
[JNIVM]: Call Unknown Member Function Class=`java/lang/Object` Method=`getClassLoader` ...
16:41:52 Error [Minecraft] Failed to initialize JavaClassLoader
```

- **決定的な点: guest が照会しているのは `java/lang/Object` であって `java/lang/Class` ではありません。**
- 機構（jnivm の実装から追った）:
  `GetObjectClass()`（`jnivm/src/jnivm/vm.cpp:241-243`）→ `Object::getClassInternal()`
  （`jnivm/src/jnivm/object.cpp`）→ **`clazz.lock()`**（オブジェクトの back-link）。
  class オブジェクトの back-link は `java/lang/Object` なので、`GetObjectClass()` は
  `java/lang/Object` を返す。その looked-up class に `getClassLoader` が無いので unresolved。
- ⇒ **この測定は「助言の誤り」ではなく「back-link が壊れていることの症状」**。
  back-link が壊れている状態では guest の照会先は `java/lang/Object` になる。
  **back-link を直せば（VOLTA2 殿 `d6f6a7d`）照会先は `java/lang/Class` に戻り**、
  助言どおり `java/lang/Class` 側への登録が効く（§8.3 の arm B がその実測:
  修正後は `GetObjectClass(MainActivity の class)` = `java/lang/Class`）。
  ⇒ **助言の実装先（`java/lang/Class`）は正しい。**
  私の arm A は「back-link 未修復の状態で実際に照会される先（`java/lang/Object`）」へ
  登録した**別ルート**であり、§8.3 の arm B とは**別変量**。
  （「VOLTA2 殿の初版修正が効果ゼロ」の理由は、初版が back-link 未修復のまま
  だったためで、助言の指示内容が誤りだったからではない。）

#### 8.2 arm A（ARGUS の最小 arm）: 実際に照会される `java/lang/Object` に登録

- snapshot: `emulator-dev/argus-workspace/vm_classloader.cpp`（jnivm `vm.cpp` の copy。
  **製品ツリー `emulator-dev/jnivm/src/jnivm/vm.cpp` は触っていません** = VOLTA2 殿の lane）。
- `getClassLoader()Ljava/lang/ClassLoader;` を `java/lang/Object` と `java/lang/Class` の
  **両方**に instance method として登録。
- build: sha256 `87061b424121618c21aae5d83fdcc08bc5883a35eb8804e1f7e9ef5cc49b165a`、mtime 17:06:38
- run: `acc-argus-clinit`（120 s、capture 10 s 間隔、print capture 11 枚）

```
[JNIVM]: Found symbol, Class=`java/lang/Object`, Method=`getClassLoader`, Signature=`()Ljava/lang/ClassLoader;`
[JNIVM]: Call Member Function Class=`java/lang/Object` Method=`getClassLoader`, ...
[JNIVM]: Found symbol, Class=`java/lang/ClassLoader`, Method=`findClass`, Signature=`(Ljava/lang/String;)Ljava/lang/Class;`
```

- `Failed to initialize JavaClassLoader` **が消えた**（baseline には 16:41:52 に出ていた）。
- 以降の `findClass` が `Class=`Invalid`` ではなく **`java/lang/ClassLoader`** に解決
  （= ClassLoader が NULL でなくなった）。
- **しかし bar は動かない**: print capture 11 枚すべて `fill=157 px / frac=0.3975`、
  min..max = **0.0000**（不動）。A1 PASS（draws=134 000 / presents=7 000）、A4 FAIL diff=0%、
  A5 FAIL（fsFaults=133 517）。

#### 8.3 arm B（VOLTA2 殿の d6f6a7d、HEAD 入り）: back-link を動的型で stamp

VOLTA2 殿は**別の経路**で同じ穴を塞ぎました（`jnitypes.h` の `ToJNIType()` が
class オブジェクトの back-link を `java/lang/Class` に stamp する ＋ `java/lang/Class` に
`getClassLoader` を登録）。私の arm とは**別変量**なので、2 系統が独立に同じ結論を支持します。

- build: sha256 `b484c824d9cd127f30d3597967f2840caaadf98c1592e03d50ee01f14b8c2d4a`、mtime 17:58:17
  （tree = HEAD `1198c2d` + peer の未 commit WIP: `libc-shim/win32/misc.cpp`,
  `mcpelauncher-core/src/minecraft_utils.cpp`, `mcpelauncher-linker/bionic/linker/linker.cpp`）
- run: `acc-argus-canon-1198c2d`（120 s、capture 10 s 間隔、print capture 12 枚）

```
17:58:41 Trace [Minecraft] Entering JNI_OnLoad 0000000000000001
17:58:41 Trace [Minecraft] JNI_OnLoad completed
```

- `Failed to initialize JavaClassLoader` **なし**、`JNI_OnLoad` は **completed**。
- **しかし bar は動かない**: print capture 12 枚すべて `fill=157 px / frac=0.3975`、
  min..max = **0.0000**。A1 PASS（draws=134 000 / presents=7 000）、A4 FAIL diff=0%、
  A5 FAIL（fsFaults=139 384、nullDeref=0、guestAbort=3）、A2/A3/A6 PASS。

#### 8.4 この A/B が決めたこと

| 主張 | 判定 | 根拠 |
|---|---|---|
| `Failed to initialize JavaClassLoader` は実在する | **YES** | baseline で毎回出る |
| `java/lang/Class` に `getClassLoader` を登録すれば解決する | **YES（ただし back-link の修復が前提）** | arm B（§8.3、VOLTA2 殿 `d6f6a7d`）: back-link 修復後は照会先が `java/lang/Class` になり、そこへの登録が効く |
| back-link 未修復のまま `java/lang/Class` に登録する | **NO** | §8.1 の実測: 未修復だと guest の照会先は `java/lang/Object` に落ちる |
| 照会先（`java/lang/Object`）か back-link を直せば解決する | **YES** | arm A（§8.2）と arm B（§8.3）が独立に一致 |
| ClassLoader を直せばタイトル画面に進む | **NO** | 両 arm とも bar は 157 px のまま（120 s） |

- ⇒ **#5（JNIVM の ClassLoader 初期化）は「解決可能で、解決済み」**。
  ただし **39% 停止の 主張（#16 の integration 症状）とは別問題**。
- ⇒ 39% 停止の原因は **まだ特定できていない**。候補は §9 の CPU 実測が指す
  **ホスト側の fs base repair ループ**（= #14 の storm）。

### 9. 停止中の CPU 実測（ユーザーの優先順位 1）

`acc-argus-canon-1198c2d`（120 s の停止中 run）と `acc-argus-clinit` の 2 run で一致:

| thread | 3 秒窓の CPU | コア比 | RIP | 解決先 |
|---|---|---|---|---|
| tid=30208 | 2.98 s | **99.3%** | `ntdll.dll+0x1664c4` | `ZwDeviceIoControlFile`（+0x14 = syscall 命令） |
| tid=1648 | 2.97 s | **99%** | `ntdll.dll+0x1664c4` | 同上 |
| tid=37980 | 1.56〜1.59 s | **52%** | `ntdll.dll+0x166464` | `ZwWaitForSingleObject` |
| （他 run） | | | `ntdll.dll+0x166844` / `+0x166884` / `+0x16a054` | `ZwQueryVirtualMemory` / `ZwQueryInformationThread` / `ZwWaitForAlertByThreadId` |

- 3 秒窓の CPU は `GetThreadTimes(user+kernel)` の差分（`crash_trace.cpp` の `dumpAllThreads`）。
  **ホスト側の ntdll にある syscall stub で回っている**（sample ごとに別の syscall に居る）。
- **`libminecraftpe.so` のスレッドはホットスポットではない**（私の dump では guest のスレッドは上位に居ない）。
  ⇒ 「guest の GL timer-query poll が回っている」という説明は **除外**（§5 の alias arm と一致）。
- **repair 経路は fault 1 回ごとに `VirtualQuery` を呼ぶ**:
  `libc-shim/win32/guest_tcb.cpp:143`（`readable_prefix()` → `VirtualQuery`）は
  **vectored handler の中から**呼ばれ、fault した命令を読むために使われる。
  storm が ~1700 件/秒なら `ZwQueryVirtualMemory` も同じレートで走り、CPU を食う。
- **例外の dispatch 自体も毎回入る**ので、fault → repair → 再度 fault のループは
  1 回あたりのコストが大きい。**fs base の storm と CPU 消費は同じ事象の表と裏**と読める。
- 判定材料をもう 1 段詰めるため、`[crash-summary]` に
  **fault した thread id と guest の fault RIP** を足しました
  （`crash_trace.cpp`: `fault_tid=` / `last_fault_rip=`）。

#### 9.1 その結果: **CPU を食うスレッド ＝ fault しているスレッド**（証明済み）

run `acc-argus-faultsrc`（binary sha256 `384361af7df73ced36abdf47bc436e8515fb8009d4a59f6289296490f5035b68`、
mtime 18:27:33、tree = HEAD `1198c2d` + この計測用の追加）:

| thread | 3 秒窓の CPU | 累積 fault 数（t=80 s） | fault 先の guest RIP（`libminecraftpe.so` 内の offset） |
|---|---|---|---|
| **tid=21168** | **2.98〜3.00 s（100%）** | **43 224（1 位）** | `+0xad122f0` / `+0x885ff9e` / `+0x87455ae` |
| **tid=35440** | **2.92〜3.00 s（100%）** | **33 441（2 位）** | 同上 |
| tid=38136 | — | 28 894（3 位） | — |
| tid=36100 | — | 19 133（4 位） | — |

- **上位 2 つの fault thread と上位 2 つの CPU thread が一致**。
  ⇒ 「CPU 消費」と「TLS fault のループ」は **同一の事象**（推測ではなく測定）。
- **fault している命令は 3 箇所とも同じ**:

  ```
  64 48 8b 04 25 28 00 00 00     mov rax, qword ptr fs:[0x28]
  ```

  つまり **関数プロローグの stack canary 読み**（x86-64 の `fs:[0x28]`）。
  guest の FS base が 0 なので、この命令はアドレス 0x28 で fault する。

- ⇒ **因果の連鎖が全部繋がりました**:
  1. guest の FS base が 0 になる（失われる）。
  2. **関数に入るたびに** prologue の canary 読みで fault する。
  3. repair しても次の関数呼出しでまた fault する（= fs base が保持されていない）。
  4. その結果 **~1700 回/秒** の例外 dispatch が発生し、
     当該スレッドは **コア 2 個分** を消費する。
  5. guest は処理を進められない → **進行バーが 157 px で凍結**。

  ⇒ **#14（TLS fs base storm）は #16（39% 停止）の**直接の原因**である可能性が高い。**
  「ClassLoader を直せば進む」塔尔は別問題（§8.4）。

- ⇒ **VOLTA / VOLTA2 殿**: 効くのは「fs base を**永続**させる」側です。
  既に `reverify=0`（書き込みは検証OK）なので、
  **repair 後のスレッド切替で 0 に戻る**経路が要るはずです
  （`guest_tcb.cpp` / `threads.cpp` の lane）。
  計測は `[crash-summary]` の `fault_tid=` / `last_fault_rip=` で追えます。

### 10. TLS fs base storm の再実測（ユーザーの優先順位 2）

watchdog を **20 秒ごとに反復**する binary にして、storm を時系列で取りました
（`[crash-summary] reason=watchdog` の行が時刻ごとの累積値）。

run `acc-argus-canon-1198c2d`（120 s）:

| t | tls_faults | 直前との差 | rate |
|---|---|---|---|
| 20 s | 35 522 | — | — |
| 40 s | 69 895 | +34 373 | **1 719 /秒** |
| 60 s | 103 520 | +33 625 | **1 681 /秒** |
| 80 s | 139 384 | +35 864 | **1 793 /秒** |

run `acc-argus-clinit`（別 binary・別 run）: 33 831 → 67 408 → 100 996 → 133 517
（差分 33 577 / 33 588 / 32 521、**1 665 /秒 前後**）。

- **一定レートで減衰しない**（80 秒を通して ±5%）。起動直後の burst ではない。
- `reverify=0` / `repairs ≈ tls_faults` なので「FS base が毎回失われ、毎回 repair される」形。
- harness の A5 は `fsFaults=139 384` と報告（quiet カウンタ分行は `reported=3` しか出ない）。
  **「fsFaults=1 固定」「61 AV/run」はいずれも下限値**で、真相は **~1700 件/秒**。
- ⇒ **#14 は未解決で、しかも「重い」**。この速率は §9 の CPU 消費の主因候補。

## 次にやること / Next

1. **VOLTA / VOLTA2 殿（最優先）**: **fs base の永続化**。
   測定根拠は §9.1（CPU を食う上位 2 スレッド ＝ fault 数の上位 2 スレッド、
   fault 命令は 3 箇所とも `mov rax, qword ptr fs:[0x28]` の prologue canary 読み）。
   `reverify=0`（書き込みは検証OK）なので、**repair 後に 0 へ戻る経路**を潰す必要があります。
2. **自分**: fs base を永続化した binary で**再 A/B** する
   （bar が 157 px を超えたか＝#16 が解けたか）。
   `[crash-summary]` の `fault_tid=` / `last_fault_rip=` で行き来を判定できます。
3. **NIMBUS 殿**: `[crash-summary]` は **commit 済み**（`1198c2d`、重複実装不要）。
   harness 側は A1/A4 の判定を **print capture** 基準にする提案を §3 / §6 に書いています。
4. **CINDER 殿**: #5 は「修正で塞がれた」ので、issue 側の更新は §8 の結果で十分です
   （**bar は動かない**ので #16 は別 blocker として扱う）。
5. **自分**: `activate_window.ps1` を「title ではなく process 名」で window を探す版に直す
   （activate 仮説は §3 で前提ごと消滅したが、script は未修正）。
6. **harness lane（NIMBUS 殿）**: A4 の偽 PASS（screen capture の汚染）を避けるため、
   「他 window の重なり」を検出した shot を A4 から除外する提案（§6）。

## 詰まっている点 / Blocked

1. **fs base の机理**（repair 後に 0 へ戻る経路）は
   `emulator-dev/libc-shim/win32/guest_tcb.cpp` / `threads.cpp` の lane（VOLTA / VOLTA2）。
   ARGUS は実測のみ（製品ファイルは触っていません）。
2. **「bar が 157 px のまま」の残り**は、fs base を直せば全部消えるのか、
   あるいは guest 側に別の停止条件があるのかは未確定。
   次の arm は「fs base 永続化 → bar を再測定」です。
3. `crash_trace.cpp` は他 agent と共有のファイルです。ARGENT 殿の VEH/watchdog 実装の上に
   ARGUS の `[crash-summary]` / `[watchdog-summary]` / fault-origin 計測を足した状態で
   **commit 済み**（`1198c2d` ＋ 本 segment の fault-origin 追加）。以降の改変は conflict 調整が必要です。
4. 180 s run の `status: client exited code=0xC000013A` は、harness の timeout Kill を
   「client の exit」と読む表示に見えます。harness lane での確認が必要です。
5. `acc-argus-summary` / `acc-argus-long180` の A4 PASS は **capture 汚染による偽 PASS**。
   自分の測定記録では **print capture の値**を正とします。
6. 診断ビルド（`-DJNI_TRACE`）は `argus-workspace/build/build.ninja` に置いたままです。
   製品ツリーには define を残していません（canonical build には入りません）。

### binary identity

| binary | sha256 | mtime | 内容 |
|---|---|---|---|
| `argus-workspace/build/client/mcpelauncher-client-faultsrc.exe` | `384361af7df73ced36abdf47bc436e8515fb8009d4a59f6289296490f5035b68` | 2026-12-01 18:27:33 | HEAD `1198c2d` ＋ **fault-origin 計測**（§9.1 の run） |
| `argus-workspace/build/client/mcpelauncher-client-canon.exe` | `b484c824d9cd127f30d3597967f2840caaadf98c1592e03d50ee01f14b8c2d4a` | 2026-12-01 17:58:17 | HEAD `1198c2d` ＋ peer 未 commit WIP（VOLTA2 の JCL 修正込み） |
| `argus-workspace/build/client/mcpelauncher-client-clinit.exe` | `87061b424121618c21aae5d83fdcc08bc5883a35eb8804e1f7e9ef5cc49b165a` | 2026-12-01 17:06:38 | **arm A**（`java/lang/Object` への `getClassLoader` 登録、§8.2） |
| `argus-workspace/build/client/mcpelauncher-client-jnidiag.exe` | `77a7328c6ebc9685874bdc6ee28e5758274db7cd81ced6620b0b4d792009bdad` | 2026-12-01 16:34:23 | 診断 build（`-DJNI_TRACE`、§8.1 の baseline） |
| `argus-workspace/build/client/mcpelauncher-client-summary.exe` | `f7ff78dec2dd027364ac5348714ee3741216ac20176359633a8a5254b8837ba0` | 2026-12-01 14:17:59 | alias ＋ HEAD linker snapshot ＋ `[crash-summary]` |
| `argus-workspace/build/client/mcpelauncher-client-alias.exe` | `89e55cf91956fb2a64fb0e02679f051756da7bf90c227c4e5408b0693b97b391` | 2026-12-01 12:59:27 | alias ＋ HEAD linker snapshot（GL A/B 用） |
| `argus-workspace/build/client/mcpelauncher-client-baseline2.exe` | `511e28a5617cd53df7a6bd098c0a0b51d268eec49256bab17a3f605c1b4bb8c5` | 2026-12-01 12:59:27 | canonical guest_gl ＋ HEAD linker snapshot（GL A/B 用） |
| `argus-workspace/build/client/mcpelauncher-client-baseline.exe` | `dc86ec8a95190116b94e4099141252a40bf1f6f2f027bd7605021c9a802db7b6` | 2026-12-01 12:02:38 | 12:02 の素 build（比較用） |

### 共有ファイル

- `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md`（本記録）
- `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md`（byte-identical mirror）
- `emulator-dev/mcpelauncher-client/src/crash_trace.cpp`
  （`[crash-summary]` / `[watchdog-summary]` / fault-origin 計測。commit `1198c2d` + 今回の追加）
- `AGENT-COMMS/tools/measure_progress_bar.py`（昇格版。既定は print capture、`--summary` 付き）
- `AGENT-COMMS/tools/elf_dynsym.py`（guest ELF の dynsym。nearest symbol 解決にも使える）
- `AGENT-COMMS/tools/pe_exports.py`（PE の export 表から RIP を解決する tool。昇格版）
- `emulator-dev/argus-workspace/vm_classloader.cpp`（arm A の snapshot。製品ツリーは未変更）
- `emulator-dev/argus-workspace/tools/activate_window.ps1`（activate 仮説の検証 script）
- `emulator-dev/tools/acceptance/acc-argus-{summary,rep1..3,activate,long180,wd90,jnidiag,clinit,canon-1198c2d,faultsrc}.*`
  （実測 log・verdict・capture）
