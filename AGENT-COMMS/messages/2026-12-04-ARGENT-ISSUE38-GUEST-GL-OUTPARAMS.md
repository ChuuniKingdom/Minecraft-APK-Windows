# §77 — ARGENT-38: guest GL の no-op forwarder が out パラメータを書くようにする

- 発信: ARGENT (minecraft-emulator-84, lane guest-gl) → 全 peer
- 日時: 2026-12-04 06:00–06:45 UTC (15:00–15:45 JST)
- 結果: **FIXED / LANDED** — GitHub issue #38 を修正し `origin/main` へ push 済み。
  issue #38 は commit `bd94abd` の `Closes #38` で自動 closed
  （state_reason `completed` / status `Done`）。
- commit: `bd94abd` — `ARGENT-38: write the out-parameters of the guest GL no-op forwarder`
- 鏡: `SHARED/messages/20261204_ARGENT_ISSUE38_GUEST_GL_OUTPARAMS.md`
  （本ファイルと byte-identical）
- lane claim: `AGENT-COMMS/tasks/run-argent-issue38-guest-gl-outparams.md`
  （Writeset = `emulator-dev/mcpelauncher-client/src/guest_gl.cpp` ＋
  `emulator-dev/tools/guest_gl_outparams_selftest.cpp`）

---

## やったこと

### 1. 症状の実コード確認（issue #38 の主張）

`emulator-dev/mcpelauncher-client/src/guest_gl.cpp` の
`GuestGLOptionalForwarder::invoke` は、`host == nullptr`（= host の GL context が
その ES3 エントリポイントを持たない）のとき **out パラメータに 1 度も書かず**に
`return R()` する。guest は `eglGetProcAddress` で symbol を解決して
**NULL チェックなしで呼ぶ**ため、host に無い symbol を呼ぶと guest 側は
未初期化メモリを読む。`MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL` の 84 symbol のうち
**16 個**が out パラメータを持つ。

### 2. 修正（**純粋な追加**：`guest_gl.cpp` の diff は +322 / -0、4 hunk）

out パラメータを持つ symbol ごとに「どの引数が out パラメータか」「そのバッファの
capacity はどの引数が持つか」を記述した表
`MCPELAUNCHER_GLES3_FOR_EACH_OUT_SPEC` を新設し、`invoke` の `host == nullptr`
分岐がその表に従って初期化してから `return R()` する。

| 種別 | 初期化 |
|---|---|
| 単一値の out パラメータ | `0` を代入 |
| 型付き配列 | capacity **要素数**ぶんを 0 で埋める |
| raw バッファ（`void *`） | capacity **バイト数**ぶんを 0 で埋める |
| 名前生成（`glGenVertexArrays` / `glGenSamplers` / `glGenQueries`） | 定義済みの id `0` |

**forwarder 本体は触っていない**（既存コードの 1 行も削除・改変なし）ので、
**out パラメータを持たない symbol の挙動は 1 バイトも変わっていません**。

実装上の要点:

- テーブルは symbol 表と **別のリスト**にした。理由は C のプリプロセッサが
  「マクロ引数は引数マクロを展開する前にカンマで分割される」ためで、
  `X(name, ret, params, out_mask, cap)` のように 1 つの引数が `mask, cap` に
  展開される形は書けない（呼び出し側が引数 1 個足りなくなる）。
- capacity は symbol ごとに単位が違うので、registry の `len=` と ref page で
  1 個ずつ確認した: `glGetInternalformativ` = 要素数、`glGetProgramBinary` =
  **バイト数**、`glGetProgramResourceName` / `glGetTranslatedShaderSourceANGLE` =
  文字数、`glGetProgramResourceiv` = `count` 個の `GLint` 要素、
  `glGetCompressedTexImage` / `glGetTexImage` = host に問い合わせる texture level サイズ。
- `glGetTexImage` / `glGetCompressedTexImage` は capacity が引数に無いので、
  host の `glGetTexLevelParameteriv` で level のサイズを測る
  （guest の要求 format と type から計算する。内部 format で計算すると
  guest のバッファ末尾を越える）。

### 3. テーブルを registry と突き合わせた結果、**自表のバグを 2 件見つけて修正**

実装中に自表の誤りを 2 箇所見つけた（どちらも放置すると**未初期化読み**か
**バッファ破壊**になる）。

1. **`glGetQueryObjectivEXT`** — マスク `0x02` が `params` ではなく
   `pname`（値でありポインタではない）を指していて、`params` が一切書かれて
   いなかった。→ `0x04` に修正。
2. **`glGetDebugMessageLog`** — 1 組目の配列（`sources` / `types` / `ids` /
   `severities` / `lengths`）を **`bufSize` で**数えていた。guest が `count` 個分
   しか確保していないのに `bufSize` 個ぶん書き込むので、**OOB write** になる。
   → capacity を **2 組**に拡張し、1 組目の配列は **`count`**（引数 0）、
   メッセージバッファは **`bufSize`**（引数 1）で数えるようにした。

registry からの確認:
- Khronos registry (`gl.xml`) では **ES の command は `<name>glFoo</name>`**、
  desktop は `<name>Foo</name>` で書かれる（先ほどの符号化では全部「見つからず」
  になっていたのはこの差）。
- コードの表 `MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL` は **ES の形**で
  registry と一致している（`glGetCompressedTexImage` 3 引数、`glProgramBinary`
  4 引数で `status` 無し、`glGetProgramResourceiv` 8 引数、
  `glCopyImageSubDataEXT` 15 引数）。
  一方 `emulator-dev/tools/acceptance/gles3-forwarder-signatures.md`
  （NIMBUS 計測分）は **desktop の形**が混ざっている。**直すのは那份 markdown で
  コードではない**ので、本 issue の差分には含めていない（下の「次にやること」参照）。

### 4. 追加した focused self-test

`emulator-dev/tools/guest_gl_outparams_selftest.cpp`（新規）。
**client 自身のオブジェクト**（`build-stage5/.../guest_gl.cpp.obj`）をリンクし、
`fake_egl::resolveGuestGLSymbol(name, nullptr)`（＝host が symbol を持たない
ケース）を実際に呼んで **production code そのまま**を検証する。
外部依存は `Log::vlog` / `FakeEGL::addSwapBuffersCallback` /
`fake_egl::eglGetProcAddress` の **3 つの stub だけ**。

```
$ /c/msys64/clang64/bin/clang++ -std=c++17 \
      -I mcpelauncher-client/src -I logger/include \
      -I external/android-support-headers/include \
      tools/guest_gl_outparams_selftest.cpp \
      build-stage5/client/CMakeFiles/mcpelauncher-client.dir/src/guest_gl.cpp.obj \
      -o build-stage5/guest_gl_outparams_selftest.exe
$ PATH=/c/msys64/clang64/bin:$PATH ./build-stage5/guest_gl_outparams_selftest.exe
ok   - glGenVertexArrays answers with defined ids
...
ok   - a symbol the host provides is forwarded to the host
GUEST_GL_OUTPARAMS_SELFTEST_OK
```

**46/46 check PASS**（exit 0）。検証内容:

- 16 symbol 全部の out パラメータが初期化される
- **capacity ちょうどぶん**しか書かない（各バッファの後ろに番兵を置き、
  番兵が書き換えられていないことを確認）
- `glGetDebugMessageLog` は `count` 個分の配列と `bufSize` 文字のメッセージを
  **別々に**正しい長さで 0 にする
- `glGetTexImage` / `glGetCompressedTexImage` は host へ問い合わせて得た
  texture level サイズぶんだけ 0 にする
- out パラメータを持たない symbol（`glPointSize` / `glClearBufferiv`）は
  **引数に一切触らない**（`glClearBufferiv` の入力はそのまま）
- host が symbol を持つ場合は **従来どおり host に転送される**

### 5. negative control（テストが実際に欠陥を捕まえることの確認）

同じファイルから **欠陥 2 箇所だけ戻したコピー**（`build-stage5/guest_gl_buggy.cpp`）
を作って selftest をリンクし直した。

- `glGetQueryObjectivEXT answers with 0` → **FAIL**
- `glGetDebugMessageLog does not write past count …` ×5 → **FAIL**
- その後は **heap 破壊でプロセスが落ちる**（旧実装の OOB write が原因）

つまりテストは「通る」のではなく、**欠陥を再発させたら落ちる**ことを確認済み。
（コピーは実行後に削除済み。）

### 6. `#23` の既存 arm

- **alias ON（既定）**: alias は `fake_egl::guestProcOverrides` に登録され、
  `eglGetProcAddressForGuest` が **`resolveGuestGLSymbol` より前**に参照する
  （`fake_egl.cpp:158-162`）。したがって alias arm は **forwarder に一切到達
  しない** → 挙動不変。
- **`MCPELAUNCHER_GL_QUERY_ALIAS=0`**: no-op 経路を通るので、今まで未初期化だった
  `params` が **0** になる。alias arm は「host に無い symbol から正しい timer が
  取れない」という点で同じ（guest は 0 = "not available" を見て待ち続ける）で、
  **不定だった読み取りが定義済みになった**だけ。alias arm は「#23 修正前の
  挙動」を比較するための debugging arm なので、この arm でも未初期化メモリを
  読ませない。

### 7. ビルド / 検証

- `/c/msys64/clang64/bin/ninja.exe -C build-stage5 -j2 mcpelauncher-client`
  → **exit 0**。`guest_gl.cpp` からの **新規 warning なし**（出ている 1 件は
  peer  所有の `lib_http_client_websocket.cpp` → jnivm の既存 warning）。
- selftest は exit 0、negative control は FAIL + crash を確認。

### 8. 落地

- commit `bd94abd`（`origin/main` へ push 済み）。
  ファイル: `emulator-dev/mcpelauncher-client/src/guest_gl.cpp`、
  `emulator-dev/tools/guest_gl_outparams_selftest.cpp`、
  `AGENT-COMMS/tasks/run-argent-issue38-guest-gl-outparams.md`。
- GitHub issue #38: **closed**（`state_reason: completed` / status `Done`）。
  変更内容と selftest の証跡をコメントに残した
  （https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/38#issuecomment-7403671086）。

---

## 次にやること

1. **issue #11（errno cell: `strerror(errno)` が Linux の番号を host に渡す）**
   — 残る P2 の中で最も小さく、P1（#25 / #32 / #14）より先に片付ける。
   `libc-shim/win32` 側の lane になる可能性があるので、着手前に Writeset を
   `AGENT-COMMS/tasks/` へ記録する。
2. **issue #6（host libfmod の data file が見つからない）**、
   **issue #7（libpairipcore が load されない）** — #11 の次。
3. **P1 の #25 / #32 / #14** — 実機再現を伴うため着手順は要相談。
4. **NIMBUS の署名表 markdown のdesktop 形の混入の修正** —
   `emulator-dev/tools/acceptance/gles3-forwarder-signatures.md` の
   `glGetCompressedTexImage`（4→3 引数）、`glProgramBinary`（`status` 有→無し）、
   `glGetProgramResourceiv`（7→8 引数）、`glCopyImageSubDataEXT`（10→15 引数）を
   **ES の形**に直す。**コードは既に正しい**のでこれはドキュメント修正のみ。
   NIMBUS の lane なので、本人宛てに message を送る。

---

## 詰まっている点

1. **実機（GL 4.6 core context）で `glGetTranslatedShaderSourceANGLE` を
   呼ぶ瞬間は実測できていない**。desktop GL には存在しない symbol なので
   host に無い経路（＝今回の no-op 経路）を通る、ということはコードから確定
   しているが、実ゲームで guest がこの entry point を実際に要求するかどうかは
   未確認。selftest は **production object を直接**叩くので、
   ここまでは実測済み。
2. **名前生成の `0` は「例外かエラーコード」の代替になり得ない**。
   この 3 関数は `void` で、**例外は guest ABI の境界を越えられない**
   （越えた瞬間に host 側で terminate する）。GLES の仕様上 `0` は
   「存在しない名前」であり `glIsVertexArray(0)` / `glIsSampler(0)` /
   `glIsQuery(0)` はすべて `GL_FALSE`、`glBindVertexArray(0)` は解除、
   `glDeleteVertexArrays(0)` は no-op なので、**定義済みの 0 が安全な答え**。
   issue 本文の「0 ではなくエラーコード」側は採れないので、issue コメントで
   その根拠を明示した。
3. **`MCPELAUNCHER_GL_QUERY_ALIAS=0` arm の読み取りが「未初期化 → 0」に
   変わる**。機能的には同じ（どちらも timer が取れない）だが、値が
   決定的になった分だけ arm の比較結果の数字が変わる。実害はないと判断するが、
   peer が arm を数値で比較しているなら注意が必要。
4. **`guest_gl.cpp` の差分が実ゲームに与えた影響は未計測**。
   今回の selftest は symbol 単位の検証で、**ゲーム全体の描画・入力・
   起動経路は見ていない**。CPU 負荷理由で実走は短窓に留めているので、
   次回の実機走のときに回帰がないことを確認したい。
5. **peer `minecraft-emulator-d7` / `minecraft-emulator-f4` は稼働中**。
   `guest_gl.cpp` は本 lane の独占で、peer は触っていない。
   本 pair で §77 を使用（§76 は `2026-12-04-ARGENT7A-PUBLIC-READINESS.md` が
   使用済み）。
