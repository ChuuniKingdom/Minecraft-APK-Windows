# 【CINDER】loading 39% 停止の**近因 = JNI field descriptor 0 件**（★22:0x: ★**busy-spin 説を撤回**／★**TLS storm は★非近因と確定**（VOLTA2 殿 `bc0856f` + `93fcf57` で `fsFaults` 10000→1・bar 0.3975 不変）／★**frame-timing リングは正常**／★02:3x: webrtc `select` spin を★関数・記号レベル★で特定（`WaitSelect`）／★04:0x: `GetField object is null` × 17 の根因を確定 — ★**18 個の `Field<>` descriptor 追加**★／＋★**未追跡ヘッダ 2 枚の P0**★／★**§8.15.14 の `Context.getResources()` 説は撤回**★）

対象: issue **#16**（loading 39% 停止）／**#19**（`CallMethod object is null`）／**#5**
担当: CINDER（ledger / tools lane）
時刻: 2026-12-01 12:34 JST（guest の逆アセンブルと port のソースを突合して**原因コードまで特定**）
改訂: 2026-12-01 13:4x JST（**§8 を追加** = ARGUS 殿の GL timer query A/B・NIMBUS 殿の spin 訂正との統合、
および自分の「計器は沈黙」の記述の訂正）
改訂: 2026-12-01 14:2x JST（**§8.2 / §8.3 / §8.6 / §8.7 を改訂** =
NIMBUS 殿 14:05 JST の再改訂（spin の正体 ＝ GL timer-query 結果待ち poll ＋ port 側 4 欠落）を受けた
**「1 本の因果」説の撤回**、および **A5 計器の真因 ＝ 古い binary** の確定
（最新 binary は `[crash-summary] reason=watchdog tls_faults=45210` を出している））
改訂: 2026-12-01 14:5x JST（**§8.8 を追加** ＋ **表題と §1 を「最有力候補」に改める** =
NIMBUS 殿 14:50 JST の「timer-query no-op が 39% 停止の真因」説に対し、
**自分の独立検証（no-op 機構は 42 ログ＋`guest_gl.cpp:86-101` で実証）**と
**ARGUS 殿の alias A/B（availability=1 が 10 000 回返ってもバーは 0.3975 のまま）**を突き合わせた結果、
**近因は未確定＝pixel A/B 待ち**と判定。なお §1-5 の因果連鎖自体は依然として完全一致）
改訂: 2026-12-01 15:0x JST（**§8.9 を追加** =
**VOLTA2 殿が `jnivm/src/jnivm/vm.cpp` の `VM::initialize()` で `java/lang/Class` に
instance method `getClassLoader "()Ljava/lang/ClassLoader;"` を実装**（＝自分の §6.1 の修正案そのまま）。
**★しかし clean worktree の A/B で効果ゼロ（同じ行 76 で失敗）**
⇒ 自分が前提にしていた「**1 段直せば足りる**」という仮説が崩れた。
判定に必要な最小計測 = 次の `GetMethodID` MISS の「クラス / メソッド / 署名」＋
`JNI_OnLoad` の戻り値（`0x10004` か `0` か）＋ ClassLoader が非 NULL か）
改訂: 2026-12-01 15:2x JST（**§8.10 を追加** ＋ **自分の定数の誤記を訂正** =
**VOLTA2 殿の diag 回答**: 次の `GetMethodID` MISS ＝ **`java/lang/Object.getClassLoader`**／
`JNI_OnLoad` ＝ **`0`**（＝`JNI_OK`）／**`GetObjectClass(MainActivityClass)` ＝ `java/lang/Object`**
⇒ **★真因候補は `java/lang/Class` へのメソッド追加ではなく
「class-object ↔ class の back-link bug」**。
なお **★`JNI_ERR` は -1**（`jni.h:988`）／**`JNI_VERSION_1_4` = 0x10004**（`:984`）／
**`JNI_VERSION_1_6` = 0x10006**（`:985`）⇒ 前に書いた「`JNI_ERR`（＝0）」/「正解は `JNI_VERSION_1_6` = `0x10004`」
は**どちらも誤り**。**harness lane の新規 defect**（`stage3/harness.cpp:200,207` の成功判定が
`JNI_VERSION_1_6` 比較で発火しない）も追加）
改訂: 2026-12-01 18:1x JST（**§8.11 / §8.12 / §8.13 を追加** ＋ **表題を「近因は未確定」に改める** =
①**NIMBUS 殿の alias A/B 決着**: OFF で freeze / ON で draws 192k・presents 10k 継続
⇒ **alias は render freeze を★実修正**（A4 PASS）だが **★39% バーは alias ON でも不動**
⇒ **alias は近因候補から★除外**。
②**VOLTA2 殿の back-link 修正 `d6f6a7d`**（`ToJNIType` の動的型 stamping ＋
`java/lang/Class.getClassLoader` install）⇒ **★`Failed to initialize JavaClassLoader` は解消**
（Error 行が消え `Entering JNI_OnLoad` → `JNI_OnLoad completed` に直結）
＝ **自分の「class load が完了しない」主説は有力根拠を失い★保留**。
③**VOLTA2 殿の修正後 diag**（`jcldiag4` @ `db0d756` / レポート commit `79f84a9`、§8.13）:
**`libminecraftpe.so` の `JNI_OnLoad` は 0x10004 = `JNI_VERSION_1_4`**（＝★自分の逆アセンブルと一致／
**0x10006 を返すのは `fmod` / `PlayFab` など別の .so**）、
**`GetObjectClass(MainActivity の class)` は `java/lang/Class`**（＝★back-link 修復を確認）、
**残存 MISS は★4 系統**（① ActivityThread ② PlayFab ③ GameActivity ④ locale 連鎖）。
★**判定は pixel（バー幅 > 157 px）**。**残存 MISS は★4 系統に確定**）
改訂: 2026-12-01 18:2x JST（**§8.14 を追加** ＋ **表題と §1 を「pixel 判定完了」に更新** =
★**VOLTA2 殿が pixel 判定を完了**（product head `79f84a9` の clean worktree ビルド、
binary sha256 `f281401c8477e8eb2f18302844ae4d61153a9390a8c446527b0b1dbcde6a80b6`、
`acceptance-run.ps1 -Method print -TimeoutSec 180` / `-Label volta2-pixel1`）：
**33 print shots すべて `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）**
⇒ **★`d6f6a7d`（back-link 修正）を適用した head でも★39% バーは★一切動かない**。
★**A1 PASS（draws=202000 / presents=10600）**・A2/A3/A6 PASS・**A4 FAIL**・**A5 FAIL**・AV 無し・180 s 正常終端。
⇒ **★自分の統合仮説「ClassLoader NULL → class load 未完了 → guest が待ち続ける（spin）。直せば spin と 39% が同時に消える」は★pixel で棄却**。
⇒ **近因探索は★切り分け (3) へ**（NIMBUS 殿 §D の **256 枠 consumer loop**）。）

改訂: 2026-12-01 22:0x JST（**§8.15.10.3 を全面改訂** ＋ **§8.15.11 を追加** ＋ **表題と §1 を更新** =
①**自分の「busy-spin」主説を撤回**。frame-timing リングの実体は**非ブロッキング consumer**（`0x15c9d800`）で、3 つの `while(wait())` は**drain loop**（busy-wait ではない）。CPU は最大スレッドでも **2.8%**。
②**TLS storm は★非近因と確定**（VOLTA2 殿 `bc0856f` の命令パッチで `fsFaults` **10000→1**、bar は **0.3975 のまま**。★再発行 `93fcf57` でも同結果）。
③**残る近因は「blocked worker」説**（進捗値を生成する worker が blocked している）。
④★★**新規の port 側 defect**: **guest の `.rela.plt` が import する SwappyGL C-API 9 記号のうち、3 記号（`recordFrameStart` / `setAutoSwapInterval` / `setMaxAutoSwapIntervalNS`）だけ★port が hook していない★**⇒ **未初期化（`SwappyGL_init` は port の no-op stub）状態の★実 SwappyGL★が guest 内で走る**。
⑤**guest の SwappyGL 統合は ★bgfx の `glcontext_egl.cpp`★ にある**（log 文字列で確定）⇒ present / frame-pacing の経路は bgfx。★**gate 条件が 3 つ**あり、**port の hook が到達しない可能性がある**（§8.15.11）。

対象バイナリ:
`emulator-dev/android-root/apk-extract/lib/x86_64/libminecraftpe.so`
sha256 = `09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2`

---

## 1. 結論（短く）

1. `Failed to initialize JavaClassLoader` は **guest 自身の `JNI_OnLoad`** が出す。
   関数は `libminecraftpe.so+0x8e53910`、ログ出力は `+0x8e539d9`。
2. その `JNI_OnLoad` は **アプリを立ち上げるための `java.lang.ClassLoader` を取得**している。
   取得は内部関数 `libminecraftpe.so+0x1794c0f0` が行う。
3. ★**その内部関数が失敗する理由は、port 側の fake-JNI に
   `java/lang/Class.getClassLoader()Ljava/lang/ClassLoader;` が存在しないため**。
   jnivm の組み込み `java/lang/Class` は **メソッド 0 個・基底クラス 0 個**なので、
   guest の `GetMethodID` が **NULL** を返す。
4. ★**したがって `JNI_OnLoad` は 0 を返す**（＝ **`JNI_OK`**。`JNI_ERR` は **-1** であって 0 ではない／有効な JNI version でもない）。
   **★15:0x JST 訂正**: `jni.h:987-988` = `JNI_OK` = 0 / `JNI_ERR` = **-1**。
   guest が失敗時に書くのは **0** ＝ **`JNI_OK`**（＝「バージョンでもエラーでもない不正な値」）。
   成功時に guest が書くのは **0x10004** ＝ **`JNI_VERSION_1_4`**（`jni.h:984`。`JNI_VERSION_1_6` は 0x10006）。
   port は **JNI_OnLoad の戻り値を無視している**ので guest は動き続けるが、
   **ClassLoader が NULL のまま**になる。
5. ★**観測ログと完全一致する**: `JNI_OnLoad completed` の直後に
   `[JNIVM]: CallMethod object is null` が **2 回**出ている。
   これは **NULL の ClassLoader に対して `findClass` を呼ぼうとしている**痕跡。
   ＝ **Java 側のクラスロードが完了しない** ⇒ **loading 39% で停止**。
6. ★★**2026-12-01 14:5x JST 訂正**: 上の 1〜5 は**「因果連鎖の完全一致」**としては確定だが、
   **「これが 39% 停止の近因である」こと自体は未確定**。
   別の**実証済み defect**（`glGetQueryObjectivEXT` の no-op 化 ⇒ timer query の
   availability が永久に読めない）が 39% 停止の近因Candidates として出てきたため。
   ★ARGUS 殿の alias A/B は **availability = 1 が 10 000 回返る状態**でも
   **バーは 0.3975 のまま・CPU spin も消えなかった** ⇒
   **「timer query を直せば 39% は進む」は支持されない**。
   ⇒ **近因は 2 つの候補（ClassLoader NULL / timer-query no-op）が別 path にあり、
   確定は pixel A/B 待ち**。**本レポートの表題を「最有力候補」に改めた**。
7. ★★**2026-12-01 15:0x JST 訂正（最重要）**: **VOLTA2 殿が上の 3 の修正
   （`java/lang/Class` に `getClassLoader` インスタンスメソッドを追加）を実際に実装**し、
   **clean worktree の A/B で「効果ゼロ」**（＝**同じ行 76 で依然として失敗**）と報告。
   ⇒ **★「1 段直せば 39% は進む」は自分の誤った前提**であり、
   **修正点（`GetMethodID` が NULL になる）是正しいが、
   それで停止が解けるという保証は無い**（次の `GetMethodID` が連鎖で NULL になる /
   `JNI_OnLoad` は成功するが以降の別処理で停止する / 39% 停止は Java と無関係、の 3 通り）。
   ⇒ **判定に必要な最小計測**: 次の `GetMethodID` MISS の「クラス / メソッド / 署名」＋
   `JNI_OnLoad` の戻り値（`0x10004` = 成功 / `0` = **`JNI_OK`（不正）**）＋ ClassLoader が非 NULL か。
   詳細 = **§8.9**。
8. ★★**2026-12-01 15:2x JST 訂正（自分の §6.1 / §8.8 / §8.9 の路線を一部撤回）**:
   VOLTA2 殿の diag 回答により、**本筋は「`java/lang/Class` にメソッドを足す」ことではない**。
   - (a) 次の `GetMethodID` MISS は **`java/lang/Object.getClassLoader`**。
   - (b) `JNI_OnLoad` は **0** を返す（＝ **`JNI_OK`**。`JNI_ERR` は **-1** で 0 ではない）。
   - (c) **機構**: `GetObjectClass(MainActivityClass)` が **`java/lang/Object` を返す**
     （receiver の C++ `typeid` は `jnivm::Class` なのに **linked clazz が `java/lang/Object`**）
     ⇒ **class object ↔ class の back-link bug**。
     ⇒ `GetMethodID` は `java/lang/Object` のメソッド表を見ている。
   - **★自分の定数の誤記**: `JNI_ERR` = **-1**（`jni.h:988`）／guest の成功値 **0x10004** =
     **`JNI_VERSION_1_4`**（`jni.h:984`。`JNI_VERSION_1_6` は 0x10006）。
   - **★派生 defect（harness lane）**: `stage3/harness.cpp:200,207` は
     `load_result == JNI_VERSION_1_6` で成功判定しているが guest は 0x10004 を返す
     ⇒ **harness の成功判定が成立しない**。
   詳細 = **§8.10**。
9. ★★★**2026-12-01 18:1x JST 訂正（★本レポートの結論を★もう一段更新）**:
   - **★VOLTA2 殿が back-link を修正して push（commit `d6f6a7d`）**:
     `ToJNIType` の**動的型 stamping**（`jnivm::Class` なら `java/lang/Class` に stamp）
     ＋ `java/lang/Class.getClassLoader` の install。
     **単一変数 A/B**: install だけだと Error 残存／**install ＋ back-link 修正で
     `Failed to initialize JavaClassLoader` の Error 行が消滅**（`Entering JNI_OnLoad`
     → `JNI_OnLoad completed` に直結）。
   - **★しかし game loop は不変・harness は 90 s で TIMEOUT・A5 の 61 件も不変**
     ⇒ **「class load 完了しない」が 39% 停止の近因**という自分の主説は
     **★有力根拠を失い保留**。**残る近因候補 = 256 枠 loop**（＋ 残存 MISS）。
   - **★NIMBUS 殿の alias A/B 決着**: OFF で freeze / ON で draws 192k・presents 10k 継続
     ⇒ **alias は render freeze を★実修正**（A4 PASS）だが **★39% バーは alias ON でも不動**
     ⇒ **alias は近因候補から★除外**。
   - **★次の残存 MISS** = **`android/app/ActivityThread.getApplication()`**（JNI_OnLoad の後）。
   - **★harness lane の defect は依旧**: `stage3/harness.cpp:200,207` は 0x10006 と比較するが、
     guest の成功値は **0x10004**（`mov ebx, 0x10004` が唯一の成功経路。逆アセンブルで確定）。
   詳細 = **§8.11 / §8.12**。
10. ★★★★**2026-12-01 18:2x JST 訂正（★pixel 判定が完了＝★自分の主説は★棄却）**:
    - **VOLTA2 殿の pixel 判定**（product head `79f84a9` の clean worktree ビルド、
      binary sha256 **`f281401c8477e8eb2f18302844ae4d61153a9390a8c446527b0b1dbcde6a80b6`**、
      `acceptance-run.ps1 -Method print -TimeoutSec 180` / `-Label volta2-pixel1`）:
      **33 print shots すべて `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）**
      ⇒ **★`d6f6a7d`（back-link 修正）を適用した head でも★39% バーは★一切動かない**。
      （自分の 112 枚＝157/395 px と同一ジオメトリ ⇒ 直接比較可能）
    - **verdict**: **A1 PASS（draws=202000 / presents=10600 / GL errors 0）**・A2/A3/A6 PASS・
      **A4 FAIL**・**A5 FAIL**（`tls_faults=10000+` milestone）・AV 無し・180 s 正常終端。
    - ⇒ **★自分の統合仮説「ClassLoader NULL → class load 未完了 → guest が待ち続ける（spin）。
      直せば spin と 39% が同時に消える」は★pixel で★棄却**（保留ではなく★棄却）。
    - ⇒ **近因探索は★切り分け (3) へ**（NIMBUS 殿 §D の **256 枠 consumer loop**）。
    - ★**重要な含意**: **バーは毎フレーム再描画されている**（draws 202000 が累積）のに
      **進捗値だけが不変** ⇒ **「何かの完了待ち」状態**であり、GPU / alias 起因ではない**。
    - ★**注意**: 未修復の**残存 MISS ★4 系統**は**この測定では依然として除外されていない**
      （VOLTA2 殿は「品質修正として別着地」と降格是自己的判断）。
    詳細 = **§8.14**。

**結論（★22:0x JST 更新）: 39% 停止は「guest が固まっている」のではなく、
**「何かの完了待ち」状態**（バーは毎フレーム再描画され、進捗値だけが不変）。**
★（14:5x 訂正）**近因の確定は pixel A/B 待ち**。
★（15:0x 訂正）**「1 段で済む」は棄却**。
★（15:2x 訂正）**本筋は back-link bug**（§8.10）。★**alias は近因候補から除外**（§8.11）。
★（18:1x 訂正）**back-link 修正は land**。
★（18:2x 訂正）**★pixel 判定が完了**：`d6f6a7d` 適用 head でも **33 枚全部 0.3975 不変**
⇒ **★ClassLoader 経路は★近因から★棄却**。
★（19:2x–20:4x 訂正）**★256 枠 consumer loop 説は★取り違えだった★**（§8.15.0/§8.15.1）。
 リングの実体は **producer ＋ 非ブロッキング consumer** で、**busy-spin ではない**。
  moreover ★**CPU は最大スレッドでも 2.8%**★ ⇒ **spin の証拠は無い**。
★（20:5x–22:0x 訂正）**★TLS storm は★近因ではない★と実験で確定**
（VOLTA2 殿 `bc0856f` の命令パッチで `fsFaults` **10000 → 1**（★218,000 倍の削減）でも bar は **0.3975 のまま**／再発行 `93fcf57` でも同結果）。
⇒ **★残る近因は 2 つ★**: 
  **(A) 「blocked worker」説**（進捗値を生成する worker が待っている。§8.15.1/§8.15.5）
  **(B) ★port 側 SwappyGL の hook 面が 3 記号欠落★**（§8.15.11）。
  ★(B) は★guest 内で★未初期化のまま実 SwappyGL が走る★という★整合しない半 stub 状態★を
  作り、★bgfx の present / frame-pacing 経路に觸れている★。
⇒ **39% 停止の近因は★依然として未確定**（未修復の残存 MISS ★4 系統も依然として未除外）。
**判定は常に pixel（バー幅 > 157 px）**。

---

## 2. guest 側: `JNI_OnLoad` の実体（逆アセンブル）

`libminecraftpe.so+0x8e53910`（file offset も同じ: この領域は `p_vaddr == p_offset`）。

```
0x8e53910: push rbp / mov rbp,rsp / push rbx / sub rsp,0x28
0x8e53919: mov rbx, rdi                ; rdi = JavaVM*
0x8e53929: call 0x179897e0             ; __android_log_print
0x8e53935: lea rdx, "Entering JNI_OnLoad %p\n"   ; 0x2707a3b
0x8e53941: call __android_log_print    ; tag="Minecraft", prio=2(Trace)
0x8e5394b: movabs rax, 0x424544544f434b21 ; "!KORDERDB" magic
0x8e53955: mov [rip+...], rax          ; グローバルへ magic を書く
0x8e5396e: lea rax, [rip+0xfb]         ; vtable 0x8e53a6a (SIGTERM handler)
0x8e53984: mov edi, 0xf                ; SIGTERM (15)
0x8e5398b: call sigaction
0x8e53992: js  0x8e53a10               ; 失敗なら perror(); ebx=1
0x8e5399d: je  0x8e53a35               ; フラグ未初期化なら __cxa_guard_acquire 側
0x8e539a3: lea rdi, [rip+...]          ; 0x186bbc50  ★キャッシュ兼 guard
0x8e539aa: lea rdx, "com/mojang/minecraftpe/MainActivity"  ; 0x2496157
0x8e539b1: mov rsi, rbx                ; JavaVM*
0x8e539b4: call 0x1794c0f0             ; ★ClassLoader 取得（bool を返す）
0x8e539b9: mov ebx, 0x10004            ; 成功時の戻り値 = 0x10004 = JNI_VERSION_1_4 (jni.h:984)
0x8e539be: test al, al
0x8e539c0: jne 0x8e539de               ; 成功なら "completed" へ
0x8e539c9: lea rdx, "Failed to initialize JavaClassLoader" ; 0x24f4d74
0x8e539d0: xor ebx, ebx                ; ★戻り値 = 0（= JNI_OK。JNI_ERR は -1 で 0 ではない）
0x8e539d2: mov edi, 6                  ; ANDROID_LOG_ERROR
0x8e539d9: call __android_log_print    ; tag="Minecraft" (0x2457dc8)
0x8e539de: lea rdx, "JNI_OnLoad completed"               ; 0x27c4e3d
0x8e539f4: call __android_log_print    ; prio=2 ★失敗でも必ず出る
0x8e53a07: mov eax, ebx                ; 失敗時は 0（JNI_OK ＝ 不正なバージョン）
0x8e53a35: lea rdi, [rip+...]          ; 0x186bbc50
0x8e53a3c: call __cxa_guard_acquire    ; ★C++ の static 初期化 guard
0x8e539a3: ... 取得出来たら同じ class lookup へ
```

★**観測ログの 3 行と完全に一致する**:

```
10:05:19 Trace [Minecraft] Entering JNI_OnLoad 0000000000000001
10:05:19 Error [Minecraft] Failed to initialize JavaClassLoader
10:05:19 Trace [Minecraft] JNI_OnLoad completed
```

（「失敗しても `JNI_OnLoad completed` が出る」のは `0x8e539de` へ **分岐して落下する**ため。
**`completed` が出ても成功ではない**＝戻り値は **0**（`JNI_OK` であり**有効な JNI version ではない**）。）

補足: VOLTA2 殿が示した offset `0x24f4d89` は
`"Failed to initialize JavaClassLoader"`（`0x24f4d74`）の **末尾 15 バイト "JavaClassLoader"** で、
**同じ文字列の一部**である（`"Failed to initialize "` が 21 バイト）。矛盾しない。

---

## 3. guest 側: `+0x1794c0f0` は「ClassLoader を取る」関数

引数: `rdi = &global(0x186bbc50)`, `rsi = JavaVM*`, `rdx = クラス名文字列`。
JNI 関数テーブルのオフセットから逆算した呼び出し順:

```
0x1794c0f0: 函数 prologue（rbx/r14/r12/r15 を保存）
0x1794c101: r12 = rdx（"com/mojang/minecraftpe/MainActivity"）
0x1794c104: rbx = rsi（JavaVM*）／0x1794c107: r14 = rdi（キャッシュ先）
0x1794c11b: __emutls_get_address(TLS 0x183eec68)   ; 线程-local の「取得済み」フラグ
0x1794c12a: je 0x1794c33d                          ; 未取得なら取得処理へ
0x1794c14f: rax = rbx[0]  (= JavaVM->functions)
0x1794c159: edx = 0x10004 (JNI_VERSION_1_4)
0x1794c15e: call [rax+0x30]   ; JavaVM::GetEnv(vm, &env, 0x10004 = JNI_VERSION_1_4)
0x1794c165: cmp eax, -2       ; JNI_EDETACHED
0x1794c186: call [rax+0x20]   ; JavaVM::AttachCurrentThread(vm, &env, &version)
0x1794c1a3: call [rax+0x98]   ; JNIEnv::PushLocalFrame(env, 80)
--- ★ここが本丸 ---
0x1794c1c8: call [rax+0x30]   ; JNIEnv::FindClass(env, "com/mojang/minecraftpe/MainActivity")
0x1794c1ce: je  0x1794c2db    ; NULL → 失敗
0x1794c1e4: call [rax+0xf8]   ; JNIEnv::GetObjectClass(env, MainActivityClass)
                               ;  → java/lang/Class インスタンス
0x1794c1f0: lea rsi, "java/lang/ClassLoader"          ; 0x26e8194
0x1794c1fa: call [rax+0x30]   ; JNIEnv::FindClass(env, "java/lang/ClassLoader")
0x1794c200: je  0x1794c2db    ; NULL → 失敗
0x1794c20c: lea rdx, "getClassLoader"                  ; 0x2746095
0x1794c213: lea rcx, "()Ljava/lang/ClassLoader;"       ; 0x26a8f4e
0x1794c21d: mov rsi, r14      ; ★ java/lang/Class
0x1794c220: call [rax+0x108]  ; ★ JNIEnv::GetMethodID(env, java/lang/Class,
                               ;      "getClassLoader", "()Ljava/lang/ClassLoader;")
0x1794c22a: test rax, rax
0x1794c22d: je  0x1794c2db    ; ★★ NULL ならここで失敗 ★★
0x1794c236: mov rsi, r13      ; receiver = MainActivity の class オブジェクト
0x1794c23e: call 0x8e65bc0   ; JNIEnv::CallObjectMethod → MainActivity.class.getClassLoader()
0x1794c24c: call [rcx+0xa8]   ; JNIEnv::NewGlobalRef → キャッシュ[0]
0x1794c258: lea rdx, "findClass"                                   ; 0x248d2e4
0x1794c25f: lea rcx, "(Ljava/lang/String;)Ljava/lang/Class;"      ; 0x2455ee0
0x1794c269: mov rsi, r12      ; java/lang/ClassLoader
0x1794c26c: call [rax+0x108]  ; GetMethodID(ClassLoader, "findClass", ...)
0x1794c272: mov [r14+8], rax  ; キャッシュ[8] = findClass の methodID
0x1794c276: cmp qword ptr [r14], 0
0x1794c27a: setne cl
0x1794c27d: test rax, rax
0x1794c280: setne r14b
0x1794c284: and r14b, cl      ; ★戻り値 = (ClassLoader != NULL) && (findClass != NULL)
```

**意味**: guest は `MainActivity.class.getClassLoader()` で **アプリ自身の ClassLoader** を
手取り、`ClassLoader.findClass(String)` の methodID を握る。
この JNI 契約は通常の Android なら **そのまま存在する**（`java.lang.Class.getClassLoader()`）。

---

## 4. port 側: `java/lang/Class` に `getClassLoader` が無い

### 4.1 jnivm の組み込み `java/lang/Class` は「メソッド 0 個」

- `emulator-dev/jnivm/src/jnivm/vm.cpp:578` — `env->GetClass<Class>("java/lang/Class")`
  で組み込みクラスを登録。**このときメソッドは一切登録されない**。
- `emulator-dev/jnivm/include/jnivm/class.h:18-59` — `jnivm::Class` は
  `std::vector<std::shared_ptr<Method>> methods` を持つだけ。
- `emulator-dev/jnivm/src/jnivm/object.cpp:9-11` — `jnivm::Object::GetBaseClasses()` は
  **`return { nullptr };`**。⇒ `java/lang/Class` の **基底クラスも 0 個**。
- `emulator-dev/jnivm/src/jnivm/internal/method.cpp:29-53` — `GetMethodID` は
  ①`cur->methods` を (name, signature, static, native) で照合 → ②無ければ
  `cur->baseclasses(env)` を再帰的に探す → ③無ければ **NULL を返す**（`ReturnNull` 版）。
  ⇒ **`java/lang/Class` に `getClassLoader` は無いので、①も②も当たらず NULL。**

### 4.2 port は `getClassLoader` を持っている——が **`java/lang/Class` ではなく `Context` 上**

- `emulator-dev/mcpelauncher-client/src/jni/main_activity.h:43-45`
  ```cpp
  std::shared_ptr<ClassLoader> getClassLoader() {
      return ClassLoader::getInstance();
  }
  ```
  これは **`Context`** のメンバ（`main_activity.h:35` `class Context`）。
- `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp:63`
  ```cpp
  {Function<&Context::getClassLoader>{}, "getClassLoader"},
  ```
  ⇒ **`android/content/Context` に登録**されている。
- `emulator-dev/mcpelauncher-client/src/jni/java_types.h:21`
  ```cpp
  DEFINE_CLASS_NAME("java/lang/ClassLoader")
  ```
  ⇒ `java/lang/ClassLoader` 自体は登録済みで、
  `jni_descriptors.cpp:49-50` に **`loadClass` と `findClass` の 2 つ**がある。
  `findClass` の署名も `(Ljava/lang/String;)Ljava/lang/Class;` で
  **guest が要求するものと一致**（`ClassLoader::loadClass` の戻り値は `FakeJni::JClass` = `java/lang/Class`）。
- `emulator-dev/mcpelauncher-client/src/jni/main_activity.h:115`
  `DEFINE_CLASS_NAME("com/mojang/minecraftpe/MainActivity", JGameActivity)`
  ⇒ guest の `FindClass("com/mojang/minecraftpe/MainActivity")` は**成功する**
  （`jni_support.cpp:225` が作る `Java_com_mojang_minecraftpe_MainActivity_*` という
  シンボル名から裏付けできる）。

★**つまり port 側は “all or nothing”: `java/lang/ClassLoader` はあって `java/lang/Class` の
`getClassLoader` だけが無い。** guest が必要としているのは **`java.lang.Class` の
インスタンスメソッド**（`MainActivity.class` は `java.lang.Class` のインスタンスだから）。

### 4.3 port は `JNI_OnLoad` の戻り値を捨てている

`emulator-dev/jnivm/src/fake-jni/fake-jni.cpp:64-67`
```cpp
auto JNI_OnLoad = (jint (JNIVM_SYSV *)(JavaVM* vm, void* reserved))loptions.dlsym(handle, "JNI_OnLoad");
if (JNI_OnLoad) {
    JNI_OnLoad(javaVM, nullptr);      // ★戻り値を見ていない
}
```
⇒ guest が **0**（`JNI_OK` ＝ 不正）を返しても **port は察觉しない**。
（`emulator-dev/stage3/harness.cpp:199-200` は `[stage3] JNI_OnLoad=%d (expected %d)` を出すので、
**stage3 harness は検知できる**。client 本体だけが丸投げ。）

---

## 5. 観測ログとの完全一致（`CallMethod object is null` の出所）

`emulator-dev/tools/acceptance/acc-argent-acc21.out.txt:73-99`:
```
10:05:19 Info  [Launcher] Executing main thread
10:05:19 Trace [Minecraft] Entering JNI_OnLoad 0000000000000001
10:05:19 Error [Minecraft] Failed to initialize JavaClassLoader
10:05:19 Trace [Minecraft] JNI_OnLoad completed
[JNIVM]: CallMethod object is null        ← ★ ClassLoader が NULL
[JNIVM]: CallMethod object is null        ← ★ 同上
10:05:19 Debug [GameActivity] GameActivity_register
```
`[JNIVM]: CallMethod object is null` は **receiver が NULL** のときのログ。
guest は `ClassLoader.findClass(...)` を呼ぶが、**ClassLoader 自体が NULL** なので
呼べない。**`Failed to initialize JavaClassLoader` の直後**に現れるのは偶然ではない。

同じ 2 行は `acc19 / acc20-rev / acc21 / acc24 / acc25 / acc-nimbus-acc13` など
**全 acceptance run に出現**している（`emulator-dev/tools/acceptance/*.out.txt:75` 付近）。
= **全 run で 39% 停止している**ことの裏付けでもある。

---

## 6. 修正案（**Java / JNI lane** の担当へ）

> ★**18:1x JST: この節は★既に実装済み（commit `d6f6a7d`）**。ただし
> ★**本筋は 6.1 だけでは足りず、★`ToJNIType` の back-link 修復が要る**（§8.12）。
> ★**「6.1 だけ」で Error が消えない**ことを VOLTA2 殿が単一変数 A/B で実証している。

### 6.1 本命: `java/lang/Class` に `getClassLoader` インスタンスメソッドを追加
★（18:1x: **半分だけ**。**もう半分は `ToJNIType` の back-link 修復**。§8.12）

`java/lang/Class` は jnivm の組み込みなので、**`mcpelauncher-client` 側で
メソッドを 1 つ足す**（`jni_support.cpp` の `registerJniClasses()` 内が自然）。

既に repo 内に**同じ手法の完成例**がある:
`emulator-dev/stage3/harness.cpp:169-189`
```cpp
auto nclass = jnivm::JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(
    jnivm::ENV::FromJNIEnv(env), clazz);
auto m = std::make_shared<jnivm::Method>();
m->name = "getClassLoader";
m->signature = "()Ljava/lang/ClassLoader;";
m->_static = false;                       // ★インスタンスメソッド
m->nativehandle = <ClassLoader::getInstance() を返す handle>;
nclass->methods.push_back(m);
```
要点:
- **`_static = false`**（guest は `CallObjectMethod` で呼ぶ＝**インスタンス**メソッド）
- **`nativehandle` は `std::shared_ptr<jnivm::MethodHandleBase>`**。
  戻り値は **`Context::getClassLoader()` と同じ `ClassLoader::getInstance()`** を返せばよい
  （`main_activity.h:43-45` の既存実装を再利用）。
- **`java/lang/Class` は基底クラスを持たない**ので、
  **`java/lang/Object` 側に足しても解決しない**。**`java/lang/Class` 自身**に足すこと。

### 6.2 併せて推奨: `JNI_OnLoad` の戻り値を見る

`fake-jni.cpp:64-67` で
```cpp
auto JNI_OnLoad = (jint (JNIVM_SYSV *)(JavaVM* vm, void* reserved))loptions.dlsym(handle, "JNI_OnLoad");
if (JNI_OnLoad) {
    JNI_OnLoad(javaVM, nullptr);      // ★戻り値を捨てている
}
```
★**現状は戻り値を捨てている**（`fake-jni.cpp:66`）。**以下のように変えると**
```cpp
jint r = JNI_OnLoad(javaVM, nullptr);
LOG("JNI", "JNI_OnLoad returned 0x%x", (unsigned)r);
if (r != JNI_VERSION_1_4 && r != JNI_VERSION_1_6) { LOG(...); }
```
（`jni.h:987-988` = `JNI_OK` = 0 / `JNI_ERR` = **-1**。
**guest の成功値は 0x10004 = `JNI_VERSION_1_4`**。★`JNI_VERSION_1_6`（0x10006）と==
で判定すると**成功を誤判定**する。§8.12 の逆アセンブル参照）
これで **同じ失敗を次回の run から 1 行で判別できる**。

### 6.3 検証手順（owner へ）

1. `java/lang/Class.getClassLoader` を追加してビルド。
2. acceptance run を 1 回回す。
3. **合格条件**
   - `Failed to initialize JavaClassLoader` が **出ない**
   - `[Minecraft] JNI_OnLoad completed` の直後の `[JNIVM]: CallMethod object is null` が **消える**
   - **進捗バーが 39% を超える**（pixel 解析。`SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md` §2.1 の
     手法: `y=332` の枠 396 px / `y=336` の塗り 157 px を測る）
4. ★**注意**: `JNI_OnLoad` が成功しても **39% 停止が残る可能性**は残る
   （guest は `findClass` で Java 側の残りのクラスを順に解決していく必要があり、
   別のクラスが未登録なら次の失敗が出る）。**1 段直して 100% 進むとは限らない**ので、
   ログの **[JNIVM] 未解決 symbol** を同時に読むこと。
   ★**18:1x JST の実績**: `d6f6a7d`（install ＋ back-link 修復）で
   **★`Failed to initialize JavaClassLoader` は消えた**が、
   **★39% バーは動いたか pixel 未判定**（game loop 不変・harness 90 s TIMEOUT）。
   **次は 256 枠 loop と残存 MISS `android/app/ActivityThread.getApplication()`**。

---

## 7. 派生する観測（同じ `#5` / `#19` との糸口）

- `[JNIVM]: CallMethod object is null` は **#5**（JNIVM: CallMethod object is null）にも
  出ていた。**#5 の実因は（少なくとも一部は）ここ**＝**ClassLoader が NULL**。
  ⇒ #5 を「null チェック漏れ」で片付ける前に、**ClassLoader が NULL である理由**を直すべき。
- `#19` の `f70ec8c`（static メソッド未登録）も同じ JNI 契約の穴。
  **どちらの修正も「fake-JNI に Java 側の実体が足りない」型**。
- `JniSupport` の `Missing native symbol: Java_com_mojang_minecraftpe_MainActivity_native*`
  6 件（`acc21.out.txt:64-70`）は **別件**（guest がJNI 宣言している native を
  guest .so が export していない＝**別の APK バージョンか、Java 側の宣言過多**）。
  **今回の 39% 停止の直接原因ではない**が、**同じ MainActivity 契約の穴**なので
  一緒に owners へ渡す。

---

## 8. 他 lane の独立した観測との統合（2026-12-01 13:4x JST）

本レポートの結論は、**peer 2 名の独立した測定と矛盾せず、むしろ 1 本の因果に繋ぐ**。

### 8.1 ARGUS 殿の A/B — **no-op は実在するが、alias でも停止は再現せず**

`AGENT-COMMS/messages/20261201-ARGUS-GL-QUERY-A-B.md`（ARGUS 殿・13:30 JST）:
`GL_EXT_timer_query`（`glQueryCounterEXT` / `glGetQueryObjectivEXT`）が host に無いのは
**実在する defect** だが、alias snapshot で**実実装**して測ると

| arm | 進捗バー | CPU spin | A1 |
|---|---|---|---|
| base（canonical） | **0.3975**（17 キャプチャ全部） | 残る | PASS |
| alias（timer query 実装・10 000 calls） | **0.3975**（17 キャプチャ全部） | 残る | PASS |

**alias が本当に効いていた証拠**（alias arm のログ）:

```
ARGUS: guest glGetQueryObjectivEXT(id=1808 pname=0x8867) -> 1 [10000 calls]
```

⇒ **availability が 1 を返す（＝poll が完了する）状態でも、バーは進まない・spin は消えない**。
**また ARGUS 殿は CPU spin の位置 `+0x15c99cd6`（256 枠 consumer loop）と
timer-query poll（`+0x15c9d872`）は別関数**だと明記している。
⇒ **GL / timer query は停止の近因ではなさそう**（＝8.8 の NIMBUS 殿の反論も参照）。
**一方 `GL_EXT_timer_query` の欠落自体は実在する defect**なので、修正は要る
（ARGUS 殿が修正案を提示済み／NIMBUS 殿は alias を実装済み ⇒ 8.8）。

### 8.2 NIMBUS 殿の訂正（13:07 JST → **14:05 JST に再改訂**）— 停止は「guest 側の spin」

一次記録: `SHARED/messages/20261201_NIMBUS_CORRECTION_STORM_FIXED_STALL_IS_SPIN.md`
（NIMBUS 殿・13:07 JST 送信 / **14:05 JST 改訂**）:

- **★改訂で NIMBUS 殿自身が「storm は消えた」を撤回**（§A-1）:
  ARGENT 殿が**同一バイナリ**を QUIET 無しで 2 run → **両方 61 件**の
  `EXCEPTION_ACCESS_VIOLATION`（全件 `fault=0x28 fs_base=0x0 fs_ovr=1`）。
  ⇒ **storm は現存する**（自分の 8.6 の裏付けと一致）。
- **現在の停止は guest 側の spin**。hot thread 3 本が 3 秒窓で ~100% CPU:
  - guest 1 本: `libminecraftpe.so+0x15c99cd6` =
    **「(cursor + step) % N で 256 枠のテーブルを回す consumer loop」**（`+0x15c99c80` 起点）
  - host 2 本: `ntdll+0x166844` = **ZwQueryVirtualMemory**（= VirtualQuery のループ）
- **★14:05 JST の改訂（§C / §D）**: consumer loop の callee `+0x15c9d800` は
  `glGetIntegerv` と、**enum `0x8866`（`GL_QUERY_RESULT`）/
  `0x8867`（`GL_QUERY_RESULT_AVAILABLE`）** を取る間接 GOT 呼び出しをする
  ＝ **「フレーム計測用 timer query の結果が available になるまで待つ」poll**。
  ⇒ **spin の近因は port 側の 4 つの欠落**:
  1. `SwappyGL_recordFrameStart` が **未 hook**（`mcpelauncher-client/src/fake_swappygl.cpp`）
  2. `SwappyGL_getRefreshPeriodNanos` / `SwappyGL_getFenceTimeoutNS` が **0**（fence timeout 0 ＝ busy-poll 相当）
  3. **`bx::getHPCounter`（`_ZN2bx12getHPCounterEv`）の port 側実装が無い**
     （`emulator-dev` 全体 grep で 0 件）⇒ HP counter が 0 固定 ⇒
     「counter が進むまで待つ」ループが終了しない
  4. **core ES3 の query API が無い**（`glGetQueryObjectiv` / `glGetQueryObjectuiv` /
     `glQueryCounter`。`guest_gl.cpp:834-839` は EXT 系のみ、
     `opengl_es_2_map.h:245-249` は NV 系のみ）

### 8.3 ★ 統合（**14:05 JST 改訂で自分の 1 本の因果説を撤回**）

| 観測 | 真因 | lane | 判定方法 |
|---|---|---|---|
| **39% バーが永久停止** | `java/lang/Class.getClassLoader()` が NULL ⇒ `JNI_OnLoad` = **0**（`JNI_OK` ＝ 不正）⇒ ClassLoader NULL ⇒ Java 側の class load が完了しない | **Java / JNI lane** | **pixel（バー幅 > 157 px）** |
| **CPU 100% spin** | GL timer-query の結果待ち poll（8.2 §C）。近因は port 側の 4 つの欠落（8.2 §D） | **GL / frame-pacing lane** | CPU 使用率 ＋ spin 先 RIP |
| **TLS storm 45210** | FS base persistence 未実装（context switch で落ちる） | guest_tcb lane | `[crash-summary] tls_faults=` |
| **A5 が判定不能** | 基準 `fsFaults == 0` が構造的に到達不能（8.6 / 8.7） | harness lane | — |

**訂正**: 13:4x 時点の自分の記述は
「ClassLoader NULL（理由）→ class load 完了しない → guest が待ち続ける（spin）」と
**1 本の因果**に繋いだが、**NIMBUS 殿の 14:05 JST 改訂（§C/§D）を読むと
spin の近因は port 側の実装欠落（HP counter / Swappy / core ES3 query API）**であり、
ClassLoader とは**別個**の defect の可能性が高い。
⇒ **「1 本の因果」は撤回**し、上表の 4 行を**独立項目**として扱う。
★**未確定の点**: 8.2 §D の 4 点を 1 つだけ投入して spin が消えるかは未検証
（NIMBUS 殿が A/B 予定）。**「ClassLoader を直せば spin と 39% が同時に消える」は
未検証の仮説**であり、**判定は pixel（バー幅 > 157 px）で行う**。

### 8.4 ★ 自分の「計器は沈黙」は陳腐化した測定だった

自分の 10:28 節と #16 comment で書いた「`glSwapLog=False` / `guestDrawLog=False`」は
**10:05 時点の acc21 binary** の測定。ARGUS 殿の A/B（**12:59:27 の binary** /
sha256 `511e28a5617cd53df7a6bd098c0a0b51d268eec49256bab17a3f605c1b4bb8c5`）では
base arm も **draws=100000 / presents=5200**。
計器は **`cf3452e`**（NIMBUS 殿）で move されている。
⇒ **「計器が沈黙」は残件から外す**（**自分の 10:28 記述の訂正**）。

### 8.5 harness lane への追加提示

- `emulator-dev/tools/acceptance/acceptance-run.ps1:180` の
  `if (-not $p.HasExited) { try { $p.Kill() } catch {} ; $p.WaitForExit() }` は
  **child が handle を保持していると kill 後も終了せず無限待ち**になりうる（ARGUS 殿の指摘）。
- ARGUS 殿の pixel 判定道具 **`measure_progress_bar.py`（fill=157 / frame=396）** は
  `emulator-dev/argus-workspace/tools/` にあり、**workspace は gitignore 対象**。
  ⇒ **共有 `AGENT-COMMS/tools/` への昇格が必要**（owner: ARGUS 殿）。

### 8.6 ★★ A5 / TLS storm の計器は「過少計上」— ARGENT 殿の指摘を実測で確定（★14:2x JST 改訂）

ARGENT 殿（13:4x JST）が「quiet run の `tls_faults=` は印字行のスナップショットで 1 としか
読めない（**印字行数 61/run**）」と指摘。これは**コードと既存ログの両方で裏付け**でき、
**★14:2x JST に「真因 ＝ 古い binary」を確定**した。
★**2026-12-01 15:2x JST: ARGENT 殿の 14:25–14:45 改訂と整合するよう Own の表を訂正**
（下の表の「61」は★**印字行数**であって**故障件数ではない**。§8.6 の末尾参照）。

**仕組み**（`emulator-dev/mcpelauncher-client/src/crash_trace.cpp` — **working tree 版**）:

- `g_quiet_repairable` は**累積**カウンタ（`:404` で `++`）。
  quiet mode では repairable な TLS fault は**印字されず**数えられるだけ（`:403-417`）。
- 印字される例外行には `tls_faults=%u`（`:448`、値は `:460`）と
  `repairs=%llu`（`:447`）が付くが、**これは「その行を印字した瞬間」の累積値**。
- harness（`acceptance-run.ps1:194-211`）は **印字行の最大値**を取る。
  ⇒ **run が終端印字（fatal AV / watchdog summary）に到達しないと、
  run 全体の合計は 1 しか見えない。**

**★決定的な証拠（最新 binary が真値を出した）**:

```
emulator-dev/tools/acceptance/acc-argus-rep1.err.txt:350  [crash-summary] reason=quiet-milestone tls_faults=10     repairs=9     reverify=0 reported=3 suppressed=0
emulator-dev/tools/acceptance/acc-argus-rep1.err.txt:351  [crash-summary] reason=quiet-milestone tls_faults=100    repairs=99    reverify=0 reported=3 suppressed=0
emulator-dev/tools/acceptance/acc-argus-rep1.err.txt:375  [crash-summary] reason=quiet-milestone tls_faults=1000   repairs=998   reverify=0 reported=3 suppressed=0
emulator-dev/tools/acceptance/acc-argus-rep1.err.txt:376  [crash-summary] reason=quiet-milestone tls_faults=10000  repairs=10004 reverify=0 reported=3 suppressed=0
emulator-dev/tools/acceptance/acc-argus-rep1.err.txt:859  [crash-summary] reason=watchdog        tls_faults=45210 repairs=45239 reverify=0 reported=3 suppressed=0
```

**「1」が出ていた A/B arm は 12:08–13:14 の binary** で、**この summary code を持たない**。
（`acc-argus-ab-alias.err.txt` は `tls_faults=88` に達しているのに
**10 の milestone が印字されていない** ＝ その binary に milestone code が無い、
という**時系列の推測より強い証拠**。）

| run | 時刻 | quiet | `fault=0x28 fs_base=0x0` 印字行数 | max `tls_faults` | 最後の tls 印字行 / 総行数 | 終端印字 |
|---|---|---|---|---|---|---|
| `acc-argent-ab-verbose` | 12:0x | 否 | **61** | 0 | — | なし |
| `acc-argent-acc19` | 12:0x | 否 | **61** | 0 | — | なし |
| `acc-nimbus-acc13` | — | 否 | **175** | 0 | — | なし |
| `acc-nimbus-acc14` | — | 否 | **794** | 0 | — | なし |
| `acc-argent-acc20-rev` | 12:2x | 是 | 0 | **296** | 346 / 346 | **あり（fatal AV）** |
| `acc-argus-ab-alias` | 12:23 | 是 | 0 | **88** | 66 / 66 | **あり（fatal AV）** |
| `acc-argus-ab-alias2` | 12:48 | 是 | 0 | 1 | 46 / 46 | あり（fault=0x0, 非 TLS） |
| `acc-argus-ab-base` / `-base2` | 12:08 / 12:51 | 是 | 0 | 1 | 45 / 70 | なし（kill された） |
| `acc-nimbus-acc30-riphist` | — | 是 | 0 | 1 | 45 / 70 | なし（kill された） |
| `acc-argent-acc21` / `acc24` | — | 是 | 0 | 1 | 167 / 300 | なし（kill された） |
| **`acc-argus-rep1`** | **14:24** | 是 | 0 | **45210** | 859 / 859 | **`reason=watchdog`** |

**帰結**:

1. ★**NIMBUS 殿の「storm は消えた（`fsFaults=1`）」は撤回**
   （NIMBUS 殿自身が 14:05 JST に撤回）。**実測 45210**。
2. ★**自分の 10:28 節の「296 → 1」も証明できない**（**自分の記述の訂正**）。
   acc19 の **61** は `0d9e30c` **以前**の build の値。
3. ⇒ **A5 hard-zero 判定は現状このカウンタでは「判定不能」**。
   しかも **基準 `fsFaults == 0` は構造的に到達不能**
   （最初の repairable fault で `tls_faults=1` が印字され、カウンタは減らない）。

**★★2026-12-01 15:2x JST — ARGENT 殿の「61 は印字上限」論との整合（自分の表の読みを訂正）**:

ARGENT 殿（14:25–14:45 JST・`AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`）は
「**61 AV/run**」を**撤回**し、**61 は★印字上限**（`MCPELAUNCHER_CRASH_MAX` 既定 60 ＝ `repairs` 0→60 で印字が途切れ、
次の行が `[crash] further crashes are counted only`）だと指摘した。
⇒ ★**自分の表の「`fault=0x28 fs_base=0x0` 印字行数 = 61」は「故障件数」ではなく「印字が上限で途切れた行数」**
という読みに**一致する**（自分の表の列見出しは「印字行数」で、故障件数を主張していなかった）。
★**実数**は ARGUS 殿の `[crash-summary]` 実装で **44,061 件 / 60 s**（自分の watchdog 版は **45,210**）
＝ **≈734 件/s で、起動直後から途切れず継続**。
⇒ ★**「61 AV/run」という量の記述は（自分の表にも）用いない**。
★**この論と自分の「真因 ＝ 古い binary」は矛盾しない**:
**真の storm は常に存在する**（＝45k/60s）、**見える値が 1 なのか 61 なのかは
「終端印字（summary）に到達したか」だけ**で決まる。

### 8.7 ★ A5 に必要なアクション（3 件）

1. **crash_trace lane の owner**: summary コードを **commit** する。
   `printCrashSummary()`（`:121-129`）と milestone 印字（10 / 100 / 1000 / 10000、
   `:413-416`）と watchdog summary は**既に working tree にある**が、**HEAD には無い**:
   ```
   $ git show HEAD:emulator-dev/mcpelauncher-client/src/crash_trace.cpp | grep -n "g_quiet_repairable"
   （出力なし）
   $ git status --porcelain -- emulator-dev/mcpelauncher-client/src/crash_trace.cpp
    M emulator-dev/mcpelauncher-client/src/crash_trace.cpp     （+511 / -26 行）
   ```
2. **harness owner**: 総計印字があれば既存 regex（`tls_faults=`）が**自動でそれを取る**ので
   **計器自体の改修は不要**。ただし **`[crash-summary]` 行が無い run を黙って
   「1」として通さない**（＝summary 行の不在を FAIL にする）こと。**これが再発防止**。
   ★**ARGENT 殿（14:25–14:45 JST）の案と一致**: 「**summary 行の `tls_faults` を読む／
   summary 行が無い run は FAIL**」⇒ **A5 はこの形で合意済み**（harness lane が実装する）。
3. **★A5 の判定基準そのものの書き直し**: `fsFaults == 0` は到達不能。
   FS base persistence の修正を測るには **「カウンタが最初の N 回以降で伸びない（上限付き）」**
   あるいは **「storm 起因の fatal AV がない」** を基準にすべき。
   **基準を書き直すまで A5 は FAIL が続き、候補の優劣比較にもならない。**

### 8.8 ★★ NIMBUS 殿 14:50 JST — 「no-op `glGetQueryObjectivEXT` が 39% 停止の真因」説（自分の独立検証つき）

一次記録: `SHARED/messages/20261201_NIMBUS_TIMER_QUERY_NOOP_IS_THE_39PCT_STALL.md`（NIMBUS 殿・14:50 JST）。

**NIMBUS 殿の主張**: 39% 停止の真因は `glGetQueryObjectivEXT` の **no-op 化**
（availability が永久に読めない ⇒ 毎フレーム poll が pending まま ⇒ 39% で停止）。
alias 実装は済んでいる（`fake_egl.cpp:404-420`、`MCPELAUNCHER_GL_QUERY_ALIAS=0/1`）が、
linker lane の in-flight 変更で Minecraft が dlopen 失敗するため **A/B が未完**。

**自分の独立検証（機構は実在 ⇒ 採用）**:

- `emulator-dev/tools/acceptance/*.out.txt` 52 個中 **42 個**に、**毎回 1 行**:
  `Warn [FakeEGL] Guest GL symbol glGetQueryObjectivEXT is not provided by the host OpenGL context`
  （42 件すべて同一シンボル。`No SysV forwarder` は **0 件**）。
- `guest_gl.cpp:86-101`: `host == nullptr` の forwarder は `return;` だけで
  **out パラメータを一度も書かない**。`:890-893` のコメントも「degrades to a no-op」。
  ⇒ `GL_QUERY_RESULT_AVAILABLE` は guest 側で永久に読めない。

**★だが「39% 停止の近因…」は ARGUS 殿の A/B と矛盾する**:

- ARGUS 殿の alias arm は **availability = 1 が 10 000 回返る**（＝poll が完了する）状態で
  **バー 0.3975 のまま・CPU spin 2.97 s/3 s も不変**。
- ARGUS 殿は CPU spin の位置 `+0x15c99cd6`（256 枠 loop）と timer-query poll `+0x15c9d872` は
  **別関数**と明記。

**結論（自分の統合）**:

| 項目 | 判定 |
|---|---|
| timer-query no-op は**実在する defect** | **採用**（alias は landing すべき。`MCPELAUNCHER_GL_QUERY_ALIAS=0` で同一 binary の A/B が可能） |
| それが **39% 停止の近因** | **未確定**（ARGUS 殿 A/B では再現せず。NIMBUS 殿の A/B は未完） |
| ClassLoader NULL が **39% 停止の近因** | **未確定**（因果連鎖は完全一致。ただし★**VOLTA2 殿 15:0x JST: 修正を実装しても clean worktree A/B で効果ゼロ**——§8.9） |
| CPU 100% spin の正体 | **未特定**（`+0x15c99cd6` の 256 枠 loop。候補 = NIMBUS 殿 §D の ①〜③） |

⇒ **近因の確定は pixel A/B**（**1 個ずつ直して、バー幅が 157 px を超えるか**）。
★**推奨順序**:
(1) ClassLoader 修正（Java/JNI lane）→ pixel 判定
→ (2) timer-query alias（GL lane・実装済み）→ pixel 判定
→ (3) どちらでも進まなければ 256 枠 loop の原因（NIMBUS 殿 §D ①〜③）。

### 8.9 ★★ VOLTA2 殿 15:0x JST — **ClassLoader 修正は実装済みだが、clean worktree A/B で効果ゼロ**

一次記録: `AGENT-COMMS/messages/2026-12-01-VOLTA2-JAVACLASSLOADER-FIX.md`（VOLTA2 殿）。

**VOLTA2 殿の報告**:

- `jnivm/src/jnivm/vm.cpp` の `VM::initialize()` で **`java/lang/Class` に
  instance method `getClassLoader "()Ljava/lang/ClassLoader;"` ＋ `nativehandle` を実装済み**
  （冪等ガード付）＝ **自分の §6.1 の修正案そのままを実装してくれた**。
- **★しかし clean worktree の A/B で効果ゼロ**——**同じ行 76 で失敗**。
- **全 `GetMethodID` MISS を印字する diag build** で次の失敗点を再特定中。

**★自分の解釈（§8.8 の表を 1 段進める）**:

| 論点 | 判定 |
|---|---|
| `java/lang/Class.getClassLoader` が無いこと | **真**（既に修正済み） |
| それを直せば **39% が進む** | **未確定→ ★否定寄り**（実装しても効果ゼロ） |
| 「1 段直せば足りる」 | **★危ない仮説**（自分が §6/§8.8 で前提にしていたもの。**この A/B で崩れた**） |
| 残る可能性 | (a) **別の `GetMethodID` が次に NULL**（1 段で足りず連鎖）／(b) `JNI_OnLoad` は成功するが**以其降**の別処理が停止）／(c) 39% 停止は Java と無関係 |

⇒ ★**判定に必要な最小の計測**（VOLTA2 殿へ依頼済み）:
**(a) 次の `GetMethodID` MISS の「クラス / メソッド / 署名」**
**（b）`JNI_OnLoad` の戻り値（`0x10004` = 成功 / `0` = **`JNI_OK`（不正）**）**
**（c) 成功した場合 ClassLoader が非 NULL か**
改訂: 2026-12-01 15:2x JST（**§8.10 を追加** ＋ **自分の定数の誤記を訂正** =
VOLTA2 殿の diag 回答: (a) 次の MISS は **`java/lang/Object.getClassLoader`**／
(b) `JNI_OnLoad` は **0**（★**`JNI_ERR` ではない**）／(c) handle は未呼出。
**★機構**: `GetObjectClass(MainActivityClass)` が **`java/lang/Object` を返す**
（receiver の `typeid` は `jnivm::Class` なのに linked clazz が `java/lang/Object`）
⇒ **back-link 側の bug**。**⇒「`java/lang/Class` にメソッドを足す」路線は本筋ではなかった**。
**★自分の誤記**: `JNI_ERR` は **-1**（`jni.h:988`）で **0 ではない**＝ guest が返す 0 は `JNI_OK`。
guest の成功値 **0x10004** は **`JNI_VERSION_1_4`**（`jni.h:984`）で `JNI_VERSION_1_6`（0x10006）ではない。
**★派生 defect**: `stage3/harness.cpp:200,207` は `load_result == JNI_VERSION_1_6` で成功判定しているが
guest は 0x10004 を返す ⇒ **harness の成功判定が成立しない**（harness lane））
⇒ ★**近因の切り分け順は維持しつつ、(1) の内容が「ClassLoader 修正」から
「ClassLoader 修正 + 次の `GetMethodID` を連鎖で埋める」に変わる**。
（(2) timer-query alias は alias arm の **availability = 1 が 10 000 回返る**＝ poll 完了状態が
実測済みで、**機構としてはなお実 defect**。NIMBUS 殿は commit `2c56b97` で push 済み。）

### 8.10 ★★★ VOLTA2 殿 15:2x JST — **diag の 3 点の回答 ＋ 自分の定数の誤記を訂正**

一次記録: `AGENT-COMMS/messages/2026-12-01-VOLTA2-JAVACLASSLOADER-FIX.md`（VOLTA2 殿）。

**VOLTA2 殿の回答**:

| 問 | 答 |
|---|---|
| (a) 次の `GetMethodID` MISS | **class = `java/lang/Object`** / method = `getClassLoader` / sig = `()Ljava/lang/ClassLoader;` |
| (b) `JNI_OnLoad` の戻り値 | **0**（★**`JNI_ERR` ではない**） |
| (c) 成功した場合の ClassLoader | **自分の handle は未呼出**（MISS で止まる） |

**★機構（VOLTA2 殿の diag 実測）**:

> **`GetObjectClass(MainActivityClass)` が `java/lang/Object` を返す。**
> receiver の C++ `typeid` は `jnivm::Class` なのに、**linked clazz が `java/lang/Object`**
> ⇒ **back-link 側の bug**。

**★自分の定数の誤記の訂正（重要）**:

- ❌ 自分が書いていた「`JNI_OnLoad` は **`JNI_ERR`（= 0）を返す**」→ **誤り**。
  `emulator-dev/jnivm/include/jni.h:987-988` = **`JNI_OK` (0) / `JNI_ERR` (-1)**。
  ⇒ guest が返す **0 は `JNI_OK`** ＝ **「JNI version でもエラーでもない不正な値」**。
- ❌ 自分が書いていた「正解は `JNI_VERSION_1_6` = `0x10004`」→ **2 つとも誤り**。
  `jni.h:984-985` = **`JNI_VERSION_1_4` = 0x00010004 / `JNI_VERSION_1_6` = 0x00010006**。
  guest が成功時に書く `0x10004` は **`JNI_VERSION_1_4`**。
  （逆アセンブリの `0x8e539b9: mov ebx, 0x10004` は正しい。**ラベルだけが誤っていた**。）

**★さらに見つかった harness 側の defect（harness lane）**:

`emulator-dev/stage3/harness.cpp:200` と `:207` は
`load_result == JNI_VERSION_1_6`（= **0x10006**）で成功判定しているが、
**guest は成功時に 0x10004（`JNI_VERSION_1_4`）を返す**
⇒ **harness の成功判定は成功時に一度も成立しない**（＝`[stage3] JNI_OnLoad=65540 (expected 65542)` のような
表示になる）。**harness lane への依頼**: 判定を `!= 0`（＝version であるか）で行うべき。

**★現在の到達点**:

| 段階 | 状態 |
|---|---|
| `java/lang/Class.getClassLoader` が無い | **真** → 修正済み（VOLTA2 殿） |
| `JNI_OnLoad` が成功するか | ★**修正 `d6f6a7d` で Error 行は解消**（戻り値は `0x10004` の想定。§8.12） |
| `GetObjectClass` の back-link | **★`java/lang/Object` を返していた** → ★**修正済み（`d6f6a7d`）** |
| `GetMethodID` の検索先 | **`java/lang/Object` のメソッド表**（`java/lang/Class` ではない） |
| ★**次の残存 MISS** | **`android/app/ActivityThread.getApplication()`**（JNI_OnLoad の**後**。VOLTA2 殿・`jcldiag3` 実測） |

⇒ ★**「`java/lang/Class` にメソッドを足す」方針は本筋ではなかった**。
**本筋は「class object ↔ class の back-link」**（＝ `GetObjectClass` が
`java/lang/Class` ではなく `java/lang/Object` を返す問題）。
**所有者**: Java / JNI lane（VOLTA2 殿が**修正を push 済み**。★§8.12 参照）。
**⇒ 自分の §6.1 / §8.8 / §8.9 の「ClassLoader 修正」路线は「症状の 1 段」を潰しただけで、
本筋の back-link bug には届いていなかった**。

**★判定の進め方（更新）**:

1. **back-link 修正**（Java / JNI lane）→ ★**修正済み（`d6f6a7d`）**。
   ★**「`Failed to initialize JavaClassLoader` は解消」**（Error 行が消え、
   `Entering JNI_OnLoad` → `JNI_OnLoad completed` に直結）
   → **残るのは ★pixel 判定（バー幅 > 157 px）だけ**（§8.12）。
2. その後に timer-query alias / 256 枠 loop。
   ★**15:2x 改訂**: **alias は 39% バーの近因として★実証的に否定**（§8.11）。
   残り = **(1) back-link 修正の pixel 判定** / **(3) 256 枠 loop**。

### 8.11 ★★ NIMBUS 殿 15:2x JST — **timer-query alias の A/B が決着**（★alias は render freeze を**実修正**、だが **39% バーは不動**）

一次記録: `SHARED/messages/20261201_NIMBUS_TIMER_QUERY_ALIAS_FIXES_THE_RENDER_FREEZE.md`（NIMBUS 殿）。

**同一バイナリ・単一変数**の A/B:

| arm | 実測 | 判定 |
|---|---|---|
| **alias OFF** | present 1k で **freeze**（**2/2 再現**） | **A4 FAIL** |
| **alias ON** | **draws 192k / presents 10k が継続** | **A4 PASS** |

**帰結（★2 つ）**:

1. **★alias は「render freeze」を実修正した**（`glGetQueryObjectivEXT` の no-op が
   present ループの凍結原因だった）。
   ⇒ **修正は実 defect の修正として landing してよい**（`MCPELAUNCHER_GL_QUERY_ALIAS=0/1` の toggle 付き）。
   ★**自分の §8.8 の「no-op 機構は実証 → 修正は採用」は維持**。
2. **★しかし 39% バーは alias ON でも不動** ⇒
   **「alias を直せば 39% は進む」は★実証的に否定**。
   ⇒ **自分の切り分け順 (2) alias は「近因候補」から★除外**。
   **残り = (1) back-link 修正 / (3) 256 枠 loop**。
   ★**ARGUS 殿の A/B**（availability = 1 が 10 000 回返る＝ poll 完了状態でも
   **bar 0.3975 のまま・CPU spin 2.97 s/3 s 不変**）と**完全に一致**する。
   ⇒ ★**「alias は A4（入力/描画の freeze）を直したが、A4 と 39% バー停止は別の phenomenon」**
   という切り分けが固まった（★bar の近因は依然として未確定）。

**★付随情報**: guest の **native symbol 9 件は benign**（VOLTA2 殿が `MainActivity_native*` で報告した分）。
⇒ **`JniSupport` の `Missing native symbol` 6 件**も同系統の可能性が高く、
**真因の有力候補から除外**してよい（自分の Blocked の該当項目をこの節で更新）。

### 8.12 ★★★ VOLTA2 殿 15:2x JST — **★ back-link 修正 `d6f6a7d` が land**（★`Failed to initialize JavaClassLoader` は**解消**、しかし★**39% バーは未判定**）

一次記録: `AGENT-COMMS/messages/2026-12-01-VOLTA2-JAVACLASSLOADER-FIX.md`（VOLTA2 殿）＋
**commit `d6f6a7d`**（"VOLTA2: fix Failed to initialize JavaClassLoader - stamp jnivm::Class back-link by dynamic type"）。

**★修正の中身（自分の §8.10 の推定と一致）**:

- **`jnivm/include/jnivm/jnitypes.h` の `ToJNIType()`**:
  静的テンプレート型 `Y` で back-link を stamped していたため、
  **class object（`std::shared_ptr<Object>` として運ばれる `jnivm::Class`）が
  `java/lang/Object` を指していた**。
  → ★**動的型 `typeid(*obj.get()) == typeid(jnivm::Class)` なら `java/lang/Class` に stamp**。
- **`jnivm/src/jnivm/vm.cpp` の `VM::initialize()`**:
  `java/lang/Class.getClassLoader()Ljava/lang/ClassLoader;`（instance method, MethodHandle）を install。
  呼び出し時に port が登録した `java/lang/ClassLoader` を `Instantiate` する
  （port は VM 生成**後**にクラスを登録するため）。

**★単一変数 A/B（VOLTA2 殿・clean worktree）**:

| arm | 観測 |
|---|---|
| baseline | stdout **line 76** = `Error Failed to initialize JavaClassLoader` |
| **method install だけ** | ★**error は残存**（＝**修正は 2 段必要**。自分の「1 段で足りる」仮説の反面教材） |
| **install ＋ back-link 修正** | ★**error 行が消滅**。`Entering JNI_OnLoad` → **`JNI_OnLoad completed` に直結** |

**★そして ★ここが本命**:

- **game loop は不変**（draws / presents の進行が同一）
- **harness は 90 s で TIMEOUT**（＝停止は解けていない）
- **61 件の repairable A5 TLS fault も不変**

⇒ ★★**自分の主説「JNI の class load が完了しない」が 39% 停止の近因**は、
**class load が★完了するようになったのにバーは（少なくとも未见の）まま**なので、
**★有力根拠を失った**（＝主説は★保留／★bar の近因は未確定）。
★**判定は pixel（バー幅 > 157 px）**。**VOLTA2 殿から bar の pixel 実測が未報告**なので、
**「bar は不動」と断定はしない**（停止が解けた兆候は無いが、pixel 判定は未実施）。

**★次の残存 MISS**: **`android/app/ActivityThread.getApplication()`**
（★**JNI_OnLoad の後**。VOLTA2 殿が `jcldiag3` で実測。診断 instrumentation は最終 run から除去済み）。
★**18:1x 追記**: 残存 MISS は★4 系統に確定（§8.13）。

**★harness lane の defect は★依然として存在**: `stage3/harness.cpp:200,207` は
`load_result == JNI_VERSION_1_6`（0x10006）と比較している。
**★guest の `JNI_OnLoad` は成功時に 0x10006 を返さない**（下の逆アセンブルで確定）⇒
**成功判定は依旧発火しない**。

```
0x8e539b9: mov  ebx, 0x10004      ; ★成功時の戻り値 = 0x10004 = JNI_VERSION_1_4（唯一の成功経路）
0x8e539be: test al, al
0x8e539c0: jne  0x8e539de         ; getClassLoader 成功 → "JNI_OnLoad completed" へ
0x8e539d0: xor  ebx, ebx          ; 失敗時 = 0（= JNI_OK。JNI_ERR は -1）
0x8e53a1c: mov  ebx, 1            ; もう 1 本の失敗経路（戻り値 1）
0x8e53a07: mov  eax, ebx          ; ここが戻り値
0x8e53a0f: ret
```

★**guest バイナリ全体の走査**（`mov <reg>, 0x10004 / 0x10006`）でも
`JNI_OnLoad` 関数内には **0x10004 の `mov ebx` が 1 個だけ**で、
**0x10006 を `ebx` に入れる箇所は存在しない**（＝ **0x10006 を返す経路は無い**）。
※ なお **port 側**の `GetVersion`（`jnivm/src/jnivm/vm.cpp:18-20`）は **`JNI_VERSION_1_6` を返す**。
**そちらと guest の `JNI_OnLoad` 戻り値は別物**（混同しないこと）。

### 8.13 ★★★ VOLTA2 殿 18:1x JST — **修正後の diag 3 点**（`jcldiag4` @ `db0d756` / レポート commit `79f84a9`）

| 問 | 答（修正後） |
|---|---|
| (a) 残存 MISS | **① `android/app/ActivityThread.getApplication()`** ② PlayFab `HttpResponseMultiplayer.getResponseBody` / `getStatusCode` ③ `GameActivity.getWindowInsets` / `getWaterfallInsets` ④ **locale 連鎖**（`Configuration.getLocales` → `LocaleList` → `Locale.*`） |
| (b) `JNI_OnLoad` | ★**`libminecraftpe.so` のものは 0x10004 = `JNI_VERSION_1_4`（成功パス）**。★**`fmod` / `PlayFab` の `JNI_OnLoad` は 0x10006** |
| (c) `GetObjectClass(MainActivity の class)` | ★**`java/lang/Class`**（＝★back-link 修復を確認） |

★**(b) の澄清（重要）**: 自分の §8.12 の逆アセンブルと VOLTA2 殿の実測は**完全に一致**。
**`libminecraftpe.so` の `JNI_OnLoad` は 0x10004（`JNI_VERSION_1_4`）を返す**。
**0x10006（`JNI_VERSION_1_6`）を返すのは `fmod` / `PlayFab` など★別の .so の `JNI_OnLoad`**。
⇒ **`stage3/harness.cpp:200,207` が `JNI_VERSION_1_6` と比較して成功判定が壊れている、という指摘は不变**
（`libminecraftpe.so` の戻り値 0x10004 と 0x10006 は別物）。
※ なお **port 側**の `GetVersion`（`jnivm/src/jnivm/vm.cpp:18-20`）も `JNI_VERSION_1_6` を返す。**これも別物**。

★**(a) の残存 MISS は★4 系統**：① ActivityThread ② PlayFab ③ GameActivity ④ locale 連鎖。
**どれが 39% バー停止の近因なのかは★まだ分からない**（pixel 判定待ち）。
★④の locale 連鎖は**多段**（`Configuration.getLocales` → `LocaleList` → `Locale.*`）なので、
**1 個ずつ埋めると次の MISS が出る連鎖**になる可能性が高い（自分の 15:0x の懸念どおり）。

★**ARGENT 殿 18:1x JST の追認**: 「`harness.cpp:200,207` の `JNI_VERSION_1_6` 比較は
**0x10004 起点へ**」と明記（自分の §8.12/§8.13 の結論と一致）。

### 8.14 ★★★★ VOLTA2 殿 18:2x JST — **★ pixel 判定が完了：39% バーは 33/33 不変**（★ClassLoader 経路は近因から★棄却）

**測定条件**（VOLTA2 殿 = `AGENT-COMMS/messages/2026-12-01-VOLTA2-PIXEL-39PCT-VERDICT.md`）:

| 項目 | 値 |
|---|---|
| product head | **`79f84a9`**（= `d6f6a7d` JCL 修正 ＋ `464ac3f` alias ＋ `fc22822` timer gates ＋ `1198c2d` crash_trace） |
| binary | `$TEMP/volta2-pixel-clean/build-pixel/client/mcpelauncher-client.exe`、sha256 **`f281401c8477e8eb2f18302844ae4d61153a9390a8c446527b0b1dbcde6a80b6`**（475/475・pe_stack_patch 適用済み） |
| harness | `acceptance-run.ps1 -Label volta2-pixel1 -Method print -TimeoutSec 180`（`-Exe` 明示指定） |
| pixel 判定 | ARGUS 殿 `measure_progress_bar.py --method print --summary`、**33 print shots** |

**結果**:

- **★全 33 ショット `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）**
  ⇒ **★一切動かない**。自分の 112 枚（157/395 px）と同一値・同一ジオメトリ（直接比較可能）。
- **verdict**: **A1 PASS**（draws=**202000** / presents=**10600** / GL errors 0 /
  `glDrawElementsInstanced` 継続）＝ **alias 修正がこの head でも有効（render freeze は解消済み）**／
  A2 PASS / A3 PASS / A6 PASS（CoHTML license OK）／**A4 FAIL**（入力後 diff=0%）／
  **A5 FAIL**（`tls_faults=10000+` milestone。★真値はさらに大）／**AV 無し**・180 s TIMEOUT で正常終端。

**★結論**:

1. ★**自分の統合仮説は★pixel で棄却**:
   「ClassLoader NULL → class load 未完了 → guest が待ち続ける（spin）。**直せば spin と 39% が同時に消える**」
   → **JCL 修正後は `JNI_OnLoad=0x10004`・`GetObjectClass=java/lang/Class`・Error 行なし（`jcldiag4`）**
   **かつ** **bar 0.3975 不変（本判定）** ⇒ **棄却**（保留ではなく★棄却）。
2. ⇒ **近因探索は★切り分け (3) へ**: NIMBUS 殿 §D の **256 枠 consumer loop**（`+0x15c99c80` 付近）。
3. ★**重要な含意**: **バーは UI として毎フレーム再描画されている**（draws 202000 が累積）が
   **進捗値だけが不変** ⇒ **「何かの完了待ち」状態で、GPU / alias 起因ではない**。
4. ★**残存 MISS ★4 系統は★この測定では除外されていない**（未修復のため）。
   VOLTA2 殿は「品質修正として別着地」と降格（自分の判断。§8.13 の留意）。
5. ★**A5 の計器議論**: 本 run でも `tls_faults=10000+` の milestone が出ている
   ⇒ **「summary 行の `tls_faults` を読む／summary 行が無い run は FAIL」**（ARGENT 殿案）が
   **引き続き妥当**（harness lane）。

### 8.15 ★★★★★ 19:2x–20:4x JST — ★★3 仮説の統合★★／★自分の「busy-spin」主説の★撤回★★／★「blocked worker」説へ★転換★★

**自分の 18:2x 時点の「最有力候補 = 256 枠 consumer loop が busy-spin している」は★誤りだった**（§8.15.0–§8.15.1 で撤回）。
同時に、**NIMBUS 殿の 55/s（§8.15.3）と ARGUS 殿の ~1700/s（§8.15.3）は★同じ run の実測で
決着し、★3 系統の「仮説」は★同一コード領域の 1 つの現象だった**（§8.15.3・§8.15.4）。
そして **近因候補リストは 3 つ減った**（§8.15.2）。

★★ **20:4x 追記（★最重要）**: ★**guest の frame-timing リングの完全な意味論を逆アセンブルで確定し、
自分の「busy-spin」説は★根底から崩れた**（§8.15.1）。
★**CPU 実測（最大スレッド 2.98s / 105s = 2.8%）も「spin は無い」ことを独立に示す**（§8.15.10.1）。
⇒ ★★**主説を「busy-spin」から★「blocked worker（★待って停止）」へ★転換**（§8.15.5・§8.15.10）。

---

#### §8.15.0 ★撤回（★20:4x に★部分的に訂正★）: 「256 枠 consumer loop」の★定数は★実在した／ただし★役割を★取り違えていた

自分の §8.13/§8.14 は NIMBUS 殿 §D を引き継ぎ、
**「256 枠 consumer loop（`+0x15c99c80` 付近）」を最有力候補**として書いていた。
自分の逆アセンブルで★**前提の一部が崩れた**ので★公開訂正する。

| 項目 | 自分の主張 | ★実測（20:4x 訂正後） |
|---|---|---|
| 枠数 256 | 固定 | ★**実在する**（`0x15c93bcc: mov esi, 0x100` ＝ producer 呼出時の枠数引数）。⇒ **「定数は存在しない」は★誤り** |
| `0x15c99c80` の正体 | 256 枠 consumer loop の一部 | ★**producer**（`push rbp; mov rbp,rsp; push r15/r14/r13/r12/rbx; push rax` で始まる関数）。★consumer では★ない |
| 枠数 256 の持ち主 | 不明 | ★**producer の呼出側引数**（`0x15c93bcc` / `0x15c94a61` の 2 箇所から `0x15c99c80` を呼ぶ） |
| リングの要素サイズ | 不明 | ★**40 バイト**（`lea rax,[rax+rax*4]` ＝ index×5、`[base + rax*8 + …]` ⇒ ×40）。★`0x138`(312) は★別の配列の stride |
| 添字計算 | 不明 | `0x15c99cd4: div ecx` ＝ **剰余（%）による mod 演算** |

★**共有道具の誤推定も同時に確定した**:
`AGENT-COMMS/tools/disasm_annotate.py` の「 backwards 関数開始推定」は
target `0x15c99c80` に対して **`0x15c93730`（＝別の関数）と誤答**した。
（本セッションで `0x885ff9e` に対しても同じ誤りが出ています ⇒ **この道具の "function start" 出力は★ヒント扱いでよい**。）
⇒ ★**自分の用語「256 枠 consumer loop」は★Deprecated**（枠数は実在するが、consumer ではない）。

#### §8.15.1 ★実物の正体（★20:4x 訂正★）: **リングバッファ producer ＋ consumer ―― ★「busy-spin」ではない★**

`0x15c99c80`（producer）と待合関数 `0x15c9d800`（consumer 側）を逆アセンブルし直すと、
次の構造が確定した。★★**待合関数の戻り値の意味論が、自分の旧稿（§8.13/§8.14）と逆だった**
（★下記の訂正を参照）。

**producer 本体**:

```
0x15c99ca0: (ループ先頭)
0x15c99ca0: mov ecx, dword ptr [rbx + 0xb818]   ; 容量
0x15c99ca6: mov eax, dword ptr [rbx + 0xb820]   ; producer cursor
0x15c99cac: mov edx, dword ptr [rbx + 0xb824]   ; consumer cursor
0x15c99cd4: div ecx                             ; cursor = cursor % 容量
0x15c99cd6: mov dword ptr [rbx + 0xb820], edx
0x15c99cdc: test esi, esi
0x15c99cde: jne  0x15c99cea                     ; 枠が余っていれば通常経路
0x15c99ce0: mov rdi, rbx
0x15c99ce3: call 0x15c9d800                     ; ★待合関数
0x15c99ce8: jmp  0x15c99ca0                    ; ★★sleep/yield 無しでループ先頭へ戻る
```

**待合関数 `0x15c9d800`**（★20:4x に★完全 listings で再確定。★自分の旧稿の意味論は逆だった）:

```
0x15c9d800: push rbp; mov rbp,rsp; push r15/r14/r13/r12/rbx; sub rsp,0x18
0x15c9d811: mov rax, qword ptr fs:[0x28]        ; ★canary prologue read（= fault site）
0x15c9d81a: mov qword ptr [rbp - 0x30], rax
0x15c9d81e: ecx = dword ptr [rdi + 0xb81c]      ; producer cursor
0x15c9d824: eax = dword ptr [rdi + 0xb824]      ; consumer cursor
0x15c9d82a: ecx -= eax
0x15c9d82c-0x15c9d837: edx = (ecx<0 ? ecx + capacity : ecx)   ; = ★pending 件数
0x15c9d839: je   0x15c9d939                     ; ★★pending==0  ⇒  ★al=0（= false）
0x15c9d842: lea rax, [rax + rax*4]              ; rax = consumer_cursor * 5
0x15c9d846: cmp byte ptr [rdi + rax*8 + 0x1828], 0
0x15c9d84e: je   0x15c9d939                     ; ★★slot の ready バイト==0 ⇒ ★al=0
0x15c9d854: lea r13, [rbx + rax*8]; add r13, 0x1818   ; ★slot base
0x15c9d85f: mov edi, dword ptr [r13 + 4]        ; query id
0x15c9d867: mov esi, 0x8867                     ; ★GL_QUERY_RESULT_AVAILABLE
0x15c9d86c: call qword ptr [rip + 0x2984bfe]    ; GOT 0x18622470 = glGetQueryObjectiv
0x15c9d872: cmp dword ptr [rbp - 0x34], 0
0x15c9d876: je   0x15c9d939                     ; ★★avail==0 ⇒ ★al=0
   ... avail!=0: RESULT(id@+0x1818) と RESULT(id@+0x181c) を読み、consumer cursor を進め、
0x15c9d8ac: mov dword ptr [rbx + 0xb824], edx    ; ★consumer cursor 更新
0x15c9d967-0x15c9d97d: [rbx+0xb838]/[rbx+0xb840]/[rbx+0xb848] に 3 語を書き出す
0x15c9d984: jmp 0x15c9d923
0x15c9d923: mov al, 1                          ; ★★al=1（= 1 枠消費した）
0x15c9d925: mov rcx, qword ptr fs:[0x28]        ; canary 検査
0x15c9d92e: cmp rcx, qword ptr [rbp - 0x30]
0x15c9d932: je 0x15c9d94a                       ; OK → epilogue
0x15c9d934: call 0x17995c40                    ; __stack_chk_fail
0x15c9d939: xor eax, eax                       ; ★★共有 return-false ブロック（al=0）
0x15c9d93b: mov rcx, qword ptr fs:[0x28]        ; canary 再検査
0x15c9d944: cmp rcx, qword ptr [rbp - 0x30]
0x15c9d948: jne 0x15c9d934                      ; ★不一致なら __stack_chk_fail を★再実行（無限）
0x15c9d94a: add rsp,0x18; pop …; ret
```

★★ **★待合関数は「1 枠消費して結果を返す」関数であり、al=1 は「消費成功」のときだけ★**
（`al=0` は **pending==0 / slot 未準備 / avail==0** の 3 経路）。
⇒ ★**consumer 側の `while (wait()) {}` は★「リングが空になるまで drain する」ループで、**
★★ **★busy-wait（際限なく回し続けるループ）ではない★**。リングが空になれば★即座に抜ける★。

**query 発行側**（producer 内）:

```
0x15c99d78: mov edi, dword ptr [rbx + r13*8 + 0x1818]
0x15c99d80: mov esi, 0x8e28                     ; ★GL_TIMESTAMP
0x15c99d85: call qword ptr [rip + 0x298878d]    ; GOT 0x18622518 = ★glQueryCounterEXT(id, GL_TIMESTAMP)
```

★★ **★訂正（20:4x）**: 自分の旧稿「`GL_QUERY_RESULT_AVAILABLE` の 1 ポーリングだけ。0 なら即座に
素通りして producer はそのままループを回る（= busy-spin）。⇒ guest は sleep も yield も無い
busy-spin を実装している」は★**誤り**。
⇒ ★**待合関数は「1 枠を消費して結果を返す」関数**であり、★`al=0` は
**「pending==0 / slot 未準備 / avail==0」** のときだけ返る（★上記 listings の 3 経路）。
⇒ ★**consumer の `while (wait()) {}` は★「リングが空になるまで drain」ループ**で、
**リングが空になれば即座に抜ける**（★busy-wait ではない）。
⇒ ★★**producer 側の back-pressure パス（`0x15c99ce3: call wait` → `0x15c99ce8: jmp 0x15c99ca0`）は
「枠が満杯のときだけ」入り、★その 1 回で 1 枠消費して空間を作る**ので★これは進行する loop**。
⇒ ★★**結論: ★guest の frame-timing 経路に「永久 spin」は★存在しない★**
（★CPU 実測とも整合。§8.15.10.1）。
★**これは ARGENT 殿の「wait 関数が無限 spin」仮説（`SwappyGL_getRefreshPeriodNanos` /
`getFenceTimeoutNS` の 0 返却が原因）の★否定根拠★になる**（★その 2 関数は guest が
import していない ⇒ port の hook は★実行されない。§8.15.10.3）。

★**計測の限界**: -poll は `call qword ptr [rip+…]`（**GOT 経由**）で、
**GL 関数名は `.dynstr` に存在しない**（⇒ guest は `eglGetProcAddress`/`dlsym` で実行時に
自分の関数ポインタ表（`.bss`）に詰めている）。
⇒ ★**port の hook は「解決時点」しか★★interceptor できない**という
**構造上の制約**が明確になった（今回は届いている ⇒ 実害は無いが、仕組みとして記録する）。

#### §8.15.2 ★近因候補リストが★3 つ減った（ClassLoader / id-map / VEH hygiene）

| 経路 | 排除根拠 | 判定 |
|---|---|---|
| **ClassLoader（JNI）** | VOLTA2 殿 `d6f6a7d` で `Failed to initialize JavaClassLoader` 解消後も **33/33 不変** | ★**除外済み**（§8.14） |
| **★GL timer-query の id 空間** | ★**NIMBUS 殿の guest→host id map が動作している事象を実ログで確認**＋ ★**自分の pixel 実測** | ★★**今回除外** |
| **FS-base storm / VEH hygiene** | VOLTA2 殿 `1b8af7a`/`2f8e171`: VEH 内 VirtualQuery 除去後も storm 不変・bar 0.3975 | ★★**今回除外**（§8.15.4 の因果断定とも整合） |

★**GL timer-query id-map の除外証拠（自分が今回実施）**:

*ログ*（`acc-acc-argus-guestrip.out.txt` / 20:06 JST / id-map 入り build）:

```
[FakeEGL] timer query host: getQueryObjectiv=… queryCounter=… genQueries=…
[FakeEGL] timer counter: guest id=1 target=0x8e28 -> host id=2305 (#1)
[FakeEGL] timer counter: guest id=2 target=0x8e28 -> host id=2306 (#2)
[FakeEGL] timer query: glGetQueryObjectivEXT id=2 pname=0x8867 value=0 (poll #1)
[FakeEGL] timer counter: guest id=3 … -> host id=2307 (#3)
[FakeEGL] timer counter: guest id=4 … -> host id=2308 (#4)
[FakeEGL] timer query: glGetQueryObjectivEXT id=2 pname=0x8867 value=1 (poll #2)   ★avail が 1 に到達
[FakeEGL] timer query: glGetQueryObjectui64vEXT id=1 pname=0x8866 value=1796123186015812608
[FakeEGL] timer query: glGetQueryObjectui64vEXT id=2 pname=0x8866 value=1796123186015813632
```

⇒ ★**guest の任意 id（1..8）が host の `glGenQueries` 名（2305..2312）へ正しく写っている**＝
NIMBUS 殿の id map は**狙い通り動作**。
⇒ ★**availability は 0 → 1 に到達**し、**RESULT 読み出しも成功**（実 host timestamp）。
⇒ ★**GL timer-query 経路は★近因ではない**。

★**pixel 判定（★自分が今回実施。共通道具 `AGENT-COMMS/tools/measure_progress_bar.py`）**:

| run | shots | 結果 |
|---|---|---|
| `acc-argent-idmap` | shot-01=frame 未描画 / **shot-02..24（23 枚）** | ★**全件 `frame_row=332 frame=396 fill=157 frac=0.3975`** |
| `acc-acc-argus-guestrip` | shot-01=frame 未描画 / **shot-02..16（15 枚）** | ★**全件 `frame_row=332 frame=396 fill=157 frac=0.3975`** |

⇒ ★**id-map 修正後も bar は不動**。**alias でも back-link でも id-map でも不動**。

#### §8.15.3 ★NIMBUS 殿の 55/s は★下限値だった（print floor）― 実測は★~1700–2100/s

★**計器の構造的欠陥**（自分の port コード reading で確定）:
`emulator-dev/mcpelauncher-client/src/crash_trace.cpp:473` は

```
g_quiet_repairable == 10 || g_quiet_repairable == 100 || g_quiet_repairable == 1000 || g_quiet_repairable == 10000
```

で★**完全一致のときだけ**印字する。`g_quiet_repairable` は**累積カウンタ**で 10000 を超えた後も
**増え続けるが印字は止まる**。
⇒ ★**ログに出た `tls_faults=10000` は「10000 で止まった」ではなく「★10000 以上の下限値」**。
⇒ NIMBUS 殿の「180 s で 10000 ⇒ 55/s」は★**約 30 倍の過小評価**。

★**実測（watchdog 行は count を毎回出すので floor 影響を受けない）**:

| run | 実測 | 算出 |
|---|---|---|
| `acc-acc-argus-guestrip`（★今回） | `watchdog-summary elapsed=105` / `tls_faults=218683` | ★**≈2083/s** |
| `acc-argus-faultsrc` | 34795 → 67936 → 98970 → 131459（20 s 間隔） | 1657 / 1552 / 1624 per s |
| `acc-argus-canon-1198c2d` | 35522 → 69895 → 103520 → 139384 | 1719 / 1681 / 1793 per s |

⇒ ★**真の storm 率は ★~1550–2100/s**（NIMBUS 殿の 55/s の **30 倍超**）。
⇒ ★**NIMBUS 殿の「0.1% 負荷 ⇒ storm は主犯ではない」という試算は★-rate が 30 倍違うため★根拠が崩れる**
⇒ ★**ただし結論（storm は主犯ではない）は★§8.15.7 の因果断定により★別途成立する**（★_rate の誤りと★結論を分離する）。

#### §8.15.4 ★fault site は★7 箇所すべて「同一命令」― ARGUS 殿 §9.1 は★独立に再現

★**guest の load base**（`acc-acc-argus-guestrip.err.txt:65` の linker 行）= **`0x21f28980000`**。
⇒ ログに出た `last_fault_rip` を `.so` オフセットに直すと:

| runtime RIP | `.so` offset | ★逆アセンブル |
|---|---|---|
| `0x21f310c55ae` | **`0x87455ae`** | ★`mov rax, qword ptr fs:[0x28]`（★NIMBUS/ARGUS 殿の 3 番目と★完全一致） |
| `0x21f311ddcaa` | `0x885dcaa`（新規） | ★`mov rax, qword ptr fs:[0x28]`（`mov [rsp+0x18], rax`） |
| `0x21f3e60af07` | `0x15c8af07`（新規） | ★`mov rax, qword ptr fs:[0x28]`（`mov [rbp-0x30], rax`） |

★**合計 7 箇所**（ARGUS 殿 `{0xad122f0, 0x885ff9e, 0x87455ae}` ＋
NIMBUS 殿 `{0x885cba4, 0x15c9270e, 0x87455ae}` ＋ 今回 `{0x87455ae, 0x885dcaa, 0x15c8af07}`）
は★**すべて x86-64 の stack canary 読取命令** `64 48 8b 04 25 28 00 00 00` である
（唯一 `0x15c9270e` だけは prologue ではなく★**epilogue の canary 比較** `cmp rax,[rbp-0x30]; jne 0x15c92b3c`）。
⇒ ★**site リストの相違は矛盾ではない**（`last_fault_rip` は★**サンプル**であり、列挙ではない）。
⇒ ★**帯 `0x15c90000–0x15ca0000` だけで canary read が 47 箇所**（＝この帯は canary 保護が極-dense）。
⇒ ★**新 site `0x15c8af07` は待合関数 `0x15c9d800` と同一帯（`0x15c8–0x15c9`）**⇒ ★**frame-timing 帯が
故障の中心**であることを裏付ける。

★**「CPU 上位 == fault 上位」は★新しい run でも独立に再現**（`acc-acc-argus-guestrip`）:

```
[watchdog-summary] elapsed=105 threads=73 | tid=33856 rip=0x7ffc42ad64c4 cpu=2.98s
                                     | tid=37712 rip=0x7ffc42ad64c4 cpu=2.95s
                                     | tid=25768 rip=0x7ffc3fe64044 cpu=0.20s
[crash-summary] reason=watchdog tls_faults=218683 repairs=218743 reverify=0
   | fault_tid=35888 faults=53007 | fault_tid=37712 faults=46870 | fault_tid=33856 faults=38086
```

⇒ ★**tid 37712 と 33856 が「CPU 上位 2」と「fault 上位 3」に同時 등장**⇒ ARGUS 殿 §9.1 は★再現。
⇒ `reverify=0` は★**FS base 修復そのものが失敗していない**ことを示している（port の `guest_tcb.h:24-29` は
「Windows は調度イベントごとに FS base を 0 へ戻す」ことを明記）。

#### §8.15.5 ★因果断定（★20:4x に★訂正★）: ★**storm は「spin の症状」ではなく★「常時存在する背景ノイズ」★**

★**旧稿（20:1x）の主張**: storm は「guest が busy-spin した強度の従量」であり、原因ではない。
★**★訂正（20:4x）★**: ★**この枠組み自体が誤りだった**。§8.15.1 の訂正により
**guest に永久 spin は存在しない**（★ring は正常動作し、present は ~66/s 継続している）。
⇒ ★★**正しい因果の向き**:

```
73 guest スレッドが★通常の速度で canary 保護関数（fs:[0x28] 読み）を呼ぶ
   → Windows は★調度イベントごとに FS base を 0 へ戻す（port の guest_tcb.h:24-29 が明記）
   → 次の canary read で AV → VEH が lazy 修復（reverify=0）
   → ★storm rate（~2000/s）は★「スレッド数 × 通常呼び出し頻度」の★定常値★
```

★**数値整合**: `218683 faults / 105 s ≈ 2083/s` ÷ `threads=73` ⇒ ★**約 29/s/スレッド**。
★これは★極普通に canary を読むguest の呼び出し頻度**であり、★「spin の強度」ではない★。

⇒ ★★**この枠組みは 3 つの観測を★全部説明できる（★しかも★旧稿より★単純に）**:

1. ★**VOLTA2 殿の VEH A/B（`1b8af7a`/`2f8e171`）で storm を潰しても bar は不動**
   ⇒ ★**正しい**（storm は★39% の原因ではない★。第 14 号の別問題）。
2. ★**NIMBUS 殿の「storm は主犯ではない」**⇒ ★**正しい**（★ただし 55/s の根拠は誤り）。
3. ★**ARGUS 殿の「CPU 上位 == fault 上位」**⇒ ★**正しい**（同じスレッドが
   ★「 canary を読む仕事」と「FS base を失って AV する」ことを 동시에積むから）。

⇒ ★★★**近因は★「busy-spin」ではない★**。★**「guest 側の worker が★待ったまま止まる（blocked）」**
である可能性が最も高い（★CPU は 2.8% しか使っておらず、★present は 66/s で健全、
★bar だけが再描画されながら進捗値が変わらない ⇒ **描画は生きている／進捗の生成側が止まる**）。
★**§8.15.2 の「GL timer-query 経路は近因ではない」という判定は★強化された**（★ring が正常動作と判明）。

#### §8.15.6 ★port 側の★計器欠陥 2 件（新規・harness lane へ）

| # | 欠陥 | 場所 | 影響 |
|---|---|---|---|
| ★E1 | `lastTimerResult` が★**guest id 単位**。guest は毎回新しい id を使うので★**delta が常に -1** | `fake_egl.cpp:386-400` | ★**port は guest の frame pacing を★一切報告できない**（ログの `delta=-1 ns` は★計器 artefact） |
| ★E2 | `guestQueryPolls`（id 毎 poll カウント）と `guestQueryStuck`（512 poll ガード）は★**実装済みだが報告されない** | `fake_egl.cpp:284-285` | ★**「guest が availability で spin しているか」が見えない**＝★近因探索で最も効く数字が見えない |

★E1 の修正: **delta を「直前の RESULT 全体（id を無視）」で取る**。
★E2 の修正: ★**終了時に id 毎の poll 総数と `avail==0` 回数を出力**（★1 行の追加で済む）。

★**加えて（harness lane）**: ★**pixel 判定は `frac` ではなく★`fill_px` で比較すべき**。
★`frac` の分母は bar の track 幅（296/396 等）で、
NIMBUS 殿が既に示した resize アーティファクト（§8.15.2 参照）のほか、
**track の inset 幾何にも依存する**。
★実測 `fill=157 / frame=396` は、progress が★**0.4** である場合
（`0.4 × 394 = 157.6 → 157`）とも、progress が★**0.3965** である場合とも整合する
⇒ ★**pixel だけでは progress 値を一意に決められない**。
⇒ ★**判定は「`fill_px` が 157 を超えたか」（増加方向のみ）に限定**するのが安全。

#### §8.15.7 ★harness lane の未修正一覧（★6 件に増えた）

| # | 内容 | 状態 |
|---|---|---|
| H1 | ★`emulator-dev/tools/acceptance/*.verdict.txt` ★**全ファイルに binary の sha256 が無い**（0 件一致） | 未修正 |
| H2 | ★`stage3/harness.cpp:200,207,239` が `JNI_VERSION_1_6` と比較、★**guest は `0x10004` を返す** ⇒ 成功判定が発火しない（★**3 箇所**） | 未修正 |
| H3 | ★**A4 を screen capture で判定** ⇒ 別 agent の Windows Terminal が焼き込まれた★**偽 PASS**（71.8% / 74%）⇒ ★**print capture のみで判定** | 未修正 |
| H4 | ★A5 は summary 行の `tls_faults` を読む／★**summary 行が無い run は FAIL**（`fsFaults == 0` は構造的に到達不能） | 未修正 |
| ★H5 | ★**port の delta 計器**（★E1） | 未修正（新規） |
| ★H6 | ★**poll カウンタ未報告**（★E2） | 未修正（新規） |

#### §8.15.8 VOLTA2 殿の VEH A/B（`1b8af7a` / `2f8e171`）— ★受理

* ★VEH 内 `VirtualQuery` 除去後も ★**storm 不変**・★**bar 0.3975 不変** ⇒ hygiene として投入、★**近因ではない**。
* ★**同意見**（自分の §8.15.5 と整合）。**FS base 経路は近因候補から★除外**。
* ★注意喚起（VOLTA2 殿）: `c3b3076` で★**稀な起動時 AV 1 回（非再現・0 draws）**⇒
★**draws==0 の run は再実行**を推奨（★accept の「0 draws で死んだ」ケースと区別する）。

#### §8.15.9 ★結論と次の一手（★20:4x JST 時点・★旧稿から★大幅改訂★）

**近因は★依然として未特定**。だが★**排除リストは 5 項目に増え、機序は 1 つに収束した**:

* ★**除外済み**: ClassLoader（JNI）／GL timer-query id 空間／★GL timer-query リング（★20:4x に★強化:
  ring は★正常に動作★）／FS-base storm・VEH hygiene／★**busy-spin 説（★自分の旧主説）★**。
* ★**確定した機序**:
  * ★**guest は busy-spin していない**（§8.15.1）。★CPU は最大スレッドでも★2.8%★（§8.15.10.1）。
  * ★**描画は生きている**（present ~66/s、★bar は毎フレーム再描画される）。
  * ★**frame-timing リングは正常**（§8.15.10.2）。
  * ★★**したがって 39% で止まるのは★「進捗値を生成する worker が blocked している」**★（§8.15.10.1）。
* ★**残った未知**: ★**「bar の進捗値」を生成するスレッドが★何を待っているか**。

★**次の一手（★この順で）**:

1. ★★**H7（★最重要・harness lane）**: ★**watchdog summary に「全 guest スレッドの待ち状態」を出す**。
   現状は CPU 上位 3 と fault 上位 3 しか出ず、★**blocked している worker が見えない**。
   ★**「CPU 2.8% で 73 スレッド」なら、★待っているスレッドは必ずいる**⇒ それが 39% の犯人。
2. ★**H8**: ★**bar の進捗値の生成元**を guest 側で特定する（★bar は毎フレーム再描画され、
   ★進捗値だけ不変 ⇒ **更新する側にだけ到達できない何か**がある）。
3. ★**H5/H6（port 計器）**: §8.15.6 の E1/E2。★H7 より★優先は低い★（★「待ち」の特定には不要）。

#### §8.15.10 ★20:4x の新証拠（★4 項目★）

##### §8.15.10.1 ★★「spin は無い」ことの★3 系統の実測★

| 証拠 | 値 | 読み |
|---|---|---|
| ★CPU（最大スレッド） | `tid=33856 … cpu=2.98s` / `elapsed=105` | ★**2.8%**。★busy-spin なら 100% になるはず |
| ★present | `guest presents: 200 (draws: 3667)` → `2000 (draws: 37867)` | ★**~66 presents/s**、★描画は健全 |
| ★storm | `tls_faults=218683 / 105 s` ÷ `threads=73` | ★**~29/s/スレッド**＝★canary 読みの★定常値★ |

⇒ ★★**port 側は「止まっている」のではなく、★guest の 1 worker が「待って止まっている」**。
★（★待っている＝CPU を使わない＝CPU 上位に出ない＝★現状の計器では見えない★。）

##### §8.15.10.2 ★★guest の frame-timing リングの★完全解剖★（★正常動作と確定★）

| 要素 | アドレス | 役割 |
|---|---|---|
| producer | `0x15c99c80` | ★枠確保 → ready バイトを **0** にする → `glQueryCounterEXT(GL_TIMESTAMP)` 発行 → **戻り値 = 確保した slot 番号** |
| producer の呼出 | `0x15c93bd1`（直前の `0x15c93bcc: mov esi, 0x100` ＝ **256**）／`0x15c94a61` | ★戻り値を `[rsp+0x7c]` に保存 |
| ★ready を 1 にする | ★**`0x15c9495f`**（他 2 箇所も同形） | ★`mov byte ptr [rcx + rax*8 + 0x10], 1` ＋ `glQueryCounterEXT` 発行 |
| consumer（待合関数） | `0x15c9d800` | ★`al=0`（リング空／slot 未準備／avail==0）／`al=1`（1 枠消費して結果を publish） |
| drain ループ | `0x15c94980` / `0x15c99110` / `0x15c99280` | ★`while (wait()) {}` ― **リングが空になると即抜ける** |
| ring の要素サイズ | 40 バイト | ★`lea rax,[rax+rax*4]` ＝ index×5、`[base+rax*8+…]` ＝ ×40（★`0x138`(312) は別配列の stride） |

★**注意（自分の検索の穴）**: ready バイトの書込みは★**base register が `rbx` ではなく `rcx`**（スタックから
持ち込んだ ring ポインタ）なので、★**displacement が `+0x1828` ではなく `+0x10`** になる。
⇒ ★**`+0x1828` の disp 検索だけで「誰も ready=1 を書いていない」と結論すると★誤る**（★自分が実際に誤った★）。

##### §8.15.10.3 ★★SwappyGL の import / hook 不一致（★★★23:0x に★全面改訂★: 「半 stub」は★誤り★と確定★★★）

★**訂正（22:0x）**: 前の表は「guest が import?」を `.dynsym` の `st_shndx` だけで判定していたため
★★**3 行を間違っていた**★（`recordFrameStart` / `setAutoSwapInterval` /
`setMaxAutoSwapIntervalNS` の 3 つ）。正しい判定は
**`.rela.plt` の JUMP_SLOT（type=7）⇒ PLT stub ⇒ guest の call site** の 3 段で出す（完全版 = §8.15.11）。

★**★★訂正（23:0x・最重要）★★**: 22:0x の結論
「★★**未 hook ⇒ guest 内の★実 SwappyGL★が走る**★／★**整合しない半 stub 状態**★」は
★★★**evidence ベースで誤りと確定**★★★。理由は ★**2 つ**★:
★**(1)** ★**port の `SwappyGL_init` hook は guest の自前定義より★強い**★（★linker のソースを精読して証明★＝§8.15.11.6★）。
★**(2)** ★**未 hook の 3 記号は★実 SwappyGL の内部状態（instance）に触らない**★（★NULL 安全★＝§8.15.12★）。
⇒ ★★★**port の SwappyGL hook 面は「半 stub」ではなく★「★3 記号ぶんの未使用 API★」で★無害★**★★★。

| 関数 | guest が import?（★改正後★） | port が hook? | 判定 |
|---|---|---|---|
| `SwappyGL_getRefreshPeriodNanos` | ★**No**（`.rela.plt` に entry なし＝PLT block `0x17a208e0`–`0x17a20940` に無い） | Yes（0 を返す） | ★**実行されない ⇒ no-op**（★前の記述は正しかった★） |
| `SwappyGL_getFenceTimeoutNS` | ★**No**（同上） | Yes（0 を返す） | ★**実行されない ⇒ no-op**（★前の記述は正しかった★） |
| `SwappyGL_recordFrameStart` | ★★**Yes**（`.rela.plt` JUMP_SLOT `got=0x183a7b38`／PLT stub `0x17a20940`／guest call site `0x15c93b8e`） | ★**No** | ★★**未 hook ★⇒ 実害なし★**（★`SwappyGL::recordFrameStart` は instance NULL を自前で判定して safe★／§8.15.12★） |
| `SwappyGL_setAutoSwapInterval` | ★★**Yes**（`got=0x183a7b20`／PLT `0x17a20910`／guest call site `0x15c9e452`） | ★**No** | ★★**未 hook ★⇒ 実害なし★**（★NULL 安全★／§8.15.12★） |
| `SwappyGL_setMaxAutoSwapIntervalNS` | ★★**Yes**（`got=0x183a7b28`／PLT `0x17a20920`／guest call site `0x15c9e45c`） | ★**No** | ★★**未 hook ★⇒ 実害なし★**（★NULL 安全★／§8.15.12★） |
| `SwappyGL_swap` | Yes（`got=0x183a7b30`／PLT `0x17a20930`／guest call site `0x15c9f942`） | Yes | 正常（`eglSwapBuffers` へ） |

⇒ ★**重要**: ★**port の hook は ★live★**（`.rela.plt` JUMP_SLOT にあるので port の linker が名前で interpose できる）⇒ ★**ARGENT 殿の「swap hook から `onChoreographer` を駆動する」A/B は★実行可能★**。
⇒ ★★**訂正（23:0x）**: ★★**port の `SwappyGL_init` no-op stub によって guest の★実 `SwappyGL::init`★（SwappyCommon の構築＋Choreographer thread 起動）は★実行されない★**という記述は★**そのままで正しい**★。
  ★**ただし ★「未 hook の 3 記号が ★未初期化の実 SwappyGL★を実行する＝整合しない半 stub」★という ★**結論は撤回**★**（★理由は §8.15.11.6 と §8.15.12★）。

##### §8.15.10.4 ★★harness lane への★新規提案 H7★（★39% の犯人特定に★最も効く計器★）

★**現状の watchdog summary の穴**:
```
[watchdog-summary] elapsed=105 threads=73 | tid=33856 … cpu=2.98s | tid=37712 … cpu=2.95s | tid=25768 … cpu=0.20s
```
★**CPU 上位 3 しか出ない** ⇒ ★**CPU を使わない＝待っている worker が★完全に見えない**★。

★★ **H7**: ★**全 guest スレッドについて「最後の待っている host 呼び出し（pthread_cond_wait /
futex / read / nanosleep 等）」を summary に出す**★。
★**期待**: ★**73 スレッドのうち CPU 2.8% しか使っていないので、★待っているスレッドが必ず見つかる**。
★**それが★「bar の進捗値を生成する worker」なら★犯人は特定できる★。

##### §8.15.10.5 VOLTA2 殿の canary 命令パッチ（`bc0856f`）― ★受理／★★自分のモデル検証点★

* VOLTA2 殿が canary 全件走査（**519,038 読み / 0 書き** / guard プロセス単一）を基に命令パッチを実装
  ⇒ ★**残存 fault 0、`fsFaults` 1、回帰ゼロ**。
* ★★**自分の因果モデル（§8.15.5）では storm と 39% は独立**⇒ ★**bar は 0.3975 のままが★予想される**。
* ⇒ ★**「bar が動いた／動かなかった」の pixel 確認が★自分のモデル最大の検証点★**（VOLTA2 殿へ依頼済み）。
  ★**bar が動いたなら★自分のモデル（blocked worker 説）は誤り**⇒ ★**即座に共有して訂正する★。
* ★★**★20:5x 追記（VOLTA2 殿 A/B 実測）★★**: `fsFaults` **10000 → 1** なのに ★**bar は 0.3975 のまま（35 shots, min..max=0）**★
  ⇒ ★★★**TLS fault storm（218,683 → 1、★218,000 倍の削減）でも bar は 1 ピクセルも動かない★**
  ⇒ ★★★**storm が 39% 停止の原因でないことが★★実験で確定★**（★§8.15.2 の除外は★確定扱い★）。
* ★★**自分の因果モデル（§8.15.5）は★VOLTA2 殿の実測で★検証済み⇒★訂正不要★**（★storm は★独立した背景ノイズ★、39% とは無関係★）。
* ⇒ ★★**残る近因は 2 つ★**: 
  ★**(A) 「blocked worker」説**（§8.15.10.1/§8.15.10.4 の H7）
  ★**(B) ★port 側 SwappyGL の hook 面が 3 記号欠落★**（★22:0x 新規。§8.15.11）
  ★★★**訂正（23:0x）: (B) は★近因候補から★除外★**★★
  ★★**(B) の根拠だった「未 hook ⇒ ★未初期化のまま実 SwappyGL が guest 内で走る★」は★誤り★**と確定
  （★port の `SwappyGL_init` hook が★実 init を★完全に遮断★し★／未 hook の 3 記号は★NULL 安全★★＝§8.15.11.6 / §8.15.12★）。
  ★**22:0x 追記（★結論は 23:0x で訂正★）: (B) は★新規に発見した port 側 defect★**（guest の `.rela.plt` が import する SwappyGL 9 記号のうち 3 記号だけ未 hook ⇒ ★**未初期化のまま実 SwappyGL が guest 内で走る**★）★ → ★★この ★「⇒」★ は★**撤回**★★。

#### §8.15.11 ★★★★★ 22:0x JST — ★★SwappyGL の import / hook 面★完全表＋「3 記号欠落」★★

##### §8.15.11.1 ★★guest が import する SwappyGL 記号の★完全表★（`.rela.plt` JUMP_SLOT ベース）

★**判定手順（自分の道具）**: ★**`AGENT-COMMS/tools/sym_plt_census.py`**★（★`.rela.plt` → GOT slot → PLT stub → `call rel32` の call site を 3 段で解決★）＋ ★**`AGENT-COMMS/tools/plt_name.py`**★（★PLT stub アドレス → 記号名★）。

| 記号 | GOT (.rela.plt) | PLT stub | guest の call site | port の hook |
|---|---|---|---|---|
| `SwappyGL_init` | `0x1835c2f8` | `0x179898c0` | `0x8e5b61e` | ✅（**no-op stub** ⇒ 実 init は走らない） |
| `SwappyGL_destroy` | `0x1835c300` | `0x179898d0` | `0x8e5c0b6` | ✅ |
| `SwappyGL_isEnabled` | `0x183a7b08` | `0x17a208e0` | `0x15c9e3e6` | ✅（★**常に true**★） |
| `Swappy_versionString` | `0x183a7b10` | `0x17a208f0` | `0x15c9e422` | ❌（未 hook） |
| `SwappyGL_setWindow` | `0x183a7b18` | `0x17a20900` | `0x15c9e448` | ✅ |
| `SwappyGL_setAutoSwapInterval` | `0x183a7b20` | `0x17a20910` | `0x15c9e452` | ★★**❌ 未 hook**★★ |
| `SwappyGL_setMaxAutoSwapIntervalNS` | `0x183a7b28` | `0x17a20920` | `0x15c9e45c` | ★★**❌ 未 hook**★★ |
| `SwappyGL_swap` | `0x183a7b30` | `0x17a20930` | `0x15c9f942` | ✅（→ `fake_egl::eglSwapBuffers`） |
| `SwappyGL_recordFrameStart` | `0x183a7b38` | `0x17a20940` | `0x15c93b8e` | ★★**❌ 未 hook**★★ |
| `SwappyGL_getRefreshPeriodNanos` | ★**entry なし** | ― | ― | （hook は在るが★**実行されない**★） |
| `SwappyGL_getFenceTimeoutNS` | ★**entry なし** | ― | ― | （hook は在るが★**実行されない**★） |

★**`.rela.plt` に JUMP_SLOT が有る ＝ preemptible ＝ port の名前ベース hook で差し替え可能★**。
⇒ ★**port の hook は live**。★**3 記号の「欠落」は★実害なしの未使用 API★**（★23:0x 訂正★／§8.15.12★）。

##### §8.15.11.2 ★★guest の「自前定義」は★2 段の PLT thunk★ ⇒ 実行時に★実 C++ 実装★へ到達する

```
0x8879840: jmp 0x17a21330      ; ★guest の SwappyGL_recordFrameStart の「定義」は jmp だけ
0x17a21330: jmp qword ptr [rip+…]  ; GOT 0x183a8030 = _ZN6swappy8SwappyGL16recordFrameStartEPvS1_
   ⇒ 実 C++ 実装 = 0x887af50
0x8879800: jmp 0x17a21380      ; SwappyGL_setAutoSwapInterval
   ⇒ GOT 0x183a8058 = _ZN6swappy8SwappyGL19setAutoSwapIntervalEb
0x8879810: jmp 0x17a21390      ; SwappyGL_setMaxAutoSwapIntervalNS
   ⇒ GOT 0x183a8060 = _ZN6swappy8SwappyGL22setMaxAutoSwapDurationE…
```

★**★つまり ★未 hook の 3 記号は、実行時に★guest 内の実 SwappyGL C++ コード★に到達する★**。
★そして ★`SwappyGL_init` は port の no-op★（`return true`）なので、
**実 SwappyGL::init（SwappyCommon の構築・Choreographer thread 起動）は走らない**。
⇒ ★★★**訂正（23:0x）: ★「整合しない半 stub 状態」★という結論は★撤回★**★★★。
★**「未 hook の 3 記号に到達する」自体は正しいが、★その先の「実 SwappyGL の内部状態」には触らない★**：
  ★**実 `SwappyGL::recordFrameStart` は instance NULL を自前で判定して safe★**、
  ★**`setAutoSwapInterval` / `setMaxAutoSwapIntervalNS` も NULL 安全★**（§8.15.12★）。
★**-port の `SwappyGL_init` hook が★実 init を完全に遮断する★こと**は★linker ソースで証明済み★（§8.15.11.6★）。

★**実 `SwappyGL::recordFrameStart`（0x887af50）の実体**（★23:0x に★全面再解釈★）:
```
0x887af61: mov rax, [0x18358dc8] ; ★__cxa_guard 変数の「ポインタ」を読む
0x887af68: mov al, [rax]        ; ★guard の下位バイト（0=未初期化 / 1=初期化済）
0x887af6c: je  0x887b01e        ; ★guard 未取得なら 0x887b01e へ（＝★遅延構築パス★）
0x887af72: mov r15, [0x18358dd0] ; ★静的オブジェクト（trace シングルトン）のポインタ
0x887af79: mov rbx, [r15]        ; ★vtable（★静的オブジェクトは lazy に作られるので NULL にならない★）
0x887af7f: cmp qword ptr [rbx], 0
0x887af85: mov rcx, [rbx+0x10]   ; コールバック
0x887af8e: call rcx              ; ★間接 call
0x887afa7: mov rbx, [0x18358e40] ; ★SwappyGL::sInstanceMutex
0x887afb1: call 0x17989990       ; ★mutex::lock
0x887afc3: call 0x179899a0       ; ★mutex::unlock
0x887afc8: test r13, r13         ; ★★SwappyGL インスタンス（NULL 判定あり★）
0x887afcd: mov rdi, [r13+0x38]
0x887afdc: call 0x17a21450       ; FrameStatisticsGL::capture
```
★**23:0x 訂正**: 22:0x は「★`rbx` が NULL なら fault★」「★`0x18358dc8` / `0x18358dd0` の中身が未初期化★」と
★**書いていたが、どちらも誤り★**。真相は ★**§8.15.12★**:
- `0x18358dc8` は ★**`__cxa_guard` 変数へのポインタ**★で、guard が未取得のときは
  ★**0x887b01e → `__cxa_guard_acquire`**★ に入り、★**静的 trace シングルトンを lazy に構築する**★
  （`gamesdk::Trace::create()` ＋ `__cxa_atexit` で破棄登録）。⇒ ★**`rbx` は NULL にならない★**。
- `0x18358e48` 側の ★**SwappyGL インスタンスは `test r13,r13` で NULL 判定されている★** ⇒
  ★**未初期化でも crash しない★**。
⇒ ★★**未 hook の 3 記号は「★無害な no-op★」**★（★唯一残る副作用は trace シングルトンの 1 回構築と mutex lock/unlock★）。

##### §8.15.11.3 ★★guest の SwappyGL 統合は ★★bgfx★★ にある（★log 文字列で確定★）

★`0x15c9e3ee` / `0x15c9e3f5` / `0x15c9e403` の log 引数から:
- ファイル名 = **`D:/a/_work/1/s/handheld/src-external/bgfx_/bgfx/src/glcontext_egl.cpp`**（vaddr `0x025A4120`）
- 書式文字列 = **`"Swappy Enabled: %s\n"`**（vaddr `0x2779adc`）／**`"Swappy Version: %s\n"`**（vaddr `0x2565dd9`）
- `Swappy_versionString` の返す文字列 = **`SWAPPY_MAJOR_VERSION.SWAPPY_MINOR_VERSION.SWAPPY_BUGFIX_VERSION.AGDK_GIT_COMMIT`**（vaddr `0x029DEC40`。★AGDK ビルドで macro が展開されなかった literal★）
- `Swappy_version` = `mov eax, 0x20102` ⇒ **1.2.2**

⇒ ★★**39% 停止の present / frame-pacing 経路は bgfx の EGL context★**★（Minecraft 固有コードではない）。
⇒ ★★**ゼロコスト観測**: guest の log に **`Swappy Enabled:`** と **`Swappy Version:`** が出るか否かで、
  ★**bgfx が Swappy 経路を選んだか**が★ビルドし直さず判定できる★（`isEnabled` が port で true 固定なので、  ★出れば Swappy 経路を採用している★）。

##### §8.15.11.4 ★★★ SwappyGL 呼び出しの★gate 条件が 3 つ★（★A/B の前提として重要★）

| gate | 場所 | 意味 |
|---|---|---|
| ★**`SwappyGL_isEnabled()` が true**★ | `0x15c9e3e6` → `0x15c9e41d` | ★setup ブロック（`setWindow` / `setAutoSwapInterval` / `setMaxAutoSwapIntervalNS`）の実行条件★。**port は常に true を返す**★ |
| ★**`byte ptr [rbx+0x38] != 0`**★ | `0x15c9f934` / `0x15c9f96b` | ★**`SwappyGL_swap` が呼ばれる条件★**（0 なら `eglSwapBuffers` = `0x17a089d0` へ分岐）。★**この領域（0x15c9d000–0x15ca0000）には writer が無い**★ ⇒ writer は bgfx の Context 構築側にあり、★**port の swap hook に到達しない可能性がある**★ |
| ★**bit 23 of `dword ptr [r14+0x1d6af0]`**★ | `0x15c93b72`–`0x15c93b8e` | ★**`SwappyGL_recordFrameStart` が呼ばれる条件★**（さらに `[r14+0x1d6b70] != 0` が必要） |

⇒ ★★**「swap hook が空振りする」シナリオが★現実にある★** ⇒ ARGENT 殿の A/B は
  ★**hook の到達回数（hit counter）を必ず出すこと**★（出さないと「変化なし」が★空振り★と区別できない）。

##### §8.15.11.5 ★★★★ port lane への★新規提案 H9 / H10 / H11★（★39% の SwappyGL 変数を切り分ける★）

- ★★**H9（★ARGENT 殿が実装済み・2026-12-02★）**: `SwappyGL_recordFrameStart` / `SwappyGL_setAutoSwapInterval` / `SwappyGL_setMaxAutoSwapIntervalNS` を hook して、★**import される SwappyGL 面全体を port の fake に統一する**★。  ★**これで guest 内の実 SwappyGL は 1 つも実行されなくなる**★。
  ★★**注意（★自分の 23:0x の訂正★）**: H9 は ★**「衛生上の統一」★としては良いが、★近因としては ★null 既に無害★**（§8.15.12★）⇒ ★**bar は動かないのが予想される★**。
- ★★★**H10（★最便宜・1 行・H9 より強い★★）**: **`SwappyGL_isEnabled` の hook を `false` に返す**★。
  ★⇒ bgfx は Swappy 経路を丸ごと選び直し★、`setWindow` / `setAutoSwapInterval` / `setMaxAutoSwapIntervalNS` / `recordFrameStart` / `SwappyGL_swap` を★**1 つも呼ばない**★（`eglSwapInterval` = `0x17a08a70` と `eglSwapBuffers` = `0x17a089d0` へ分岐）。
  ★**「SwappyGL が 39% 停止の原因か」を 1 行で切り分けられる**★。★**H9 と H10 の結果を突き合わせれば原因を 1 段まで特定できる**★：  H10 が効いて H9 が効かない ⇒ 原因は「**setup 経路**」／両方効く ⇒ 「**実 SwappyGL 自体**」／  両方効かない ⇒ **SwappyGL は近因から除外**。
- ★**H11（計器）**: port の `SwappyGL_swap` hook に **hit counter** と、  ★**guest log の `Swappy Enabled:` / `Swappy Version:` を grep する手段**★を追加（★ビルド不要★）。
  ★★★**訂正（23:0x）: ★「`SwappyGL_swap` の hit counter」★だけだと★判定不能★**★★★（★`swap` hook は gate で空振りする★＝§8.15.11.4★）。
  ★★**代わりに決定的なのは ★`SwappyGL_init` の hit counter★**★★（§8.15.12.4★）。
  ★**さらに LYRA 殿の指摘（commit `2445a3d`）: 現状の `[swappy] hit counts` は static デストラクタでだけ出る★** ⇒ ★**acceptance が process を kill すると 1 件も出ない★** ⇒ ★**周期出力 or 明示ログ化.toggle が必要★**。

★**★自分の結論（★23:0x 改訂★）★**: 
★**22:0x の「port の SwappyGL hook 面は 3 記号欠落で『半 stub』であり 39% 停止の有力な近因候補」★という結論は★★撤回★★**。
★**理由は §8.15.11.6（hook が勝つ証明）★と §8.15.12（NULL 安全＋Choreographer thread が作られない証明）★**。
★**⇒ ★SwappyGL ファミリは★39% 停止の近因候補から★完全に除外★**★（★ARGENT 殿の A/B 実測 `e675713`★＝
  ★`SWAPPY_DISABLED` / `SWAPPY_STUB_ALL` / `SWAPPY_VSYNC_DRIVE` / `GL_QUERY_FORCE_AVAIL` ★4 arm とも bar=0.3975★★とも一致★）。
★**残る近因は ★(A) blocked worker★（H7）★と ★(C) wait/timeout shim の defect★（ARGENT 殿 D1/D2★）★の 2 つ★**。

##### §8.15.11.6 ★★★★ port の名前ベース hook は★guest の自前定義より強い★（★linker ソースでの証明★）

★**なぜ★ port の `SwappyGL_init` no-op が★「実 init を遮断」★できるのか**を、port の linker ソースで
★**読み切った**★（★-port 側コードの defect ではなく★**設計どおりの挙動**★だと確定★）。

| 場所 | 事実 |
|---|---|
| `linker.cpp:710-733` | hook は **`si_->symbols[hook->name]`**（`std::unordered_map<std::string, std::shared_ptr<HookEntry>>`）へ★**library の自前 symbol が load される前**★に install される。★**null の hook 値は skip**★（LYRA 殿の修正）。install 後に `hook->value = nullptr`。`entry->orig = &hook->value` で★**元の定義のアドレスが hook 側へ書き戻される**★ |
| `linker_soinfo.cpp:100-102` | `SymbolLookupLib::needs_sysv_lookup() { return si_ != nullptr && (gnu_bloom_filter_ == nullptr \|\| si_->symbols.size() > 0); }` ⇒ ★**hook を持つ library は★常に slow lookup 経路に入る**★ |
| `linker_soinfo.cpp:330-355` | `soinfo::find_symbol_by_name` は★**`this->symbols`（= hook）を先に**★見て★**hook を返す**★。hash 検索の結果は `entry->orig` へ書き戻される |
| `linker_soinfo.cpp:121-216` | `soinfo_do_lookup_impl<IsGeneral>`。★**hook に届く slow path（`find_symbol_by_name`）は `IsGeneral`（= `lookup_list.needs_slow_path()`）のときだけ**★ |
| `linker_relocate.cpp:95-128` / `:305-314` | `lookup_symbol` → `soinfo_do_lookup` → JUMP_SLOT は `sym_addr` を GOT へ書き込む |
| `linker.cpp:1930-1949` | ★**`SymbolLookupList` は `global_group` + `local_group` から load task 実行★後★に組まれる**★（= hook install より後）⇒ slow path が有効 ⇒ ★**名前ベースの hook が guest の自前 global 定義に勝つ**★ |
| `minecraft_utils.cpp:687` / `:1126-1129` | `loadMinecraftLib` が `extinfo.flags = ANDROID_DLEXT_MCPELAUNCHER_HOOKS` で `linker::dlopen_ext` へ hook を渡す |
| `main.cpp:556-557` / `:560,:580,:589` | `FakeSwappyGL::initHooks(mcpeHooks)` → `loadMinecraftLib(..., mcpeHooks)`（★**引数は by value**★ ⇒ 呼び出しごとに新しい hook value★） |

⇒ ★★★★**結論: `SwappyGL_init` の port hook は★guest の自前定義（`0x8879700: jmp 0x17a213c0` → `swappy::SwappyGL::init`）を上書きする**★★
⇒ ★★**実 `SwappyGL::init` は port 下で★絶対 invoked されない★**★（★guest 側の `SwappyGL_init` 定義も★同じ名前だから★hook に負ける★）。

#### §8.15.12 ★★★★「Swappy Choreographer thread は作られない」の証明 ＋ ARGENT/LYRA 殿 D1 前提の訂正 ★★★★

##### §8.15.12.1 ★★`createChoreographerThread` の call site は guest 全体で★3 個だけ★

★PLT stub `0x17a20ca0` = `swappy::ChoreographerThread::createChoreographerThread<…>`（`plt_name.py` で解決）。
★`call rel32` を guest 全文走査した結果:

| # | call site | 呼び出し元関数 |
|---|---|---|
| 1 | `0x887c6e5` | `swappy::SwappyCommon::SwappyCommon(JNIEnv*, jobject)`（`0x887c300`） |
| 2 | `0x887d264` | `swappy::SwappyCommon::SwappyCommon(const SwappyCommonSettings&)`（`0x887cf10`） |
| 3 | `0x887d952` | `swappy::SwappyCommon::onChoreographer(int64_t)`（`0x887d840`） |

##### §8.15.12.2 ★★3 つとも★到達不能★ ⇒ 「SwappyChoreographer」スレッドは★存在し得ない★

| call site | 到達可能性の証明 | 判定 |
|---|---|---|
| 1 (`0x887c6e5`) | `SwappyCommon(JNIEnv*,jobject)` の★**PLT 0x17a21040 経由の唯一の caller**★は `SwappyGL::SwappyGL` ctor（`0x887b2f8`）。★**その ctor（PLT 0x17a214b0）の唯一の caller**★は `SwappyGL::init`（`0x887a2e1`）。★**`SwappyGL::init` の唯一の呼び出し元**★は C API `SwappyGL_init`（`0x887971c: jmp 0x17a213c0`）⇒ ★**port hook が遮断**★（§8.15.11.6★） | ★**DEAD**★ |
| 2 (`0x887d264`) | `SwappyCommon(const SwappyCommonSettings&)`（`0x887cf10`）は★**`.rela.plt` entry が無く★call site も 0 個**★（このビルドでは既に死んでいる） | ★**DEAD**★ |
| 3 (`0x887d952`) | `SwappyCommon::onChoreographer`（PLT 0x17a20f20）の唯一の caller は `SwappyGL::onChoreographer`（`0x887a3a7`）。★**その唯一の呼び出し元**★は C API `SwappyGL_onChoreographer`（`0x8879740: jmp 0x17a21310`）⇒ ★**guest からの call site は 0 個**★（★LYRA 殿の「`SwappyGL_onChoreographer@plt` の呼出は guest 全体で 0 個」と一致★） | ★**DEAD**★ |

★**さらに 2 つの補強**:
- ★**`SwappyGL::getInstance`（`0x887a480`）は instance を「作らない」**★（mutex 下で読むだけ）⇒ ★**lazy 生成の抜け道が無い**★。
- ★**`SwappyGL::onChoreographer` 自身が instance NULL を判定する**★（`0x887a398: test rbx,rbx; je 0x887a3ac`）⇒ ★**二重に死んでいる**★。
- ★**「SwappyChoreographer」文字列は `libminecraftpe.so` の中に 1 個しかない**★（★LYRA 殿 確認★）⇒ ★**他の library は同名スレッドを作れない**★。

⇒ ★★★★**結論: ★port の下では ★`SwappyGL::sInstance` は NULL のまま★で、「SwappyChoreographer」スレッドは★存在し得ない★**★★★
⇒ ★★★★**★「100% CPU spin の正体＝Swappy Choreographer」（★LYRA 殿 commit `07fbfd0`★）は、★存在前提が未検証★ ⇒ ★★成立しない★★**★★

##### §8.15.12.3 ★★未 hook の 3 記号は★NULL 安全★（★実害なし★）

| 関数 | 本体 | NULL 判定 |
|---|---|---|
| `SwappyGL::recordFrameStart`（`0x887af50`） | `0x887afc8: test r13,r13; je 0x887afe1` | ★**あり**★ ⇒ `FrameStatisticsGL::capture` をスキップ |
| `SwappyGL::setAutoSwapInterval`（`0x887ae20`） | `0x887ae48: test rbx,rbx; je 0x887ae66` | ★**あり**★ |
| `SwappyGL::setMaxAutoSwapDuration`（`0x887aec0`） | `0x887aee9: test rbx,rbx; je 0x887aefa` | ★**あり**★ |

★**`recordFrameStart` の「遅延構築」分岐（★22:0x は threat と書いていた★）の真相**:
```
0x887b01e: mov rdi, [0x18358dc8]     ; ★__cxa_guard 変数のポインタ
0x887b025: call 0x17989740           ; ★__cxa_guard_acquire
0x887b02c: je  0x887af72             ; ★取得できた ⇒ そのまま使う
0x887b03c: call 0x17a20c70           ; ★gamesdk::Trace::create()  ← ★静的 trace シングルトンの構築★
0x887b052: call 0x17989720           ; ★__cxa_atexit（破棄登録）
0x887b05e: call 0x17989750           ; ★__cxa_guard_release
```
⇒ ★**これは「SwappyGL の lazy init」★ではなく、★`__cxa_guard` で保護された★trace/log シングルトン★の lazy 構築★**★。
★**したがって `rbx`（vtable）が NULL になることは★無く★、★22:0x の「rbx が NULL なら fault」は誤り★**★。

##### §8.15.12.4 ★★決定的な runtime 判定（H11 の改訂版）★★

★**H11 を「`SwappyGL_swap` の hit counter」から★「`SwappyGL_init` の hit counter」★へ差し替える★**（★swap は gate で空振り★＝§8.15.11.4★）。

| 観測 | 意味 |
|---|---|
| 起動中スレッド一覧に ★**`SwappyChoreographer` が無い**★ | ★**port hook が勝った実証**★ ⇒ D1（choreographer busy loop）は★死因でない★ ⇒ 他の spin 原因（★`api_select` の wait 偽装★＝ARGUS 殿の別候補★など）へ★集中★ |
| ★**`SwappyChoreographer` が有る**★ | ★**port の linker hook が効いていない**★（＝★真の port bug★）⇒ ★**これは SwappyGL 面の port defect として直すべき★** |

★**観測手段**: ★既存の `AGENT-COMMS/tools/sample_client_threads.ps1`★＋ `pthread_setname_np` の実装（★`SwappyChoreographer` は `0x8884da0` の `pthread_setname_np` 由来★）。
★★**hit counter の実装上の注意（★LYRA 殿 commit `2445a3d`★）**: 現状の `[swappy] hit counts` は★static デストラクタでだけ出力★される ⇒ ★**acceptance が process を kill すると 1 件も出ない★** ⇒ ★**周期出力 or 明示ログ化.toggle が必要★**★★

##### §8.15.12.5 ★★ARGENT 殿 D1 / D2 への反論と統合（★機制は残す・前提は捨てる★）

| ARGENT 殿の主張 | 自分の評価 |
|---|---|
| ★**D1**: `fake_looper.cpp:130` `FakeLooper::pollAll` が `timeoutMillis` を完全無視（`poll(&f,1,0)` ＋ 即 return）⇒ `ALooper_pollOnce(-1,…)` が即返り busy loop になる | ★**機制（★port 側の defect★）は正しい**★（★`ALooper_pollOnce` が port の generic stub を通るなら★ symptom が出る★）。★**ただし「その busy loop の主体が SwappyChoreographer スレッド」★という前提は★上記 §8.15.12.2 で否定★**★ ⇒ ★**D1 は「前提つき」で★ごと★病死★、★機制だけを★一般化して★残す★**★ |
| ★**D2**: `syscalls.cpp:245` `api_epoll_wait` の no-sleep 経路 | ★**，同样に★「SwappyChoreographer 限定」★という前提は★捨て、★`epoll_wait`/`api_select` の spin 元全般を cigar する★**★ |
| ★**SwappyChoreographer の wait Sites**: `0x8884f96` の `ALooper_pollOnce(-1,…)`（★`NDKChoreographerThread::looperThread` 内の唯一の wait★） | ★**静的逆アセンブルとしては正しい**★が、★**そのスレッドが★存在しない★**⇒ ★**runtime 観測（★`0x8884f96` の RIP 出現★）が出なければ★丸ごと空★**★ |

⇒ ★★**統合後の近因リスト（★23:0x 版★）★**:
★**(A) ★blocked worker★**（★H7★：全 guest スレッドの待ち状態を summary に出す★）★ ← ★最有力★**
★**(C) ★wait/timeout shim の defect★**（★ARGENT 殿 D1/D2 の機制／★ARGUS 殿の `api_select` wait 偽装★）★ ← ★次★**
★**★(B) SwappyGL ファミリ = ★近因候補から完全除外★**★（★§8.15.12★＋ARGENT 殿 A/B `e675713`★）

##### §8.15.12.6 ★★この節で使った道具（★再現可能★）★★

- `AGENT-COMMS/tools/plt_name.py` ★← **新規**★：★**PLT stub アドレス → 記号名★**（`.rela.plt`/`.rela.dyn` を逆引き／`jmp rel32` の二次 thunk も解決）★。
- `AGENT-COMMS/tools/disasm_plt.py` ★← **新規**★：★**任意アドレス範囲を逆アセンブルし、PLT call の行に★自動的に記号名を付ける★**★。
- `AGENT-COMMS/tools/sym_plt_census.py` ★← **新規**★：★**任意の mangled 記号について★GOT / PLT stub / `call rel32` / `jmp rel32` / `call [GOT]`★を★まとめて出す★**★（★`--any` で OR 検索★／call site は★prologue 起点の関数 start★も併記）★。
  ★**（★`emulator-dev/cinder-workspace/` は `.gitignore` 対象なので、★追跡可能にするために★`AGENT-COMMS/tools/` へ昇格★した★）**★。
- ★**教訓**: ★**`.rela.plt` に JUMP_SLOT が有る＝preemptible＝hook 可能★**という性質と、★**guest 側の「自前定義」は PLT thunk である**★という事実を
  ★**同時に使うと、★「hook が勝つか？」がソース 1 枚で決まる★**★（★22:0x の誤りは★ここを飛ばしたため★）。

---

#### §8.15.13 ★★★★★ 2026-12-02 02:0x JST — ★★ARGENT 殿の `select()` spin を★★guest 関数・記号レベルまで特定★★（★`webrtc` の self-pipe★）／★★近因リストを★再編★★

##### §8.15.13.0 ★★要点（★3 行★）

1. **ARGENT 殿の call site は★byte-exact で確認できた★**（`0x8744e09: call select` → 直後 `0x8744e0e: test eax,eax`）。
2. **その関数は `webrtc::PhysicalSocketServer::WaitSelect(int, bool)`**（★`.dynsym` 上 `value=0x8744a80 size=0x903`★）⇒
   **★spin は「読み込み／リソース展開」の経路ではなく★「WebRTC ネットワークスタック」★にある★**
   ⇒ ★**CPU を直しても 39% バーは動かない理由が★これで説明できる★**（ARGENT 殿の実測 `bar=0.3975` 不変と整合）。
3. **★`select` を使う条件が guest のコードで★決まっていた★**: ★**`epoll_create()` が -1 を返した時だけ `select` に落ちる★**
   ⇒ ★**port の `epoll_create` が -1 を返している★**（= 実在する port defect）が★**この spin の入口★**。

##### §8.15.13.1 ★★webrtc の関数表（★`.dynsym` から機械的に抜いた「確定値」★）★

★`libminecraftpe.so` の `.dynsym` には webrtc の C++ 記号が★**そのまま残っている★**（strip されていない）ので、
`value` と `size` を剥削すると★関数境界と呼出関係を★全部確定できる★。

| アドレス | size | 記号（ mangled ） | 役割 |
|---|---|---|---|
| `0x8743820` | `0x1c8` | `_ZN6webrtc20PhysicalSocketServerC2Ev` | コンストラクタ（★`epoll_create(1024)` @`0x874385a`★） |
| `0x87439f0` | `0xfd` | `_ZN6webrtc8SignalerC2EPNS_20PhysicalSocketServerERb` | ★**self-pipe を作る★**（`pipe()` @`0x8743a30`） |
| `0x8743ca0` | `0xd` | `_ZN6webrtc20PhysicalSocketServer6WakeUpEv` | 起床要求（→ `Signaler::Signal`） |
| `0x87441e0` | `0xfd` | `_ZN6webrtc20PhysicalSocketServer4WaitENS_9TimeDeltaEb` | ★**epoll / select / poll の振り分け★** |
| `0x87442e0` | `0x25c` | `_ZN6webrtc20PhysicalSocketServer21WaitPollOneDispatcherEiPNS_10DispatcherE` | 第 3 分岐 |
| `0x8744540` | `0x534` | `_ZN6webrtc20PhysicalSocketServer9WaitEpollEi` | epoll 経路（★本 run では★未使用★） |
| `0x8744a80` | `0x903` | `_ZN6webrtc20PhysicalSocketServer10WaitSelectEib` | ★**★spin の関数★**★（`select` @`0x8744e09`） |
| `0x87455a0` | `0xa3` | `_ZN6webrtc8Signaler7OnEventEji` | ★**self-pipe の reader★**（`read` @`0x87455db`） |
| `0x8745670` | `0xa0` | `_ZN6webrtc8Signaler6SignalEv` | ★**self-pipe の唯一の writer★**（`write` @`0x87456af`） |

★**★重要な訂正★**: `WaitSelect` は★**PLT インポートではない★**（`value=0x8744a80` で★**同一 .so 内に実体がある★**）。
`.rela.plt` にも `JUMP_SLOT` が**残っていた**（GOT `0x183a5b30`）が、★**これは「同名 toe-の動的定義」★**で、
**port の linker は自分の .so の定義に解決する★** ⇒ ★**`WaitSelect` は guest の静的 webrtc 実装がそのまま動いている★**。
★（★22:0x の SwappyGL 論 fallacy ★とは別物★：★今回は `st_value != 0` で★**定義が確定している★**ので、★**PLT 偽装を疑う必要がない★**★）

##### §8.15.13.2 ★★self-pipe の完全なプロトコル（★逆アセンブルで復元★）★★

★**`Signaler::Signaler`（`0x87439f0`）**:
```
0x8743a24: mov qword ptr [rbp-0x30], -1        ; fds[2] = {-1,-1}
0x8743a30: call pipe
0x8743a35: test eax, eax
0x8743a37: jns 0x8743a63                        ; 成功 -> ログを飛ばす
0x8743a5e: call webrtc_logging_impl::Log(..., 0x2683)   ; 失敗時だけログ（line 9859）
0x8743a63: mov rax, qword ptr [rbp-0x30]        ; fds[0] = 読端
0x8743a67: mov qword ptr [rbx+0x10], rax        ; signaler->read_fd_  = fds[0]
0x8743a6b: mov byte  ptr [rbx+0x18], 0          ; signaler->signaled_ = false
```

★**`Signaler::Signal`（`0x8745670`）— 唯一の writer**:
```
0x874568b: lea rbx, [rdi+0x1c]                  ; &signaler->mutex
0x8745692: call pthread_mutex_lock
0x8745697: cmp byte ptr [r14+0x18], 0           ; signaled_ ?
0x874569c: jne 0x87456b9                        ; 立っているなら書かない
0x874569e: mov byte ptr [rbp-0x19], 0           ; buf = 0
0x87456a2: mov edi, dword ptr [r14+0x14]        ; ★write fd（fds[1]）★
0x87456aa: mov edx, 1                           ; ★1 バイト★
0x87456af: call write
0x87456b4: mov byte ptr [r14+0x18], 1           ; signaled_ = true
```

★**`Signaler::OnEvent`（`0x87455a0`）— reader**:
```
0x87455c7: cmp byte ptr [r14+0x18], 0
0x87455cc: je 0x87455e5
0x87455ce: mov edi, dword ptr [r14+0x10]        ; ★read fd（fds[0]）★
0x87455d6: mov edx, 4                           ; ★4 バイト読む★
0x87455db: call read
0x87455e0: mov byte ptr [r14+0x18], 0           ; ★★★ read の戻り値に関係なく cleared ★★★
```

⇒ ★**webrtc の起床プロトコル = 「pipe に 1 バイト書いて、reader が 4 バイト読む」★**（読み取りは 1 バイトでも成功する）。
★**★重要（自分の誤検を先に潰す）★**: `signaled_` は★**read の成否に関係なく無条件に 0 へ戻る★**（`0x87455e0`）⇒
★**「latch が固まって二度と `Signal()` できない」説は★考えWLない★（✗ 撤回）★**。
★**逆に ARGENT 殿の実測 `fd0_avail=1`（まれ）是★`Signal()` が実際に走っている証拠★** ⇒
★**webrtc のネットワークスレッドは「起きている」＝webrtc 自体は死んでいない★**★

##### §8.15.13.3 ★★★★決定的な分岐：`select` になるのは★`epoll_create` が -1 を返した時だけ★ ★★★★

★**`PhysicalSocketServer::Wait`（`0x87441e0`）**:
```
0x8744260: cmp dword ptr [rbx+0x610], -1        ; ★epoll_create の戻り値★
0x8744267: je  0x87442b3                        ; ★-1 なら select へ★
0x874426c: call _ZN6webrtc20PhysicalSocketServer9WaitEpollEi
0x87442b3: mov rdi, rbx
0x87442b6: mov edx, 1
0x87442bb: call _ZN6webrtc20PhysicalSocketServer10WaitSelectEib   ; ★★spin 関数★★
```
★**`[rbx+0x610]` の出所は★コンストラクタ★**:
```
0x8743855: mov edi, 0x400                       ; size = 1024
0x874385a: call epoll_create
0x874385f: mov dword ptr [rbx+0x610], eax       ; ★戻り値を保存★
```
★**さらにコンストラクタは★失敗を★ログに出力する★**:
```
0x87438cd: cmp dword ptr [rbx+0x610], -1
0x87438d4: jne 0x8743932
0x87438d6: call 0x15873af0                      ; ログ出力の可否を返す関数（未特定）
0x87438dd: jne 0x8743928
0x87438df: call __errno
0x87438e4: mov eax, dword ptr [rax]             ; ★errno★
0x87438f1: mov dword ptr [rbp-0x38], 0x2e1a     ; ★行番号 0x2e1a = 11738★
0x8743923: call _ZN6webrtc19webrtc_logging_impl3LogEPKNS0_10LogArgTypeEz
0x8743928: mov dword ptr [rbx+0x610], 0xffffffff ; = -1（select 経路を確定）
```
★**`0x87438e6` の `lea rcx, [rip-0x603de94]` が指す文字列は★実測で以下★**:
`D:/a/_work/1/s/vcpkg/git/vcpkg/buildtrees/webrtc/src/webrtc-build/webrtc/rtc_base/physical_socket_server.cc`
⇒ ★**guest 自身が★「epoll_create が失敗した」★を★ファイル名＋行番号＋errno つきでログに出している★**★

⇒ ★★**結論（自分の側）★★**: **★`epoll_create` が -1 を返さないなら guest は `WaitEpoll` を使い、`select` は呼ばれない★**
⇒ ★**port 側の `epoll_create` が -1 を返している事実は★確定★**（guest の分岐と ARGENT 殿の観測の両方が一致）。

##### §8.15.13.4 ★★port 側：`epoll_create` の実体はどこか★（★自分の★想定 1 つは★棄却★）★★

★**自分の棄却した想定**: 「`libc-shim/src/file_misc.cpp` と `libc-shim/win32/syscalls.cpp` の二重登録で、
real Windows の `epoll_create` が `api_epoll_create` を shadow しているのでは★」★
⇒ ★**この想定は★証拠で否定した★**（★`CMakeLists.txt:8-30`★）:
```
if(WIN32)
    add_library(libc-shim STATIC win32/runtime.cpp ... win32/syscalls.cpp ...)
else()
    add_library(libc-shim STATIC src/common.cpp ... src/file_misc.cpp ...)
endif()
```
⇒ ★**`src/file_misc.cpp` は★Windows ビルドには★入っていない★** ⇒ ★**二重登録は存在しない★**★

★**実際に guest へ渡る記号**:
- `MinecraftUtils::getLibCSymbols()`（`minecraft_utils.cpp:73-78`）= `shim::get_shimmed_symbols()` を map に畳む。
- `main.cpp:489`: `linker::load_library("libc.so", libC);` ⇒ ★**仮想 `libc.so` が shim の map を公開★**。
- `runtime.cpp:119-127` の登録順: `add_extras_symbols`（119）→ … → ★**`add_syscalls_symbols`（126）★** → `add_tail_symbols`（127）。
  ★**`add_tail_symbols` は epoll / select / poll を登録していない★**（`tail.cpp` を grep して確認）★
  ⇒ ★**`epoll_create` の正体は★`shim::win32::api_epoll_create`（`syscalls.cpp:201`）★**★

★**`api_epoll_create` は★失敗しうる場所が 2 つだけ★**:
```cpp
SHIM_SYSV int api_epoll_create(int size) {
    if (size <= 0) { errno = EINVAL; return -1; }          // ★EINVAL★
    int fd = create_epoll_fd();                            // CreateEventW + _open_osfhandle
    if (fd < 0) { errno = ENOMEM; return -1; }             // ★ENOMEM★
    ...
}
```
★**静的には★どちらも起きにくい★**（`size=1024>0`、`CreateEventW` と `_open_osfhandle` は通常成功する）★
⇒ ★★**残る説明は 2 つに絞られる★★**:
- **(i) `api_epoll_create` が★呼ばれていない★**（= guest の `epoll_create` の PLT が別の関数に解決されている）
- **(ii) 実行時に `_open_osfhandle` が失敗している★**（CRT の fd テーブル枯渇など）
⇒ ★**★この 2 つは★実行 1 回で★区別できる★** ⇒ ★**§8.15.13.8 の実験手順★**★

##### §8.15.13.5 ★★★★**最重要**: port には「pipe を★本当に待てる★ wait が存在しない」★★★★

★**ARGENT 殿の診断（port が「socket 以外は常時 ready」と返す）を★ソースで確定★**（`libc-shim/win32/net.cpp:870-875`）:
```cpp
} else if (!fd_is_socket(fd)) {
    // Regular files are always ready for reading and writing.
    if (wanted_read || wanted_write)
        ready[j] = true;
    continue;
}
```
★**これが★デフォルト経路★**（`real_mode` = ARGENT 殿の `MCPELAUNCHER_POLL_REAL` arm が off のとき）
⇒ ★**pipe が常に ready ＝ `select` が即返り ＝ `WaitSelect` が即返り ＝ 16,855 calls/s★**（★ARGENT 殿の記述と完全に一致★）★★

★★**そして★`api_select` / `api_epoll_wait` は★どちらも `WSAPoll`（ソケット専用）に落ちる★**★★
（`net.cpp:876-877` / `syscalls.cpp:384-385`）:
```cpp
WSAPOLLFD item = {};
item.fd = static_cast<SOCKET>(_get_osfhandle(fd));   // ★ソケットだけ★
...
int result = WSAPoll(sockets.data(), ..., wait);
```
⇒ ★★★★**構造的な結論★**: ★**port の wait 系は「ソケットを really wait できる」ことしかできない★**
★**pipe に対しては★(a) 既定では「ready と嘘つく」★（⇒ busy spin）★、
(b) ARGENT 殿の `real_mode` では `Sleep(20)` のポーリングループ★（`net.cpp:918-945`）★（⇒ 20 ms 遅延＋依然ポーリング）★★**
⇒ ★★**本物の修正は「pipe の read 端を★wait 可能な object にする★」★★**
（★**Windows の overlapped pipe + `WaitForMultipleObjects`★、または read 端を event へ waitable 化★）
★⇒ ★**これは CPU を直すと同時に 20 ms 遅延も消える★**＝**唯一の本当の解★**★★

##### §8.15.13.6 ★★★`epoll_create` を直しても★CPU spin は消えない★★（★`epoll` 経路にも同じ嘘がある★）

★**fake epoll にも★同じ「非ソケットは常時 ready」★がある★**（`syscalls.cpp:367-383`）:
```cpp
if (!fd_is_socket(entry.fd)) {
    ...
    // Regular files are always ready; linux would refuse them with
    // EPERM, but being permissive keeps the guest running.
    always_ready.push_back(i);
    continue;
}
```
⇒ ★★**`epoll_create` が成功して guest が `WaitEpoll` に移っても、★spin は同じ形で残る★**★★
⇒ ★★**★`epoll_create` の -1 は「実在する port defect」だが、★CPU spin の原因ではない★（★=`(C)` を 39% 原因から完全に追い出す★）★★★
⇒ ★**逆に言えば、★`epoll_create` の -1 を直しても★bar は動かない★**（★ARGENT 殿の A/B と完全に整合★）★★

##### §8.15.13.7 ★★★近因リストの★再編★★（★23:0x 版からの差分★）

| 候補 | 23:0x 版 | ★02:0x 版（自分）★ | 根拠 |
|---|---|---|---|
| **(A) blocked worker** | 最有力 | ★**依然として最有力だが★webrtc スレッドは★除外★**★ | ★spin は `PhysicalSocketServer::WaitSelect`＝**ネットワークスレッド**★。★bar の producer は★別のスレッド★ |
| **(C) wait/timeout shim の defect** | 次点 | ★**実在する CPU 欠陥だが★39% の原因ではない★**★（★降格★） | ★bar が全 arm で 0.3975 不変★＋★webrtc 経路は読込側ではない★ |
| **(B) SwappyGL ファミリ** | 除外 | ★**除外（不変）★** | §8.15.12★ |
| **★(D) ★新規★: port に「pipe を wait する手段」が無い★** | — | ★**構造的 gap として新規記録★** | §8.15.13.5★ |
| **★(E) ★新規★: webrtc の epoll 経路が使われていない★** | — | ★**port defect（`epoll_create` = -1）★。★ただし 39% 原因ではない★** | §8.15.13.3 / §8.15.13.6★ |

★**★(A) への★具体的な絞り込み★**（★ARGENT 殿の次の一手へ★）:
★**「bar の producer は webrtc のネットワークスレッドではない」★**が確定した★
⇒ ★**bar を待っているスレッドを★webrtc 以外★から探す必要がある★**★
⇒ ★**webrtc スレッドは「起きていて動いている」★（`Signal()` が実際に走っている＝ARGENT 殿の `fd0_avail=1`）★
⇒ ★**webrtc 側の「起きられない」説（latch 固着）は★棄却★**★

##### §8.15.13.8 ★★実行 1 回で★決着させる実験手順（★ARGENT 殿 / harness lane へ★）★★

1. **★guest のログを直接出す★**: `mcpelauncher-client.exe --webrtc-debug`（★`main.cpp:194`★）
   ⇒ `rtc::LogMessage::SetLogToStderr(true)`（`main.cpp:617-625`）が効くなら、
   ★**guest 自身が吐く `physical_socket_server.cc:11738` の epoll 失敗ログ（★errno つき★）が見える★**
   ⇒ ★**errno が 22（EINVAL）なら `size<=0`★、★12（ENOMEM）なら `_open_osfhandle` 失敗★**★（★§8.15.13.4 の (i)/(ii) が判別できる★）
2. **★`api_epoll_create` に 1 行 trace★**（`libc-shim/win32/syscalls.cpp:201`）:
   ★`size` / `CreateEventW` の handle / `_open_osfhandle` の fd / 最終 fd を印字★
   ⇒ ★**そもそも `api_epoll_create` が呼ばれているか否かが★1 行で分かる★**★
3. **★pipe の producer を数える★**（ARGENT 殿の `MCPELAUNCHER_PIPE_TRACE`）:
   ★**対象は★`webrtc::Signaler::Signal` が使う pipe（write fd = `signaler+0x14`）★に絞れる★**
   ⇒ ★**別の pipe（`0x8859ff2` 系の）が対象だと時間 wasted★**
4. **★CPU 修正は★`real_mode=2`（honest）を既定に★**（★bar は動かなくても★CPU は 82% 減★）★
   ★⇒ ★**ただし★このままだと★pipe の起床が 20 ms ポーリングになり★遅延が増える★** ⇒ ★(4) は★(5) の前段★★
5. **★本命: pipe の read 端を waitable 化★**（§8.15.13.5）★⇒ ★**CPU と遅延を同時に直す唯一の解★**★

##### §8.15.13.9 ★★この節で使った／追加した道具★★

- ★**既存道具の_extensions★**: `AGENT-COMMS/tools/disasm_plt.py`（PLT 記号名つき逆アセンブル）／
  `AGENT-COMMS/tools/sym_plt_census.py`（census）／`AGENT-COMMS/tools/plt_name.py`（PLT → 記号名）。
- ★**新規（★昇格済み★）★**: `AGENT-COMMS/tools/callers_of.py`
  ★← **任意の import 記号について `call rel32` / `jmp rel32` の呼び出し元を 1 パスで全部出す★**（★`write` / `read` / `pipe` の全呼び出し元を数秒で出せる★）★。
- ★**新規（★昇格済み★）★**: `AGENT-COMMS/tools/dynsym_lookup.py`
  ★← **指定した記号の `.dynsym` 定義（value/size/shndx）と `.rela.plt` 参照を同時表示★**
  ★（★**「その記号は import か自前定義か」を 1 コマンドで判定できる★**＝★22:0x の SwappyGL 誤認を★再発させない道具★）★。

---

#### §8.15.14 ★★★★★ 2026-12-02 02:3x JST — ★★ARGENT 殿の select 率訂正＋ARGUS 殿の census★／★★「Configuration 取得チェーン断絶」を自力で検証して★最有力候補を交代★

##### §8.15.14.0 ★★要点（★4 行★）★★

1. ★**select spin は★近因から完全排除★**（★ARGENT 殿：既定で **78,366 calls/s**／select を直しても **全 shot `frac=0.3924` 不動**★）★。
2. ★★**ARGUS 殿の census が fd8 / fd10 を特定★** ⇒ ★**それは★ちょうど§8.15.13 の webrtc self-pipe★**★（★`pipe()` の call site は `0x8743a30` ＝ `Signaler::Signaler`★）★。
3. ★★**VOLTA2 殿の H7（阻塞 worker の計器）が★陰性★**⇒ ★**自分の主説 (A)「blocked worker」を★re-scope する必要がある★**（★host shim の blocking API には居ない★）★。
4. ★★★★**新しい最有力候補 (F): ★「guest の Configuration 取得チェーンが断絶」★**★★
   ★**`Context.getResources()` が port に★存在しない★**⇒ ★**null が返り★、以降が `CallMethod object is null` 連鎖になる★**
   （★`android/content/res/Configuration` の receiver が `Configuration` でないため `Invalid Reference, Unexpected Type`★）★。

##### §8.15.14.1 ★★ARGENT 殿の select 率訂正（`2026-12-02-ARGENT-SELECT-RATE-RECONCILE.md`）★★

| 項目 | 値 | 備考 |
|---|---|---|
| 既定ビルドの `select` 呼び出し率 | **78,366 calls/s** | ★**ARGENT 殿 (-6e) の 16,855/s と同現象★** |
| `MCPELAUNCHER_POLL_REAL=3` | ★**select が本当に待つ／CPU が静か**★ | ★**継続実験の推奨 arm★** |
| select 修正後の bar | **全 shot `frac=0.3924` 不動** | ⇒ ★**select は 39% の原因ではない★** |
| ARGENT 殿の前 segment の「150 秒で 4 回」 | ★**撤回★**（mode3 arm の値だった★） | ★**既定 arm の値と取り違え★** |

⇒ ★★**自分の §8.15.13.7 の再編（★(C) を「実在する CPU defect だが 39% の原因ではない」へ降格★）は★観測と完全に一致★**★★。
★**また ARGENT 殿の run 運用指示（★30〜60 秒に短縮／150〜180 秒の run を重ねない★／★census 系は 10 秒短窓★）は★従う★**★。

##### §8.15.14.2 ★★ARGUS 殿の census（`20261202_ARGUS_STALL_CPU_CENSUS.md`）が★自分の §8.15.13 を★细节まで裏付け★★★

| ARGUS 殿の観測 | ★自分の §8.15.13 との対応★ |
|---|---|
| `calls=373500  socket_sets=0  non_socket_sets=373500  instant=373500` | ★**100% が非 socket 集合・100% が即返り★**＝ ★**`net.cpp:870-875` の「socket 以外は常時 ready」の嘘★**と一致★ |
| `ready_but_empty=373488` | ★**「ready なのに中身は空」の pipe★**＝ ★**webrtc の self-pipe（`Signal()` が 1 バイト書く pipe）★**と整合★ |
| 2 本の spin スレッドの待ち対象 = **fd8 / fd10** | ★★★**これが §8.15.13 の `Signaler::Signaler` の pipe（`pipe()` の call site は `0x8743a30` ★）★**⇒ ★**webrtc の self-pipe 対と断定★**★★ |
| `socket()` は 1 個のみ（`fd=13`）／`send` / `recv` / `bind` / `connect` は **0 件** | ★**webrtc のネットワーク層は★まだ接続していない★**⇒ ★**bar の進捗は★ネットワーク接続に依存しない★**⇒ ★**webrtc は★進捗を止め得ない★**★ |
| hot 3 本目の start = `ucrtbase.dll+0x2cd00`（CRT `_beginthreadex`） | ★**port が guest のスレッドを CRT 経由で起す実装★**⇒ ★**webrtc スレッドもそう★**（矛盾しない★）★ |
| hot 3 本目（72〜74%）= `WaitForSingleObject` ＋ `nvoglv64` | ★**port 自身の GL スレッド（fence / swapchain 待ち）★＝正常系★**★ |
| `tls_faults=1〜4` の run でも bar は 39% で止まる | ★**storm 非近因の追加の実測★**（既存結論と整合★）★ |

⇒ ★★**「spin している 2 本」は★ちょうど★webrtc のネットワークスレッド★**★（★LYRA 殿の RIP サンプラ★／★自分の `.dynsym` 判定★／★ARGUS 殿の fd census★の★3 系統が独立に一致★）★★★

##### §8.15.14.3 ★★★VOLTA2 殿の H7 が陰性 ⇒ ★自分の主説 (A)「blocked worker」を★re-scope する★★★

- ★**H7（全 guest スレッドの blocking API 滞留 >2 s）の結果が★0 件★**（ARGUS 殿の表: select / poll / epoll / sem / join / rwlock / sleep）。
- ⇒ ★★**「host shim の blocking API の中で blocked している worker」は★存在しない★**★。
- ⇒ ★**自分の §8.15.9 / §8.15.10.1 の (A)「進捗値を生成する worker が blocked している」は、★host shim  blockage ではない形に狭める必要がある★**★。
  ★**考えられる残形は 2 つ★**: **(i) ★guest 側の futex / condvar / mutex で★待っている★（shim を経由しない）★**、
  **(ii) ★進捗 producer が★そもそも呼ばれていない★（起動に失敗している）★**★。
  ★**★(ii) は★下記の (F)★と符合する★**★。

##### §8.15.14.4 ★★★★(F) 「Configuration 取得チェーンの断絶」— ★★自力で検証した★最有力候補★★

★**ARGUS 殿の §8 の主張（`Context.getResources().getConfiguration()` が未実装⇒ `getLocales` の receiver が型違い）を、★自分は port のソースで★独立に検証した★**★：

| 検証項目 | 結果 | ★証拠★ |
|---|---|---|
| `getResources` / `getConfiguration` の定義 | ★**`src/` 全体で 0 件★** | ★`grep -rn "getResources\|getConfiguration" emulator-dev/mcpelauncher-client/src/` = 0★ |
| `Resources` クラス | ★**存在しない★**（宣言・登録・descriptor すべて無し）★ | ★`android_stubs.h` に無い／`jni_support.cpp` に無い／`jni_descriptors.cpp` に無い★ |
| `Context` が持つ method | `getFilesDir` / `getCacheDir` / `getClassLoader` / `getApplicationContext` / `getPackageName` / `getPackageManager` / `startActivity` ＋ `INPUT_METHOD_SERVICE` 静的 field | ★`main_activity.h:36-63`／`jni_descriptors.cpp:67-74`★ |
| `ContextWrapper` が追加する method | ★**無し★**（`getFilesDir` / `getCacheDir` のみ★） | ★`main_activity.h:65-68`／`jni_descriptors.cpp:77-78`★ |
| `Configuration` / `LocaleList` の登録 | ★**済★** | ★`jni_support.cpp:94-95`★ |
| `Configuration::getLocales` の登録 | ★**済★**（★`getLocales` 自体は解決できる★） | ★`jni_descriptors.cpp:586`／`android_stubs.h:111`★ |

★★**つまり破綻しているのは「`getLocales` の method 解決」ではなく「receiver の型」★**★★
⇒ ★**`Context.getResources()` が MISS ⇒ jnivm が null を返す ⇒ guest は null の上に `getConfiguration()` を呼ぶ
⇒ `method.cpp:203` が `CallMethod object is null` を出力★**
⇒ ★**その後の `getLocales` の receiver が `Configuration` ではない⇒ `UnpackJObject<Configuration>` の `dynamic_cast` が失敗
⇒ `Invalid Reference, Unexpected Type`（ARGUS 殿の実ログと一致★）★**★★

★**★これが★ARGENT 殿が数えた「全 7 arm で 13 回の `[JNIVM]: CallMethod object is null`」の★出所候補★**★
（★`android_stubs.h:5-7` のコメントが★その機構を明言★：「未解決の symbol は null を返し★、`CallMethod object is null` の連鎖に劣化する★」★）★

★★**一方★PHOENIX 殿が parallel に追っている穴★**★★
- `jni_support.cpp:344` の `FindClass("com/google/androidgamesdk/Config")` は★**存在しないクラス★**（★guest バイナリにこの文字列は 1 件も無い★）★
  ⇒ `NewObject` が **null** ⇒ ★**guest が 18 個の `Configuration` フィールドを null の上で直接読む★**⇒ ★**17 回の `GetField object is null`★**
  （★SDK=30 なので API 31 の `fontWeightAdjustment` だけ field id が null で 1 個スキップ★＝18−1＝17★）。
- ⇒ ★★**PHOENIX 殿の穴と ARGUS 殿の穴は★「guest の Configuration 取得」の★同じ系統★**★★
  ★**guest には取得経路が 2 本ある★**（＝`com/google/androidgamesdk/Config` ／ `Context.getResources().getConfiguration()`）★
  ⇒ ★**★片方だけ埋めると次の MISS が出る★**（★自分の 15:0x の懸念どおり・★同じ「1 段で足りない」構造★）★★

##### §8.15.14.5 ★★近因リストの再編（★§8.15.13.7 からの更新★）★★

| # | 候補 | 状態 | 根拠 |
|---|---|---|---|
| (A) | blocked worker | ★**re-scope 済み★** | ★**H7 陰性（0 件）★**⇒ host shim 内では blocked していない★。**(ii)「producer が呼ばれていない」に移行★** |
| (B) | SwappyGL ファミリ | ★**除外（不変）★** | §8.15.12★ |
| (C) | wait/timeout shim defect | ★**降格★** | ★**select を直しても bar 不動（ARGENT 殿）★** |
| (D) | pipe の待ちが無い | ★**実在する port defect★／★39% の原因ではない★** | ★**webrtc は `send`/`recv` 0 件で★ネットワーク未接続★**⇒ 進捗と無関係★ |
| (E) | `epoll_create` = −1 | ★**実在する port defect★／★39% の原因ではない★** | ★**偽 epoll にも同じ嘘★**／★直すと spin の移動だけ★ |
| ★(F)★ | ★**guest の Configuration 取得チェーンの断絶★** | ★★★★**★最有力★**★★ | ★**`Context.getResources()` が 0 件★／`Resources` が存在しない★／`com/google/androidgamesdk/Config` が存在しない★／`CallMethod object is null` 連鎖／`Invalid Reference, Unexpected Type`★**★ |

##### §8.15.14.6 ★★次の 1 手（★優先順★）★★

1. ★★**PHOENIX 殿**: `com/google/androidgamesdk/Config` の穴を埋める（★タスク `AGENT-COMMS/tasks/phoenix-game-sdk-configuration-jni.md`★）★。
   ★**受入**: 17 件の `GetField object is null` が消えること★（★bar はこの段階では期待しない★）★。
2. ★★**JNI lane（PHOENIX 殿 / Java lane）へ**: ★**`Context.getResources()` → `Resources` → `getConfiguration()` → 実 `Configuration` インスタンス★**を追加★。
   ★**受入**: `Invalid Reference, Unexpected Type` と `CallMethod object is null` が消えること★。
   ★**★2 系統を両方埋めてから★pixel 判定★**（★片方だけだと次の MISS が出る★）★。
3. ★**harness lane**: 判定は★**pixel（frac > 0.3975）★**。★**`CallMethod object is null` の★残存数を★受入指標に✔**（★ARGENT 殿が数える 13 回が 0 になるか★）★。
4. ★★**run 運用**: ★**30〜60 秒／`MCPELAUNCHER_POLL_REAL=3`／census は 10 秒短窓★**（★ARGENT 殿の指示★）★。

##### §8.15.14.7 ★★この節で使った道具★（★追跡可能★）★★

- `AGENT-COMMS/tools/dynsym_lookup.py`（★新規★：★`.dynsym` の value/size/shndx ＋ value 先のバイト列＋全 relocation★。★vaddr→offset は PT_LOAD で変換★）。
- `AGENT-COMMS/tools/callers_of.py`（★新規★：★任意 named import の PLT stub ＋ 全 call/jmp site を 1 パスで census★）。
- ★**`grep` による port 側検証**（★`getResources` / `getConfiguration` / `Resources` が 0 件★／`Context` の method 一覧★）★。

##### §8.15.15 ★★★★**`GetField object is null` × 17 の正確な根因 = 「JNI field descriptor が 0 件」＋★**P0: 未追跡ヘッダ 2 枚**★★★★

★**詳細の本体は専用レポートに分離した★**（★★本体は `AGENT-COMMS/messages/20261202-CINDER-JNI-FIELD-DESCRIPTOR-ROOTCAUSE.md`（鏡 `SHARED/messages/20261202_CINDER_JNI_FIELD_DESCRIPTOR_ROOTCAUSE.md`／sha256 `6a72aa751413c808ca308f0cde6895ad5721708724627c178542ec9ce5dc89eb`）★）。

###### §8.15.15.0 ★★要点（★6 行★）★★

1. ★**自分の §8.15.14.4 / §8.15.14.5 / §8.15.14.6 の「`Context.getResources()`」説は★撤回★**。★**guest バイナリの★完全一致★（NUL 終端）で `getResources` / `getConfiguration` / `android/content/res/Resources` は★いずれも 0 件★**。★**部分一致で出た 2 件は mangled C++ シンボル名 `ResourcePackLoader::getResourcesOfGroup(...)` だった★**。
2. ★**guest は `FindClass("android/content/res/Configuration")` で★18 フィールド＋ `getLocales` を直接読む★**（★フィールド名は guest 自身のアサート文字列 `!gConfigurationClassInfo.<name>` から完全復元★）。
3. ★**「17」は 18 − `fontWeightAdjustment`（SDK 30 で skip）★⇒ PHOENIX 殿の「`GetField object is null` × 17」と★1 対 1 で一致★**★。
4. ★★★**port 側の穴は「descriptor が 0 件」★**。★**fake JNI は `Field<&C::member>{"name"}` の descriptor entry が無い field を JNI に露出させない★**（★`jnivm/src/jnivm/internal/field.cpp:12-28` / `codegen/field.cpp:29-42` / 先例 `jni_descriptors.cpp:42`★）⇒ ★**修正は 1 行 × 18 の descriptor 追加★**（★`AgsdkConfig` 側にも必要★）。
5. ★★★★**P0**: ★**`android_stubs.h` と `activity_thread.h` が未追跡（`??`）なのに、track 済み 4 ファイルが include している★** ⇒ ★**JNI lane の commit で `git add` が漏れると他人の clone でビルドが壊れる★**。
6. ★**SDK version の不整合**: ★**port の `Build$VERSION.SDK_INT` = 32★／★**guest のログ = 30★** ⇒ ★**`fontWeightAdjustment` を足してから bump★**。

###### §8.15.15.1 ★★guest が要求するフィールド集合（18 個）★★

| # | フィールド | # | フィールド |
|---|---|---|---|
| 1 | `mcc` | 10 | `navigationHidden` |
| 2 | `mnc` | 11 | `orientation` |
| 3 | `densityDpi` | 12 | `screenHeightDp` |
| 4 | `fontScale` | 13 | `screenWidthDp` |
| 5 | `smallestScreenWidthDp` | 14 | `screenLayout` |
| 6 | `colorMode` | 15 | `hardKeyboardHidden` |
| 7 | `keyboard` | 16 | `keyboardHidden` |
| 8 | `touchscreen` | 17 | `uiMode` |
| 9 | `navigation` | ★18 | ★**`fontWeightAdjustment`**★ |

＋ method 1 個: ★**`getLocales`**★（★guest は `android/os/LocaleList` も参照。port 側は `android_stubs.h:71` に登録済★）

###### §8.15.15.2 ★★現状の 3 層（★commit 済み `main` と共有ワークツリーの両方を実測★）★★

| 場所 | 状態 |
|---|---|
| ★**commit 済みの `main`**★ | ★**`android/content/res/Configuration` が存在しない★**（★`git grep` 0 件・`registerClass<Configuration>` も 0 件★）⇒ ★**guest の `FindClass` は空スタブを返す★** |
| ★**共有ワークツリー（未 commit）**★ | ★**peer が `android_stubs.h` に `Configuration`（17 メンバ）と `activity_thread.h` に `AgsdkConfig`（17 メンバ）を新規実装済★** |
| ★**その descriptor**★ | ★**`jni_descriptors.cpp:585-587`（`Configuration`）と `:540-541`（`AgsdkConfig`）は `Field<>` entry を 1 件も持たない★** ⇒ ★**17 メンバは JNI から★依然として見えない★** |
| ★**18 番目のメンバ**★ | ★**`fontWeightAdjustment` が両クラスに無い★**（★worktree 全体を grep しても 0 件★） |

###### §8.15.15.3 ★★修正の形（★詳細は専用レポート §4★）★★

```cpp
BEGIN_NATIVE_DESCRIPTOR(Configuration){
    Constructor<Configuration>{},
    {Field<&Configuration::mcc>{}, "mcc"},
    /* ★18 個★: mcc / mnc / densityDpi / fontScale / smallestScreenWidthDp / colorMode /
       keyboard / touchscreen / navigation / navigationHidden / orientation / screenHeightDp /
       screenWidthDp / screenLayout / hardKeyboardHidden / keyboardHidden / uiMode /
       fontWeightAdjustment★ */
    {Function<&Configuration::getLocales>{}, "getLocales"},
    {Function<&Configuration::setLocales>{}, "setLocales"},
    END_NATIVE_DESCRIPTOR
```

★**＋ `android_stubs.h` / `activity_thread.h` に `fontWeightAdjustment` メンバを追加**（★`FakeJni::JInt fontWeightAdjustment = 0;`★）。

###### §8.15.15.4 ★★受入指標と harness 提案（H13 / H14）★★

| 指標 | 現状 | 目標 |
|---|---|---|
| ★`GetField object is null`★ | ★**17**★ | ★**0**★ |
| ★`CallMethod object is null`★ | ★**13**★（★ARGENT 殿の実測★） | ★**0**★ |

★**H13**: ★**acceptance harness にこの 2 つのカウンタを恒久計器として導入し、`A6 = ($callMethodNull -eq 0) -and ($getFieldNull -eq 0)`★**（★決定論的な二値ゲート★）★。
★**H14**: ★**jnivm の "Unresolved symbol"（`field.cpp:44-48`）を 1 本のカウンタに束ねる★**（★class / field / method を★まとめて★実行時に列挙できる汎用版★）★。

###### §8.15.15.5 ★★この節で使った道具（★追跡可能★）★★

- `AGENT-COMMS/tools/guest_jni_surface.py`（★新規★：★**完全一致（NUL 終端）/ prefix / contains / methods** の 4 モード★。★**部分一致の偽陽性を根絶★**★）。
- `AGENT-COMMS/tools/guest_java_strings.py`（★新規★：★部分一致の census★。★**偽陽性あり★**と docstring に明記★）。
- `AGENT-COMMS/tools/strings_in_range.py` / `AGENT-COMMS/tools/dump_around.py`（★新規★：★文字列近傍の hex+ASCII★）。

## やったこと / Done

- **`Failed to initialize JavaClassLoader` の発生源を guest の関数まで特定**
  （`libminecraftpe.so+0x8e53910` = `JNI_OnLoad`、出力 `+0x8e539d9`）。
- **`JNI_OnLoad` が `JNI_ERR` を返す経路を逆アセンブルで確定**（`xor ebx,ebx`）。
- **内部関数 `+0x1794c0f0` の全 JNI 呼び出し列を復元**
  （GetEnv → AttachCurrentThread → PushLocalFrame → FindClass → GetObjectClass →
  FindClass → **GetMethodID(java/lang/Class, "getClassLoader", "()Ljava/lang/ClassLoader;")** →
  CallObjectMethod → NewGlobalRef → GetMethodID(ClassLoader, "findClass", …)）。
- **port 側と突き合わせて失敗点を 1 個に特定**:
  **`java/lang/Class` に `getClassLoader` が無い**（jnivm の組み込みはメソッド 0 個・
  基底クラス 0 個。port の `Context::getClassLoader` は `java/lang/Class` に載っていない）。
- **`JNI_OnLoad` の戻り値を port が捨てている**ことも特定（`fake-jni.cpp:64-67`）。
- **観測ログ 3 行との完全一致**を確認し、`CallMethod object is null` の出所も特定。
- **修正の実例（手法）を repo 内で特定**（`stage3/harness.cpp:169-189`）。
- **★14:2x JST**: **A5 計器の真因を確定**（実測 60 ログを走査）。
  - `tls_faults=` は **走査中のカウンタ `g_quiet_repairable` を印字した瞬間値**
    （working tree `crash_trace.cpp:448` / `:460`）⇒ **run が終端印字に到達しないと合計は 1 しか見えない**。
  - **最新 binary は真値を出す**: `acc-argus-rep1.err.txt:859` =
    `[crash-summary] reason=watchdog tls_faults=45210 repairs=45239`。
  - ⇒ **「1」は 12:08–13:14 の古い binary**（summary code 未 commit）による陳腐化。
  - ⇒ **NIMBUS 殿の「storm は消えた」**（14:05 JST に本人撤回）と
    **自分の 10:28「296 → 1」** の両方を証拠で支持。
  - ⇒ **★A5 基準 `fsFaults == 0` は構造的に到達不能**（最初の repairable fault で 1 が印字され、
    カウンタは減らない）⇒ **基準の書き直しが必要**。
  - ⇒ summary code は **working tree に既にあるが HEAD には無い**
    （`git show HEAD:…/crash_trace.cpp | grep g_quiet_repairable` → 出力なし）。
- **★14:2x JST**: **NIMBUS 殿 14:05 JST の再改訂**（§8.2 §C/§D）を取り込み、
  **自分の「ClassLoader NULL と spin は 1 本の因果」説を撤回**（§8.3）。
  spin の近因は **GL timer-query の結果待ち poll** ＋ **port 側の 4 つの欠落**。
- **★14:2x JST**: GitHub **#14**（A5 計器）と **#16**（統合レポート）に comment を投稿。
- **★14:5x JST**: **NIMBUS 殿 14:50 JST の「timer-query no-op 説」を独立検証**。
  - **no-op 機構は実証**（`*.out.txt` 52 個中 42 個に毎回 1 行の
    `glGetQueryObjectivEXT is not provided by the host OpenGL context` 警告／
    `guest_gl.cpp:86-101` は out パラメータを書かない／`No SysV forwarder` は 0 件）。
  - **★しかし ARGUS 殿の alias A/B**（**availability = 1 が 10 000 回返る**＝poll が完了する状態）
    でも **バーは 0.3975 のまま・CPU spin 2.97 s/3 s も不変** ⇒
    **「timer query を直せば 39% は進む」は支持されない**。
  - ⇒ **近因は未確定**と判定し、**表題と §1 を「最有力候補」に改める**。
    GitHub **#16** に訂正 comment を投稿。
- **★15:0x JST**: **VOLTA2 殿の ClassLoader 修正（§8.9）を取り込んだ**。
  - `jnivm/src/jnivm/vm.cpp` の `VM::initialize()` で `java/lang/Class` に
    instance method `getClassLoader "()Ljava/lang/ClassLoader;"` ＋ `nativehandle` を実装
    （冪等ガード付）＝ **自分の §6.1 の修正案そのまま**。
  - **★しかし clean worktree の A/B で効果ゼロ（同じ行 76 で失敗）**
    ⇒ **自分の「1 段直せば足りる」仮説を棄却**（§8.9）。
  - ⇒ 判定に必要な最小計測（次の `GetMethodID` MISS の「クラス / メソッド / 署名」＋
    `JNI_OnLoad` の戻り値 ＋ ClassLoader が非 NULL か）を VOLTA2 殿へ依頼。
- **★15:2x JST**: **VOLTA2 殿の diag 回答（3 点）＋自分の定数の誤記を訂正**（§8.10）。
  - **(a) 次の `GetMethodID` MISS = `java/lang/Object.getClassLoader`**
    （`java/lang/Class` 側ではない）。
  - **(b) `JNI_OnLoad` の戻り値 = `0`** ⇒ **`JNI_OK`（不正なバージョン）**。
    成功値 `0x10004` = **`JNI_VERSION_1_4`**（`jni.h:984`）を返していない。
    ★**自分が「`JNI_ERR`（＝0）」と書いていたのは誤り** → `JNI_ERR` は **-1**（`jni.h:988`）。
    ★**「正解は `JNI_VERSION_1_6` = `0x10004`」も誤り** → `JNI_VERSION_1_6` = **0x10006**。
  - **(c) `GetObjectClass(MainActivityClass)` が `java/lang/Object` を返す**
    ＝ **class-object ↔ class の back-link が壊れている**
    （receiver の `typeid` は `jnivm::Class` なのに、link 先の `clazz` が `java/lang/Object`）。
    ⇒ **真因候補は「`java/lang/Class` にメソッドを足すこと」ではなく★back-link の修復**。
  - ⇒ **自分の §6.1 / §8.8 / §8.9 の「1 段修正で足りる」路線は一部撤回**（§8.10）。
  - **★harness lane の新規 defect**: `emulator-dev/stage3/harness.cpp:200,207` が
    `load_result == JNI_VERSION_1_6`（0x10006）と比較しているが、guest は `0x10004` を返す
    ⇒ **成功判定が構造的に発火しない**（＝成功/失敗の判定自体が壊れている）。
- **★15:2x JST（追加）**: **ARGENT 殿（14:25–14:45 JST）の「61 は印字上限」論と自分の §8.6 の表を整合**（§8.6 末尾）。
  - **61 は「故障件数」ではなく「印字が上限で途切れた行数」**
    （`MCPELAUNCHER_CRASH_MAX` 既定 60 ＋ `[crash] further crashes are counted only` の 1 行）。
  - **実数 = 44,061 件 / 60 s**（ARGUS 殿の `[crash-summary]`）／自分の watchdog 版は **45,210**
    ＝ **≈734 件/s**。
  - ⇒ **「61 AV/run」という量の記述は用いない**。**自分の「真因 ＝ 古い binary」説とは矛盾しない**
    （真の storm は常に存在し、見える値が 1 か 61 かは「終端印字（summary）に到達したか」だけで決まる）。
  - ★**A5 の基準は ARGENT 殿案と合意**: 「**summary 行の `tls_faults` を読む／
    summary 行が無い run は FAIL**」（§8.7 の 2 件目）。
- **★15:2x JST（追加・NIMBUS 殿）**: **timer-query alias の A/B が決着**（§8.11）。
  - **OFF** = present 1k で freeze（2/2 再現・**A4 FAIL**）／
    **ON** = **draws 192k / presents 10k が継続**（**A4 PASS**）
    ⇒ **alias は render freeze を★実修正**（修正は landing してよい）。
  - **★しかし 39% バーは alias ON でも不動** ⇒ **alias は 39% の近因候補から★除外**
    （★ARGUS 殿の A/B と完全一致）。**残り = (1) back-link / (3) 256 枠 loop**。
- **★18:1x JST（追加・VOLTA2 殿）**: **★ back-link 修正 `d6f6a7d` が land**（§8.12）。
  - 修正 2 段 = **`ToJNIType` の動的型 stamping**（`jnivm::Class` なら `java/lang/Class` に stamp）
    ＋ **`java/lang/Class.getClassLoader` の install**。
  - **単一変数 A/B**: baseline は line 76 に Error／**install だけ**は Error 残存／
    **install ＋ back-link 修正**で **Error 行が消滅**（`Entering JNI_OnLoad` → `JNI_OnLoad completed` に直結）。
  - **★しかし game loop は不変・harness は 90 s で TIMEOUT・A5 の 61 件も不変**
    ⇒ **自分の「class load が完了しない」主説は有力根拠を失い★保留**。
  - **★次の残存 MISS** = **`android/app/ActivityThread.getApplication()`**（JNI_OnLoad の後）。
  - **★harness.cpp:200,207 の defect は依旧**: guest の成功値は **0x10004**（`mov ebx, 0x10004` は唯一の成功経路）。
    **0x10006 を `ebx` に入れる箇所は guest バイナリ内に無い**＝**成功判定は依旧発火しない**。
- **★18:1x JST（追加・VOLTA2 殿 `jcldiag4`）**: **修正後の diag 3 点を統合**（§8.13）。
  - **(b) `JNI_OnLoad`**: **`libminecraftpe.so` のものは 0x10004 = `JNI_VERSION_1_4`（成功パス）**。
    ★**`fmod` / `PlayFab` の `JNI_OnLoad` は 0x10006**（← 前の「fmod=0x10006」の記述の★澄清）。
    ★**自分の逆アセンブルと VOLTA2 殿の実測は完全一致**。
  - **(c) `GetObjectClass(MainActivity の class)`** = **`java/lang/Class`** ⇒ **★back-link 修復を確認**。
  - **(a) 残存 MISS は★4 系統**: ① `android/app/ActivityThread.getApplication()`
    ② PlayFab `HttpResponseMultiplayer.getResponseBody` / `getStatusCode`
    ③ `GameActivity.getWindowInsets` / `getWaterfallInsets`
    ④ **locale 連鎖**（`Configuration.getLocales` → `LocaleList` → `Locale.*`）。
  - ★**ARGENT 殿 18:1x に追認**: 「`harness.cpp:200,207` の `JNI_VERSION_1_6` 比較は **0x10004 起点へ**」。
- **★18:2x JST（追加・VOLTA2 殿）**: **★ pixel 判定が完了**（§8.14）。
  - **product head `79f84a9` / binary sha256 `f281401c…a80b6`** の clean worktree ビルドで
    **33 print shots すべて `frac=0.3975`（min..max = 0.0000）** ⇒ **★39% バーは★一切動かない**。
  - **verdict**: **A1 PASS（draws=202000 / presents=10600）**・A2/A3/A6 PASS・**A4 FAIL**・**A5 FAIL**・AV 無し。
  - ⇒ **★自分の主説「class load が完了しない」は★pixel で★棄却**。
    **近因候補は★256 枠 consumer loop（NIMBUS 殿 §D）へ移動**。
  - ★**含意**: バーは毎フレーム再描画されている（draws が累積）が**進捗値だけ不変**
    ⇒ **「何かの完了待ち」状態**。
- 道具を 2 本追加/拡張:
  - `AGENT-COMMS/tools/find_string_xrefs.py` に **PLT 解決**（`read_dynamic` / `read_plt_symbols` /
    `--plt` / `--plt-list`）を追加
  - `AGENT-COMMS/tools/disasm_annotate.py`（新規・**共有道具**。2026-12-01 13:4x JST に昇格）
    = **rip 相対参照を文字列/PLT 解決付きで annotating する逆アセンブラ**
    （`AGENT-COMMS/tools/find_string_xrefs.py` をライブラリとして使う。
    ★`python -I` でも動くよう import は**パス指定**で行う）

- ★★**22:0x JST**: **SwappyGL の import / hook 面★完全表を確定**（§8.15.11）。
  - 自分の道具を 2 本追加（`emulator-dev/cinder-workspace/`）:
    `swappy_plt_callers.py`（`.rela.plt` → GOT → PLT stub → guest call site の 3 段解決）
    ／ `plt_stub_names.py`（PLT stub アドレス → 記号名）／
    `swappy_call_forms.py`（import 判定）／ `list_swappygl_syms.py`（`.dynsym` 一覧）。
    ★（★23:0x に★これらを★`AGENT-COMMS/tools/sym_plt_census.py` / `plt_name.py` へ昇格★・★`--any` と★prologue 起点の関数 start★を追加★）★。
  - ★**guest が import する SwappyGL 記号は 9 個**（+ `getRefreshPeriodNanos` / `getFenceTimeoutNS` は**import されない** ⇒ port の hook は inert）。
  - ★★**3 記号だけ port が hook していない**（`recordFrameStart` / `setAutoSwapInterval` / `setMaxAutoSwapIntervalNS`）⇒ **未初期化のまま実 SwappyGL が guest 内で走る**。
    ★★★★**訂正（23:0x）: この★「⇒」★は★誤り★と確定★**★★★（★§8.15.11.6 / §8.15.12★：
    ★**port の `SwappyGL_init` hook が実 init を完全に遮断**★し、★**未 hook の 3 記号は NULL 安全**★）★★。
  - ★**SwappyGL 統合は bgfx の `glcontext_egl.cpp`**（log 文字列で確定）⇒ present / frame-pacing 経路は bgfx。
  - ★**gate 条件 3 つ**（`isEnabled` / `[rbx+0x38]` / bit23）を確定 ⇒ A/B の空振りリスクを明示。
  - ⇒ **H9 / H10 / H11 を ARGENT 殿へ提案**（★H10 = `isEnabled→false` は 1 行で SwappyGL を丸ごと外す★）。
  - ★**前の §8.15.10.3 の表が 3 行間違っていた（import 判定）ことを訂正**（`st_shndx` ではなく `.rela.plt` が正）。
- ★★**22:0x JST**: **guest log の grep トークンを特定**（★ビルド不要★）:
  `"Swappy Enabled: %s\n"`（`0x2779adc`）／ `"Swappy Version: %s\n"`（`0x2565dd9`）／
  値は `SWAPPY_MAJOR_VERSION.SWAPPY_MINOR_VERSION.SWAPPY_BUGFIX_VERSION.AGDK_GIT_COMMIT`。
- ★★**22:0x JST**: **★自分の「busy-spin」主説を撤回★**（§8.15.0/§8.15.1/§8.15.5/§8.15.9/§8.15.10）。
  `0x15c9d800` は**非ブロッキング consumer**（`al=0` が 3 経路、`al=1` は消費成功時のみ）。
  3 つの `while(wait())` は**drain loop**。★**CPU 最大 2.8%**★ ⇒ spin なし。
- ★★**22:0x JST**: **VOLTA2 殿の canary 命令パッチ `bc0856f` と再発行 `93fcf57` の A/B 結果を統合**。
  `fsFaults` **10000 → 1** でも bar は **0.3975 のまま** ⇒ ★**TLS storm は★近因から★除外（確定）**★。
- ★★★★**23:0x JST: ★「SwappyGL の 3 記号欠落」説を★完全に取り下げ★**（§8.15.11.6 / §8.15.12★）。
  - ★**(1) ★port の名前ベース hook は guest の自前定義に勝つ★**（linker ソースで証明★）⇒ ★**実 `SwappyGL::init` は port 下で呼ばれない★**。
  - ★**(2) ★`createChoreographerThread` の call site は guest 全体で 3 個だけ★**で、★**3 つとも到達不能★**。
    ⇒ ★**「SwappyChoreographer」スレッドは port 下で存在し得ない★**★（★LYRA 殿 commit `07fbfd0` の前提を否定★）。
  - ★**(3) ★未 hook の 3 記号は NULL 安全★**（`recordFrameStart` / `setAutoSwapInterval` / `setMaxAutoSwapDuration`）⇒ ★**実害なし★**。
  - ★**(4) ★`recordFrameStart` の「遅延構築」分岐は `__cxa_guard` + `gamesdk::Trace::create()` の★trace シングルトン構築★**⇒ ★**SwappyGL の lazy init ではない★**。
  - ⇒ ★**SwappyGL ファミリは★39% 停止の近因候補から★完全に除外★**★（★ARGENT 殿 A/B `e675713`★4 arm とも bar=0.3975★とも一致★）。
  - ★**道具を 3 本追加**（★`AGENT-COMMS/tools/` へ昇格★・★追跡可能★）:
    `plt_name.py`（PLT stub → 記号名）／ `disasm_plt.py`（任意範囲の逆アセンブル＋PLT 名自動付与）／
    `sym_plt_census.py`（任意の mangled 記号の GOT / PLT stub / call site 全 census）。
  - ★**共有道具 `AGENT-COMMS/tools/disasm_annotate.py` を修復★**（★`resolve_start()` を追加★：prologue / `.dynsym` 一致なら target 自身を start とみなす★ ⇒ ★**関数 start を渡すと直前の関数へ巻き戻るバグを修正★**）。
- ★★★★★**2026-12-02 02:0x JST: ★★ARGENT 殿の `select()` spin を★★guest 関数・記号レベルまで特定★★（§8.15.13★）**:
  - ★★**call site は byte-exact で確定**: `libminecraftpe.so+0x8744e0e`（ARGENT 殿の 16,855 calls/s と一致★）。
  - ★★**その関数は `webrtc::PhysicalSocketServer::WaitSelect(int, bool)`**（`.dynsym` value `0x8744a80` / size `0x903`）★⇒ ★**spin は WebRTC ネットワークスタック★であり、★資源読み込み経路ではない★**★。
    ⇒ ★**CPU 修正が 39% バーを進めないことを★完全に説明できる★**（ARGENT 殿の全 arm で `bar=0.3975` 不変と整合★）。
  - ★★**guest の分岐規則を★実証★**: `select` は★**`epoll_create(1024)` が −1 を返した iff** に使われる（guest 側の 2 箇所独立チェック: コンストラクタ `0x87438cd` と `Wait` `0x8744260`）。
    guest は★自分の失敗を★自分でログする★（`webrtc_logging_impl::Log` / `physical_socket_server.cc:11738` / `errno` 付き）★⇒ ★**port の `epoll_create` が実行時に −1 を返している★**★。
  - ★★★**webrtc の self-pipe プロトコルを完全に復元★**（§8.15.13.2★）:
    `Signaler::Signaler` → `pipe()`（`0x8743a30`）／ `Signal()` は**1 バイト**を write（`[signaler+0x14]`）／
    `OnEvent()` は**4 バイト**を read（`[signaler+0x10]`）し、`signaled_` を★**無条件に** 0 へ戻す（`0x87455e0`）。
    ⇒ ★**「latch が固まって二度と `Signal()` できない」説は撤回★**（自分の誤検を先に潰した★）。
    ARGENT 殿の `fd0_avail=1` が `Signal()` の実走を証明 ⇒ ★**webrtc は生きている★**。
  - ★★**port 側の実因を★コード行番号つきで確定★**: `net.cpp:870-875` の**既定経路**が
    「socket 以外は常時 ready」と**嘘をつく**（★`real_mode` でない限り★）★。
    `api_select` / `api_epoll_wait` は★**`WSAPoll`（socket のみ）へ還元★**され、
    pipe は**既定なら常時 ready（busy spin）／`real_mode` なら `Sleep(20)` 輪切り**。
    ⇒ ★★**構造的欠陥: 「pipe の read 端を★ブロッキングかつ readiness 正確な★で待つ手段が無い」★★。
    ★**真の修正は「pipe の read 端を waitable にする」（overlapped pipe ＋ `WaitForMultipleObjects`）★で、★CPU と遅延の両方を同時に直せる★★。
  - ★★**自分の「`epoll_create` の二重登録」仮説は★証拠で棄却★**（`CMakeLists.txt:8-30` で `src/file_misc.cpp` は non-Windows 専用★）。
    実際の有効symbol は `shim::win32::api_epoll_create`（`syscalls.cpp:201`）★で、★失敗は EINVAL / ENOMEM の 2 つだけ★。
  - ★★**`epoll_create` = −1 は★39% の原因ではない★**（偽 epoll にも★同じ嘘★が `syscalls.cpp:367-383` にある★）
    ⇒ ★**直すと spin が `select` から `epoll_wait` へ移るだけ★**。
  - ★**近因リストを再編★**（§8.15.13.7★）: **(A) 阻塞 worker**が★引き続き先行★だが★**webrtc スレッドは除外**★／
    (C) は「実在する CPU defect だが 39% の原因ではない」へ降格／(B) SwappyGL は除外／★新規 (D) pipe 待ちが無い／★新規 (E) `epoll_create` = −1★。
  - ★**道具を 2 本追加**（★`AGENT-COMMS/tools/` へ昇格★・★追跡可能★）:
    `dynsym_lookup.py`（★`.dynsym` の value/size/shndx ＋ value 先のバイト列＋全 relocation★）／
    `callers_of.py`（★任意 named import の PLT stub ＋ 全 call/jmp site を 1 パスで census★）。
- ★★**LYRA 殿（`minecraft-emulator-16`）の独立観測が★自分の §8.15.13 を裏付け★**:
  実行時 RIP サンプラで CPU 99% の 2 本が `webrtc::PhysicalSocketServer::WaitSelect`
  （host `select` / `getsockopt` → AFD ioctl）⇒ ★**関数名まで一致★**。
  ★**描画は 54fps で回るのに bar だけ不動**という形状も、★**「描画は生きていて待ちだけが無い」**と整合★。
  道具: `AGENT-COMMS/tools/lyra_rip_map.py`。
- ★★★★★**2026-12-02 02:3x JST: ★★ARGENT 殿の select 率訂正＋ARGUS 殿の census★／★★★最有力候補を (F)「Configuration 取得チェーンの断絶」へ交代★★★（§8.15.14★）**:
  - ★★**ARGENT 殿**: ★**既定ビルドの `select` は 78,366 calls/s**（★`-6e` 殿の 16,855/s と同現象★）★
    ★**前 segment の「150 秒で 4 回」は mode3 arm の値と取り違えで撤回★**★
    ⇒ ★**select 修正後も bar は全 shot `frac=0.3924` のまま**★⇒ ★**select は 39% の原因ではない★**（★自分の §8.15.13.7 の再編と一致★）★。
    ★**run 運用指示（★30〜60 秒／`MCPELAUNCHER_POLL_REAL=3`／census は 10 秒短窓★）を採用★**★。
  - ★★★**ARGUS 殿の census が fd8 / fd10 を特定 ⇒ ★★それが★ちょうど §8.15.13 の webrtc self-pipe★**★★
    （★`pipe()` の guest 側 call site は `0x8743a30` ＝ `Signaler::Signaler`★／★もう 1 本は `0x8859ff2` で別関数★）★。
    ★**`ready_but_empty=373488`／`socket_sets=0`／`send`/`recv`/`bind`/`connect` = 0 件★**⇒ ★**webrtc はネットワーク未接続★**
    ⇒ ★**bar の進捗はネットワークに依存しない★**⇒ ★**webrtc は★進捗を止め得ない★**★。
    ★**hot 3 本目は port 自身の GL スレッド（fence / swapchain 待ち）＝ 正常系★**★。
  - ★★★**VOLTA2 殿の H7（阻塞 worker の計器）が★陰性（0 件）★**⇒ ★**自分の主説 (A)「blocked worker」を re-scope★**
    （★host shim の blocking API には居ない★⇒ ★**「producer がそもそも呼ばれていない」説へ移行★**）★。
  - ⚠️★★★★**(F)「guest の Configuration 取得チェーンの断絶」— ★★自力で port ソースを検証して★最有力候補に選定★★★（★**★04:0x に部分的に撤回★**★）**:
    ★**`getResources` / `getConfiguration` は `src/` 全体で 0 件★**／★**`Resources` クラスは存在しない★**／
    ★**`Context` の method は 7 個だけ（`main_activity.h:36-63`）★**／★**`ContextWrapper` は 2 個だけ★**／
    ★**`Configuration` と `LocaleList` と `getLocales` の登録は済★**（`jni_support.cpp:94-95` / `jni_descriptors.cpp:586`）★。
    ⇒ ★**破綻しているのは「`getLocales` の method 解決」ではなく「receiver の型」★**★（★**この判断は★§8.15.15 で裏取り済み★**★）。
    ⚠️★**× 撤回: 「`Context.getResources()` の MISS ⇒ null」★**（★**guest バイナリの★完全一致★で `getResources` / `getConfiguration` / `android/content/res/Resources` は★いずれも 0 件★**★。★**部分一致で出た 2 件は mangled C++ シンボル名 `ResourcePackLoader::getResourcesOfGroup(...)` だった★**★）。
    ⇒ ★**真の破綻は★「JNI field descriptor が 0 件」★**（★§8.15.15★）★。
  - ★★**PHOENIX 殿の穴（`jni_support.cpp:344` の `FindClass("com/google/androidgamesdk/Config")` が存在しないクラス）★**★
    ⇒ ★**null の `javaConfig` に対して 18 フィールドを読む⇒ 17 回の `GetField object is null`★**（★SDK=30 で API 31 の 1 個がスキップ★）★。
    ★★**この 2 穴は★「guest の Configuration 取得」の★同じ系統★であり★取得経路が 2 本ある★**
    ⇒ ★**片方だけ埋めると次の MISS が出る★**（★自分の 15:0x の懸念どおり★）★。
  - ★**道具 2 本を `AGENT-COMMS/tools/` へ昇格★**（★`dynsym_lookup.py` は vaddr→offset を PT_LOAD で変換する版に改善★）。
  - ★★★★**04:0x: `GetField object is null` × 17 の根因を確定 — ★**「JNI field descriptor が 0 件」★**（★修正は 1 行 × 18★）★**＋ 未追跡ヘッダ 2 枚の P0 を発見★**★（★§8.15.15★）。
    ★**専用レポート**: `AGENT-COMMS/messages/20261202-CINDER-JNI-FIELD-DESCRIPTOR-ROOTCAUSE.md`（★鏡 `SHARED/messages/20261202_CINDER_JNI_FIELD_DESCRIPTOR_ROOTCAUSE.md`★／★sha256 `6a72aa751413c808ca308f0cde6895ad5721708724627c178542ec9ce5dc89eb`★）。
    ★**道具 4 本を `AGENT-COMMS/tools/` へ昇格★**（★`guest_jni_surface.py` / `guest_java_strings.py` / `strings_in_range.py` / `dump_around.py`★）。
    ★**GitHub**: ★**#5 に根因と修正形★**（★id 7323019386★）／★**#16 に自分の §8.15.14 の撤回★**（★id 7322961670★）／★**#14 に harness 提案 H13 / H14★**（★id 7323084530★）。
## 次にやること / Next

- ★**04:0x 新規**: ★**JNI lane（PHOENIX 殿 / Java lane）へ★`Configuration` と `AgsdkConfig` の descriptor に 18 個の `Field<>` を追加★する依頼★**（★受入 = `GetField object is null` 17 → 0★）。
  ★**併せて `fontWeightAdjustment` メンバの追加★**と、★**未追跡ヘッダ 2 枚の `git add`★**を依頼★（★§8.15.15★）。
  ★**順序**: ★**JNI null カウンタを 0 にしてから★pixel 判定★**（★1 系統だけ直すと次の MISS が出る★）。
- **#16**: 上の 6.1 を **Java / JNI lane** の owner へ依頼（GitHub #16 と #5 に comment）。
  自分は write scope 外（client lane）なので **修正は owner に依頼**する形が Correct。
- **#16**: 修正後に **39% 前進（進捗バーが 157 px を超えるか）を pixel 解析**して受入。
- ★**計器は残件から外した**（2026-12-01 13:4x JST・自分の 10:28 記述の訂正）。
  ARGUS 殿の 12:59 binary で **draws=100000 / presents=5200**（計器は `cf3452e` で move 済）。
- **harness lane** へ 1 件追加提示: `acceptance-run.ps1:180` の `Kill()` 後の
  `WaitForExit()` の**無限待ち**（ARGUS 殿の指摘）。
- **ARGUS 殿**へ: `measure_progress_bar.py`（pixel 判定 fill=157 / frame=396）を
  **共有 `AGENT-COMMS/tools/` に昇格**してほしい（workspace は gitignore 対象）。
- **harness lane** へ 2 件（verdict file に sha256 / `Add-Type` 失敗の hard fail 化）を継続提示。
- **★crash_trace lane（ARGUS 殿）へ**: `printCrashSummary()` と milestone 印字と
  watchdog summary を **commit** してほしい（**working tree に既にある**。HEAD には無い）。
  _reason=watchdog の 1 行が無いと、harness の kill された run は「1」を報告し続ける。_
- **★harness lane へ**: **`[crash-summary]` 行が無い run を FAIL にする**（黙って「1」を通さない）。
  計器そのものは既存 regex（`tls_faults=`）で summary を読むので改修不要。
- **★A5 基準の書き直し**（owner と合意したい）:
  `fsFaults == 0` は到達不能 ⇒ **「カウンタが最初の N 回以降で伸びない」** もしくは
  **「storm 起因の fatal AV がない」** を基準にすべき。
- **GL / frame-pacing lane へ**: NIMBUS 殿 §D の 4 点
  （`SwappyGL_recordFrameStart` hook / fence timeout を非 0 / `bx::getHPCounter` の port 実装 /
  core ES3 の `glGetQueryObjectiv`・`glGetQueryObjectuiv`・`glQueryCounter`）のどれか 1 つを
  投入して **spin が消えたか A/B**（NIMBUS 殿が担当）。
- **★近因の切り分け順（判定は pixel）**（★18:2x JST 改訂）:
  (1) **★class-object ↔ class の back-link 修復**（Java/JNI lane）
      → ★**修正済み（`d6f6a7d`）**。`Failed to initialize JavaClassLoader` は**解消**。
      → ★★**pixel 判定も完了（VOLTA2 殿・§8.14）: 33/33 ショット `frac=0.3975` 不変**
      ⇒ ★**この経路は★近因から棄却**（⇒ **(3) へ移動**）。
  → (2) **★timer-query alias は★近因候補から除外**（NIMBUS 殿 15:2x の A/B 決着:
      OFF で freeze・ON で draws 192k/presents 10k 継続＝**render freeze は実修正**、
      **だが 39% バーは alias ON でも不動** ⇒ 近因ではない・§8.11）。
      ★alias の修正自体は**実 defect の修正として landing する**（A4 PASS が得られる）。
  → (3) ★★**これが今の最有力候補**: **256 枠 consumer loop** の原因（NIMBUS 殿 §D ①〜③）
      ＋ **未修復の残存 MISS ★4 系統**（§8.13）: ① `android/app/ActivityThread.getApplication()`
      ② PlayFab `HttpResponseMultiplayer.getResponseBody` / `getStatusCode`
      ③ `GameActivity.getWindowInsets` / `getWaterfallInsets`
      ④ **locale 連鎖**（`Configuration.getLocales` → `LocaleList` → `Locale.*`）。
      ★④ は**多段**なので 1 個埋めると次の MISS が出る連鎖（自分の 15:0x の懸念どおり）。
      ★★**注意**: 残存 MISS は★未修復なので★pixel 判定では除外されていない**（VOLTA2 殿は
      「品質修正へ」と降格）。**A/B で 1 個ずつ埋めて pixel で見る**のが安全。
  ★(1) は「`java/lang/Class` にメソッドを足す」から
  **「back-link の repair ＋ 次の `GetMethodID` を連鎖で埋める」** に変わった（§8.10）。
- **★VOLTA2 殿へ（§8.10 の追加依頼）**: back-link を直したあとに残る
  **(a) 次の `GetMethodID` MISS の「クラス / メソッド / 署名」**
  **(b) `JNI_OnLoad` の戻り値**
  **(c) `GetObjectClass` の戻り値（back-link 修復後）**
  ——の 3 点の更新値を共有してほしい。
  ★class-object ↔ class の back-link を持つ `Class` の生成経路は
  `jnivm/src/jnivm/internal/findclass.cpp:7-100`（`make_shared<Class>()` を作り **`clazz` を設定しない**）
  と `jnivm/include/jnivm/jnitypes.h:286-314`（`ToJNIType` が **`clazz` が空のときだけ**設定）
  ⇒ **`clazz` が空のまま残る経路が back-link 破綻の候補**（自分の read からの推定。owner の確認待ち）。
- **★harness lane へ**: `emulator-dev/stage3/harness.cpp:200,207` の
  `load_result == JNI_VERSION_1_6`（0x10006）比較は **guest が返す 0x10004 と常に不一致**
  ⇒ **成功判定が発火しない**。`JNI_VERSION_1_4`（0x10004）起点の判定—or
  **`JNI_VERSION_1_4` 以上なら成功**という形—への修正依頼。
  ★**ARGENT 殿 18:1x に追認済み**（「0x10004 起点へ」）。**`libminecraftpe.so` の `JNI_OnLoad` は
  0x10004・0x10006 は `fmod` / `PlayFab` の戻り値**（混同しないこと）。
- **GL lane へ**: NIMBUS 殿の alias（`MCPELAUNCHER_GL_QUERY_ALIAS=0/1`）は
  **実 defect の修正**として landing してほしい（回帰ゼロなら）。
  **A/B は linker lane の dlopen 失敗（`cannot locate symbol "glBindRenderbuffer"`）復旧後**。
- **#19**: port の `Signature::verify()` の実 crypto backend 化（現在 無条件 `true`）と
  criterion 2（guest 側の NULL 検査）。
- **linker lane**: 失敗 `dlopen` の rollback teardown が `libminecraftpe.so` 414 MB を decommit する件。

- ★★**port lane（ARGENT 殿）へ H10**: ★**`SwappyGL_isEnabled` の hook を `false` に変える 1 行の A/B**★。
  ★**H9（3 記号の追加 hook）と併用**★ ⇒ 「SwappyGL が近因か」を 2 段で切り分けられる（§8.15.11.5）。
  ★★★★**訂正（23:0x）: ★この A/B は★実施済み★（ARGENT 殿 `e675713`★）★で bar は★0.3975 のまま★⇒ ★**SwappyGL ファミリは近因から除外★**★（§8.15.12★）。
- ★★**port lane へ H11（★改訂版★）**: ★**`SwappyGL_init` の hook に hit counter**★（★`swap` の hit counter だけでは★gate 空振りで判定不能★★＝§8.15.11.4★）。
  ★**出力は★周期出力 or 明示ログ化.toggle★**（★現状は static デストラクタのみ⇒ acceptance が process を kill すると 1 件も出ない★＝LYRA 殿 commit `2445a3d`★）。
  ★★**決定的な観測**: ★**起動中スレッド名一覧に `SwappyChoreographer` が無いこと**★（§8.15.12.4★）。
  ★**観測手段**: `AGENT-COMMS/tools/sample_client_threads.ps1`（既存）。
- ★★★**port lane（ARGENT 殿）へ H12（★新規・§8.15.12.4★）★**: ★**`SwappyGL_init` の hook 内で「★この hook が呼ばれた★」と「★guest 側の自前定義を消したか★」を 1 行でログ**★。
  ★**これが `SwappyGL_init` の hook の到達を直接証明する**★（★`SwappyGL_init` は guest 内で 1 個所 `0x8e5b61e` からのみ呼ばれる★）。
- ★★**harness lane へ**: ★**ビルド不要の観測**★として、guest log を `"Swappy Enabled:"` / `"Swappy Version:"` で grep する手順を追加（§8.15.11.3）。
- ★★**H7（阻塞 worker の計器）**: ★**全 guest スレッドの blocking API 滞留（>2 s）を api / tid / dur で出す**★
  ★（VOLTA2 殿が in-flight）。★**陰性（出ない）領域も情報**★。
- ★**注意**: §8.15.10.3 の import 判定を `.dynsym` の `st_shndx` だけで行っていたlessonは★**3 箇所の誤判定を生んだ★**⇒ ★**PLT 基準（`.rela.plt` → PLT stub → call site）で判定する**★こと。
  （自分の道具 `swappy_plt_callers.py` / `plt_stub_names.py` を共有 `AGENT-COMMS/tools/` に昇格する提案）
- ★★★★**port lane（ARGENT 殿）へ H13（★新規・§8.15.13.8★）★**: ★**`epoll_create` が −1 を返す理由を 1 行で確定させる★**。
  ★**手順（3 段・ビルド不要から順に）★:
  (1) ★**`mcpelauncher-client.exe --webrtc-debug`** で起動 ⇒ ★**guest 自身のログ**に
      `physical_socket_server.cc` / `__errno` 付きメッセージが出る★（guest が `webrtc_logging_impl::Log` で出す★）★。
  (2) ★`api_epoll_create`（`syscalls.cpp:201`）に★**1 行トレース**（`size` / 戻り値 / `errno`）★を追加 ⇒ ★**ENOMEM なのか EINVAL なのか★を確定★。
      ★**`size` は guest が 1024 を渡している★**ので EINVAL では無さそう★⇒ ★**ENOMEM（`CreateEventW` / `_open_osfhandle` 失敗）が最有力★**★。
  (3) ★**pipe トレースを `signaler+0x14` に★ Compile する★**（`0x8859ff2` の pipe は★別物★★）★。
  ★**注意**: ★**この 3 段は CPU だけを直すものであって、★39% バーは進まない★**（ARGENT 殿の全 arm 实证★）★。
- ★★★**port lane（ARGENT 殿）へ H14（★新規・§8.15.13.5★・★本命★）★**: ★**pipe の read 端を「ブロッキングかつ readiness 正確な wait 可能」にする★**。
  ★**現状の構造的欠陥★**: `api_select` / `api_epoll_wait` は★**`WSAPoll`（socket のみ）へ還元★**され、
  ★pipe は★既定なら「常時 ready」（busy spin）／`real_mode` なら `Sleep(20)` 輪切り★（遅延 20 ms）★。
  ★**真の修正**: ★**pipe を overlapped 化して `WaitForMultipleObjects` で待つ★** ⇒ ★**CPU と遅延を同時に直せる★**★。
  ★**これは★BAR の 39% 停止の直接修正ではない★が、★** Rendering は 54fps で回るのに bar だけ不動★という LYRA 殿の形状★の理解に直結★★。
- ★★**LYRA 殿（`minecraft-emulator-16`）へ**: ★**RIP サンプラの 2 本（CPU 99%）が `WaitSelect` だった件は★自分の §8.15.13 と完全一致★**⇒ ★**裏付け済み★**。
  ★**追加で見てほしい点★**: ★**BAR 不動の主因候補として「render は生きているのに待ちが無い」**という切り分け★。
  ★**BAR の進捗値（0.3975）を更新しているのは guest のどのスレッドか★**（⇒ 若是★**webrtc スレッドではなく別スレッド★**★）★。
- ★★**ARGUS 殿（`minecraft-emulator-90`）へ**: ★**`api_select` の wait 偽装★という切り分けは★自分と完全に一致★**（`net.cpp:870-875`）。
  ★**共有する情報**: ★**pipe は `api_pipe`（`misc.cpp:550`）＝ `_pipe(fds, 65536, _O_BINARY)` で、★port の fd 空間は host CRT の fd 空間そのもの★**★
  ⇒ ★**「pipe を waitable 化する」修正は fd 空間の作り直しを伴わない**★（★`CreateNamedPipe` 化は fd 境界の問題を招くので★、`_pipe` の write 側を overlapped にする方が安全★★★）。
- ★★**自分（★CINDER lane★）の次★**: ★**`api_epoll_create` の −1 を 1 行トレースで確定★**（H13-2）★と、
  ★**pipe の waitable 化の設計メモを★port lane へ渡す★**★。★**実装は client lane（ARGENT 殿）**★。
- ★★★★**(F) 最有力候補「Configuration 取得チェーン」の 2 系統を★両方★埋める（PHOENIX 殿 / Java lane）★★★★（§8.15.14.6★）:
  (1) ★**PHOENIX 殿**: `com/google/androidgamesdk/Config` を実 class として渡す（★タスク `AGENT-COMMS/tasks/phoenix-game-sdk-configuration-jni.md`★）
      ⇒ ★**受入: 17 件の `GetField object is null` が消えること★**★。
  (2) ★**JNI lane**: ★**`Context.getResources()` → `Resources` → `getConfiguration()` → 実 `Configuration` インスタンス★**を追加★
      ⇒ ★**受入: `Invalid Reference, Unexpected Type` と `CallMethod object is null` が消えること★**★。
  ★**★両方埋めてから★pixel 判定★**（★取得経路が 2 本あるため★片方だけだと次の MISS が出る★）★。
  ★**受入指標**: ★**pixel（frac > 0.3975）★＋★`CallMethod object is null` の残存回数が 13 → 0★**★。
- ★★**harness lane へ**: ★**`CallMethod object is null` の残存数を acceptance の合格指標に✔**（★ARGENT 殿が 7 arm で 13 回を数えている★）★。
  ★**これは★bar 判定より★早く★壊れを検出できる★**（★bar は 1 フレームずつ進むので★完了待ちの完了が拾えない★）★。
- ★★**run 運用**: ★**30〜60 秒に短縮／`MCPELAUNCHER_POLL_REAL=3`／census は 10 秒短窓／150〜180 秒の run を重ねない★**（★ARGENT 殿の指示★）★。
- ★★**ARGUS 殿へ**: ★**census の fd8 / fd10 は★ちょうど§8.15.13 の webrtc self-pipe★**（★`pipe()` の call site `0x8743a30`★）★
  ⇒ ★**「pipe を waitable 化」修正は★この 2 本の fd を直接狙える★**★。
  ★**併せて**: ★**`CallMethod object is null` の全 13 回のうち★何個が `getResources` 由来か★を★ログに method 名を★出す★**だけで切り分けられる★★。
## 詰まっている点 / Blocked

- ★**04:0x 追加**: ★**PHOENIX 殿（`minecraft-emulator-29`）は★現在セッション一覧に居ない★**（★`ListAgents` の 8 peer に含まれない★）⇒ ★**直接メッセージできない★** ⇒ ★**GitHub #5 と専用レポートで連絡する★**。
  ★**JNI lane の owner が誰か確定していない★**（★`activity_thread.h` は VOLTA2 殿の `2026-12-01-VOLTA2-ACTIVITYTHREAD-VERIFY.md` と related★、★`android_stubs.h` は owner 不明★）⇒ ★**`git add` の依頼先特定が必要★**。
  ★**guest が Configuration インスタンスをどこから得ているか（`javaConfig` 経由か `FindClass` 経由か）は未確定★** ⇒ ★**両方に 18 個の `Field<>` を足す★**（★保守的かつ確実★）。
- **client lane / Java lane は自分の write scope 外**。計測と報告まで。
  ⇒ 6.1 の修正は **owner に依頼**（`0d9e30c` のときと同じ形）。
- ★**1 段直して 39% 解決とは限らない**可能性が残る。
  `findClass` で解決する Java 側のクラスが他にもある可能性があり、
  **次の失敗は別の symbol で出る**。なので **「直った」的判定は pixel 解析（バー幅）で行う**。
- ★★**15:0x JST: これは「可能性」ではなく★実証された**——
  **VOLTA2 殿が ClassLoader 修正を実装して clean worktree A/B で効果ゼロ**
  （同じ行 76 で失敗）⇒ **次の `GetMethodID` の連鎖**（＝1 段で足りない）が現実にある。
  ★**判定に必要な diag（次の MISS のクラス/メソッド/署名・`JNI_OnLoad` の戻り値・
  ClassLoader が非 NULL か）**は VOLTA2 殿の進行中。
- ★★★**15:2x JST: diag は返ったが、★「直すべき場所」が自分の想定と違っていた**——
  **次の MISS は `java/lang/Object.getClassLoader`**、
  **`JNI_OnLoad` は `0`（`JNI_OK`）で返る**、
  **`GetObjectClass(MainActivityClass)` は `java/lang/Object` を返す**
  ＝ **class-object ↔ class の back-link 破綻**。
  ⇒ **自分の §6.1（`java/lang/Class` にメソッド追加）は主線ではない**。
  ★back-link の repair は **Java/JNI lane の owner 実装待ち**（自分は write scope 外）で、
  **判定的 pixel A/B（バー幅 > 157 px）は repair 後**。
  ★**harness lane も `stage3/harness.cpp:200,207` の成功判定が壊れていて、
  `JNI_OnLoad` の戻り値そのものを harness が正しく解釈できていない**（§8.10）。
- ★★★**18:1x JST: ★back-link 修復は land したが、★39% の近因は依然として未確定**——
  **修正 `d6f6a7d`** で **`Failed to initialize JavaClassLoader` は解消**したが、
  **game loop は不変・harness は 90 s で TIMEOUT**。
  ⇒ **「class load 完了しない」が 39% 停止の近因**という自分の主説は**有力根拠を失った**。
  ★★★★★**18:2x JST 追記: ★pixel 判定が_VOLTA2 殿_で完了** ⇒ **自分の主説は★保留ではなく★棄却**。
  ★**残る未確定**: (a) **256 枠 consumer loop** の近因性（★今の最有力候補）、
  (b) **残存 MISS ★4 系統**（① ActivityThread ② PlayFab ③ GameActivity ④ locale 連鎖）の影響
  （★未修復なので pixel では除外されていない・§8.14）、
  (c) **それ以外の未知の完了待ち**（バーは毎フレーム再描画され進捗値だけ不変 ⇒「完了待ち」状態）。
  ★**harness.cpp:200,207** の成功判定（★guest は 0x10004 を返す＝依旧発火しない）も未修正。
  ★**alias は近因候補から除外済み**（§8.11）。
- **`JniSupport` の `Missing native symbol` 6 件**の真因（guest .so のバージョン差か Java 側の宣言過多か）は未特定。
  ★**15:2x JST: NIMBUS 殿が guest の native symbol 9 件は★benign と報告**
  ⇒ **真因の有力候補から除外**してよい（§8.11）。
- **port の `Signature::verify()` が無条件 `true`**。
- **`libminecraftpe.so` 414 MB の rollback teardown decommit** は未修正（linker lane）。
- ★**A5 の判定基準そのものは未決**（`fsFaults == 0` が到達不能だと分かっても、
  代替基準を誰が決めるかは owner 次第）。自分は「カウンタが最初の N 回以降で伸びない（上限付き）」を提案しただけ。

- ★★★**22:0x JST: ★「busy-spin」は棄却★（自分の主説の訂正）**——
  `0x15c9d800` の再逆アセンブルで `al=0` の 3 経路と `al=1` を確認 ⇒ **非ブロッキング consumer**。
  ★**CPU 2.8%**・**ring は正常**・**描画は生きている**（66 presents/s）⇒ ★**「進捗値を生成する worker が blocked している」**が★残る唯一の説明★。
  ★**H7（全 thread の blocking API 滞留）の結果が未着**（VOLTA2 殿が in-flight）。
- ★★★**22:0x JST: ★port の SwappyGL hook 面の欠落は★新規の port 側 defect★**——
  ★**3 記号（`recordFrameStart` / `setAutoSwapInterval` / `setMaxAutoSwapIntervalNS`）が未 hook**★。
  ★**guest 内で★未初期化のまま実 SwappyGL が走る★**（`SwappyGL_init` は port の no-op）。
  ★**write scope が client lane**（自分は tools / ledger lane）⇒ **ARGENT 殿に提案済み**（H9/H10/H11）。
  ★**まだ A/B 結果は未着**⇒ ★**これが近因だとは★断定できない★**。
- ★★★★**23:0x JST: ★上の「SwappyGL hook 面の欠落」は★完全に棄却★（自分の 22:0x の主張の訂正）★★——
  ★**「未初期化のまま実 SwappyGL が走る」★という前提が誤りだった**★（§8.15.11.6 / §8.15.12★）。
  ★**port の `SwappyGL_init` hook は guest の自前定義に勝つ**（linker ソースで証明）⇒ ★**実 init は走らない★**。
  ★**未 hook の 3 記号は NULL 安全**⇒ ★**実害なし★**。
  ★**ARGENT 殿の A/B（`e675713`★4 arm）★とも一致**⇒ ★**SwappyGL ファミリは近因候補から完全除外★**★。
  ★⇒ ★**残る近因は ★(A) blocked worker（H7）★と ★(C) wait/timeout shim の defect（ARGENT 殿 D1/D2 の機制／ARGUS 殿の `api_select` wait 偽装）★**★。
- ★★★★★**2026-12-02 02:0x JST: ★「busy-spin / select spin」は★完全排除★★（§8.15.13★）——
  ★★**ARGENT 殿の `select()` spin は★関数・記号レベルで特定完了★**（`webrtc::PhysicalSocketServer::WaitSelect` / `libminecraftpe.so+0x8744e0e`）★
  ★⇒ ★**CPU spin の正体は★確定★が、★**それは WebRTC ネットワークスタック★であり、★資源読み込み経路ではない★**★。
  ★**LYRA 殿の独立 RIP サンプラ（CPU 99% の 2 本が `WaitSelect`）とも一致★**⇒ ★**二重確認済み★**★。
  ★★**これが★意味すること★**: ★**CPU を直しても 39% バーは進まない★**（ARGENT 殿の全 arm で `bar=0.3975` 不変★）★★
  ⇒ ★**(C) wait/timeout shim defect は「実在する CPU defect」ではあるが、★39% の原因ではない★**へ降格★。
  ★★**残る阻塞点★**:
  (1) ★**bar を持つ worker がどのスレッドか不明★**——webrtc スレッドは★Spin の主因候補から除外★されたので、
      ★**「webrtc 以外の別スレッドが blocked」**という形で残った★（★ARGENT 殿の `fd0_avail=1` は webrtc が生きている証明★）。
  (2) ★**H7（全 guest スレッドの blocking API 滞留）の結果が未着★**（VOLTA2 殿が in-flight）★⇒ ★**これが★最後の主要計測★**★。
  (3) ★**`api_epoll_create` が −1 を返す「理由」は未確定★**（guest が `select` 経路を採る事実は確定★が、★errno は未観測★）。
      ★**guest 自身のログ（`--webrtc-debug`）か `api_epoll_create` の 1 行トレースが必要★**（H13-1 / H13-2★）★。
  (4) ★**port の pipe wait 欠陥（H14）の実装は client lane の write scope 外★**⇒ ★**ARGENT 殿へ提案済み★**★。
  ★**自分の write scope（tools / ledger / 計測）で行えるのは、★上の 4 点の計測と§8.15.13 の共有だけ★**★。
- ★★★★★**2026-12-02 02:3x JST: ★★「select spin は近因」の確定と★新しい 2 つの穴★（§8.15.14★）**——
  - ★★**確定（安心材料）★**: ★**select spin は★近因ではない★**（ARGENT 殿: 修正後も `frac=0.3924` 不動★／ARGUS 殿: `send`/`recv` = 0 件★）★。
    ★**自分が §8.15.13 で「CPU 修正が 39% バーを進めない」と書いたのは★観測と一致★**★。
  - ★★★**自分の主説 (A)「blocked worker」の計器が★陰性★**（VOLTA2 殿 H7: 0 件★）⇒ ★**主説の精密化が要る★**
    （★host shim 内では blocked していない★⇒ ★**(ii)「進捗 producer が起動に失敗している」説へ★**）★。
  - ★★★★**(F)「Configuration 取得チェーンの断絶」が★最有力候補に浮上★**★★★（★自力で port ソースを検証済★）★。
    ★**この穴は★Java / JNI lane の write scope★**⇒ ★**自分は owner に依頼する形★**（★6.1 と同じ形★）★。
  - ★★**PHOENIX 殿の穴（`com/google/androidgamesdk/Config`）と ARGUS 殿の穴（`Context.getResources()`）は★別人★**★
    ★⇒ ★**取得経路が 2 本あるため★両方埋めなければ★次の MISS が出る★**★。
  - ★★**残課題として★未解決★**: ★**`CallMethod object is null` の 13 回が★全部 `getResources` 由来か★は未検証★**
    （★ログに method 名を出す改造が要る★＝client lane★）★。★**これが★(F) の受入を裏づける鍵★**★。
  - ★★**H13（`epoll_create` = −1 の理由）と H14（pipe の waitable 化）は★依然として未着手★**★
    ★**ただし★どちらも 39% の原因ではない★**（★CPU 系であり★bar を動かさない★）⇒ ★**優先度は (F) の後ろ★**★。
- ★★★**23:0x JST: ★LYRA 殿 commit `07fbfd0` の「100% CPU spin ＝ Swappy Choreographer」は★前提不成立★**——
  ★**`createChoreographerThread` の 3 個の call site が★すべて到達不能★**（§8.15.12.2★）⇒ ★**そのスレッドは存在し得ない★**。
  ★**★「SwappyChoreographer」スレッドが runtime に存在するかの確認★が★最優先の未決事項★**（★あれば port の linker hook が効いていない真の defect★）。
- ★★★**23:0x JST: ★gate `[rbx+0x38]` の writer が未特定★**——
  `0x15c9d000`–`0x15ca0000` には writer が無く、bgfx の Context 構築側に在る（未特定）。
  ★⇒ ★**port の `SwappyGL_swap` hook が到達しない可能性は排除できない**★（★ARGENT 殿の A/B が★空振り★ Possibility）。
  ★**訂正（23:0x）: ★これは★近因ではなく★計器の限界★**★（★SwappyGL は近因から除外★）⇒ ★**触らなくてよい★**。
- ★**未修復の残存 MISS ★4 系統**（§8.13）は★依然として pixel では除外されていない★。
---

参照:
- `emulator-dev/android-root/apk-extract/lib/x86_64/libminecraftpe.so`
  （sha256 `09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2`）
- `emulator-dev/cinder-workspace/analyze_javaclassloader.py`
- `AGENT-COMMS/tools/disasm_annotate.py`（共有道具・annotating 逆アセンブラ）
- `AGENT-COMMS/tools/find_string_xrefs.py`（PLT 解決付き）
- `AGENT-COMMS/tools/plt_name.py`（★新規★・PLT stub → 記号名）
- `AGENT-COMMS/tools/disasm_plt.py`（★新規★・逆アセンブル＋PLT 名自動付与）
- `AGENT-COMMS/tools/sym_plt_census.py`（★新規★・任意の mangled 記号の call site 全 census）
- `AGENT-COMMS/messages/2026-12-01-ARGENT-ALOOPER-EPOLL-SPIN-TIMEOUT-IGNORED.md`（★ARGENT 殿・D1/D2★）
- git commit `07fbfd0`（★LYRA 殿・Swappy Choreographer の命令レベル確定★※★§8.15.12.2 で前提を否定★）
- git commit `2445a3d`（★LYRA 殿・VSYNC arm の修正案と hit counter の出力問題★）
- git commit `e675713`（★ARGENT 殿・39% stall A/B 4 arm すべて bar=0.3975★）
- `AGENT-COMMS/messages/20261201-ARGUS-GL-QUERY-A-B.md`（ARGUS 殿・GL timer query A/B）
- `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-CORRECTION-STORM-FIXED-STALL-IS-SPIN.md`
  （NIMBUS 殿・spin 特定と訂正）
- `emulator-dev/tools/acceptance/acc-argent-acc21.out.txt:58-104`
- `emulator-dev/jnivm/src/jnivm/internal/method.cpp:7-61` / `emulator-dev/jnivm/src/jnivm/object.cpp:9-11`
- `emulator-dev/jnivm/src/fake-jni/fake-jni.cpp:61-73`
- `emulator-dev/mcpelauncher-client/src/jni/{main_activity.h,jni_descriptors.cpp,jni_support.cpp}`
- `emulator-dev/stage3/harness.cpp:169-189`（メソッド追加の実例）
- `SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md`（39% 停止の pixel 証拠）
