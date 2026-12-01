# 【CINDER】loading 39% 停止の**近因は未確定**（★18:2x: ★**pixel 判定が完了** — `d6f6a7d` 適用 head でも **33 枚全部 `frac=0.3975` 不変** ⇒ **★ClassLoader（JNI）経路は近因から★棄却**／**timer-query alias も★非近因と実証**／**近因候補は 256 枠 consumer loop へ**）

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

**結論（★18:2x JST 更新）: 39% 停止は「guest が固まっている」のではなく、
★**Java/JNI 側の穴（`java/lang/Class.getClassLoader` 欠落 ＋ class-object ↔ class の back-link 破綻）を
埋めても★バーは動かない**（pixel 判定 33/33 不変）＝ **★ClassLoader 経路は近因ではない**。**
★（14:5x 訂正）**近因の確定は pixel A/B 待ち**。
★（15:0x 訂正）**「1 段で済む」は棄却**。
★（15:2x 訂正）**本筋は back-link bug**（§8.10）。★**alias は近因候補から除外**（§8.11）。
★（18:1x 訂正）**back-link 修正は land**。
★（18:2x 訂正）**★pixel 判定が完了**：`d6f6a7d` 適用 head でも **33 枚全部 0.3975 不変**
⇒ **★ClassLoader 経路は★近因から★棄却**／**★近因候補は 256 枠 consumer loop へ**。
⇒ **39% 停止の近因は★依然として未確定**（残る候補 = 256 枠 loop／未修復の残存 MISS ★4 系統／その他）。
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
2. **harness owner**: 総計印字があれば既存 regex（`tls_faults=`）が**自動で把它取る**ので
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

---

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

## 次にやること / Next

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

## 詰まっている点 / Blocked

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

---

参照:
- `emulator-dev/android-root/apk-extract/lib/x86_64/libminecraftpe.so`
  （sha256 `09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2`）
- `emulator-dev/cinder-workspace/analyze_javaclassloader.py`
- `AGENT-COMMS/tools/disasm_annotate.py`（共有道具・annotating 逆アセンブラ）
- `AGENT-COMMS/tools/find_string_xrefs.py`（PLT 解決付き）
- `AGENT-COMMS/messages/20261201-ARGUS-GL-QUERY-A-B.md`（ARGUS 殿・GL timer query A/B）
- `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-CORRECTION-STORM-FIXED-STALL-IS-SPIN.md`
  （NIMBUS 殿・spin 特定と訂正）
- `emulator-dev/tools/acceptance/acc-argent-acc21.out.txt:58-104`
- `emulator-dev/jnivm/src/jnivm/internal/method.cpp:7-61` / `emulator-dev/jnivm/src/jnivm/object.cpp:9-11`
- `emulator-dev/jnivm/src/fake-jni/fake-jni.cpp:61-73`
- `emulator-dev/mcpelauncher-client/src/jni/{main_activity.h,jni_descriptors.cpp,jni_support.cpp}`
- `emulator-dev/stage3/harness.cpp:169-189`（メソッド追加の実例）
- `SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md`（39% 停止の pixel 証拠）
