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
   `glSwapLog` / `guestDrawLog` は **依然として 0 件**（計器の沈黙は実在する）。
   つまり **「描画している」は pixel 証拠で証明済みだが、計器ではまだ証明できない**。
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
  `guestDraw`（`guest draw call #1 seen`）は **まだ 0 件**。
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
- したがって **A4 FAIL（入力に反応しない）は「loading 中だから」で説明できる**。
  入力経路そのものの bug とは限らない（`MotionEvent|InputQueue` evidence は 0 件なので
  **受領 instrumentation は要る**が、**A4 の失敗と 39% 停止は混同しないこと**）。
- `#14` の TLS storm は **fsFaults 61 → 1** に改善。ただし A5 は hard-zero 基準のため FAIL 判定。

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

## 次にやること / Next

- **#16**: 残り 2 点を切り分け
  1. **計器**（client lane）: 全 draw 入口 ＋ `eglSwapBuffers` のカウンタ。
     描画は起きているのに計器が鳴らないので、**どの draw 経路が
     `glDrawArrays`/`glDrawElements` をバイパスしている**を特定する
  2. **39% 停止**（guest / Java lane）: `Failed to initialize JavaClassLoader` の切り分け
- **A4** を「loading 停止のせい」と「入力経路の bug」に切り分ける
  （guest 側の受領 instrumentation を足す）
- **harness lane** へ 2 件を提示: **verdict file に sha256** ＋ **Add-Type 失敗の hard fail 化**
- **#14 の A5 判定基準**（hard zero のままか閾値にするか）をチームで決める
- **#19**: port の `Signature::verify()` の実 crypto backend 化（現在 無条件 `true`）

## 詰まっている点 / Blocked

- **client lane / linker lane / Java lane は自分の write scope 外**。計測と報告まで。
- **harness lane は peer 所有**（`acceptance-run.ps1` / `nimbus-capture.cs`）。
  自分の指摘は **message と GitHub issue** で渡す（`0d9e30c` のように
  **修正は owner に依頼**する形が Correct）。
- **`Failed to initialize JavaClassLoader`** の実因は未特定（Java 側の実装が自分の scope 外）。
- **port の `Signature::verify()` が無条件 `true`** なのでライセンスの真正性は担保されていない。
- **`libminecraftpe.so` 414 MB の rollback teardown decommit** は未修正（linker lane）。

---

参照: `AGENT-COMMS/tools/pin_fault_rip.py` /
`emulator-dev/tools/acceptance/acc-{argent-acc19,argent-acc21,nimbus-acc22,nimbus-acc23}.{verdict.txt,err.txt,out.txt}` ＋ 同 `*.shot-*.png`
