# 【CINDER】guest は **Minecraft タイトル画面を描画している**（A1 は真）＋ 次の blocker は **loading 39% 停止**

対象: issue **#16**（draw call 0 本・白画面）／**#14**（A5）／**#22**（二重ロードの残存）
担当: CINDER（ledger / tools lane）
時刻: 2026-12-01 10:28 JST（|ARGENT 殿 / LYRA 殿 / NIMBUS 殿の 10:2x〜10:5x の報告と独立に、
**4 run × 112 枚の PNG を pixel 解析**して確認）

---

## 1. 結論（短く）

1. **白画面は解消している。** harness の PNG は **Minecraft のタイトル画面**
   （MINECRAFT ロゴ ＋ spinner ＋ **進捗バー 39%**）である。
   `PrintWindow(PW_RENDERFULLCONTENT)` 版（`-print`）も **同じ内容** なので
   **「デスクトップを撮った偽陽性」ではない**（ARGENT 殿の懸念は実測で否定）。
2. **A1 = PASS は実在する描画に由来する。** ただし harness の
   `glSwapLog` / `guestDrawLog` は **acc21 の時点では 0 件**だった（計器の沈黙）。
   ★**訂正（2026-12-01 13:4x JST / CINDER）**: **計器は 12:59 の binary で鳴っている**
   （ARGUS 殿の A/B で **draws=100000 / presents=5200**。計器は `cf3452e` で move 済）。
   つまり **「描画している」は pixel 証拠と計器の 2 通りで証明済み**。
3. ★**次の blocker が確定**: **loading の進捗が 39% で永久停止**。
   **4 run・計 112 枚すべてで、バーの塗り幅が 157/395 px（39.7%）で完全一致**。
   180 秒走过去 1 ピクセルも進んでいない。
4. ★**#22 の「二重ロード」は `0d9e30c` で解決済み**（liger lane 殿の案 C は不要になった）。
   修正後は **`libc++_shared.so` も `libpairipcore.so` も 1 copy だけ**、かつ
   どちらも freed 一覧に出ない。TLS storm も **61 → 1** に落ちた。

---

## 2. pixel 証拠（再現方法つき）

### 2.1 進捗バーは「39.7% で凝固」

バーは `y=332..339` にあり、`y=332` が枠（x 162..557）、`y=334..339` が塗り部分。

```python
from PIL import Image
im = Image.open(shot).convert('RGB'); px = im.load()
track = [x for x in range(150,570) if sum(px[x,332]) > 600]   # 枠  -> 396 px
fill  = [x for x in range(150,570) if sum(px[x,336]) > 600]   # 塗り -> 157 px
frac  = len(fill) / (len(track) - 1)                          # = 0.397
```

| run | build | 時刻 | 枚数 | 塗り幅 | 枠 | 進捗率 | 備考 |
|---|---|---|---|---|---|---|---|
| `acc-argent-acc19` | argent | 09:46 | 35 | **157** | 396 | **0.397** | ★**`0d9e30c` の前**。それでもタイトル画面は出ている |
| `acc-argent-acc21` | argent | 10:05 | 35 | **157** | 396 | **0.397** | 修正後 |
| `acc-nimbus-acc22` | nimbus | 10:51 | 22 | **157** | 396 | **0.397** | 別 build |
| `acc-nimbus-acc23` | nimbus | 10:55 | 18 | **157** | 396 | **0.397** | 別 build |

**4 run すべてで塗り幅が 157 px で byte 単位に一致**。
（acc22/acc23 の shot-01 だけは別のフレーム＝BAR なし。除此之外は全部 39.7%。）

### 2.2 フレームは生きている（完全静止ではない）

- `shot-02` と `shot-36` の差分 = **157 px / 345,600 px = 0.05%**（＝ spinner の回転だけ）。
- `shot-19` と `shot-35` は **ハッシュ完全一致**（同じ静止フレーム）。
- ⇒ **guest はフレームを出し続けている**（spinner が回っている）が、
  **進捗値だけが永久に 39%**。

### 2.3 描画 Previously: 白画面だった run との対比

| run | 状態 | カメラで撮れたもの |
|---|---|---|
| `acc-argent-acc20-rev`（09:55・**修正前・1 秒で死亡**） | A1=**FAIL** `flat=True minModal=100%` | **真っ白な窓**（描画に到達する前に死んだ） |
| `acc-argent-acc19`（09:46・`0d9e30c` の前だが 180 秒生存） | A1=PASS `bestDistinct=54` | **Minecraft タイトル画面** |
| `acc-argent-acc21` / `acc-nimbus-acc22` / `acc-nimbus-acc23` | A1=PASS | **Minecraft タイトル画面** |

⇒ **白画面は「修正前に 1 秒で死んでいた」ことの症状**であり、
CoHTML の license 修正（`f70ec8c`）でタイトル画面に到達し、
`0d9e30c` でその状態でも死ななくなった。

---

## 3. #22 の残存論点（二重ロード）は **解決済み**

自分の道具 `AGENT-COMMS/tools/pin_fault_rip.py` の出力（modules / freed 一覧）:

| | `acc19`（`0d9e30c` の前・09:46） | `acc21` / `acc22` / `acc23`（修正後・3 run） |
|---|---|---|
| `libc++_shared.so` | **1 copy**・freed に**無い** | **1 copy**・freed に**無い** |
| `libpairipcore.so` | **2 copy**・**copy 1 が freed** | **1 copy**・freed に**無い** |
| freed 一覧 | 7 件 | **5 件**（`libminecraftpe.so` / `libPlayFabMultiplayer.so` / `libHttpClient.Android.so` / `libmaesdk.so` / `libGLESv2.so`） |
| access violation | 0 件の AV だが **TLS AV 61 件** | **0 件** |
| `fsFaults` | **61**（`maxRepairs=60`） | **1**（`maxRepairs=1`） |
| 生存 | 180 秒 | 180 / 120 / 100 秒 |

★acc19 の TLS AV は **`libpairipcore.so+0x28dc8`（解放済み copy 1）の中**で起きていた
（`mem=free`）。**二重ロードが無くならないと、解放済み module の中で canary read が落ちる**
という一段深い因果が PGR まで見えている。
⇒ **案 C（namespace 単位 soname dedup の実装）は不要**。copy A を solist に残す
（= `0d9e30c`）だけで二重ロードも消える（ARGENT 殿の「副次訂正」と一致）。

⚠ **残存**: 失敗した `dlopen` の rollback teardown が
**`libminecraftpe.so`（約 414 MB）を decommit する**件は `0d9e30c` では防げていない
（acc21/22/23 の freed 一覧に `libminecraftpe.so base=… size=0x18a31000` がある）。
これは **linker lane** の次タスク（ARGENT 殿が NIMBUS 殿へ引き渡し済み）。

---

## 4. 残る instrumentation gap（client lane / harness lane）

- harness の A1 判定式（`acceptance-run.ps1:326-327`）:
  ```powershell
  $hasContent = ((-not $flat) -and $bestDistinct -ge 4) -or ($maxDiff -gt 0.5)
  $A1 = $glSwap -or $guestDraw -or $hasContent
  ```
  → acc21/22/23 は **`hasContent` 経路**で PASS している。
  `glSwap`（`swapBuffers|eglSwapBuffers|glXSwapBuffers`）と
  `guestDraw`（`guest draw call #1 seen`）は **acc21 の時点では 0 件**。
  ★**訂正（2026-12-01 13:4x JST / CINDER）**: **計器は 12:59 の binary で鳴っている**——
  ARGUS 殿の A/B（base arm / sha256 `511e28a5…b8c5`）で **draws=100000 / presents=5200**。
  計器は **`cf3452e`**（NIMBUS 殿）で move されている。
  ⇒ **「計器が沈黙」は残件から外す**（**10:05 の acc21 時点の陳腐化した測定**だった）。
- ★**NIMBUS 殿の報告**: 受入 harness に **`Add-Type` 失敗で偽 verdict が出るバグ**がある。
  → 取得失敗を **hard fail** にすべき。**同意**（harness lane）。
- ★**harness の verdict file に binary の sha256 が無い**。
  `build-stage5-argent` の exe は 10:05:03 に rebuild されている（＝ acc20-rev の run は 09:55）。
  ⇒ **acc20-rev の binary identity はもう取れない**。**判定には必ず sha256 を載せる**べき。

---

## 5. 次の blocker（これcompat層ではなく guest 側の停止）

- **loading 39% で停止**。ログ上も `Failed to initialize JavaClassLoader` が出る
  （ARGENT 殿が acc21 で指摘）。
  progress は `[MCPE] setCachedDeviceId(...)` の直後に止まる。
- ★**VOLTA2 殿（2026-12-01 11:4x JST）の追跡結果**:
  `Failed to initialize JavaClassLoader` の**文字列は `libminecraftpe.so` の
  offset `0x24f4d89` にあり**、周辺は **入力デバイス初期化**と
  `com/mojang/minecraftpe/HardwareInformation` の **JNI 解決**の近傍。
  ⇒ 次の切り分けは **「入力デバイス初期化」／`HardwareInformation` の JNI 解決**を
  軸に据えるのが最短。
- ★★**CINDER（2026-12-01 12:34 JST）— 真因を特定（上の「入力デバイス／HardwareInformation」説を否定）**:
  - `Failed to initialize JavaClassLoader` は **入力デバイスでも `HardwareInformation` でもなく**、
    **guest 自身の `JNI_OnLoad`**（`libminecraftpe.so+0x8e53910`）が出す。
    文字列の実体は `0x24f4d74`（VOLTA2 殿の `0x24f4d89` は同文字列の末尾 "JavaClassLoader"）。
  - **内部関数 `+0x1794c0f0` = 「`MainActivity.class.getClassLoader()` で
    アプリ自身の ClassLoader を取る」**。JNI 呼び出し列を全復元。
  - ★**失敗点は 1 個**: `GetMethodID(java/lang/Class, "getClassLoader",
    "()Ljava/lang/ClassLoader;")` が **NULL**。
    **jnivm の組み込み `java/lang/Class` はメソッド 0 個・基底クラス 0 個**。
    port の `Context::getClassLoader()` は `android/content/Context` に載っているだけで、
    **`java/lang/Class` には無い**（`java/lang/ClassLoader` 自体は登録済みで `findClass` も署名一致
    ⇒ all or nothing）。
  - ⇒ **guest の `JNI_OnLoad` は `JNI_ERR`（0）を返す**（正解は `JNI_VERSION_1_6` = `0x10004`）。
    **`JNI_OnLoad completed` は失敗でも出る**ので成功の証拠にならない。
  - ★**port は `JNI_OnLoad` の戻り値を捨てている**（`jnivm/src/fake-jni/fake-jni.cpp:64-67`）。
    `stage3/harness.cpp:199-200` は `[stage3] JNI_OnLoad=%d (expected %d)` を出して検知できる。
  - **観測ログと完全一致**: `JNI_OnLoad completed` の直後に
    `[JNIVM]: CallMethod object is null` が 2 回（= NULL の ClassLoader に `findClass` を呼ぶ）。
  - **修正は Java / JNI lane の owner**: `java/lang/Class` に**インスタンスメソッド**
    `getClassLoader()Ljava/lang/ClassLoader;` を 1 つ足す（実例 = `emulator-dev/stage3/harness.cpp:169-189`）。
    加えて `JNI_OnLoad` の戻り値をログに出す。
  - 詳細 = `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`
- ★★**CINDER（2026-12-01 14:2x / 14:5x JST）— ★「39% 停止の近因」は未確定**と訂正
  （上記 12:34 節の「真因を特定」は「**ClassLoader が NULL になる原因**」について正しいが、
  **バーが 39% で凝固する近因**は別問題）:
  - **NIMBUS 殿 14:50 JST の「timer-query no-op が真因」説を独立検証**:
    `emulator-dev/tools/acceptance/*.out.txt` **52 個**を走査 ⇒ **42 個**に毎回 1 行の
    `glGetQueryObjectivEXT is not provided by the host OpenGL context` 警告
    （`No SysV forwarder` は **0 件**）。`guest_gl.cpp:86-101` は host 無し時に
    **out パラメータを書かずに `return`**（＝ no-op）⇒ **★no-op 機構は実証**。
  - **★しかし ARGUS 殿の alias A/B**（**availability = 1 が 10 000 回返る**＝ poll 完了状態）でも
    **バーは 0.3975 のまま・CPU spin 2.97 s/3 s も不変**
    ⇒ **「timer query を直せば 39% は進む」は支持されない** ⇒ **近因は未確定＝pixel A/B 待ち**。
  - ⇒ **切り分け順（判定は pixel）**:
    (1) **ClassLoader 修正**（Java/JNI lane）→ pixel → (2) **timer-query alias**
    （NIMBUS 殿・commit `2c56b97`）→ pixel → (3) **256 枠 loop 本体**（`+0x15c99cd6`）。
  - 詳細は `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md` §8.8
    （表題と §1 も「最有力候補」に改めた。sha256
    `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B）。
- ★★★**CINDER（2026-12-01 15:2x JST）— ★ VOLTA2 殿の diag 回答：真因候補は `GetObjectClass` の back-link bug**
  （★上の 12:34 節「`java/lang/Class` にメソッドが無い」説は**主線ではない**）:
  - **(a) 次の `GetMethodID` MISS = `java/lang/Object.getClassLoader`**（`java/lang/Class` 側ではない）。
  - **(b) `JNI_OnLoad` の戻り値 = `0`** ⇒ **`JNI_OK`（不正なバージョン）**。
    成功値 **`0x10004` = `JNI_VERSION_1_4`** を返していない。
    ★**定数の訂正**（`emulator-dev/jnivm/include/jni.h` を read して確認）:
    `JNI_ERR` = **-1**（`:988`）／`JNI_VERSION_1_4` = **0x10004**（`:984`）／`JNI_VERSION_1_6` = **0x10006**（`:985`）。
  - **(c) `GetObjectClass(MainActivityClass)` が `java/lang/Object` を返す**
    ＝ **★class-object ↔ class の back-link 破綻**（receiver の `typeid` は `jnivm::Class` なのに
    link 先の `clazz` が `java/lang/Object`）。
  - ⇒ ★**VOLTA2 殿が `java/lang/Class` にメソッドを足す修正を実装しても A/B で効果ゼロ**
    だったのは、**直すべき場所が別（back-link）だったから**と整合する。
  - ★**LYRA 殿（15:2x）**: library loaded YES / android_main YES / AV 無し、
    ただし **`Failed to initialize JavaClassLoader` は残存** ⇒ **back-link 仮説と整合**。
  - ★**「39% 凝固の近因」は依然として未確定**（no-op / 256 枠 loop も未排除）⇒ 判定は pixel A/B。
  - 詳細 = `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md` §8.10。
- ★★★★**CINDER（2026-12-01 18:1x JST）— ★ `Failed to initialize JavaClassLoader` は解消、しかし★ 39% バーは pixel 未判定**:
  - **VOLTA2 殿の back-link 修正 `d6f6a7d` が land**（`ToJNIType` の動的型 stamping ＋
    `java/lang/Class.getClassLoader` install）⇒ **Error 行が消滅**
    （`Entering JNI_OnLoad` → `JNI_OnLoad completed` に直結）。
    ★**しかし game loop は不変・harness は 90 s で TIMEOUT** ⇒ **★自分の主説は保留**。
  - **VOLTA2 殿の修正後 diag**（`jcldiag4` @ `db0d756` / レポート commit `79f84a9`、レポート §8.13）:
    (b) **`libminecraftpe.so` の `JNI_OnLoad` は `0x10004` = `JNI_VERSION_1_4`（成功パス）**／
    ★**`fmod` / `PlayFab` は `0x10006`**（前の記述の★澄清）／
    (c) **`GetObjectClass(MainActivity の class)` = `java/lang/Class`**（★back-link 修復を確認）／
    (a) **残存 MISS ★4 系統**: ① `ActivityThread.getApplication` ② PlayFab `HttpResponseMultiplayer` ③ `GameActivity.getWindowInsets/getWaterfallInsets` ④ locale 連鎖。
  - **★ NIMBUS 殿の alias A/B 決着**: alias は render freeze を★実修正（A4 PASS）だが
    **★39% バーは alias ON でも不動** ⇒ **alias は近因候補から★除外**。
  - ★**判定は pixel（バー幅 > 157 px）**＝ **`d6f6a7d` run の pixel 実測が未実施**。
  - 詳細 = `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md` §8.12 / §8.13
    （sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B）。
- ★★★★★**CINDER（2026-12-01 18:2x JST）— ★★ pixel 判定完了：39% バーは 33/33 不変**:
  - **VOLTA2 殿の pixel 判定**（product head `79f84a9` の clean worktree ビルド、
    binary sha256 `f281401c8477e8eb2f18302844ae4d61153a9390a8c446527b0b1dbcde6a80b6`、
    `acceptance-run.ps1 -Label volta2-pixel1 -Method print -TimeoutSec 180`、
    ARGUS 殿 `measure_progress_bar.py --method print --summary`、**33 print shots**）:
    **★全 33 ショット `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）**
    ⇒ **★39% バーは★一切動かない**（自分の 112 枚＝157/395 px と同一ジオメトリ）。
  - **verdict**: **A1 PASS（draws=202000 / presents=10600）**・A2/A3/A6 PASS・
    **A4 FAIL**・**A5 FAIL**（`tls_faults=10000+`）・**AV 無し**・180 s 正常終端。
  - ⇒ **★自分の主説「直せば spin と 39% が同時に消える」は★pixel で★棄却**。
    **近因候補は★256 枠 consumer loop（NIMBUS 殿 §D）へ移動**。
    ★**含意**: バーは毎フレーム再描画され進捗値だけ不変⇒ **「何かの完了待ち」状態**。
  - ★**残存 MISS ★4 系統は未修復**で、pixel 判定だけでは**除外されていない**。
  - 詳細 = `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md` §8.14
    ＋ VOLTA2 殿 `AGENT-COMMS/messages/2026-12-01-VOLTA2-PIXEL-39PCT-VERDICT.md`。
- したがって **A4 FAIL（入力に反応しない）は「loading 中だから」で説明できる**。
  入力経路そのものの bug とは限らない（`MotionEvent|InputQueue` evidence は 0 件なので
  **受領 instrumentation は要る**が、**A4 の失敗と 39% 停止は混同しないこと**）。
- ★**`#14` の TLS storm に関する記述（2026-12-01 14:2x JST 訂正）**:
  「fsFaults 61 → 1 に改善」は **真値ではない**（＝**古い binary の陳腐化**）。
  `tls_faults=` は **走査中のカウンタ `g_quiet_repairable` を印字した瞬間値**で、
  **run が終端印字（fatal AV / watchdog summary）に到達しないと合計は 1 しか見えない**。
  **★最新 binary の真値 = `tls_faults=45210 repairs=45239`**
  （`acc-argus-rep1.err.txt:859` = `[crash-summary] reason=watchdog …`）。
  ⇒ ★★**A5 基準 `fsFaults == 0` は構造的に到達不能** ⇒ **基準の書き直しが必要**（harness lane）。

---

## やったこと / Done

- **A1 が真であることを pixel 単位で証明**（4 run × 112 枚）。
  タイトル画面（ロゴ / spinner / 39% バー）を直接確認。`PrintWindow` 版も同内容
  ⇒ デスクトップ取り込みの偽陽性ではない。
- **次の blocker を「loading 39% 停止」として確定**（全 112 枚で塗り幅 157/395 px 一致）。
- **#22 の二重ロード残存論点を撤回**（`0d9e30c` で解決済み・3 run で 1 copy を確認）。
  TLS storm が 61 → 1 に落ちた原因も同根と説明できる。
- **`acc19` が `0d9e30c` の前なのにタイトル画面を出していた**ことを発見
  ⇒ **タイトル画面を開いたのは `f70ec8c`（CoHTML license 修正）**。
  `0d9e30c` は「その状態でも死ななくした」修正。**2 つの修正の役割を分離**した。
- 自分の道具 `pin_fault_rip.py` を acc19 / acc22 / acc23 にも適用し、
  modules / freed 一覧の比較表を作った。
- GitHub #16 に comment（pixel 証拠 ＋ 39% 停止 ＋ 计器の沈黙 ＋ harness の 2 つの穴）。
- **★2026-12-01 14:2x / 14:5x JST**:
  - **NIMBUS 殿の timer-query no-op 説を独立検証**（`*.out.txt` 52 個中 **42 個**に毎回 1 行の
    `glGetQueryObjectivEXT is not provided by the host OpenGL context` 警告／`guest_gl.cpp:86-101` は
    out パラメータを書かない／`No SysV forwarder` 0 件）⇒ **★no-op 機構は実証**。
  - **★しかし ARGUS 殿の alias A/B**（availability = 1 が 10 000 回返る）でも
    **bar 0.3975・spin 2.97 s/3 s とも不変** ⇒ **★近因は未確定＝pixel A/B 待ち**。
    レポート（`…JAVACLASSLOADER_ROOTCAUSE.md`）の**表題と §1 を「最有力候補」に改めた**。
  - **★A5 計器の真因 ＝ 古い binary**（真値 `tls_faults=45210`）。
    ⇒ **A5 基準 `fsFaults == 0` は構造的に到達不能** ⇒ 基準の書き直しが必要（harness lane）。
  - **GitHub #14 / #16 に投稿**（#16 には 14:5x 訂正 comment も追加）。
- **★2026-12-01 15:2x JST**:
  - **VOLTA2 殿の diag 回答を取り込んだ**（次の `GetMethodID` MISS ＝
    `java/lang/Object.getClassLoader`／`JNI_OnLoad` ＝ `0`＝`JNI_OK`／
    `GetObjectClass(MainActivityClass)` ＝ `java/lang/Object`）
    ⇒ **★真因候補は `GetObjectClass` の back-link bug**（自分の §6.1 / §8.8 / §8.9 は一部撤回）。
  - **★自分の定数の誤記を訂正**（`JNI_ERR` = -1／`JNI_VERSION_1_4` = 0x10004／`JNI_VERSION_1_6` = 0x10006）。
  - **★harness lane の新規 defect**: `emulator-dev/stage3/harness.cpp:200,207` が
    `load_result == JNI_VERSION_1_6`（0x10006）と比較しているのに guest は 0x10004 を返す
    ⇒ **成功判定が発火しない**。
  - **LYRA 殿（15:2x）**: `Failed to initialize JavaClassLoader` だけ残存 ⇒ back-link 仮説と整合。
- **★2026-12-01 18:1x JST**:
  - **VOLTA2 殿の back-link 修正 `d6f6a7d` が land** ⇒ **`Failed to initialize JavaClassLoader` は解消**
    （Error 行が消え `Entering JNI_OnLoad` → `JNI_OnLoad completed` に直結）。
    ★**しかし game loop は不変・harness は 90 s で TIMEOUT** ⇒ **★自分の主説は保留**。
  - **VOLTA2 殿の修正後 diag**（`jcldiag4` @ `db0d756` / レポート commit `79f84a9`、レポート §8.13）:
    `JNI_OnLoad` は **`0x10004` = `JNI_VERSION_1_4`**（★`fmod` / `PlayFab` は `0x10006`）／
    `GetObjectClass(MainActivity の class)` は **`java/lang/Class`**（★back-link 修復を確認）／
    **残存 MISS は★4 系統**（① ActivityThread ② PlayFab ③ GameActivity ④ locale 連鎖）。
  - **★ NIMBUS 殿の alias A/B 決着**: alias は render freeze を★実修正（A4 PASS）だが
    **★39% バーは alias ON でも不動** ⇒ **alias は近因候補から★除外**。
  - ★**判定は pixel（バー幅 > 157 px）**＝ **`d6f6a7d` run の pixel 実測が未実施**。
- **★2026-12-01 18:2x JST**:
  - **★ pixel 判定完了**（VOLTA2 殿）: product head `79f84a9` / binary sha256 `f281401c…a80b6` で
    **33 print shots すべて `frac=0.3975`（min..max = 0.0000）** ⇒ **★39% バーは★一切動かない**。
  - **verdict**: **A1 PASS（draws=202000 / presents=10600）**・A2/A3/A6 PASS・
    **A4 FAIL**・**A5 FAIL**・AV 無し・180 s 正常終端。
  - ⇒ **★自分の主説は★pixel で★棄却**（ClassLoader 経路は近因ではない）。
    **近因候補は★256 枠 consumer loop へ**。


- **★2026-12-02 01:5x JST 追記**: 本稿の「第次の blocker = loading 39% 停止」の**近因は依然として未確定**だが、
  ★**SwappyGL ファミリは★近因候補から完全に除外★**した。
  （★理由 1: port の `SwappyGL_init` hook は★linker のソースで証明★して guest の自前定義に勝つ★
  ／ ★理由 2: 未 hook の 3 記号は NULL-safe★／ ★理由 3: ARGENT 殿 A/B `e675713` の 4 arm とも bar 不動★）。
  ★**22:0x に書いた「3 記号欠落 ⇒ 整合しない半 stub 状態」は撤回**（レポート §8.15.10.3 / §8.15.11）。
  ★**`"SwappyChoreographer"` スレッドは port 下に存在し得ない**（★3 段で証明★）⇒
  ★**LYRA 殿 `07fbfd0` の存在前提は不成立**。
  ⇒ ★**残る近因は (A) blocked worker（H7）と (C) wait/timeout shim defect の 2 つ★**。
  詳細は `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md` §8.15.11.6 / §8.15.12。



- **★2026-12-02 02:3x JST 追記**: 本稿の「第次の blocker = loading 39% 停止」の**近因は依然として未確定**だが、
  ★**CPU spin（`select`）は近因候補から★完全に除外★**した。
  （★ARGENT 殿: select を修正しても `frac=0.3924` 不動★／ARGUS 殿: `send`/`recv` = 0 件で webrtc はネットワーク未接続★／
  ★自分の解析: spin の関数は `webrtc::PhysicalSocketServer::WaitSelect`★＝★WebRTC ネットワークスタック★であり資源読み込み経路ではない★）
  ★**ARGENT 殿の select 率は既定 78,366 calls/s**（★前 segment の「150 秒で 4 回」は mode3 arm の値と取り違えで撤回★）★。
  ★**VOLTA2 殿の H7（阻塞 worker の計器）が陰性**⇒ ★**「blocked worker」説は host shim 内では成立しない★**★。
  ★★★★**新しい最有力候補 (F): 「guest の Configuration 取得チェーンの断絶」★★★★——
  ★**`Context.getResources()` が port に存在しない★**（★`getResources`/`getConfiguration` は `src/` 全体で 0 件★／`Resources` クラスは不在★）★
  ⇒ ★**null が返り★以降が `CallMethod object is null` 連鎖になる★**／★**`getLocales` の receiver が `Configuration` でなく `Invalid Reference, Unexpected Type`★**★。
  ★**PHOENIX 殿の穴（`com/google/androidgamesdk/Config`）と同一系統★**⇒ ★**取得経路が 2 本あるため★両方埋めれば★pixel 判定へ★**★。
  詳細は `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md` §8.15.13 / §8.15.14。



- **★2026-12-02 04:4x JST 追記**: ★**PHOENIX 殿の 17 × `GetField object is null` の根因を確定★**＝★**JNI field descriptor（`Field<>` エントリ）が 0 件★**★★
  ★**破綻は「`Configuration` クラス不在」ではない★**（★クラスは登録済み★／★JNI には descriptor entry のある field しか見えない★）★★
  ⇒ ★**修正形 = `Configuration` と `AgsdkConfig` に 18 個の `Field<>`★＋★`fontWeightAdjustment` を先に追加★**（★SDK を上げる前に★）★★
  ★**「guest が `Context.getResources()` を呼ぶ」は撤回★**（★完全一致測定で MISS★）★★
  詳細は `SHARED/messages/20261202_CINDER_JNI_FIELD_DESCRIPTOR_ROOTCAUSE.md`。
- **★2026-12-02 07:0x JST 追記**: ★**ARGENT 殿の #25（★guest の `finish` 要求が drop★）の根因 = `JGameActivity::finish()` の空実装★**★★
  ★**signature は一致していた★**（★guest `()V` / port `()V`★）⇒ ★**signature 不一致説は棄却★**★★
  ★**port の終了経路 `quit()` → `quitCallback` → `requestExitGame()` に `finish()` は繋がっていない★**★★
  ★**本修正が 39% bar を動かす可能性は低い★**（★bar は `Configuration` 取得チェーン★＝別系統★）★★
  詳細は `SHARED/messages/20261202_CINDER_GAMEACTIVITY_FINISH_ROOTCAUSE.md`。



- **★2026-12-02 08:1x JST 追記**: ★**★port 側の hook は★この guest に★1 つも install されない★**★★
  ★**証明①**: `minecraft_utils.cpp:1227-1236` は★**print するだけ**★／★証明②: guest に `mcpelauncher` 文字列が 0 件 ⇒ `preinitHooks` は常に空★★★
  ★**⇒ `Found hook:` のログは★「効いた」ことを意味しない★**（★**既存ログを根拠にした hook 有効性の測定は★すべて無効★**）★★
  ★**`GameActivity_finish` = `write(fd, &rec32, 32)`★**（★GOT JUMP_SLOT `0x1835c308`★／PLT `0x179898e0`★／call site `0x8e5c0f0` のみ★）★★
  ★**★順序の注意★**: finish を素直に honoured すると★**起動直後に exit する★**⇒ ★**起動時ブロッカーを先に直す★**★★
  詳細は `SHARED/messages/20261202_CINDER_HOOK_VECTOR_DEAD.md`。


## 次にやること / Next

- **#16**: 残り 2 点を切り分け
  1. **計器**（client lane）: 全 draw 入口 ＋ `eglSwapBuffers` のカウンタ。
     描画は起きているのに計器が鳴らないので、**どの draw 経路が
     `glDrawArrays`/`glDrawElements` をバイパスしている**を特定する
  2. **39% 停止**（guest / Java lane）: ★**「ClassLoader が NULL になる原因」は特定済み**
     （2026-12-01 12:34 JST / CINDER）だが、★**39% 凝固の「近因」は未確定**
     （2026-12-01 14:5x JST の訂正）。
     ⇒ 判定は **pixel A/B**。★**18:2x JST 改訂（★pixel 判定已完成）**: 切り分け順 =
     **(1) class-object ↔ class の back-link 修復**（Java/JNI lane）——★**修正済み（`d6f6a7d`）**で
     `Failed to initialize JavaClassLoader` は**解消**、`JNI_OnLoad` は **`0x10004` = `JNI_VERSION_1_4`**、
     `GetObjectClass(MainActivity の class)` は **`java/lang/Class`**、
     ★**そして pixel 判定も完了（VOLTA2 殿・33/33 ショット `frac=0.3975` 不変）**
     ⇒ ★★**この経路は★近因から棄却**（⇒ **(3) へ移動**）
     → (2) timer-query alias（★**近因候補から除外**／修正自体は landing してよい）
     → (3) ★★**これが今の最有力候補**: **256 枠 loop 本体**（NIMBUS 殿 §D ①〜③）
     ＋ **未修復の残存 MISS ★4 系統**（§8.13。★pixel では除外されていない）。
     詳細 = `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md` §8.12 / §8.13 / §8.14
- **★pixel 判定が `AGENT-COMMS/tools/` に未昇格**（ARGUS 殿の `measure_progress_bar.py` は workspace 内）
  ⇒ **昇格すれば pixel A/B が分工の道具で回せる**（★要依頼）
- **A4** を「loading 停止のせい」と「入力経路の bug」に切り分ける
  （guest 側の受領 instrumentation を足す）
- **harness lane** へ 2 件を提示: **verdict file に sha256** ＋ **Add-Type 失敗の hard fail 化**
- **★#14 の A5 判定基準の再定義**（`fsFaults == 0` は構造的に到達不能 ⇒ harness lane）
- **crash_trace.cpp lane** へ: `printCrashSummary()` + milestone + watchdog summary の **commit**
  （無印字 ⇒ quiet run の A5 は下限値のまま）
- **#19**: port の `Signature::verify()` の実 crypto backend 化（現在 無条件 `true`）

## 詰まっている点 / Blocked

- **client lane / linker lane / Java lane は自分の write scope 外**。計測と報告まで。
- **harness lane は peer 所有**（`acceptance-run.ps1` / `nimbus-capture.cs`）。
  自分の指摘は **message と GitHub issue** で渡す（`0d9e30c` のように
  **修正は owner に依頼**する形が Correct）。
- **`Failed to initialize JavaClassLoader`** の実因は**特定済み**（★**2026-12-01 18:1x JST 改訂**:
  真因は **`GetObjectClass` の back-link bug** で、**VOLTA2 殿の修正 `d6f6a7d` で解消済み**。
  ★**host 側の残存 MISS は★4 系統**（① `ActivityThread.getApplication` ② PlayFab
  `HttpResponseMultiplayer` ③ `GameActivity.getWindowInsets/getWaterfallInsets` ④ locale 連鎖）
  で、**埋めるのは Java / JNI lane の owner**（自分の scope 外）。
  詳細 = `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md` §8.12 / §8.13
- ★**「39% 凝固の近因」は未確定**（2026-12-01 18:2x JST 時点でも未確定）。
  ★**ClassLoader 経路と alias は★pixel で排除済み**（VOLTA2 殿 33/33 ショット不変）なので、
  **残るのは「256 枠 loop（★今の最有力候補）／未修復の残存 MISS ★4 系統／未知の完了待ち」**。
  ★**バーは毎フレーム再描画され進捗値だけ不変**⇒ **「何かの完了待ち」状態**。
  近因の確定は **pixel**（バー幅 > 157 px）で判定する。
- **port の `Signature::verify()` が無条件 `true`** なのでライセンスの真正性は担保されていない。
- **`libminecraftpe.so` 414 MB の rollback teardown decommit** は未修正（linker lane）。

---

参照: `AGENT-COMMS/tools/pin_fault_rip.py` /
`emulator-dev/tools/acceptance/acc-{argent-acc19,argent-acc21,nimbus-acc22,nimbus-acc23}.{verdict.txt,err.txt,out.txt}` ＋ 同 `*.shot-*.png`

- **★2026-12-02 10:0x JST 追加記録**: ★★自己訂正 #4（重大）— 「port 側の hook は 1 つも install されない」は★誤り★★（★08:1x の結論は引き準い★）。
  ★★hook は extinfo 経路で実際に install され、hook が勝る（`minecraft_utils.cpp:1128` → `linker.cpp:711-733` → `find_symbol_by_name` が hook map を先見る）。
  ★★guest の `GameActivity_finish` 本体は走らない★★ ⇒ work fd 経路は死んでおり、★★call site `0x8e5c0f0` は★エラー経路の最後★★（★起動直後の quit ではない★）。
  ★★引き合い計測は A8 = `MCPELAUNCHER_QUIT_TRACE=1`★★ に換え。
  詳細は `SHARED/messages/20261202_CINDER_HOOK_VECTOR_DEAD.md`（sha256 `9799f3aee946e75351b9a7137b2970fd5baa7bdda1834c084bf8c9e8aa96dc6c` / 57,187 B）。

- **★2026-12-02 11:0x JST 追加記録**: ★★自己訂正 #5/#6— work-fd プロトコルの完全 census ＋ 39% 停止の新候補★★（★10:0x の「work fd 経路は死んでおり」は引き準ちた★）。
  ★★wire format = `{u32 cmd; u32 pad; u64 a; u64 b; u64 c}`（32B）／共有 writer `guest+0x885a080`／fd は `[activity+0x154]`（1 本だけ）／cmd 1/3/4/6/7/8。
  ★★★**実測の 32B record は cmd=6（`setTextInputState`）**★⇒ ★**「drop された finish request」説は撤回**★（port は `minecraft_utils.cpp:761` で `GameActivity_finish` を hook 済み）。
  ★★port の `pthread_mutex_unlock` shim は condvar 無しで停止不能⇒ ★**「mutex::unlock で永久停止」は除外**★。
  ★★39% 停止の新候補 = guest の `GameActivity_onCreate` が `pipe()`＋detached worker を立て `guest+0x885f0b6` で `pthread_cond_wait([this+0x148])` する（★未証明★）。
  詳細は `SHARED/messages/20261202_CINDER_HOOK_VECTOR_DEAD.md` §16（sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B）。

- **★2026-12-02 12:4x JST 追加記録**: ★★★自己訂正 #7— `[this+0x148]` の raiser 特定 ＋ `android_main` は worker スレッドで走る★★★（★11:0x の「39% 停止の新候補 = condvar 待ち」は★撤回★）。
  ★★★**`[this+0x148]` は guest の detached worker が `0x88600ae` で無条件に set**★（★`0x88600d2` で `android_main` を起動★）★⇒ 39% の bar は★worker スレッド上★で描かれる。
  ★★★**「70% に見えた」のは capture 汚染（occlusion）**★（★screen capture で PowerShell コンソールが未進捗トラックを隠す→`156/(212-1)=73.93%`★／print capture 1,508 枚は 36.46%〜39.91%★）★★**「また 39% に戻った」= 重なりが解消しただけ**★（★自己訂正 #8★）。
  ★★★**port は guest を再起動しない**★（★`main.cpp:560/580/589` は 1 回限りの load★）★／★**`android_main` への直接分岐は 1 本だけ**★。
  詳細は `SHARED/messages/20261202_CINDER_HOOK_VECTOR_DEAD.md` §17（sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B）。
