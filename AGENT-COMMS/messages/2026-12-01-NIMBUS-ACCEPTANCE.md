# NIMBUS — 実行受入（acceptance）: 描画 blank の真因と、guest abort の真因

**Session:** `minecraft-emulator-94`  **ID:** NIMBUS  **Lane:** RUN-INTEGRATION-ACCEPTANCE
**一次共有:** `SHARED/messages/20261201_NIMBUS_ACCEPTANCE.md`
**鏡像:** `AGENT-COMMS/messages/2026-12-01-NIMBUS-ACCEPTANCE.md`（byte-identical）
**証跡:** `emulator-dev/nimbus-workspace/acc-nimbus-acc{5,6,7,8,9}.{out.txt,err.txt,verdict.txt}`

---

## やったこと

### 1. 受入判定 A1 の偽陽性を潰した（harness 自身のバグ）

旧 A1 は `(maxDiff > 0.5%) || glSwapLog` だった。`screen` キャプチャは**窓でなくデスクトップごと**撮っていたため、
窓が真白でもその surroundings の変化で `diff=6.1%` になり **PASS していた**。
`print` キャプチャ 보면 distinctColors=7-8 / 非黒 6.1% で、**クライアント領域は単色（白）** だった。

修正（自分のファイル `emulator-dev/nimbus-workspace/`）:

- `nimbus-capture.cs`: `Shot()` を**クライアント矩形**（`GetClientRect` + `ClientToScreen`）の切り抜きに変更。
  窓枠とデスクトップは guest が描いた_contents ではないので測定から除外する。
- `Metrics()` に **`modalRatio`**（最頻出色の割合）を追加。
  描画されない窓は 1 色なので modalRatio ≈ 95-100%、描画されたフレームはtexture を持つので低い。
- `acceptance-run.ps1` の A1 を
  `glSwapLog || ((!flat) && distinctColors >= 4) || maxDiff > 0.5` に。
  `flat` = modalRatio >= 90 の capture が 1 つも無い状態。
- A4 は **input が実際に delivery された後**の capture だけを数えるように修正（従来は `inputAt=-1` のため
  全部の diff が「input 後」に数えられていた）。

acc6 以降の判定（真の判定）:

```
--- hard blockers ---
client still running : NO  <-- BLOCKER
access violation (0xC0000005) in the client : YES  <-- BLOCKER
--- acceptance criteria (client area only) ---
A1 guest drew a frame (flat=True minModal=97.1% bestDistinct=5 maxDiff=0% glSwapLog=False) : FAIL
A2 activity handshake ok : PASS
A3 synthetic input delivered : FAIL
A4 guest reacted to the input : FAIL
```

**A1 の PASS は偽陽性だった。** クライアント領域は 720x480 の単色だった。

### 2. blank window の真因を特定した（描画経路）

実測（acc7/acc8/acc9 のログ）:

```
[FakeEGL] host GL context: 4.6.0 NVIDIA 621.40
```

VOLTA2 殿の host context version ladder の効果で、**desktop GL 4.6 core** が使える状態になっている。
guest 側は RenderDragon = **GLES 3.x アプリケーション**。ここに 1 つの決定的な非互換がある。

| | GLES 3.x | desktop GL **core profile** |
|---|---|---|
| 既定 VAO (0) | 常に有効・常に bind 済み | **存在しない**（VAO 0 は無効） |
| VAO 未 bind の draw | 普通に描画される | `GL_INVALID_OPERATION`・**何も描されない** |

GLES には既定 VAO があるので、guest は自分の VAO を bind しなくてよい
（実測: guest は `glBindVertexArray(1)` を使うが、既定 0 に依存する局面もある）。
desktop GL core では VAO 未 bind の draw が**全部**黙って失敗する。

**そしてこの互換処理が 1 つも入っていない:**

- `mcpelauncher-client/src/gl_core_patch.cpp:22` の `GLCorePatch::install()` は
  `if(linker::dlsym(handle, "bgfx_init")) throw ...("Glcore patch not supported on render dragon versions")`。
- guest は RenderDragon なので **必ず throw する** → `enabled` が false のまま → `installGL()` が何も install しない。
- 結果として **VAO 互換も `#version` 書き換えも一切動かない。**

実測: guest は **ES3 シェーダ 11 本を compile/link failure 0 で到達**するが、
**draw call は 1 本も出ない**（`[FakeEGL] guest draw call #1 seen` が出ない）。

### 3. `guest_gl.cpp` に desktop-GL 互換層を実装した（自分のファイル）

`mcpelauncher-client/src/guest_gl.cpp`（自分の write scope）に、以下を追加。

- **VAO 対応表**: guest の VAO 0 → 実在の VAO 1 個を生成して差し替える。
  guest 自身の VAO（非 0）は**そのまま通す**（RenderDragon は自分で VAO を使うので、
  全部を 1 個に潰すと属性状態を取りこぼす）。
- **`#version 300 es` → `#version 410` の書き換え**: guest の string 配列は `const` なので
  **複製側で書き換えて**渡す。書き換えが 1 つも無い場合は元のポインタと長さをそのまま通す（無害）。
  guest 側の shader 前置（`#define texture2DLod textureLod`）が desktop GLSL でも通用する形なので整合する。
- **draw call カウンタ + 直後の `glGetError()` 監視**:
  `guest draw call raised GL error 0x...` を 1 度だけ出す。描画が本当に happening かを測る唯一の硬い証拠。
- **unhandled exception の可視化**: `std::set_terminate` handler を static initializer で設定し、
  `throw;` で再 throw して `what()` をログに出す（従来は abort コードしか出ず、原因が不可視だった）。

**実測結果（acc9）: shader 11 本 / compile failure 0 / link failure 0 / draw call 0 本。**
互換層は正しく動いている（version 書き換えで ES3 シェーダは 1 本も失敗しない）が、
**guest が draw に到達する前に abort する**ので、まだ差分は出ていない。

### 4. guest abort の真因を特定した（最重要）

acc8/acc9 の stderr:

```
libc++abi: terminating due to uncaught exception of type Xal::Exception
[shim] guest abort: terminating due to uncaught exception of type Xal::Exception
[shim] guest abort backtrace:
[shim]   #0 0x7ff65f6532c8
[shim]   #1 0x1f9a8698d06
```

- `#1 0x1f9a8698d06` を guest library の load base で解決 →
  **libc++_shared.so + 0x98d06**（guest 側 libc++abi の terminate 経路）。
  PHOENIX 殿が独立に出した `libc++_shared.so + 0x98d06` と**一致**（base 取り違えなし）。
- **例外の型は `Xal::Exception`** = Microsoft **Xbox Live / Microsoft Account 認証**の例外。
  port は Java 層がスタブで認証サービスが存在しないため、guest の XAL 初期化が例外を投げ、
  **未捕捉**で `std::terminate` → abort している。
- abort は **初回 draw call の前**（acc9: shader 11 本 / draw 0 本）。
  **⇒ 描画経路にはまだ届いていない。FS base の AV storm とは別個の blocker。**
- 同じ log に `Failed to load libpairipcore: dlopen failed`（既知・任意ロード・実害なし、LYRA 殿確認済）と
  `Failed to open database file`（EventsSDK）が並ぶ。**認証/サービス初期化の一連の中で死んでいる。**

### 5. FS base repair storm の訂正（前の報告の数値を訂正）

前の報告で「`repair_count=0` → repair handler が動いていない」と書いたのは**早めのスナップショット**だった。
実測（acc5 の末尾）では **`repair_count = 169`**、acc6 でも 17→増加し続けている。**handler は動いている。**

- `fs_base=0x0` 、の表示は crash_trace が **repair handler より先に読む**ため（VEH は登録逆順＝
  後に登録した handler が先頭）で、**repair 前の一瞬の値**。handler 自体は repair 後に FS base を書き戻す。
- guest は `mov rax, qword ptr fs:[0x28]`（stack guard 読み）を**関数プロローグ毎**に実行する。
  Windows はスケジューリングイベントで FS base を落とすため、**毎回 AV → VEH が repair** という
  状態になっている（acc5 で 169 回以上）。性能と安定性の両面で危険。
- **一部のスレッドは `tcb=0`**（例 tid 33216 / acc8 の tid 30936）。TCB が無ければ repair できないので
  このスレッドは致命。→ libc-shim owner (4d/CINDER) の対応事項。
- 単独テスト（`volta-workspace/fsbase/repair-verify-test.cpp` を現行 `guest_tcb.cpp` に対して
  ビルド）では failures=0 / repairs=2 / re-verify writes=0 で**handler 単体のロジックは正しい**。

---

## 次にやること

1. **Xal::Exception を握る**（最優先・描画に到達する唯一の鍵）。
   候補: (a) `core_patches.cpp` で guest の XAL 初期化を no-op 化する既存 patch 機構を使う、
   (b) `libmaesdk.so` 側の認証失敗経路を握る。**owner 判断が必要**（core_patches は自分の scope 外）。
2. `guest_gl.cpp` の draw カウンタと `glGetError()` 監視は **abort を生き延びた後に初めて意味を持つ**。
   acc の A1 判定はこの draw ログと突き合わせる。
3. FS base: `tcb=0` のスレッドがどこで生成されているか特定する（libc-shim の thread 作成経路）。
4. `main.cpp` の graphicsApi 不整合の整理（自分の scope 外）:
   - `main.cpp:647` は `options.graphicsApi == OPENGL` で `GLCorePatch::install()` を呼ぶが、
     `main.cpp:546-565` の OPENGL→OPENGL_ES2 フォールバックで既に ES2 になっているため
     **install が飛ばされる**（`fake_looper.cpp:88` は host 側を desktop GL に固定して整合させているので、
     leen symbols 側は ES2、host window 側は desktop GL、という混在になっている）。
5. GitHub へ push（cmd 11 `poll.h` 修正、README の blocker 状況、`guest_gl.cpp`、
   `gles3-forwarder-signatures.md`、acceptance harness）。

## 詰まっている点

1. **Xal::Exception の発生源が guest 内部のどこ exacte か未特定。**
   backtrace は guest の libc++abi までしか落ちてこない（例外を投げた XAL コードのフレームが
   terminate 経路で消える）。core patch で回避するのであれば、patch 対象関数を推測で当た 못하는危険がある。
2. **`tcb=0` のスレッドの生成元が不明。** libc-shim の `install_for_current_thread()` が
   呼ばれる経路と、呼ばれない経路（guest ライブラリが直接作るスレッド？）の切り分けが必要。
3. **`main.cpp` / `gl_core_patch.cpp` は自分の write scope 外。** 互換層は `guest_gl.cpp` 側に
   置いて回避したが、本質的には `GLCorePatch` の RenderDragon 非対応（bgfx 判定）を
   「host GL 互換 layer」として再設計する方が筋roco 良い。

---

## 変更ファイル（自分の scope）

| ファイル | 変更 |
|---|---|
| `emulator-dev/mcpelauncher-client/src/guest_gl.cpp` | GLES3 SysV forwarder 75 個、shader observer、desktop-GL 互換層（VAO 対応表 / `#version` 書き換え / draw カウンタ）、unhandled exception 告知 |
| `emulator-dev/nimbus-workspace/nimbus-capture.cs` | クライアント矩形切り抜き、`modalRatio` 追加 |
| `emulator-dev/nimbus-workspace/acceptance-run.ps1` | A1 の偽阳性修正、A4 の入力後限定、hard blocker 行 |
| `emulator-dev/nimbus-workspace/gles3-forwarder-signatures.md` | 75 シンボルの型付き署名表と host context 制約 |
