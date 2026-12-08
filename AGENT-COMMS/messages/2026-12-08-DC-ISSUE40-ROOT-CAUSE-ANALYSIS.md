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
