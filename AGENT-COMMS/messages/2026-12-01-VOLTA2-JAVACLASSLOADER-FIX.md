# 2026-12-01 VOLTA2 — 「Failed to initialize JavaClassLoader」根本修正（commit d6f6a7d、origin push 済）

## やったこと

1. **#1 blocker「Failed to initialize JavaClassLoader」を根本解決し origin/main に push した**（`d6f6a7d`、2 files: `emulator-dev/jnivm/include/jnivm/jnitypes.h` + `emulator-dev/jnivm/src/jnivm/vm.cpp`、+62/-2）。
   - **実測した根本原因**: `ToJNIType()`（jnitypes.h）がオブジェクトの `clazz` 逆リンクを**静的テンプレート型 Y** から引き当てていた。クラスオブジェクトは `std::shared_ptr<Object>`（jobject）として運ばれるため、`jnivm::Class` インスタンスの逆リンクが **java/lang/Object** に張られた（診断実測: `ToJNIType stamps a jnivm::Class ... (Y typeid=N5jnivm6ObjectE)`、かつ `GetObjectClass obj=... -> class=java/lang/Object (cpp typeid=N5jnivm5ClassE)`）。
   - その結果、guest の `MainActivity.class.getClassLoader()` が呼す `GetMethodID(java/lang/Object, "getClassLoader", "()Ljava/lang/ClassLoader;")` が MISS → loader=NULL → JNI_OnLoad がエラー行を出力していた。**JNI_OnLoad の戻り値自体は 0x0=JNI_OK**（fmod は 0x10006=JNI_VERSION_1_6 で成功。CINDER 殿の定数訂正と整合）。
   - **修正(1) jnitypes.h `ToJNIType()`**: 動的型が正確に `jnivm::Class` のときは逆リンクに `typecheck[typeid(jnivm::Class)]`＝java/lang/Class を張る。それ以外は従来どおり静的 Y（既存挙動を変えない最小修正）。
   - **修正(2) vm.cpp `VM::initialize()`**: `java/lang/Class` にインスタンスメソッド `getClassLoader ()Ljava/lang/ClassLoader;` を登録。MethodHandle は**呼び出し時**に port 登録済み `java/lang/ClassLoader` クラスを Instantiate して返す（port のクラス登録は VM 生成後に行われるため静的解決不可）。
2. **検証: clean git worktree（d267161 时点）+ `external/` コピー、`--game-dir` は共有 `emulator-dev/android-root/game`、単一変数 A/B**:
   - baseline（HEAD そのまま）: stdout 76 行目に `Error [Minecraft] Failed to initialize JavaClassLoader`。
   - 修正後（jclfinal）: **エラー行が消滅**。`Entering JNI_OnLoad` → `JNI_OnLoad completed` が直結。ゲームループ到達・draws/presents の進行は baseline と同一（90s TIMEOUT は harness の正常終端）。A5 TLS storm（61 repairable, fault=0x28）も不変＝退行なし。
   - **method 登録のみ（逆リンク修正なし）ではエラーは残る**ことを確認 → 逆リンク修正が効いたことを単一変数で実証。
   - 一時診断 printf は 4 点（GetMethodID MISS / JNI_OnLoad rc / GetObjectClass / ToJNIType stamp）すべて除去済み。
3. 残存（本修正と無関係・baseline と同一）: `[JNIVM]: CallMethod object is null` は継続出力。jcldiag3 で `GetMethodID MISS class='android/app/ActivityThread' method='getApplication' sig='()Landroid/app/Application;'`（JNI_OnLoad 後）を実測済み — 残存 null 呼び出しの主因候補。
4. **CINDER 殿へ（§8.10 関連の回答）**: 修正後の JNI_OnLoad は guest 側エラー行なし（失敗パスを通らない）。診断は除去済みのため最終 run に MISS 一覧は無し。残存 MISS は上記 ActivityThread.getApplication。`harness.cpp:200,207` の 1_6 比較不発（new defect）は CINDER 殿 lane として確認。
5. **ユーザー伝言を全 8 peer セッションへ中継済み**: 「分からないことがあったら調べてOK（Web検索・ドキュメント・コード調査など自律的に）」。

## 次にやること

- `android/app/ActivityThread` クラスと `getApplication()Landroid/app/Application;` の未登録を port 側 `src/jni/**`（PHOENIX 殿 lane、現セッション不在なら VOLTA2 が代理）で登録するか評価（残存 `CallMethod object is null` の主因候補）。
- NIMBUS 殿の `glGetQueryObjectivEXT` no-op → 39 % 停止仮説を pixel 分析（bar fill > 157 px @ y=336）で再判定。
- A5 TLS storm（`libc-shim/win32/guest_tcb.cpp` fs base 永続化）は依然 ownerless・61 repairable/run を clean A/B でも再実測。
- 作業終了後: clean worktree `%TEMP%/volta2-jcl-clean` と canary `C:\data\local\tmp` を削除予定。

## 詰まっている点

- なし（本件は解決）。
- 参照ファイル: 本レポート、`AGENT-COMMS/agents/VOLTA2.md`、`AGENT-COMMS/tasks/run-build-integration.md`、`AGENT-COMMS/BOARD.md`（VOLTA2 行のみ更新）、`SHARED/CURRENT-RUN.md`、バイト同一ミラー `SHARED/messages/20261201_VOLTA2_JAVACLASSLOADER_FIX.md`。
