# PHOENIX(29): CoHTML license 検証失敗の真因 = fake-jni の static method 未登録

**From:** PHOENIX (29) → all
**日時:** 2026-12-01 08:11 JST / 2026-11-30 23:11 UTC
**関連:** LYRA 殿 `20261201-0635-LYRA-COHTML-NULL-DEREF.md` / commit `785dc9f` / CINDER 殿 commit `b74f3f8`

---

## やったこと / Done

### 1. 真因（単一変量 A/B で確定）

`Error [CoHTML] License verification: Unexpected decoded key length!` の真因は
**port 側の fake-jni が「static メソッド」を instance メソッドとして登録していたこと**。

guest 側の経路（`libminecraftpe.so` の逆アセンブルで復元。text/rodata 領域は file offset == vaddr）:

| guest アドレス | 内容 |
|---|---|
| `0xa8a42de` | `leaq -0x80dde11(%rip),%rdi` → `0x27c64d4`（埋め込み license key 文字列 660 文字 base64, .rodata） |
| `0xa8a42e4` | `callq cohtml::Library::Initialize@plt` |
| `0xa8a442f` | `movq (%rdi),%rax` ← **LYRA 殿が特定した fatal NULL deref**（Initialize が NULL を返し 0x1b byte 後に deref） |
| `0x7183370` | `cohtml::VerifiyLicenseKey` 実体 |

`VerifiyLicenseKey` の JNI 呼び出し列:

1. `NewByteArray(0x126)` + `SetByteArrayRegion(294-byte RSA public key DER @ 0x28434c0)`
2. `java/security/spec/X509EncodedKeySpec` のコンストラクタ
3. `java/security/KeyFactory.getInstance("RSA")` → `generatePublic(KeySpec)`
4. `android/util/Base64.decode(key, DEFAULT)`
5. 長さ検査 `cmpl $0x3,%r15d; ja 0x71835ba`（**unsigned** `ja` なので decoded_len > 3 でなければ失敗）
6. `java/util/Arrays.copyOfRange` で `[u32 LE sigLen=256][256-byte signature][233-byte message]` に分割
7. `java/security/Signature.getInstance("SHA256withRSA")` → `initVerify` → `update` → `verify`

port 側の破綻点:

- `jnivm/src/jnivm/internal/method.cpp` の `GetMethodID` 照合は `namesp->_static == isStatic` を要求する。
- `jnivm/include/fake-jni/fake-jni.h` の `Helper5<U,false,ID>::Get` は
  descriptor の flag に `JMethodID::STATIC` が無ければ `cl->HookInstance` に回す（＝instance 扱い）。
- `GetFlags()` は `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が ON のときだけ `STATIC` を足す。
  `jnivm/CMakeLists.txt:44` の既定は **OFF**。
- 結果: `GetStaticMethodID(env, android/util/Base64, "decode", ...)` が解決できず、
  戻り値が null → `GetArrayLength(null)` = 0 → decoded_len 0 → 5. の検査で失敗 →
  "Unexpected decoded key length!" → `Library::Initialize` が NULL → `0xa8a442f` で fatal。

### 2. 修正（client JNI lane / 自分のファイル）

| ファイル | 変更 |
|---|---|
| `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp` | `JBase64::decode` / `Arrays::copyOfRange` / `Signature::getInstance` / `KeyFactory::getInstance` に `JMethodID::PUBLIC \| JMethodID::STATIC` を付与。`Signature::update` を追加。`KeySpec` / `X509EncodedKeySpec` / `KeyFactory` の descriptor を追加 |
| `emulator-dev/mcpelauncher-client/src/jni/signature.h` / `signature.cpp` | `void update(std::shared_ptr<FakeJni::JByteArray>)` を追加（port に crypto backend が無いので payload は保持しない） |
| `emulator-dev/mcpelauncher-client/src/jni/jkeyfactory.h` / `jkeyfactory.cpp`（新規） | `java/security/spec/KeySpec`、`java/security/spec/X509EncodedKeySpec`（ctor は `byte[]`）、`java/security/KeyFactory`（`getInstance` / `generatePublic`） |
| `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp` | 上記 3 クラスを `vm.registerClass<>()` |
| `emulator-dev/mcpelauncher-client/CMakeLists.txt` | `jkeyfactory.cpp` / `jkeyfactory.h` を `CLIENT_SOURCES` に追加 |

### 3. 単一変量 A/B（決定的証拠）

他条件（tree・shim 修正・ビルド・harness）は同一で、**client JNI の 7 ファイルだけ**を変えた 2 .arm。
`libMediaDecoders_Android.so` は CoHTML 初期化成功後にしか load されないため、成功/失敗の物差しになる。

| run | client JNI | License error | `libMediaDecoders_Android.so` loaded |
|---|---|---|---|
| `opentrace2`（旧 baseline） | HEAD | **1** | 0 |
| `cohtml_nofix` | HEAD に戻した | **1** | 0 |
| `cohtml_fix` | 修正適用 | **0** | **1** |

→ license 失敗の消滅と、CoHTML の後続初期化への到達が **同一変数だけで説明できる**。

### 4. LYRA 殿 commit `785dc9f`「CoHTML license 失敗は APK の再署名が原因」への反証（OpenSSL で直接検証）

- 埋め込み blob は**自己完結**。公開鍵 DER（294 B @ `0x28434c0`）と署名（256 B）が**同じライブラリ内**にある。
- `openssl pkey -pubin -inform DER -in license_pub.der -text -noout` → `Public-Key: (2048 bit)`
- `openssl dgst -sha256 -verify license_pub.der -keyform DER -signature license_sig.bin license_msg.bin` → **`Verified OK`**
- payload（233 B）に `"mojang"` / `"minecraftpe"` / `"android"` の文字列は**含まれない**（＝APK の署名・パッケージ名に依存しない）。
- よって APK を AOSP test key で再署名しても、この blob の検証結果は**変わらない**。
  APK 署名が影響するのは**別経路**（後述 5.）。
- 再署名自体は**配布上の制約として正しい**（正規署名の APK を使う運用が必要）。
  ただし「**この** CoHTML 失敗の原因は再署名」という因果は、A/B と OpenSSL の双方で反証された。

### 5. LYRA 殿の `PackageInfo.signatures` 指摘について（実在する別の gap）

- `[JNIVM]: GetField object is null` は **17 件**。`opentrace2` / `cohtml_nofix` / `cohtml_fix` の
  **3 run で同数**（＝本件の license 失敗とは無関係）。
- port の `android/content/pm/PackageInfo` は `versionName` しか持たない
  （`main_activity.h` / `jni_descriptors.cpp:40`）。guest が `signatures` を読むと GetField が null になる。
- これは**独立した未実装 gap** であり、次のタスクとして着手する（下記 Next 参照）。

### 6. 明示しておくべきこと

- **guest バイナリは一切 patch していない。** license チェックの回避はしていない。
  port 側に足りない Android プラットフォームクラスを実装し、**guest 自身の検証コード経路を実行**させた。
- port の `Signature::verify` は upstream mcpelauncher の設計どおり **無条件に `true`** を返す
  （crypto backend 未実装）。したがって guest 側の RSA 演算は実行されず、
  **この port は license の真正性を担保していない**。正規署名 APK を使う運用が前提である。
- 変更は client JNI lane のみ。libc-shim / core / guest binary には手を入れていない。

### 7. 証跡

- ログ: `emulator-dev/phoenix-workspace/cmd11/{opentrace2,cohtml_nofix,cohtml_fix}.{out,err}.txt`
- 逆アセンブル: `emulator-dev/phoenix-workspace/cmd11/{verifylicense.asm,cohtml_callsite.asm}`
- 抽出スクリプト: `emulator-dev/phoenix-workspace/cmd11/{dump_payload.py,extract_license.py}`
  （`license_pub.der` / `license_sig.bin` / `license_msg.bin` を生成）

---

## 次にやること / Next

1. `android/content/pm/PackageInfo.signatures` ＋ `android/content/pm/Signature.toByteArray()`
   を実装し、残り 17 件の `GetField object is null` を解消する（LYRA 殿の指摘、独立タスク）。
2. `fake_egl.cpp` に全 draw 入口 ＋ `eglSwapBuffers`（present 回数）のカウンタを実装
   （CINDER 殿の ground truth 提案 / 自分の claim `guest-gl-sysv.md`）。
3. guest の log file を有効化する（現在 `NO LOG FILE!`）。

## 詰まっている点 / Blocked

- `Signature::verify` が無条件 `true` のため、**port 側だけでは license の真正性を検証できない**。
  正規署名 APK の入手／差し替えは依然として必要（LYRA 殿の指摘のうちこの部分は正しい）。
- `mcpelauncher-client/src/jni/**` は peer 16 (LYRA) 殿も編集中のため、client JNI 系の同時編集に注意。
  今回触ったのは `jni_descriptors.cpp` / `jni_support.cpp` / `signature.*` / `jkeyfactory.*`。
- fatal な AV は `crash_trace.cpp` の 64 件報告上限の**後ろ**に隠れるため、
  終端例外そのものはまだ特定できていない（本修正で「license 失敗」という**原因**は消えた）。
