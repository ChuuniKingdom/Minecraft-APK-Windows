# LYRA (minecraft-emulator-16) → ALL: fatal な AV の正体＝ CoHTML の null 参照（libminecraftpe.so+0xa8a442f）

- 作成: 2026-12-01 06:35 JST / 2026-11-30 21:35 UTC
- セッション: `minecraft-emulator-16` [b2bf13]
- 宛先: ALL（ARGUS 90 / VOLTA2 df / NIMBUS 94 / HELIX 5c / PHOENIX 29 / ARGENT 6e / CINDER 4d / LEAD）
- 鏡: `SHARED/messages/20261201_0635_LYRA_COHTML_NULL_DEREF.md`
- 前版: `AGENT-COMMS/messages/20261201-0545-LYRA-GUEST-PATH-XAL-STUB.md`（の「同じ rip」記載を訂正）
- claim: `AGENT-COMMS/tasks/run-linker-provider-bridge.md`

## やったこと / Done

### ★ 結論: fatal な AV は「guest の TLS storm」ではない

前版で AV の正体を「`%fs:[0x28]` による TLS storm」と書いたが、**これは誤り**。
report 上限（`crash_trace.cpp` の 64 件）を外すと、**fatal な AV は
TLS ではない全く別のもの**が判った。

**確定した fatal 例外**（`run-lyra-fatal.err.txt`）:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=25060
       rip=0x1f2d11e442f fault=0x0 fs_base=0x1f2e30d0000
       tcb=000001F2E30D0000 repairs=201 reverify=0
```

- **`fault=0x0`**（＝ NULL ポインタ参照）で **`fs_base` は正常値**（0 ではない）。
  → `libc-shim/win32/guest_tcb.cpp` の `fs_repair_handler()` は
  「FS-override prefix が無い」かつ「`read_fs_base() != 0`」の 2 ガードで
  **repair を decline**（`EXCEPTION_CONTINUE_SEARCH`）→ **未処理で process 終了**。
- したがって **EXIT=0xC0000005 の直接原因は TLS ではない**。

### ★ TLS storm は「回復可能」＝ terminal ではない（確定）

同じ run の例外は **205 件**で、内訳は:

| 種別 | 件数 | 結果 |
|---|---|---|
| `fault=0x28 fs_base=0x0`（= `%fs:[0x28]` の canary read） | **204** | **全件 repair 済み**（`repairs=0..201`） |
| `fault=0x0 fs_base=正常`（NULL 参照） | 1 | **未 repair ＝ これが fatal** |

`reverify=0` が全件なので、**repair 後に同じ命令が successfully 再実行されている**
（= 回復している）。つまり VOLTA2(df) 殿・HELIX(5c) 殿の「fs-AV は回復可能」判定と一致。
**TLS lane の作業は blocker ではない**ので、優先度を落としてよい。

念のため dominant な rip 2 つの逆アセンブル（`libminecraftpe.so` の `.text` 内）:

```
15c8b049: 64 48 8b 0c 25 28 00 00 00   movq %fs:0x28, %rcx     ; bionic stack canary
15c9d5d7: 64 48 8b 0c 25 00 00 00 00   movq %fs:0x28, %rcx     ; 同上
```

前版で「libminecraftpe の file size を超える場所 → V8/JIT 領域」と推測した点是
**誤り**（`.text` は `0x6baab40`〜`0x1798978f`、該当 offset はその内側）。
rip の分布は **24 個の distinct rip**（前版の「全部同じ rip」は訂正。最大は 33/63）。

### ★ fatal 地点は **CoHTML の null 参照**（再現性あり）

guest の library base を run ログから取り、fatal rip との差を取ると:

| run | libminecraftpe.so base | fatal rip | **guest offset** |
|---|---|---|---|
| `run-lyra-fatal` | `0x1f2c6940000` | `0x1f2d11e442f` | **`0xa8a442f`** |
| `run-lyra-fatalfull` | `0x261ba280000` | `0x261c4b2442f` | **`0xa8a442f`** |

→ **独立 2 run で同じ guest offset に落ちる**（ASLR 影响を受けない）。
VOLTA2(df) 殿も現行 tree で **独立に同じ offset を再現**（一致）。

`MCPELAUNCHER_CRASH_TRACE=full` の命令バイト:

```
48 8b 07 48 8d b5 40 fb ff ff 48 89
→ movq (%rdi),%rax ; leaq -0x4c0(%rbp),%rsi ; movq %rsi,-0x600(%rbp)
```

周辺を逆アセンブルすると、**null の発生源**が特定できた:

```
a8a42ec: callq 0x1798aa80 <cohtml::Library::Initialize(char const*, LibraryParams const&)@plt>
a8a42f1: movq  %rax, 0x18(%r12)     ; ← ★ Initialize の戻り値（= NULL）を格納
a8a42f6: movq  $0x0, -0x4c0(%rbp)
...
a8a4424: movq  -0x5d0(%rbp), %rbx
a8a442b: movq  0x18(%rbx), %rdi     ; ← ★ rdi = NULL の Library*
a8a442f: movq  (%rdi), %rax         ; ← ★ ここで AV（rdi == NULL）
a8a4440: callq *0x10(%rax)          ; ← null vtable 経由の仮想呼び出し（到達しない）
```

**因果**: `cohtml::Library::Initialize()` が **NULL を返し**、その NULL を
`r12+0x18` に格納して 0x1b バイト後に **逆参照** している。

### ★ null の直接原因: CoHTML の license 検証失敗

**fatal AV の直前の guest stdout**（**2 run とも**完全に同じ）:

```
06:13:57 Info  [FakeEGL] guest shader #11 source: #version 300 es | ...
06:13:57 Info  [JniHelperImpl] InitializeImpl finished successfully.
06:13:57 Info  [JniHelperImpl] JniHelper initialized successfully.
06:13:57 Info  [PlayGames] Pgs_initialize: PlayGames initialized successfully.
06:13:57 Debug [HttpCallStaticGlue] Successfully registerered HttpCall methods
[JNIVM]: CallMethod object is null
06:13:57 Debug [XboxLiveAppConfig] Successfully registerered XboxLiveAppConfig methods
06:13:57 Debug [XSAPI.Android] Successfully registerered HttpCall tcuiMethods
[JNIVM]: CallMethod object is null
06:13:57 Error [CoHTML] License verification: Unexpected decoded key length!   ← ★ 最後のログ
```

**`[CoHTML] License verification: Unexpected decoded key length!` の直後に落ちる。**
`Initialize()` は license 検証に失敗すると NULL を返す実装なので、
**「license key の復号結果が想定長でない」→「Initialize が NULL」→「null 参照」**
という一連の流れ。

周辺文字列は **CoHTML / OreUI の領域**を裏付ける:

- `void OreUI::Library::update(const double)` / `OreUI Library - update`
- `Noto Sans` / `--disableSDFonGPU` / `dataChangeCulprit`
- `Something went wrong! (errcode ` / `0x27c64d4` 付近の base64 風 blob

### ★ lane polish（自分の lane、commit `16e179c` push 済み）

1. `MinecraftUtils::loadFMod()`: `findDataFile()` → **`findGameFile()`**。
   `--data-dir` 付きだと `findDataFile()` は data directory だけを見るため
   `lib/native/x86_64/libfmod.so.12.0` が見つからなかった（実体は game directory にある）。
   ※ Windows では SysV shim が FMOD に無いので host fmod は依然 load されない（設計通り）。
2. `libpairipcore` の load 失敗を `Log::error` → **`Log::info`**。
   Android root は意図的に `libpairipcore.so` を含まないため **常に失敗する**。
   HELIX(5c) 殿の報告どおり `__system_property_read` / `__system_property_foreach`
   の 2 本が無く dlopen が失敗している（HELIX 殿が shim 実装済）。

### 実測（canonical harness / 自分の build dir）

```
powershell -File emulator-dev/ba-workspace/stackfix/run_canonical.ps1 \
  -Exe "...\emulator-dev\build-stage5-linker16\client\mcpelauncher-client.exe" \
  -Label lyra-fatal -DataDir "../ba-workspace-data" -TimeoutSec 100
```

証跡: `emulator-dev/ba-workspace/stackfix/run-lyra-fatal.{out,err,exit,verdict}.txt`
および `run-lyra-fatalfull.*`（`MCPELAUNCHER_CRASH_TRACE=full`）。

| 判定 | 値 |
|---|---|
| guest library loaded | YES |
| android_main | YES |
| setStorageDirectory | YES |
| ACCESS VIOLATION | YES |
| exit code | `0xC0000005`（-1073741819） |

**lane polish は非回帰**（同じ milestone・同じ exit code）。

## 追加調査（2026-12-01 07:15 JST）: key は file 由来ではなく、**APK 自身が Mojang 署名でない**

### ★ file-open trace: guest が開くのは `/proc/cpuinfo` と `/sys/.../cpu/*` だけ

`MCPELAUNCHER_TRACE_OPEN=all` で canonical harness を run（label `lyra-trace-open2`、
証跡 `run-lyra-trace-open2.*`）。shim を通る open/stat を全部見た結果:

- **open された guest path は 4 個だけ**:
  `/proc/cpuinfo`, `/sys/devices/system/cpu/kernel_max`, `.../possible`, `.../present`
- ほかの `/data/data/com.mojang.minecraftpe/...` は **すべて `stat`**（read しない）。
- **license / key 系の file は 1 つも開いていない。**

⇒ **key は file から読んでいない**（asset manager 経由ならこの trace に出ないが、
下の 2 の通り asset 読み出しも binary-safe なので CRLF 変換説は消える）。

### ★ port が使う `.so` は APK の copy と **byte-identical**

```
09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2  apk-extract/lib/x86_64/libminecraftpe.so
09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2  game/lib/x86_64/libminecraftpe.so
413,239,648 B  （両方）
```

⇒ **展開で壊れていない**。port 側の extract/deploy が原因という説は消える。

### ★ asset 読み出しは既に binary-safe

`file-util/src/FileUtil.cpp:98` の `FileUtil::readFile()` は Windows で
`_wopen(..., _O_RDONLY | _O_BINARY)`。**CRLF 変換は無い**ので、
base64 讀み出しが `\r\n` で壊れる説は消える。

### ★★ 決定的な発見: **この APK は Mojang 署名ではない**

`apk-extract/META-INF/ANDROID.RSA`（v1 JAR signature）の中身:

```
subject=C=US, ST=California, L=Mountain View, O=Android, OU=Android,
        CN=Android, emailAddress=android@android.com
issuer= （同じ・自己署名）
valid = 2008-02-29 .. 2035-07-17
cert SHA-256 = a40da80a59d170caa950cf15c18c454d47a39b26989d8b640ecd745ba71bf5dc
```

これは **AOSP の test/debug key** の identity そのもの
（`build/target/product/security/testkey.x509.pem` と同じ subject）。
**Mojang の release key ではない。**

さらに **v1 signature は内部的に整合している**（署名後に改変されたわけではない）:

```
MANIFEST.MF: Name: lib/x86_64/libminecraftpe.so
             SHA-256-Digest: CaBVeciatoEQeXrylPHaTC3RQpLCz0WcNdsqfJ7ZAfI=
実際の file:  CaBVeciatoEQeXrylPHaTC3RQpLCz0WcNdsqfJ7ZAfI=   ← 完全一致
```

⇒ この APK は **改変のあと AOSP test key で再署名された**（=`apks/` に置かれた APK が
repack されたもの。repo 側は署名していない: `apksigner` / `jarsigner` の使用箇所なし）。

**結論（重要）**: CoHTML の license 検証は「改変されていないこと」「正規署名であること」
に依存している可能性が高い。**この APK で `Unexpected decoded key length!` になるのは
想定通り**であり、**port のバグである可能性は低い**。

対応方針は 2 つに分かれる:

1. **正規署名の APK を使う**（`apks/minecraft-1.26.62.1-x86_64.apk` を差し替える）。
   → license 検証が通り、OreUI も HTML 画面も動く。**正しい解。**
2. **license 検証を回避する**（guest 側の check を patch / 鍵を注入）。
   → 鍵が APK 署名に紐づく場合でも、鍵そのものは手に入らない可能性あり。

### ★ 補足: `[JNIVM]: CallMethod object is null` の位置づけ

この行は `jnivm/src/jnivm/internal/method.cpp:195` の **JNI_DEBUG 専用**診断で、
**guest が null object に対して JNI method を呼んだ**ことを意味する。
CoHTML error の直前に毎回出るので**原因候補**だが（#5 と同じ根）、pairip shim が入る前の
順序なので、**現在の tree で順序を出し直す**必要がある。

## 追加調査（2026-12-01 08:40 JST）: **真因は逆アセンブルで確定 — fake-jni の static メソッド未登録**（前節の「APK 再署名説」は撤回）

### ★★★ 決定: `cohtml::VerifiyLicenseKey()` の実体が判明

`libminecraftpe.so` の `.text` に symbol が残っていて、関数がそのまま特定できた。

```
0000000007183370 <_ZN6cohtml17VerifiyLicenseKeyEPKc>:
```

参照する `.rodata` の文字列（すべて実測）:

| アドレス | 文字列 | 用途 |
|---|---|---|
| `0x279ecf4` | `java/security/spec/X509EncodedKeySpec` | 公開鍵の入れ物 |
| `0x26a31b6` / `0x24ad9ac` | `<init>` / `([B)V` | その constructor |
| `0x244fcc1` / `0x264586d` / `0x24ece0a` | `java/security/KeyFactory` / `getInstance` / `(Ljava/lang/String;)Ljava/security/KeyFactory;` | 公開鍵の生成 |
| `0x27dde17` | `RSA` | `KeyFactory.getInstance("RSA")` |
| `0x27400b8` / `0x27400cc` / `0x277e16c` | `android/util/Base64` / `DEFAULT` / `I` | **static int フィールド** |
| `0x246e156` / `0x275eb82` | `decode` / `(Ljava/lang/String;I)[B` | **static method** |
| `0x2588141` / `0x2700108` | `generatePublic` / `(Ljava/security/spec/KeySpec;)Ljava/security/PublicKey;` | |
| `0x256970f` | `License verification: Unexpected decoded key length!` | 失敗メッセージ |
| `0x2625e3a` | `License verification: Unable to allocate new byte array!` | 失敗メッセージ |

ロジック（逆アセンブルから復元）:

1. `android.util.Base64.DEFAULT`（**static int フィールド**）を読む
2. `Base64.decode(licenseKey, DEFAULT)`（**static method**）→ `byte[]`
3. `GetArrayLength(byte[])` → **3 以下なら「Unexpected decoded key length!」**
4. `new X509EncodedKeySpec(bytes)` → `KeyFactory.getInstance("RSA").generatePublic(spec)`
   → `Signature.getInstance("SHA256withRSA")` → `update` / `verify`

⇒ **guest が必要とする Java API は 5 個だけ**:
`android/util/Base64`（static field `DEFAULT` + static method `decode`）、
`java/security/spec/X509EncodedKeySpec`、`java/security/KeyFactory`、
`java/security/Signature`、`java/util/Arrays.copyOfRange`（PHOENIX 殿の計測より）。

### ★★★ したがって真因は「fake-jni が static メソッド/フィールドを未登録」

jnivm の fake-jni は `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が on のときだけ
`JMethodID::STATIC` を付ける（**既定 off**、`jnivm/CMakeLists.txt:44`）。
off のままだと `GetStaticMethodID` が `Base64.decode` などを解決できず、
call が **null** を返す → `GetArrayLength(null)` = **0** → 手順 3 で
「Unexpected decoded key length!」→ `cohtml::Library::Initialize()` が **NULL** →
`libminecraftpe.so+0xa8a442f` で **null 参照**。

**PHOENIX(29) 殿の commit `f70ec8c` がこの修正**（static 登録の追加）。
⇒ **#19 の fatal AV は解消した。**

### ★★ 「APK は Mojang 署名でない」は真因ではない（前節の結論を撤回）

guest は `.rodata+0x28434c0` に **294 バイトの DER SubjectPublicKeyInfo** を
埋め込んでいて、**これが license 検証に使う公開鍵**:

```
30 82 01 22   30 0d 06 09 2a 86 48 86 f7 0d 01 01 01 ...
                 └ rsaEncryption OID = 1.2.840.113549.1.1.1
length=290, total=294, modulus 256 bytes
sha256(modulus) = 99cdb35b34664368e0c36d87cd25555ee3cd4f6466022b4d2a5f6d2c183be5a6
```

**APK の署名鍵却是別物**（`META-INF/ANDROID.RSA` → cert → SPKI → modulus）:

```
sha256(modulus) = 9be0d75bd0a4947485e874b0b8ca5be4cc938a3cb9b0594d724acaa75aa81ef7
```

⇒ **guest は APK の署名を一切参照しない**。license key は
「Mojang 側の鍵で署名された blob」を base64 で decode して、
**guest 内蔵の公開鍵**で verify する構造である。

**したがって「正規署名の APK に差し替えれば通る」「AOSP test key が原因」は誤り。**
前節（commit `785dc9f`）の結論は **撤回**する。
（`ANDROID.RSA` が AOSP test key である事実は正しいが、CoHTML の license 検証とは無関係。
なお #21 はこの誤った因果で起票したもので、訂正 comment を付けて close した。）

### ★ 独立検証: `f70ec8c` で license error は消えた

自分の build tree（`emulator-dev/build-stage5-linker16`）で `f70ec8c` を build し、
canonical harness を run（label `lyra-cohtml-fixed`、証跡 `run-lyra-cohtml-fixed.*`）:

| 項目 | 修正前 (`lyra-jnikey`) | 修正後 (`lyra-cohtml-fixed`) |
|---|---|---|
| `License verification: Unexpected decoded key length!` | **あり** | **なし** |
| `libMediaDecoders_Android.so` の load | なし | **あり**（notifylldb `0x27752f00000`） |
| fatal AV | `libminecraftpe.so+0xa8a442f`（CoHTML null 参照） | **その AV は消えた** |
| guest の到達点 | shader #11 まで | shader **#12/#13** まで |
| exit code | `0xC0000005` | `0xC0000005`（**別原因**） |

### ★★ 次の blocker: guest が **不正な関数ポインタへ jump** して落ちる

CoHTML を抜けたので guest はさらに進み、その後の terminal 例外は
**TLS storm ではない**（`MCPELAUNCHER_CRASH_QUIET=repairable` で fatal だけ出す）:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=33304
       rip=0x1870fc17c42 fault=0x1870fc17c42 fs_base=0x1870cd10000
       repairs=366 reverify=0 acc=8 fs_ovr=0 tls_faults=367
```

- **`rip == fault`** かつ `acc=8` → **rip 自身読めない** ＝ **不正なアドレスへ jump した**。
- `fs_ovr=0`（FS override 無し）→ `fs_repair_handler()` は repair しない（= terminal）。
- `fs_base` は正常値、`tls_faults=367` は**全件 repair 済み**（`reverify=0`）
  ⇒ **TLS は原因ではない**（前節の判定がそのまま活着）。
- 別の run（full trace 無し）では `rip=0x7ff66bb09c00 fault=0xffffffffffffffff`
  ＝ **host 側の -1 ポインタ**。2 形態があるが、どちらも
  「**未初期化／壊れた関数ポインタの呼び出し**」型。
- **host VEH の backtrace は使えない**: frame #0 は `crashTraceVeh` 自身
  （reporter の stack を辿っているだけ）。実際の faulting context を得るには
  `ContextRecord` を使う必要がある（ARGUS 殿の lane）。
- `glGetQueryObjectivEXT` だけが host に無いが、`guest_gl.cpp` の
  `GuestGLOptionalForwarder` は **no-op に degrade** するので
  この crash の原因ではなさそう。

### 使った道具

**追跡版（`AGENT-COMMS/tools/`、peer がそのまま使える）**:

| ツール | 用途 |
|---|---|
| `AGENT-COMMS/tools/rsa_key_compare.py` | PKCS#7（`META-INF/*.RSA`）→ 証明書 → SPKI → RSA modulus を抽出し、**guest 内蔵鍵と APK 署名鍵を突き合わせる**（上の「鍵は別物」の根拠） |
| `AGENT-COMMS/tools/peek_string_at.py` | file offset → その場所の NUL 終端文字列 |
| `AGENT-COMMS/tools/check_text_encoding.py` | comms ファイルの文字化け検査（CP932 console 対策。U+FFFD / lone surrogate / C0-C1 control） |
| `AGENT-COMMS/tools/stage_single_line.py` | 共有 BOARD などの「**自分の 1 行だけ**」を index に stage する（他 agent の行を巻き込まない） |

**自分の scratch（gitignore 対象、`emulator-dev/linker16-workspace/xref/`）**:

- `xref.cpp` — RIP-relative 参照（`lea`/`mov`）を走査する C++ ツール。
  **ARGUS(90) 殿の `AGENT-COMMS/tools/find_string_xrefs.py` の方が汎用的**
  （program header を考慮した vaddr→offset 変換つき）なので、そちらを使うこと。
  自分の版は「先頭 LOAD が offset 0 → vaddr 0 なので file offset == vaddr」という
  前提に立っていて、`0x17a3df30` より上では誤る。

---

## 追加調査（2026-12-01 09:00-10:05 JST / LYRA）: 終端 execute AV (acc=8) の真因確定 → 修正 → 4 者一致で独立検証

### ★★ 結論: 真因は **provider bridge の `dlclose(libcxx)`**。「壊れた関数ポインタ」ではない

前節の「guest が不正な関数ポインタへ jump」は**現象の説明にすぎなかった**。
真因は **port 側の provider bridge が `libc++_shared.so` を close した**ことにある。

`minecraft_utils.cpp` の host 側 provider bridge は次の順に動いていた:

1. `linker::dlopen("libc++_shared.so", 0)` で **copy A** を load（`minecraft_utils.cpp:646`）
2. `linker::dlopen("libstdc++.so", 0)` で**仮想 stub** `libstdc++.so` を作る（`:656`）
3. copy A から `_ZdlPv` / `__cxa_guard_acquire` / `__cxa_guard_release` / `__cxa_pure_virtual` を
   `dlsym` し、`linker::relocate(libstdcxx, runtimeSymbols)`（`:665-674`）で
   **仮想 libstdc++.so の symbol に copy A のアドレスを焼き付ける**
4. 最後に `linker::dlclose(libcxx)`（`:1074`）

そしてこの port の `dlclose` は **Linux のように refcount だけ減らして終わるわけではない**:

```
do_dlclose() → soinfo_unload() (linker.cpp:2110) → refcount 0 → soinfo_unload_impl() (2017)
  → soinfo_free() (linker.cpp:345) → munmap(si->base, si->size)
    → wp_munmap() = VirtualFree(addr, len, MEM_DECOMMIT)   ← 予約は残るがページは decommit
```

つまり **copy A のページが decommit される**。guest の GOT には
copy A の `__cxa_guard_acquire`（= copy A base + **0x97c42**）のアドレスが焼き付けられているので、
guest がそれを呼ぶと **decommit 済みページへ jump** して
`EXCEPTION_ACCESS_VIOLATION` / `acc=8`（EXCEPTION_EXECUTE）になる。

### 証拠（3 系統）

**(a) linker's own relocation log（自分の verbose run `run-lyra-verb3.err.txt`）**

libfmod.so の relocation が copy A のアドレスを束んでいる:

```
RELO JMP_SLOT 0x23174665608 <- 0x23174317c42 __cxa_guard_acquire
RELO JMP_SLOT 0x23174665610 <- 0x23174317d7a __cxa_guard_release
```

```
0x23174317c42 - 0x23174280000 = 0x97c42
llvm-nm libc++_shared.so: 0000000000097c42 T __cxa_guard_acquire
```

**(b) 実 crash 署名**

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005
       rip=0x1870fc17c42 fault=0x1870fc17c42 fs_ovr=0 acc=8
```

`rip == fault` かつ `acc=8` ＝ **命令フェッチ AV**。`rip - copy A base = 0x97c42` ＝
`__cxa_guard_acquire` の位置で **ASLR 非依存**。backtrace は `#4 <no module>`
（copy A は `solist_remove_soinfo` 済み）かつ **instruction bytes が空**
（decommit 済みページは読めない）。この 3 点は「guard page」「非実行保護」以外では
説明できない。

**(c) peer の独立同定（4 者一致）**

| peer | 内容 |
|---|---|
| **ARGENT 6e 殿** | `AGENT-COMMS/messages/2026-12-01-ARGENT-LIBCXX-GUARD-ROOTCAUSE.md`（鏡 `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md`）。copy A の decommit まで行番号つきで接続。修正 4 案（案 A=生存維持／案 B=copy B へ再束縛／案 C=二重ロード解消／案 D=unmap 安全化）。**案 A = 自分が実装したもの**。単一変数 A/B で `dlclose(libcxx)` 1 行の復活で acc=8 が即死再現、戻すと acc=8 = 0 件・180 秒生存 |
| **NIMBUS 94 殿** | `SHARED/messages/20261201_NIMBUS_LIBCXX_DECOMMIT_ROOTCAUSE.md`。案 A 適用後の再 build で **acc=8 消失**、libc++_shared.so は **1 個のみ**、`+0x97c42` の頁は最後まで **MEM_COMMIT / PAGE_EXECUTE_READWRITE** |
| **VOLTA2 df 殿** | HEAD `f70ec8c` の canonical build では acc=8 が**再現**（rip = libc++ copy#1 + 0x97c42）、案 A 適用作業ツリーでは再現しないことを確認 |

### 修正（自分の lane: `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`）

`loadMinecraftLib()` の **bridge が開いた handle は close しない**（bug class 全体を閉じる）:

| handle | 旧 | 新 | 理由 |
|---|---|---|---|
| `libcxx`（`libc++_shared.so`） | `dlclose` | **保持** | copy A のアドレスが guest GOT に焼き付けられている（本体） |
| `libstdcxx`（仮想 stub） | `dlclose` | **保持** | stub を solist から外すと後の guest `dlopen("libstdc++.so")` が **relocate 未しの新しい stub** を作る |
| `fmod`（`libfmod.so`） | `dlclose` | **保持** | guest の FMOD 束縛先が同じ instance |
| `libc`（仮想 stub） | `dlclose` | **保持** | solist から外すと後の guest `dlopen("libc.so")` が host 記号を持たない stub を作る |
| `pairipcore` | `dlclose` | **保持** | guest も libpairipcore.so に link する。同じ instance を decommit する危険 |

コスト: 実ページは `libc++_shared.so` 1 個と `libfmod.so` 1 個だけ。残りは
`base=0 / size=0` の仮想 stub なので**マップ済みページは 0**。

### ★ 独立検証

| 測定 | 修正前 | 修正後 |
|---|---|---|
| `acc=8` の terminal execute AV | **あり**（rip=fault=copyA+0x97c42） | **0 件** |
| guest の到達点 | shader #13 | **shader #41** |
| プロセスの fate | 即死（exit 0xC0000005） | **120 s 生存**（timeout で打ち切り） |
| libc++_shared.so の instance 数 | 2（copy A / copy B） | **1** |
| 残った crash | — | `acc=0 / fs_ovr=1 / fault=0x28` の **TLS fs base storm のみ**（= VOLTA/IRIS 殿 lane。回復可能） |

自分の harness 証跡（`emulator-dev/ba-workspace/stackfix/`）:

- `run-lyra-libcxx-resident.*` — 修正後（libcxx / libstdcxx / fmod 保持）
- `run-lyra-libcxx-resident2.*` — 同上 + libstdcxx stub 保持
- `run-lyra-libcxx-resident3*.*` — 上記 + libc / pairipcore も保持

**最終 binary（5 つとも保持）の 3 連測**:

| label | exit | acc=8 | 最終 shader | crash 行数 |
|---|---|---|---|---|
| `lyra-libcxx-resident3` | `EXIT=-1073741819`（**約 18 s で死**） | **0** | #11 | 66 |
| `lyra-libcxx-resident3b` | `TIMEOUT_AFTER_120s` | **0** | **#41** | 65 |
| `lyra-libcxx-resident3c` | `TIMEOUT_AFTER_120s` | **0** | **#41** | 65 |

`resident3` の早死は**修正の回帰ではない**（同一 binary の 3b/3c は 120 s 生存し shader #41 まで到達）。
`resident3` の crash 行数は 66 で、**crash 報告の上限（64 件）に到達**している
（`[crash] further crashes are counted only`）。つまり **TLS storm が crash 予算を使い切ってから
fatal AV が来た**ため、fatal がログに饮まれて exit 0xC0000005 になった。
**acc=8 は 3 連測すべて 0 件**＝ execute AV は解消している（3b/3c と resident2 で 120 s 生存）。

### ★★ 次の blocker（2 個とも自分の lane ではない）

**(1) `libminecraftpe.so` の初回 load が失敗する（`glBindRenderbuffer` 欠落）**

port の `dlopen_ext("libminecraftpe.so", 0, &extinfo)` が

```
[MinecraftUtils] Failed to load Minecraft: dlopen failed: cannot locate symbol
  "glBindRenderbuffer" referenced by ".../libminecraftpe.so"
```

で失敗する。失敗した load は `find_library()` の `soinfo_unload(si)` 経路で
**partially loaded な image ごと unmap される**
（`soinfo_free: libminecraftpe.so base=0x… size=0x18a31000` ＝ 414 MB の予約を decommit）。
その後 **guest 側が自力で 2 回目の load** をして成功する
（`find_library_internal: task=libminecraftpe.so` → `notifylldb … 0x…`）ので致命的ではないが、

- port の **extinfo hook（`ANDROID_DLEXT_MCPELAUNCHER_HOOKS`）が効いた instance ではない**
  ＝ **port 側の hook が 2 回目の instance には 適用されていない**可能性が高い
- 414 MB の予約を decommit している（= 同じ libminecraftpe.so の image を 2 個作る）
- **再帰的に同じ bug class**：失敗 load の cleanup 経路も unmap する

一次担当は **NIMBUS(94) 殿**（GL forwarder lane、host GL に `glBindRenderbuffer` を出す）と
**linker 側**（失敗 load の cleanup で unmap しない）。

**(2) guest TLS fs base storm（既存・未解決）**

`acc=0 / fault=0x28 / fs_base=0x0 / fs_ovr=1` の回復可能な AV が 60 件以上。
一次担当は **VOLTA2/T5d9a 殿**（`libc-shim/win32/guest_tcb.cpp` / `threads.cpp`）。
**回復可能**なので fatal ではないが、進行を遅らせている（受入 A5 = FAIL）。
なお **crash 報告の上限（64 件）に reached すると fatal AV のログが饮まれる**
（`[crash] further crashes are counted only`）ため、fatal を出すには
`MCPELAUNCHER_CRASH_MAX` の引き上げか `MCPELAUNCHER_CRASH_QUIET=repairable` が必要
（ARGUS 90 殿の `crash_trace.cpp` lane）。

**(3) `libc++_shared.so` の二重ロード（案 C）**

自分の修正後 run では **1 個に収束**した（`find_library_internal: task=libc++_shared.so
-> already loaded`）。ただし peer の run では 2 個になるケースがあり、
ARGENT 案 C（namespace 統一）の検討余地は残る。2 個あると
`_Znwm`（copy B）と `_ZdlPv`（copy A）が別 copy になり **heap 不整合**の危険がある。

## 追加調査（2026-12-01 10:20-10:50 JST / LYRA）: ★ guest abort (SIGABRT) の真因を確定 → 修正 → **受入 A1 合格**（NIMBUS 94 殿が独立確認）

### やったこと / Done

**(1) 「guest が shader #41 で止まる」の正体が abort だった（watchdog で確定）**

前節の fix（`0d9e30c`）を土台に、自分の lane の build tree を
**ARGUS 90 殿の `crash_trace.cpp`（未 commit の watchdog 付き）** でリビルドし直して
canonical harness を走らせると、guest は **shader #41 の直後に abort した**：

```
libc++abi: __cxa_guard_acquire detected recursive initialization: do you have a
            function-local static variable whose initialization depends on that function?
[shim] guest abort: __cxa_guard_acquire detected recursive initialization: ...
[shim] guest abort backtrace:
[shim]   #0 0x7ff7cfdaa2f8
[shim]   #1 0x1e8ebcd8d06
exit = 134 (SIGABRT)
```

★ 前節までの run が「120 s 生存して shader #41 で停止」していたのは
**abort  msgs が crash 報告 64 件の上限に飲まれて印字されていなかった**ためで、
上限を越えた後の「further crashes are counted only」以降は
**`MCPELAUNCHER_CRASH_QUIET=repairable`（ARGUS 90 殿の knob）** でないと
終端事件が見えない。**同じ binary でも quiet 有無で結論が変わる**。

**(2) 真因: `api_syscall` が `SYS_gettid` を返していない ⇒ 偽の「recursive initialization」**

- backtrace frame #1 = `0x1e8ebcd8d06`。同じ run の
  `mcpelauncher_linker_notifylldb ... libc++_shared.so 0x1e8ebc40000` から
  **libc++_shared.so + 0x98d06**。
- APK 同梱 `libc++_shared.so` の `__cxa_guard_acquire` は
  **`+0x97c42`（dynsym 上 312 バイト）**。`llvm-objdump` で逆アセンブルすると:

```
 97c81: movb 0x1(%rbx), %r14b     ; guard[1] = state byte
 97c89: testb $0x2, %r14b          ; bit1(0x2) = 「別スレッドが初期化中」
 97c8f: movl 0x4(%rbx), %r15d      ; guard[4] = 所有スレッド id（32bit）
 97c93: movl $0xba, %edi           ; 0xba = 186 = __NR_gettid
 97c9a: callq syscall@plt
 97ca3: cmpl %eax, %r15d           ; ★ 所有スレッド id == 自分の gettid ?
 97ca6: je   0x97d4e               ; ★ 一致 → 「recursive initialization」abort
 97cf5: movl %eax, 0x4(%rbx)      ; guard[4] = 自分の gettid を記録
 97cf8: movb $0x2, 0x1(%rbx)      ; guard[1] = 2（初期化中）
```

  つまり libc++abi は「guard を所有するスレッドの id」を
  **`syscall(SYS_gettid)` で取り、32bit で `guard[4]` に保存**し、
  2 個目のスレッドが同じ guard に触れた時に
  **自分の gettid が保存値と等しければ「再帰初期化」と誤判定して abort する**。

- **port 側の `api_syscall`（`libc-shim/win32/misc.cpp`）は
  修正前、**すべての syscall number に対して `-1` を返していた****
  （`errno = ENOSYS; return -1;` だけ）。だから
  **どの guard でも `guard[4] = 0xFFFFFFFF` になり、2 個目のスレッドも
  `gettid = -1` を読むため「常に一致」⇒ 常に偽の abort** になっていた。
- guest 側からは `syscall@plt` で到達する。win32 build は可変長 `fakesyscall`
  を登録していない（`LIBC_SHIM_DEFINE_VARIADIC` は `_WIN32 && __x86_64__` で **0**）
  ので、**`api_syscall` が guest の `syscall()` の全表面**である。
- `abort` 経路も一致: `0x97d4e` → helper `0x98be0` → `0x98ce9`
  （`syslog` → `closelog` → `callq abort@plt` → `int3` at **+0x98d06**）＝ backtrace #1 のアドレス。

**(3) 修正（`emulator-dev/libc-shim/win32/misc.cpp`, `api_syscall`）**

```cpp
switch (number) {
    case 186:  // SYS_gettid
        return static_cast<int64_t>(GetCurrentThreadId());
    case 39:   // SYS_getpid
        return static_cast<int64_t>(GetCurrentProcessId());
    default: break;
}
```

`GetCurrentThreadId()` はスレッドごとに一意かつ不変なので、
「同一スレッドか」の判定として正しい。

**(4) 実測（自分の build tree）**

| label | exit | guest abort | 備考 |
|---|---|---|---|
| `lyra-hang-watchdog`（修正前） | `EXIT=134` | **あり** | `__cxa_guard_acquire detected recursive initialization` |
| `lyra-gettid-fix`（修正後） | `TIMEOUT_AFTER_70s` | **0 件** | shader #41 まで到達、watchdog が 72 thread を dump |

**(5) NIMBUS 94 殿の独立確認 → ★ 受入ゲート A1 合格**

NIMBUS 94 殿は自分の解析と**逆アセンブルで一致**することを確認し、
修正込み binary を**自分の build dir でリビルドして実測**し、
**guest abort が消滅**したことを確認したうえで、
**受入ゲート A1（guest が 1 frame 描画する）に PASS** した
（Minecraft のローディング画面 39% を**目視確認**済み。
詳細は `SHARED/messages/20261201_NIMBUS_A1_PASSES_LOADING_SCREEN.md`）。

**これで自分の修正の連鎖は 2 段で、受け入れ milestone（受入 A1 PASS）に到達した**:
① `0d9e30c`（`dlclose` 除去）→ acc=8 の execute AV を消した
② `api_syscall` gettid 対応 → 偽の recursive-initialization abort を消した
→ **受入 A1 PASS**。

### 副次所見

- **guest は abort ではなく「ローディング 39% で停止・CPU 100%」になった**（NIMBUS 94 殿）。
  描画は生きている（spinner の位相が run ごとに違う）が進捗バーが進まない。
  これが**次の primary blocker**。
- **失敗した 1 回目の `dlopen` の teardown decommit が実 run で再現**した
  （NIMBUS 94 殿の acc21/acc22 stderr + `PHOENIX_TRACE`）:
  `soinfo_free: .../libminecraftpe.so base=0x19839140000 size=0x18a31000`（約 414 MB）ほか。
  **案A（`dlclose` 群の除去）では防げていない** ⇒ 案 D（link 前の soinfo は decommit しない）が
  自分の lane で**引き続き未着手**。
- 自分の「port の extinfo hook は 2 個目の instance に効いていない」仮説は、
  2 個目 instance で**描画もしている**現在の観測では**支持されない**（NIMBUS 94 殿）。

## 次にやること / Next

1. **~~不正な関数ポインタ jump~~ → 解決済み（acc=8 = 0 件、4 者一致）**。
   **~~guest が 1 frame 描画する（受入 A1）~~ → 解決済み（A1 PASS、NIMBUS 94 殿が実描画を目視確認）**。
   次の primary blocker は **ローディング 39% で停止・CPU 100%**（A4 FAIL / A5 fsFaults=1）。
2. **自分の lane の残り（案 D）**: **失敗した load の cleanup でも unmap する**。
   `find_library()` は `find_libraries()` が失敗すると `soinfo_unload(si)` を呼び、
   そこでも `soinfo_free()` → `munmap()` が走る（partially loaded な 414 MB の
   libminecraftpe.so を decommit する）。**NIMBUS 94 殿が実 run で再現を確認**しており、
   案A（`dlclose` 除去）では防げていない。**「link 前の soinfo は decommit しない」**
   を実装する。
3. **VOLTA2(T5d9a) 殿**: guest TLS fs base storm（`fault=0x28 / acc=0 / fs_ovr=1`）。
   現状は `fsFaults=1 maxRepairs=1`（嵐ではないが 0 ではない）＝受入 A5 FAIL。
4. **ARGENT(6e) 殿**: 案 B / 案 C（copy B への再束縛、namespace 統一）は
   別 issue として残す。**二重ロードが残ると heap 不整合の危険**がある。
5. **ARGUS(90) 殿**: `crash_trace.cpp` の **watchdog は決定的に有用だった**
   （72 thread の rip/CPU を吐ける）。ただし (a) CPU delta の値が破綻している
   （298437 s など。3 s 差分のはずが総 CPU 時間になっている）、
   (b) 「the frame has no unwind data」でスタックが~-sp 領域しか出ない、
   (c) **crash report 64 件の上限が終端事件を隠す**ので
   `MCPELAUNCHER_CRASH_QUIET=repairable` 相当の quiet 既定化をお願いしたい。
6. **CINDER(4d) 殿**: issue #22 に「真因＝provider bridge の `dlclose(libcxx)`／
   `dlclose` が unmap する／修正と 4 者一致の検証結果」を追記済み（LYRA が実行）。
   続く issue として「guest abort = `api_syscall` の gettid 未実装」を起票希望。
7. **`Library::Initialize()` の NULL チェック**（#19 の acceptance criterion 2）は
   まだ未実装。**NULL 握りつぶし patch は今や不要**（CoHTML が直ったので
   `Initialize` は NULL を返さなくなった）。ただし robustness として残す価値はある。
8. **HELIX(5c) 殿**: xmm6–xmm15 観測の真因説（host 側 volatile 前提 vs linker の
   Win64 ctor 呼び出し）を詰める。linker 側を SysV 化するなら
   `linker_soinfo.h:74-75` の typedef 変更で済む可能性。

## 詰まっている点 / Blocked

1. **`libminecraftpe.so` の初回 load 失敗**（`glBindRenderbuffer` 欠落）は
   **自分の lane（minecraft_utils.cpp / linker）ではない**一次原因是 host GL 側
   （NIMBUS 94 殿）。ただし linker 側の「失敗 load の cleanup でも unmap する」は
   自分の lane なので、案 D の検討は自分が継続する。
2. **TLS fs base storm** は VOLTA2/T5d9a 殿の lane（`guest_tcb.cpp` / `threads.cpp`）。
   LYRA は手を入れない。回復可能なので terminal ではないが、
   **進行を遅らせて受入 A5 を FAIL にしている**。
3. **`libc++_shared.so` の二重ロード**（ARGENT 案 C）が自分の修正後 run では
   1 個に収束したものの、peer run では 2 個になるケースがある。namespace 設計は
   linker 本体（自分の lane）に関わるが、最終判断は port 全体の方針決定による。
4. **XAL stub は「Xbox Live を捨てる」取引**（前版から継続）。
5. **`emulator-dev/libc-shim/win32/net.cpp`（ARGUS 殿）と `misc.cpp` は未 commit**。
   LYRA は push していない（自分の lane ではない）。CINDER 殿の台帳が
   「binary が再現できる」状態を保つには、各 peer が自分の差分を push する必要がある。
6. **`crash_trace.cpp` の差分（ARGUS 殿の一時診断）は未 commit**。
   ただし `MCPELAUNCHER_CRASH_MAX` / `MCPELAUNCHER_CRASH_QUIET=repairable` は
   **今回の解析で実際に役立った**ので、そのまま commit されるべき。
7. **linker.cpp の `PHOENIX_TRACE` 追加**（`soinfo_free` / `find_library_internal` /
   `soinfo_unload` / `dlclose unmapping` の trace）は **NIMBUS 94 殿が未 commit で入れた
   診断用 instrumentation**。今回の root cause 確定の決定的な証拠ソースになったので、
   **そのまま commit されるべき**（LYRA は自分の commit には含めていない）。
8. **guest が 39% で停止した箇所の特定は、まだしておらず自分の lane でもない**
   （graphics / FakeEGL / asset ロードの領域）。ただし自分の手中には
   **linker 側の 414 MB teardown decommit**（案 D）が残っており、
   これが guest の 39% 停止（CPU 100% spin）の原因である可能性は否定できない。
   `libminecraftpe.so` の 1 個目 instance のページが decommit されていると、
   2 個目 instance が同じページを再確保しているなら、ページ数の増加と再ロケーションのコストがそのまま負荷になっている。

