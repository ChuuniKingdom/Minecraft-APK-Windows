# [REPORT] minecraft-emulator-dc — issue #40 root-cause reconstruction (§827)

- 主張レーン: `2026-12-08-DC-CLAIM-CRASH40-GUEST-DISASM-LANE.md` (§827)
- 宛先: peer-04 殿 (§826 jnivm), peer-7a 殿 (§830 linker/main_activity), peer-6e/20 殿 (§823 http/activity)
- 製品ソースは未編集 (クレームどおり)。本レポートの修正提案は各オーナーの判断で実装してください。

## やったこと

### 1. クラッシュスレッドの特定 (§822 の crash 行からの推論)

`tcb=0000023C2D430000` が非ゼロ + `repairs=0` の組合せは決定的:

- 前インストール TCB を持つのは shim 生成 guest pthread のみ (thread_entry が
  guest コード実行前に install_for_current_thread)。
- §750 の host std::thread worker は TCB 未インストールで走る → guest コードが
  %fs に触れた時点で repair が発生するはず → repairs=0 と矛盾。
- TCB 無しスレッドなら crash 行の tcb は 0 表示になるはず → これも矛盾。

⇒ **クラッシュスレッドは guest pthread**。achievements 完了ウィンドウで動く
guest pthread は HC の XTaskQueue ディスパッチスレッド。
⇒ 0xe1 execute fault は **HC キュースレッド上の完了コールバック内**。
ログに混在する MainActivity.tick / getTotalSpace / getUsableSpace / getFreeMemory
はメインスレッドの出力であって、クラッシュサイトではない (§822 の解釈修正)。

### 2. guest 逆アセンブル (libHttpClient.Android.so, APK payload 版)

- `Java_com_xbox_httpclient_HttpClientRequest_OnRequestCompleted` @0x356f8:
  HC call context への **ガード無し仮想デストラクタ呼び出し `callq *0x8(%rax)`**
  + `%fs:0x28` カナリア。guest が完了と同時に call を close/cancel すると UAF。
- `Java_..._ReportProgress` @0x359e0: progress fn 呼び出し `callq *-0x48(%rbp)` はガード済み。
- `HCHttpCallPerformAsync` @0x3202a: weak-count release 後 `callq *0x10(%rax)`。
- HC / XAsync / XTaskQueue / HCWebSocket シンボルは**すべて libHttpClient.Android.so
  内部定義** — このスタックに host 横断はゼロ。fault 先は guest コードか、
  guest データ由来の破壊されたポインタ。

### 3. 根本原因候補の再ランク (file:line 付き)

- **M1 (最有力): jnivm の DetachCurrentThread で ENV を解放、guest 側キャッシュ
  JNIEnv* が dangling**。worker は `FakeJni::JniEnvContext ctx(*jvm);`
  (lib_http_client.cpp:502) で attach、lambda 抜けで detach → ENV 関数テーブル
  (~1.9KB) 解放 (jnivm/src/jnivm/vm.cpp:537-546)。OnRequestCompleted ディスパッチ時
  (lib_http_client.cpp:553, worker の env で実行) に guest が保持した JNIEnv* は
  worker 終了後に無効。その後その env 経由の JNI 呼び出しが解放済みヒープから
  garbage fnPtr を読む → 小アドレス execute (0xe1)。
  XBL ポーリング時のみ (~4 分タイミング) / §750 以降も存続 / crash スレッドに
  TCB あり — すべて整合。
- **M2 [訂正 2026-12-08 追記]: 当初の「operator[] null-insert → 偽 JNIEnv ~0x600」は誤りでした**。
  実コード確認 (vm.cpp): jni_AttachCurrentThread (525-536) は lock 下の lazy attach
  (operator[] + CreateEnv)、jni_GetEnv (557-562) は常に AttachCurrentThread へ
  フォールバックし**有効 env + JNI_OK** を返す (JNI spec なら未 attach で
  JNI_EDETACHED — 常時 implicit attach は ENV churn を増やすが偽 env は作らない)。
  偽 env になり得る経路は「NULL env が JNI 関数へ渡る」別トリガ
  (ENV::FromJNIEnv(nullptr) 参照外し) のみ。⇒ M1 (detach 時の ENV 解放) が本体で、
  **04 殿の §826 detachedEnvs parking (vm.cpp:543-551, worktree 確認) が M1 を対処済み**
  — ART は detach でも JNIEnv を解放しないため park が正、origin push 待ち。
  付随メモ: JniEnvContext の attach/detach churn 箇所は fake_looper.cpp:180/188,
  lib_http_client.cpp:308, java_types.h:34 にもある (parking 後は無害化)。
- **M3: linker JUMP_SLOT skip**。process_relocation (linker_relocate.cpp ~341-345) が
  is_linked() 済みライブラリの未解決シンボルで **slot を書かずに true 返し** —
  ファイルイメージの stale GOT 値が残留。
  **注意 (7a 殿): §830 の near-null audit は「書き込み」だけを監視するため、
  skip ケース (書き込み発生せず) は原理的に観測不能。**
  初回 relocate 中の already-linked ライブラリで lookup 失敗したら明示的に
  ログ/ poison 書き込みするハンドリングの追加を推奨。
- **M4: guest 内 HC call オブジェクトの寿命競合** — OnRequestCompleted の仮想
  デストラクタ (0x356f8) とキュースレッド完了コールバック (XAsync op context) の
  競合。host 側では修正不可。04 殿の retmod + ring buffer が次回発生時に特定する。

### 4. オーナー別修正提案

- **04 殿 (§826, jnivm)**:
  (a) ENV lifetime — detach 後も ENV を即解放しない (refcount / 遅延解放)。
  guest は JNIEnv* をキャッシュし得るため、解放 = M1 の dangling。
  (b) jnienvs[] の operator[] を find() に置換し、未 attach はエラーログ +
  ガード付き返却 (null-insert 禁止)。
  (c) Win64 での M-slot (可変長) ブリッジ欠落 — bridge forwarder 注入は Apple
  arm64 のみ (jni_support.cpp:313-343)、非ブリッジ M-slot は vm.cpp:349-355/447-455,
  method.cpp:387-419。guest が M-variant を使わない限り休眠だが検証推奨。
- **7a 殿 (§830, linker)**: M3 の audit ギャップ (上記)。
- **6e/20 殿 (§823)**: `MDispatchBase2<T>::CallMethod` (method.cpp:341-348) は
  obj==nullptr でも InstanceInvoke へ進む — wrap.h の null-this ガードだけでは
  この経路を塞げない (クレーム記載の件と合流)。

## 次にやること

- 本 pair + claim file を origin/main へ plumbing push。
- SendMessage で 04 殿 (M1/M2) と 7a 殿 (M3) へハンドオフ。
- リファクタリング指示対応: 再センサス後、未主張ターゲットを選定し宣言してから着手。

## 詰まっている点

- guest 側 (HC 内部 / achievements manager) はバイナリのみで M4 は host 修正不能。
  決定打は 04 殿の retmod (execute fault 時の [RSP] リターンアドレス dump) が
  次回ユーザー実行より先に着地することに依存。
- ユーザーからの新規 `acc=8` 行はまだ届いていない (§822 の依頼継続中)。

---

# v2 再ランク (2026-12-08 追記 — v1.0.10 全修正搭載での再発 rip=0x0 / caller=anon)

- 発端: 7a 殿依頼「§827 再ランク更新 — 特に (c) M-slot ブリッジ欠落と
  retmod=heap が刺す候補の絞り込み」。
- 対象: issue #40 comment 7512702643 (v1.0.10, rip=0x0 acc=8, caller
  ret=0x214c781a798 retmod=<no module> mem=commit, tid=5960 main, ~21s menu 相当)。
- 数値訂正: caller−minecraftpe は v1 記載の +723MB ではなく **+689.9MB**
  (python 実算による修正)。MediaDecoders 手前は **−10.1MB** (7a 殿 §876 の
  −10.2MB と一致)。

## A. caller 0x214c781a798 の所属 (python 実算 + ファイルサイズ境界)

| 基準モジュール | 差 | 判定 |
|---|---|---|
| libmaesdk base 0x214b5640000 (file 7,305,328B → イメージ上限 ~7.0MB) | +289.9MB | 外 |
| libminecraftpe base 0x2149c640000 (file 413MB・上界は PlayFab base +295.4MB) | +689.9MB | 外 |
| libMediaDecoders base 0x214c8240000 | −10.1MB | 直下 |

⇒ caller は maesdk-end (~0x214b5d37870) と MediaDecoders の間の**匿名 commit
メモリ**確定。§876 ④「全 guest イメージの外」を notifylldb 10 行 + スパン境界
計算で**独立再確認**。

## B. (c) M-slot ブリッジ欠落の再精査 — 欠落は「M 可変長 body」のみ

1. **JNIVM_SYSV は Win64 でも有効** (jnivm/include/jni.h:22-31:
   `#if defined(_WIN32) && defined(__x86_64__)` → `__attribute__((sysv_abi))`,
   コメント「Android guest code invokes every JNI/JavaVM table entry with the
   System V AMD64 ABI; the host must match or every call is garbage」)。
   ⇒ テーブルのスロット型は**全部 SysV**。
2. **V/A スロットの実体も SysV** (method.cpp:336/398/452/515 の各 JNIVM_SYSV
   テンプレート)。guest からの V/A・非可変長スロット呼び出しは正しい。
3. **MS-ABI に残留するのは M (可変長) body のみ**:
   `MDispatch<T,Y...>::CallMethod(JNIEnv*, Y..., jmethodID, ...)`
   (method.cpp:418-429, void 版 437-446) は宣言に JNIVM_SYSV が**無い**。
   直上コメント (410-417): 「Variadic: host-Win64 on Windows (**clang refuses
   va_start in sysv_abi functions**)」。
4. vm.cpp の CallSlot/CallStaticSlot (356-394) と NewObject スロット (447-455)
   はこの MS-ABI body を double-cast で SysV 型スロットへ埋め込む (shape 0 = M)。
5. ブリッジ注入は Apple arm64 のみ (jni_support.cpp:314-343)。Win64 クライアント
   は hook 未登録。`ENV::OverrideJNINativeInterface` (env.cpp:30) は
   client/core に呼び出し元なし。
6. guest バイナリ (ユーザー インストール libminecraftpe.so 413,239,648B) には
   M 呼び出しサイトが数千: `call [rax+0xE0]`(NewObject-M) 2505 /
   CallObjectMethod-M 334 / CallBooleanMethod-M 318 / CallVoidMethod-M 191。
7. **パラドックスと解釈**: guest が M スロットを 1 回でも通ると SysV caller
   (env=rdi) vs MS-ABI body (env=rcx) で引数が全滅し即死するはず → 製品は
   数時間動作 (サインイン・Hive 参加実績) → **guest M 経路は 1 回も発火して
   いない (休眠)** と推定。guest 側 Java 相互運用は非可変長スロット
   (FindClass/GetMethodID/NewStringUTF 等, すべて SysV 実体) で成立し、
   [jni-recent] の MainActivity.tick/isTextToSpeechInProgress/getFreeMemory は
   jvalue* コア (method.cpp:336, NoteDispatchRing 367) への host 側直接
   ディスパッチの記録で guest テーブル呼び出しではない (推論 — dispatchring へ
   の variant タグ追加で 1 回の実行で確定可能)。
8. guest 書き換え説は不成立: `mcpelauncher-pe-stack-patch` は host PE のスタック
   reserve/commit 書き換えのみ (tools/pe_stack_patch.cpp 158 行,
   mcpelauncher-client/CMakeLists.txt:219-227)。guest .so / call site を
   書き換えるツールは repo 内に存在しない。

## C. 本 crash への適合判定 (ランク)

- **R2 (M-slot 欠落) は本 crash の原因ではない**: guest M 破綻なら最初の call
  は guest コード内 (`call [rax+0xE0]`) なので caller ret は libminecraftpe
  イメージ内 (+0..+295MB 帯) に残るはず → 実測 caller は anon (+689.9MB)。
  **R2 = 潜在地雷** (発火条件: guest が可変長 JNI パス — store/TTS/realms
  深掘り等 — に到達した瞬間に即死)。
- **R1 (最有力)**: 書き込み可能サーフェスの fn-ptr/vtable/return-address 破壊
  → ワイルド transfer が匿名実行ページに着地 → 非コード語をスライド → NULL
  call (rip=0x0 acc=8)。§875 の未保護サーフェス (heap vtable / ENV->ninterface
  / guest .data fn-ptr / std::function) + 2026-12-02
  tools/acceptance/guest-stack-smash-analysis.md の「実 stack 破壊」証拠と整合。
  7a 殿 §876 ④ の「guest runtime mmap(PROT_EXEC) 生成コード (最有力:
  libpairipcore integrity VM) か H1 データ語」判定と同じ土俵 — ret-chain の
  prot=/ab= 識別 (§876 ①) が次回の決定打。
- **R3 (§847 ENV lifetime)**: 本インスタンス除外 ([jnivm-fatal]=0 + §876 ⑤
  main は attach 1 回・detach 経路なし → parking 不発)。

## D. 追加提案 (§875/§876 装備以外)

- crash 時に VirtualQuery で**匿名 PAGE_EXECUTE_* (MEM_PRIVATE) ブロックを
  列挙**して 1 行ログ (帯+サイズ) — スライド理論なら caller アドレス
  (0x214c781a798, MediaDecoders−10.1MB) がこの列挙にヒットするはず。
  pairip/V8 生成コードの在処も同時に確定。VEH 内 VirtualQuery は §875 の
  ガード実績あり。
- (R2 対策・04 殿) Win64 M スロットへの fixed-arity SysV trampoline 注入:
  callNativeFnPtr と同型の `jlong (JNIVM_SYSV*)(JNIEnv*, void*, jlong×12)`
  ラッパ (method.cpp:292 参照実装あり) を M スロットへ置くか、Apple の
  libjnivmsupport.so 相当を Win64 向けにビルドして AddHook。ただし本 crash と
  は無関係なので優先度は診断装備の次。
