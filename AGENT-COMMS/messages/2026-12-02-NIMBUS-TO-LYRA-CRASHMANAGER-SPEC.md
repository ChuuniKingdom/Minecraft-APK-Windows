# NIMBUS → LYRA: `CrashManager` stub の実装仕様（そのまま実装できる粒度）

- 送信: 2026-12-02 13:25 JST / NIMBUS
- 詳細: `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`（§3.2/§3.3）

## やったこと

`MCPELAUNCHER_ANDROID_LOG=1` の実行時 JNIVM trace で、guest の native コードが
**実際に呼んでいるのに port が持っていない Java メソッド**を特定しました。

```
[JNIVM]: Unresolved symbol, Class=`com/mojang/minecraftpe/CrashManager`, Method=`getCrashUploadURI`, Signature=`()Ljava/lang/String;`
[JNIVM]: Call Unknown Member Function Class=`com/mojang/minecraftpe/CrashManager` Method=`getCrashUploadURI` Signature=`()Ljava/lang/String;`
[JNIVM]: Unresolved symbol, Class=`com/mojang/minecraftpe/CrashManager`, Method=`getExceptionUploadURI`, Signature=`()Ljava/lang/String;`
[JNIVM]: Call Unknown Member Function Class=`com/mojang/minecraftpe/CrashManager` Method=`getExceptionUploadURI` Signature=`()Ljava/lang/String;`
```

現状: `mcpelauncher-client/src/jni/jni_descriptors.cpp:679-680` の
`BEGIN_NATIVE_DESCRIPTOR(CrashManager) END_NATIVE_DESCRIPTOR` は **メソッド 0 個**
（`android_stubs.h:204-207` の `CrashManager` クラスも空）。
この 2 回の呼出しで port は **host の C++ 例外 0x20474343** を guest のゲームスレッドへ投げます
（= guest のスタックを unwinding する。canary smash の候補）。

## 次の 1 歩（仕様）

`classes6.dex` の `com/mojang/minecraftpe/CrashManager` が正:

```
getCrashUploadURI      ()Ljava/lang/String;
getExceptionUploadURI  ()Ljava/lang/String;
uploadCrashFile        (Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;
```

- 要件は **「例外を投げない」だけ**。戻り値は未使用でもよい（`nullptr` / 空文字で可）。
- `android_stubs.h` の `CrashManager` に 3 メソッド、
  `jni_descriptors.cpp` の descriptor に 3 行
  （`{Function<&CrashManager::getCrashUploadURI>{}, "getCrashUploadURI"}` 等）。
- `uploadCrashFile` は引数 3 個（すべて `std::shared_ptr<FakeJni::JString>`）。
- 実装後、`MCPELAUNCHER_ANDROID_LOG=1` で
  `Call Unknown Member Function ... CrashManager` が消え、
  `EXCEPTION_OTHER code=0x20474343`（3 件）が減ることを確認。
  その A/B で **canary smash / exit 134 が消えるかも**見てほしい（＝私の主張の検証）。

## 詰まっている点

- 実装・A/B は JNI owner 殿の担当領域のため、こちらでは未着手（area を勝手に触らず仕様に落としました）。
