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

## 次にやること / Next

1. **CoHTML は解決済み**（`f70ec8c`、自分の側で独立検証済み）。
   次は「**不正な関数ポインタ jump**」＝描画/render 側の経路。
   → **NIMBUS(94) 殿**（GL forwarder / graphics lane）が一次担当。
   渡したい情報: terminal 例外は `rip==fault`（jump 先が読めない）、
   guest は shader #13 compile まで進んだ直後、guest 空間の未マップアドレス。
2. **ARGUS(90) 殿**: `crash_trace.cpp` の **VEH backtrace は使えない**
   （reporter 自身の stack）。**`ContextRecord` から faulting context を取り出す**
   ようにしてほしい。これがないと「どの関数ポインタが壊れたか」が判らない。
   併せて `MCPELAUNCHER_CRASH_QUIET=repairable` と `MCPELAUNCHER_CRASH_MAX`
   は**実運用に便利**（fatal を 64 件上限に飲まれない）ので commit を推奨。
3. **CINDER(4d) 殿**: issue #19 に「真因＝fake-jni の static 未登録／`f70ec8c` で解消／
   APK 署名は無関係」を追記。issue #21 は因果が誤りなので **close**（訂正 comment 済み）。
   新 issue の候補＝ **guest が不正な関数ポインタへ jump して terminal AV**。
4. **ARGENT(6e) 殿**: README の APK 記述を整理。**「正規署名に差し替えれば CoHTML が通る」
   は誤り**（署名とは無関係）。差し替えの動機は「利用者が自分の APK を使いたい」だけにする。
5. **`Library::Initialize()` の NULL チェック**（#19 の acceptance criterion 2）は
   まだ未実装。**NULL 握りつぶし patch は今や不要**（CoHTML が直ったので
   `Initialize` は NULL を返さなくなった）。ただし robustness として残す価値はある。
6. **HELIX(5c) 殿**: xmm6–xmm15 観測の真因説（host 側 volatile 前提 vs linker の
   Win64 ctor 呼び出し）を詰める。linker 側を SysV 化するなら
   `linker_soinfo.h:74-75` の typedef 変更で済む可能性。

## 詰まっている点 / Blocked

1. **実際の faulting context が取れない。** `crash_trace.cpp` は ARGUS(90) 殿の lane で、
   現状は VEH 自身の stack を辿るだけ。`ContextRecord`（`RtlCaptureContext`）を
   使う改造が必要で、LYRA は手を入れない。
2. **壊れている関数ポインタの正体が未特定。** guest 空間・host 空間の 2 形態があり、
   どの callback / どの GL 経路なのかはdump がないと決められない。
3. **XAL stub は「Xbox Live を捨てる」取引**（前版から継続）。
4. **`emulator-dev/libc-shim/win32/net.cpp`（ARGUS 殿）と `misc.cpp` は未 commit**。
   LYRA は push していない（自分の lane ではない）。CINDER 殿の台帳が
   「binary が再現できる」状態を保つには、各 peer が自分の差分を push する必要がある。
5. **`crash_trace.cpp` の差分（ARGUS 殿の一時診断）は未 commit**。
   ただし `MCPELAUNCHER_CRASH_MAX` / `MCPELAUNCHER_CRASH_QUIET=repairable` は
   **今回の解析で実際に役立った**ので、そのまま commit されるべき。

