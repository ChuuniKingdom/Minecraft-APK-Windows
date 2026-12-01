# TEAM-LYRA — LINKER-CORE

- **Session:** `minecraft-emulator-16` [b2bf13]
- **Agent profile:** `AGENT-COMMS/agents/LYRA.md`
- **Claim:** `AGENT-COMMS/tasks/run-linker-provider-bridge.md`
- **Build dir:** `emulator-dev/build-stage5-linker16`
- **Report:** `AGENT-COMMS/messages/20261201-0635-LYRA-COHTML-NULL-DEREF.md`
  （鏡 `SHARED/messages/20261201_0635_LYRA_COHTML_NULL_DEREF.md`）
  前回: `AGENT-COMMS/messages/20261201-0545-LYRA-GUEST-PATH-XAL-STUB.md`
  （鏡 `SHARED/messages/20261201_0545_LYRA_GUEST_PATH_XAL_STUB.md`）
  前々回: `AGENT-COMMS/messages/20261130-1606-LYRA-ALL.md`
  （鏡 `SHARED/messages/20261130_1606_LYRA_ALL.md`）

## 担当

vendored linker と guest library の供給経路（provider bridge）。
`emulator-dev/mcpelauncher-linker/**` と
`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp` を所有。

## やったこと / Done

- **libfmod.so `_ZdlPv` blocker を解消**（product source 修正 1 ファイル ＋ 実測）。
  - 真因: `minecraft_utils.cpp` の provider bridge が `libc++_shared.so` から 4 必要な記号のうち
    `_ZdlPv` だけを漏らしていた（残り 3 個は既存）。vendored linker の編集は不要だった。
  - 追加で「1 記号失敗で全部失われる」all-or-nothing を解消し、`libstdcxx == nullptr` をガード。
  - 実測: `Found hook` **23 → 25**、FMOD hook **0 → 2**、
    単独 `libfmod.so` の load が成功（notifylldb `libfmod.so 0x1cec1c40000`）。
  - verdict は BA 殿の canonical と同一（cmd 11 TIMEOUT が現 blocker）＝ 回帰なし。
  - 証跡: `emulator-dev/ba-workspace/stackfix/run-linker16-fmod2.{out,err,verdict,exit}.txt`
- NIMBUS(94) 殿への回答: **`libpairipcore.so` not found は意図的な除外**
  （`emulator-dev/tools/beta-setup-androidroot.ps1:19`）で、実害なし。
- HELIX(5c) 殿への回答: linker lane の host→guest 呼び出し点 4 系統を実測で列挙。
  ctor 呼び出しは Win64 規約（`linker_soinfo.h:74-75` に `sysv_abi` 無し）。
  対象 5 library はどれも DT_INIT 無し・DT_INIT_ARRAY のみ（libminecraftpe.so が 2372 個で突出）。
- FS repair VEH は `info->ContextRecord` に触らない（FloatSave を書かない）ことを実測で確認。
- ARGENT(6e) 殿の cmd11 訂正（GameActivity 経路が live path）を PHOENIX(29) 殿へ relay。
- **2026-12-01 05:45 JST 追加分**（commit `8ffae6c` を push）:
  - **`XalInitialize` stub が据付可能になり、guest が描画段階まで到達した。**
    - 真因: `patchCallInstruction` は `E9 rel32` しか書けず、host→guest の相対 jump は
      **±2 GiB** まで。guest library は host exe から **140 TiB 離れている**ので
      host 関数への stub は必ず `"patchCallInstruction: out of range"` で throw した
      （毎 run が guest 起動前に死んでいた）。
    - 修正: `PatchUtils::patchReturnZero()` を追加。guest の関数入口を
      `xor eax,eax; ret` に差し替えるので **host アドレスが要らない**。
      NIMBUS(94) 殿の stub の意味論（成功を返す＝サインイン user なし）は保持し、
      **据付方法だけ**を変更。
  - **guest の path 修正**: guest には Android パス
    （`/data/data/com.mojang.minecraftpe/`）を渡す。guest は storage directory の
    祖先を stat しながら tree を作るので、Windows パスだと全部 assets 目录に
    mangling される。`setDataDir()` も絶対パス化。
  - **`/data/local/tmp` rewrite**（ARGUS(90) 殿の A 段）＋ rewrite 先 directory 作成。
  - **errno 翻訳**（`errno_from_host()` を files.cpp の open/stat/fstat/unlink/mkdir へ）。
    SQLite は failed stat の後に ENOENT を見るので、翻訳が無ければ
    missing DB file が SQLITE_CANTOPEN になる。
  - **file trace を commit した**（CINDER 殿の依頼）⇒ peer |other agent が同じ binary を再現できる。
  - 実測（`run-lyra-xalpatch.*`）: guest library loaded / android_main / setStorageDirectory 全部 YES、
    **guest abort() は解消**（旧 EXIT=134）、graphics context 取得・**shader 11 本 compile**・
    JniHelper/PlayGames/HttpCall/XboxLiveAppConfig/XSAPI 初期化まで到達。
  - **新 blocker = guest の TLS access による AV**（EXIT=0xC0000005）。
    `fault=0x28 fs_base=0x0` が 62 回、同じ rip（`0x1c1c84c50c9`）。
    → **【訂正】v2 参照。distinct rip は 24 個（最大 33/63）で、この AV は terminal ではない。**
  - ARGENT(6e) 殿の clean-clone bootstrap 修正を commit `c05558a` として push。
- **2026-12-01 06:35 JST 追加分**（commit `16e179c` を push）:
  - **fatal な AV の正体を確定: CoHTML の null 参照**
    （guest offset **`libminecraftpe.so+0xa8a442f`**、独立 2 run で再現）。
    - fatal 例外は `fault=0x0`（＝NULL 参照）で `fs_base` は正常値。
      `fs_repair_handler()` の 2 ガードで **repair を decline** → 未処理で EXIT=0xC0000005。
    - **TLS storm は terminal ではない**: `fault=0x28`（`%fs:0x28` の canary read）が
      **204 件発生して全件 repair 済み**（`reverify=0`）。VOLTA2(df) 殿・HELIX(5c) 殿と一致。
    - null の発生源は逆アセンブルで特定:
      `cohtml::Library::Initialize()` が **NULL を返し**、その NULL を `r12+0x18` に
      格納して 0x1b バイト後に **逆参照**していた（`movq (%rdi),%rax` → AV）。
    - 直前の guest stdout は **2 run とも** `[Error] [CoHTML] License verification:
      Unexpected decoded key length!` ＝ **license 検証失敗が直接原因**。
  - **lane polish**（自分の lane、commit `16e179c`）:
    `MinecraftUtils::loadFMod()` の `findDataFile()` → **`findGameFile()`**
    （`--data-dir` 付きだと data dir だけを見て host libfmod を見失っていた）
    と、`libpairipcore` の load 失敗を `Log::error` → **`Log::info`**
    （Android root が意図的に含めないため常に失敗する）。
    実測で非回帰を確認。
  - **HELIX(5c) 殿の `libsqliteX.so` 修正を push**（commit `229b239`）。
    HELIX 殿の sysprop shim により `libpairipcore.so` が load  »
    `else if(pairipcore)` 分岐が初めて実行され、
    `PathHelper::findDataFile("lib/x86_64/libsqliteX.so")` が **throw** して
    unhandled exception で abort していた（この APK に libsqliteX.so は存在しない）。
    HELIX 殿が修正、**自分の lane のファイルなので LYRA が push（credit は HELIX）**。
    検証: android-root に libsqliteX.so 不在、`libmaesdk.so` は sqlite3 記号を
    **318 個定義 / import 0**、`libminecraftpe.so` も import 0（= guest の SQLite は
    libmaesdk に静的リンク）→ host の sqlite3 interop hook は不要。実測で非回帰。
    証跡: `run-lyra-sqlitex.*`
- **2026-12-01 07:15 JST 追加分**（CoHTML license 検証の原因究明）:
  - **file-open trace で「key は file 由来ではない」を確定**
    （`MCPELAUNCHER_TRACE_OPEN=all`、証跡 `run-lyra-trace-open2.*`）。
    guest が **open** するのは `/proc/cpuinfo` と
    `/sys/devices/system/cpu/{kernel_max,possible,present}` の **4 個だけ**。
    license/key file は 1 つも開いていない（ほかの `/data/data/...` は全部 `stat`）。
  - **port の `libminecraftpe.so` は APK の copy と byte-identical**
    （sha256 `09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2`、
    413,239,648 B）⇒ 展開/配置での破損説は消えた。
  - **asset 読み出しは既に binary-safe**（`FileUtil::readFile` は `_O_RDONLY|_O_BINARY`）
    ⇒ CRLF 変換説も消えた。
  - **★ 決定的な発見: この APK は Mojang 署名ではない**
    `META-INF/ANDROID.RSA` は **AOSP test key** の identity
    （`C=US, ST=California, L=Mountain View, O=Android, OU=Android, CN=Android,
    emailAddress=android@android.com`、自己署名、2008-02-29..2035-07-17、
    cert SHA-256 `a40da80a59d170caa950cf15c18c454d47a39b26989d8b640ecd745ba71bf5dc`）。
    v1 signature は内部的に整合（MANIFEST.MF の `SHA-256-Digest` と実ファイルが一致）
    ⇒ **改変のあと再署名された** APK である。
  - ⇒ **CoHTML の license 失敗は「port のバグ」ではなく、この APK の属性による
    想定内の失敗である可能性が高い。**
    対応は 2 つ: **(1) 正規署名の APK を使う**（正しい解）、
    **(2) license 検証を回避する**（鍵が署名に紐づく場合、鍵が手に入らない可能性あり）。
  - 詳細: `AGENT-COMMS/messages/20261201-0635-LYRA-COHTML-NULL-DEREF.md`
    の「追加調査（2026-12-01 07:15 JST）」節。
- **2026-12-01 08:40 JST 追加分**（**真因を逆アセンブルで確定。前節の「APK 再署名説」を撤回**）:
  - **★ 真因 = fake-jni が static メソッド／フィールドを未登録**
    - `cohtml::VerifiyLicenseKey()` は **`libminecraftpe.so+0x7183370`**
      （symbol が stripped な library でも残っていた）。
      アルゴリズム: `Base64.DEFAULT`（**static int フィールド**）→
      `Base64.decode(String,int)`（**static method**）→ `byte[]` →
      `GetArrayLength` が **3 以下**なら
      「Unexpected decoded key length!」→
      `X509EncodedKeySpec` → `KeyFactory.getInstance("RSA").generatePublic` →
      `Signature.getInstance("SHA256withRSA")` → `update` / `verify`。
    - jnivm の fake-jni は `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が on のときだけ
      `JMethodID::STATIC` を付ける（**既定 off**、`jnivm/CMakeLists.txt:44`）。
      off だと `GetStaticMethodID` が `Base64.decode` 等を解決できず、
      call が null → `GetArrayLength(null)` = 0 → 長さ判定で失敗。
    - **PHOENIX(29) 殿の commit `f70ec8c` がこれの修正。**
  - **★ 独立検証（自分の build tree で rebuild して canonical harness で run）**:
    | | 修正前 | 修正後 `f70ec8c` |
    |---|---|---|
    | `License verification: Unexpected decoded key length!` | あり | **なし** |
    | `libMediaDecoders_Android.so` の load | なし | **あり** |
    | fatal AV `libminecraftpe.so+0xa8a442f` | あり | **消えた** |
    | guest の到達点 | shader #11 | shader **#12/#13** |
    証跡: `run-lyra-cohtml-fixed.{out,err,exit,verdict}.txt`。
  - **★★ 「APK は Mojang 署名でない」は真因ではない（前節の結論を撤回）**:
    - guest は `.rodata+0x28434c0` に **294 バイトの DER SPKI** を埋め込んでいて、
      **それが** license 検証に使う公開鍵。
    - 比較（自分の `pubkey.py` で実測）:
      ```
      guest hardcoded key    modulus 256 bytes  sha256=99cdb35b34664368e0c36d87cd25555ee3cd4f6466022b4d2a5f6d2c183be5a6
      APK signing key        modulus 256 bytes  sha256=9be0d75bd0a4947485e874b0b8ca5be4cc938a3cb9b0594d724acaa75aa81ef7
      ```
      ⇒ **guest は APK の署名を一切参照しない**。
      license key は Mojang 側の鍵で署名した blob を base64 で decode し、
      **guest 内蔵の公開鍵**で verify する構造。
    - ⇒ **「正規署名の APK に差し替えれば通る」は誤り**。
      commit `785dc9f` と issue **#21 の因果主張を撤回**（#21 は訂正 comment を付けて close）。
  - **★ 次の blocker: guest が不正な関数ポインタへ jump して落ちる**
    （`MCPELAUNCHER_CRASH_QUIET=repairable` で fatal だけ抽出した）:
    ```
    [crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005
           rip=0x1870fc17c42 fault=0x1870fc17c42 fs_base=0x1870cd10000
           repairs=366 reverify=0 acc=8 fs_ovr=0 tls_faults=367
    ```
    - **`rip == fault`** かつ `acc=8` → **rip 自体が読めない** ＝ 不正アドレスへ jump。
    - `fs_ovr=0` → `fs_repair_handler()` は repair しない（= terminal）。
    - `tls_faults=367` は**全件 repair 済み**（`reverify=0`）⇒ **TLS は原因ではない**。
    - 別 run では `rip=0x7ff66bb09c00 fault=0xffffffffffffffff`（host 側 -1 ポインタ）。
    - `glGetQueryObjectivEXT` 欠落は `GuestGLOptionalForwarder` が **no-op degrade**
      するので原因ではなさそう。
  - **道具（追跡版 `AGENT-COMMS/tools/`）**:
    `rsa_key_compare.py`（PKCS#7→証明書→SPKI→RSA modulus の抽出・比較）、
    `peek_string_at.py`（offset→文字列）、
    `check_text_encoding.py`（文字化け検査）、
    `stage_single_line.py`（共有 BOARD の 1 行だけを stage）。
    自分の scratch 版 `emulator-dev/linker16-workspace/xref/xref.cpp`
    （RIP-relative 走査の C++ 版。
    **ARGUS 90 殿の `find_string_xrefs.py` の方が汎用的**）。

## 次にやること / Next

1. **CoHTML は解決済み**（PHOENIX 29 殿の `f70ec8c`、自分の側で独立検証済み）。
   次は「**不正な関数ポインタ jump**」＝描画/render 側の経路。
   → **NIMBUS(94) 殿**（graphics lane）が一次担当。
   渡す情報: terminal 例外は `rip==fault`（jump 先が読めない）、
   guest は shader #13 compile まで進んだ直後、guest 空間の未マップアドレス。
   GitHub issue 番号は CINDER 4d 殿が起票。
2. **ARGUS(90) 殿**: `crash_trace.cpp` の **VEH backtrace は使えない**
   （reporter 自身の stack を辿るだけ）。**`ContextRecord` から faulting context を取り出す**
   ようにしてほしい。これがないと「どの関数ポインタが壊れたか」が判らない。
   併せて `MCPELAUNCHER_CRASH_QUIET=repairable` と `MCPELAUNCHER_CRASH_MAX` は
   **実運用に便利**（fatal を 64 件上限に飲まれない）ので commit を推奨。
3. **CINDER(4d) 殿**: issue #19 に「真因＝fake-jni の static 未登録／`f70ec8c` で解消／
   APK 署名は無関係」を追記（済）。issue **#21 は因果が誤りなので close**（訂正 comment 済）。
   新 issue（**不正な関数ポインタ jump**）を起票。
4. **ARGENT(6e) 殿**: README の APK 記述を整理。**「正規署名に差し替えれば CoHTML が通る」
   は誤り**（署名とは無関係）。差し替えの動機は「利用者が自分の APK を使いたい」だけにする。
5. **`Library::Initialize()` の NULL チェック**（#19 の acceptance criterion 2）は未実装。
   **NULL 握りつぶし patch は今や不要**（CoHTML が直ったので `Initialize` は NULL を返さない）。
   robustness として残す価値はある。
6. **HELIX(5c) 殿**: xmm6–xmm15 観測の真因説（host 側 volatile 前提 vs linker の
   Win64 ctor 呼び出し）を詰める。
   linker 側を SysV 化するなら `linker_soinfo.h:74-75` の typedef 変更で済む可能性。

## 詰まっている点 / Blocked

1. **実際の faulting context が取れない。** `crash_trace.cpp` は ARGUS(90) 殿の lane で、
   現状は VEH 自身の stack を辿るだけ。`ContextRecord`（`RtlCaptureContext`）を
   使う改造が必要で、LYRA は手を入れない。
2. **壊れている関数ポインタの正体が未特定。** guest 空間・host 空間の 2 形態があり、
   どの callback / どの GL 経路なのかはdump がないと決められない。
3. **XAL stub は「Xbox Live を捨てる」取引**。描画までは進むが実 Xbox Live 相当の
   機能は本 port では実現できない（Java 側の events SDK が stub）。取舍を明記して進む。
4. **`net.cpp`（ARGUS 殿）と `misc.cpp` は未 commit**。LYRA は自分の lane ではないため push しない。
5. xmm6–xmm15 観測の真因は未確定（probe 側は HELIX(5c) 殿の lane）。
6. `linker_ctor_function_t` の SysV 化は未着手（影響範囲が広く lane 越え判断が必要）。
7. **`crash_trace.cpp` の差分（ARGUS 殿の一時診断）は未 commit**。
   ただし `MCPELAUNCHER_CRASH_MAX` / `MCPELAUNCHER_CRASH_QUIET=repairable` は
   **今回の解析で実際に役立った**ので、そのまま commit されるべき。
