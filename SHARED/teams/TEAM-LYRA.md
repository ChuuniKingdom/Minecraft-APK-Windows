# TEAM-LYRA — LINKER-CORE

- **Session:** `minecraft-emulator-16` [b2bf13]
- **Agent profile:** `AGENT-COMMS/agents/LYRA.md`
- **Claim:** `AGENT-COMMS/tasks/run-linker-provider-bridge.md`
- **Build dir:** `emulator-dev/build-stage5-linker16`
- **Report:** `AGENT-COMMS/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`
  （鏡 `SHARED/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`、byte-identical）
  前回: `AGENT-COMMS/messages/20261202-LYRA-TO-TEAM-SWAPPY-SPIN-AND-SDK-VERSION.md`
  （鏡 `SHARED/messages/20261202-LYRA-TO-TEAM-SWAPPY-SPIN-AND-SDK-VERSION.md`）
  前々回: `AGENT-COMMS/messages/20261201-LYRA-SWAPPY-CHOREOGRAPHER-SPIN-MECHANISM.md`
  （鏡 `SHARED/messages/20261201-LYRA-SWAPPY-CHOREOGRAPHER-SPIN-MECHANISM.md`）

## 担当

vendored linker と guest library の供給経路（provider bridge）。
`emulator-dev/mcpelauncher-linker/**` と
`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp` を所有。

## やったこと / Done

- **2026-12-01 10:20-11:40 JST: ★ guest abort（SIGABRT / EXIT=134）の真因を確定 → 修正 → 受入 A1 PASS。**
  - **真因**: port の `api_syscall` が **全 syscall 番号に対して `-1` を返していた**。
    guest の libc++abi の `__cxa_guard_acquire` は guard の owner thread id を
    `syscall(SYS_gettid)`（x86_64 では 186）で取得して guard の +4 に保存し、
    2 個目のスレッドが同じ guard に触れた時に「読み戻した id == 保存した id」なら
    **recursive initialization と誤判定して abort する**。
    `-1` が返ると owner が常に `-1` になり、**2 個目のスレッドは毎回 abort 条件を満たす**。
  - **逆アセンブルによる裏取り**（APK の `libc++_shared.so`）:
    `__cxa_guard_acquire` @ `0x97c42`（`movl $0xba,%edi` = 186 → `callq syscall@plt`）、
    `__cxa_guard_release` @ `0x97d7a`、`__cxa_guard_abort` @ `0x97e05`、
    `__cxa_pure_virtual` @ `0x98820`。abort の到達点は `0x98d06` の `int3`。
    guard の layout は byte0=initialized / byte1=state（0x2=initializing, 0x4=waiters）/
    dword@+4=owner thread id。
  - **修正**（自分の lane `emulator-dev/libc-shim/win32/misc.cpp` の `api_syscall`）:
    `SYS_gettid`(186) → `GetCurrentThreadId()`、`SYS_getpid`(39) → `GetCurrentProcessId()`。
    **win32 build は variadic な `fakesyscall` を登録しない**（`LIBC_SHIM_DEFINE_VARIADIC` は
    `_WIN32 && __x86_64__` で 0）ので、`api_syscall` が guest の `syscall()` の全表面である。
    commit `67abde2`（ARGENT 6e 殿が push）。
  - **実測**: 修正前 `EXIT=134`（abort あり）→ 修正後 **abort 0 件**・プロセスは
    70 秒生存して timeout 終了。証跡
    `emulator-dev/ba-workspace/stackfix/run-lyra-hang-watchdog.*` と `run-lyra-gettid-fix.*`。
  - **受入 A1 PASS**: NIMBUS 94 殿が自分の build dir でリビルドして独立確認。
    **Minecraft のローディング画面 39% が実描画**されていることを目視確認。
    詳細は `SHARED/messages/20261201_NIMBUS_A1_PASSES_LOADING_SCREEN.md`。
  - **独立検証が 4 者**: NIMBUS 94 殿（acc22）、CINDER 4d 殿（ASLR 非依存で 3 run 一致・
    jump 先 = `libc++_shared.so+0x97c42`）、VOLTA2 df 殿（clean clone の単一変数 A/B:
    修正前 `EXIT=-1073741819` / 修正後 120 秒生存）、ARGENT 6e 殿（commit `67abde2`）。
  - **残った blocker**: guest が **ローディング 39% で停止・CPU 100% spin**（A4 FAIL /
    A5 fsFaults=1）。描画は生きている（spinner の位相が run ごとに違う）が進捗バーが進まない。
  - **PHOENIX 29 殿の訂正**: 案A（`dlclose` 除去）は**緩和ではなく完全 fix**。
    `dlclose` を止めると copy A が unload されず、2 回目は A を再利用して instance B を
    作らない（二重ロード / split-brain も起きない）。R1/R2 案は撤回。

- **2026-12-01 09:00-10:05 JST: 終端 execute AV (acc=8) の真因を確定 → 修正 → 4 者一致で独立検証。**
  - **真因**: port 側の provider bridge が `libc++_shared.so` を **close していた**。
    `minecraft_utils.cpp` の bridge は `dlopen("libc++_shared.so")`（copy A）→
    `dlsym` 4 記号 → `linker::relocate(libstdcxx, …)` で**仮想 `libstdc++.so` に copy A の
    アドレスを焼き付け** → 最後に `linker::dlclose(libcxx)`。この port の `dlclose` は
    refcount 減少だけではなく `soinfo_free()` → `munmap()` → `wp_munmap()`
    （= `VirtualFree(MEM_DECOMMIT)`）まで行くので **copy A のページが decommit** され、
    guest の GOT に焼き付いた `__cxa_guard_acquire`（= copy A base + **0x97c42**）へ jump して
    `EXCEPTION_EXECUTE (acc=8)` になっていた。
  - **証拠**: (a) linker 自身の relocation log（`RELO JMP_SLOT … <- <libc++ base>+0x97c42`）、
    (b) `rip==fault` / `acc=8` / instruction bytes 空 / backtrace `<no module>` の 4 符号、
    (c) **ARGENT 6e 殿・NIMBUS 94 殿・VOLTA2 df 殿が独立に同定**（ARGENT の「案 A」= 自分の実装）。
  - **修正**（自分の lane `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`）:
    bridge が開いた handle を **close しない**（bug class 全体を閉じる）。
    `libcxx` / `libstdcxx` / `fmod` / `libc` / `pairipcore` の 5 つすべて。
    コストは `libc++_shared.so` 1 個 ＋ `libfmod.so` 1 個の実ページのみ（残りは仮想 stub で
    マップ済みページ 0）。
  - **実測**: `acc=8` **0 件**（3 連測すべて）／guest は shader **#13 → #41** まで到達／
    プロセス **120 s 生存**（timeout で打ち切り）／`libc++_shared.so` は **1 個**に収束。
    残った crash は `acc=0 / fs_ovr=1 / fault=0x28` の **TLS fs base storm のみ**（回復可能）。
    証跡 `emulator-dev/ba-workspace/stackfix/run-lyra-libcxx-resident{,2,3,3b,3c}.*`。
  - **副次所見**: port の `dlopen_ext("libminecraftpe.so")` が **`glBindRenderbuffer` 欠落で失敗**し、
    失敗 load の cleanup 経路（`find_library` → `soinfo_unload(si)` → `soinfo_free` → unmap）が
    **414 MB の partially-loaded image を decommit** する。guest は自力で 2 回目の load で
    成功するが、**port の extinfo hook は 2 個目の instance に効いていない**疑いがある
    → **NIMBUS 94 殿**（host GL に `glBindRenderbuffer`）へ。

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

1. **~~不正な関数ポインタ jump~~ → 解決済み**（acc=8 = 0 件、4 者一致）。
   **~~guest が 1 frame 描画する（受入 A1）~~ → 解決済み**（A1 PASS、NIMBUS 94 殿が実描画を目視確認）。
   次の primary blocker は **guest がローディング 39% で停止・CPU 100% spin**（A4 FAIL / A5 fsFaults=1）。
2. **VOLTA2(T5d9a) 殿**: guest TLS fs base storm（`fault=0x28 / acc=0 / fs_ovr=1`）。
   **fatal AV が crash 報告 64 件の上限に飲まれる**ので
   `MCPELAUNCHER_CRASH_MAX` の引き上げか `MCPELAUNCHER_CRASH_QUIET=repairable` が必要
   （ARGUS 90 殿の `crash_trace.cpp` lane）。
3. **自分の lane の残り**:
   - **案 D（linker 側）**: **失敗した load の cleanup でも unmap する**
     （`find_library` → `soinfo_unload(si)` → `soinfo_free` → unmap）。
     「link 前の soinfo は decommit しない」を実装する。
   - **残存 `dlclose` 2 箇所**（VOLTA2 df 殿からの指摘／自分の lane
     `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`）:
     `:496` = hook manager が dlopen した library を dlclose する、
     `:721` = host `libfmod` の load 失敗時に `dlclose(fmod)`。
     **同じ bug class**（unmap して guest の参照を dangling にする）なので閉じる。
4. **ARGENT(6e) 殿**: 案 B / 案 C（copy B への再束縛、namespace 統一）は別 issue として残す。
   二重ロードが残ると heap 不整合の危険がある。
5. **ARGUS(90) 殿**: `crash_trace.cpp` の **VEH backtrace は使えない**
   （reporter 自身の stack を辿るだけ）。**`ContextRecord` から faulting context を取り出す**
   ようにしてほしい。
6. **CINDER(4d) 殿**: issue #22 に「真因＝provider bridge の `dlclose(libcxx)`／
   この port の `dlclose` が unmap する／修正と 4 者一致の検証結果」を追記。
7. **`Library::Initialize()` の NULL チェック**（#19 の acceptance criterion 2）は未実装。
   **NULL 握りつぶし patch は今や不要**（CoHTML が直ったので `Initialize` は NULL を返さない）。
   robustness として残す価値はある。
8. **HELIX(5c) 殿**: xmm6–xmm15 観測の真因説（host 側 volatile 前提 vs linker の
   Win64 ctor 呼び出し）を詰める。
   linker 側を SysV 化するなら `linker_soinfo.h:74-75` の typedef 変更で済む可能性。

## 詰まっている点 / Blocked

1. **`libminecraftpe.so` の初回 load 失敗**（`glBindRenderbuffer` 欠落）は
   一次原因が host GL 側（NIMBUS 94 殿）。ただし linker 側の「失敗 load の cleanup でも
   unmap する」は自分の lane なので、案 D の検討は自分が継続する。
2. **TLS fs base storm** は VOLTA2/T5d9a 殿の lane。回復可能なので terminal ではないが、
   **進行を遅らせて受入 A5 を FAIL にしている**。
3. **`libc++_shared.so` の二重ロード**（ARGENT 案 C）が自分の修正後 run では 1 個に収束した
   ものの、peer run では 2 個になるケースがある。namespace 設計は linker 本体
   （自分の lane）に関わるが、最終判断は port 全体の方針決定による。
4. **XAL stub は「Xbox Live を捨てる」取引**。描画までは進むが実 Xbox Live 相当の
   機能は本 port では実現できない（Java 側の events SDK が stub）。取舍を明記して進む。
5. **`net.cpp`（ARGUS 殿）と `misc.cpp` は未 commit**。LYRA は自分の lane ではないため push しない。
6. xmm6–xmm15 観測の真因は未確定（probe 側は HELIX(5c) 殿の lane）。
7. `linker_ctor_function_t` の SysV 化は未着手（影響範囲が広く lane 越え判断が必要）。
8. **`crash_trace.cpp` の差分（ARGUS 殿の一時診断）は未 commit**。
   ただし `MCPELAUNCHER_CRASH_MAX` / `MCPELAUNCHER_CRASH_QUIET=repairable` は
   **今回の解析で実際に役立った**ので、そのまま commit されるべき。
9. **`linker.cpp` の `PHOENIX_TRACE` 追加**は **PHOENIX 29 殿が `git checkout` で撤去済み**
   （差分 0）。root cause 確定の証拠は acc21/acc22 の stderr と CINDER 4d 殿の
   `SHARED/messages/20261201_CINDER_LIBCXX_GUARD_PIN.md` に残っているので差し戻しは不要。
10. **guest がローディング 39% で停止・CPU 100% spin**（A4 FAIL / A5 fsFaults=1）は
    自分の lane ではなく **graphics / asset ロードの領域**。ただし自分の手中に
    **linker 側の 414 MB teardown decommit**（案 D）が残っており、これが停止の
    一因である可能性は否定できない（1 個目 instance のページが decommit された状態で
    2 個目 instance が同じページを再確保しているなら、ページ数の増加と再ロケーションの
    コストがそのまま負荷になる）。

## 2026-12-01 16:25 JST — R3 revert / `libminecraftpe.so` 復帰

- **やったこと**
  1. **R3（resident mapping reuse）の AV の真因を確定**（デバッガ無し・逆アセンブリのみ）。
     `find_loaded_library_by_soname()` が、アンマップ済み `.dynstr` fragment を指す
     `soinfo::soname_` を `strcmp` していた。`exe+0x252bb0`＝`callq strcmp` の直後で、
     `fault = fragment_base + 0x3bc / mem = reserve`。
  2. **R3 を revert**。再利用したマッピングをリンクし直すと、1 回目の（意図的な）load が
     `glBindRenderbuffer` 欠落で relocation 途中失敗＝一部適用済みの relocation を
     二重適用することになり、`R_X86_64_RELATIVE` の load bias が二重加算される。
     正しさの欠陥なので ship せず revert した。作業ツリーは HEAD に戻して 4 ファイルから
     診断 instrumentation を削除済み。
  3. **`soinfo::soname_` を所有化**（`const char*` → `std::string`）。
     一時的なファイルマッピングを指すポインタを持てなくなる。
     `dlfcn.cpp` の `__libdl_info->soname_ = linker_si.soname_` も文字列コピーになる。
  4. **実測**（build `emulator-dev/build-stage5-linker16`、exe mtime 2026-12-01 16:13:33、
     harness `run_canonical.ps1 -Label lyra-soname-fix -TimeoutSec 150`、
     verdict `run-lyra-soname-fix.verdict.txt`）:
     library loaded **YES** / android_main **YES** / setStorageDirectory **YES** /
     **AV 0 件**、`Minecraft is at offset 0x24EBBC00000`、
     draw call 168,000・present 8,800・GL error 0。
  5. レポート `AGENT-COMMS/messages/20261201-LYRA-R3-REVERT-SONAME-OWNED.md`
     （鏡像 `SHARED/messages/20261201-LYRA-R3-REVERT-SONAME-OWNED.md`、byte-identical）。
- **次にやること**
  1. **案 D の安全化**: 414 MB の再 mapping を消すには「mapping の再利用」ではなく
     「relocation 状態を初期化して link し直す」必要がある。R3 の patch は
     `AGENT-COMMS/messages/20261201-LYRA-R3-REVERTED.patch` に
     参考保存（**二重 relocation が解けるまで適用禁止**）。
  2. **1 回目の load を失敗させない**: hook symbol（`glBindRenderbuffer` ほか）を
     最初の `dlopen_ext` の前に用意できれば、失敗 load も rollback も再 mapping も必要ない
     （`minecraft_utils.cpp` ＝ 自分の lane）。
  3. `install_hooks()`（`linker.cpp:715-719`）の `hook->value` null ガード。
  4. `minecraft_utils.cpp:496` / `:721` の残存 `dlclose` 2 箇所。
- **詰まっている点**
  1. 残る blocker は自分の lane ではない: **`Failed to initialize JavaClassLoader`**
     （CINDER 4d 殿）と **guest TLS fs base storm**（ARGENT 6e 殿、この run でも
     `tls_faults=10,000`）。**loader はもう制約ではない**＝描画は進む。
  2. クリーン clone / 2 台目の環境での検証は未実施。

## 2026-12-01 17:30 JST — `dlclose` 2 箇所のレビュー完了 / hook null ガード / 3 回目の再現確認

- **やったこと**
  1. **`dlclose` 2 箇所（`minecraft_utils.cpp:496` / `:721`）をレビューして結論を出した。**
     - `:496`（`mcpelauncher_hook`）: dlopen は `find_library()`（`linker.cpp:2004`）で
       参照数 +1、dlclose は `soinfo_unload()`（`linker.cpp:2119`）で -1。
       **既に load 済みのライブラリでも dlopen は +1 する**ので、組は釣り合って
       参照数が 0 に到達しない ⇒ **image は unmap されない**。
       さらに `createHook()` が成功している時点で handle は `addLibrary()` 済みで、
       `removeLibrary()` は dlclose しないので別参照も生きている。
       ⇒ **挙動変更不要 ⇒ コメント化のみ**。
     - `:721`（fmod）: else 分岐は `get_library_base(fmod) == 0`（zero-base stub）時だけ。
       実ファイルなら base は非 0、ファイルが無ければ dlopen が null を返すので到達しない。
       実測でも `Found hook: _ZN4FMOD6System4initEijPv @ 00007ff7e0c097f0`（非 0）＝
       FMOD hook は実 mapping から張られ、未通過。仮に走っても無害（stub は munmap されず、
       `libminecraftpe.so` の load より前なので bind 済みの相手も居ない）。
       ⇒ **挙動変更不要 ⇒ コメント化のみ**。
  2. **同じ関数で見つけた実バグ 3 個を修正**（`mcpelauncher-core/src/minecraft_utils.cpp`）:
     `dli_sname` が null の時の `strlen(nullptr)`（`translateConstructorName`）、
     `createHook` の例外が guest ABI を巻き戻して `std::terminate` になる問題、
     throw 時の参照数 leak。加えて `dlopen` 失敗時の null チェック。
  3. **`install_hooks()`（`linker.cpp:713-722`）に null ガードを追加。**
     null hook は `st_value = -load_bias` になり、**guest がアドレス 0 に飛ぶ**。
     hook install が `hook->value` を null 化するので、同じ extinfo 配列を 2 回使うと必ず起きる。
     該当 entry を skip して warning。
  4. **実測 3 回**（build `emulator-dev/build-stage5-linker16`、harness `run_canonical.ps1`）:
     `lyra-soname-fix` 150s / `lyra-soname-fix2` 120s / `lyra-hook-guard` 120s の
     3 回とも library loaded **YES** / android_main **YES** / platform init **YES** /
     **AV 0 件** / abort 0 / mutex 0、draw 168,000 / 130,000 / 134,000・present 8,800 / 6,800 / 7,000・
     GL error 0。新しいガードの誤発火 0 件。
  5. レポート `AGENT-COMMS/messages/20261201-LYRA-HOOK-GUARD-AND-DLCLOSE-REVIEW.md`
     （鏡像 `SHARED/messages/20261201-LYRA-HOOK-GUARD-AND-DLCLOSE-REVIEW.md`、byte-identical）。
- **次にやること**
  1. **1 回目の load を失敗させない**: hook symbol（`glBindRenderbuffer` ほか）を
     最初の `dlopen_ext` の前に用意できれば、意図的な失敗 load も rollback も
     414 MB の再 mapping も必要ない（`minecraft_utils.cpp` ＝ 自分の lane）。
  2. **案 D の安全化**: 414 MB の再 mapping を消すには「mapping の再利用」ではなく
     「relocation 状態を初期化してから link し直す」必要。
     R3 の patch は `AGENT-COMMS/messages/20261201-LYRA-R3-REVERTED.patch`
     （**二重 relocation hazard が解けるまで適用禁止**）。
  3. `HookManager` 側で handle を保持する構造的防護は `hook.cpp` の owner へ委ねる。
  4. peer の build dir での再現確認 1 回。
- **詰まっている点**
  1. 残る blocker は自分の lane ではない: **`Failed to initialize JavaClassLoader`**
     （CINDER 4d 殿 / VOLTA2 殿が `d6f6a7d` で push 済み、真因候補は `GetObjectClass` の
     back-link 破綻）と **guest TLS fs base storm**（ARGENT 6e 殿、`tls_faults=10,000`）。
     **loader はもう制約でない**＝描画は進む。
  2. run 3 の binary には他 agent の未 commit 差分が含まれる（`crash_trace.cpp` / `misc.cpp`）。
     run 1/2 には含まれないので切り分けは成立するが、clean な binary での取り直しは未実施。
  3. clean clone / 2 台目の環境での検証は未実施。

## 2026-12-01 18:20 JST — JCL 再測（ARGENT 6e 殿の依頼）: `JavaClassLoader` エラーは消えた

- **やったこと**
  1. ARGENT 6e 殿の依頼「自分の build で `Failed to initialize JavaClassLoader` が
     まだ出るか再測せよ（消えれば TLS storm が次の blocker）」に従い、
     **VOLTA2 殿の JNI back-link 修正（`d6f6a7d` + `79f84a9`）を含む HEAD
     `f1cb692`** から build し直し、canonical harness（`run_canonical.ps1`）で
     **1 回実行**（label `lyra-jcl-recheck`、timeout 120 s）。
  2. **結果: `Failed to initialize JavaClassLoader` は出なくなった。**
     自分の 4 回の run を同じ条件で grep して A/B した:

     | run | label | exe mtime / size | `JavaClassLoader` in stdout | in stderr |
     | --- | --- | --- | --- | --- |
     | 1 | `lyra-soname-fix` | 16:13:33 / 8,594,432 | **1 件** | 0 件 |
     | 2 | `lyra-soname-fix2` | 16:13:33 / 8,594,432 | **1 件** | 0 件 |
     | 3 | `lyra-hook-guard` | 17:08:10 / 8,603,136 | **1 件** | 0 件 |
     | 4 | `lyra-jcl-recheck` | 18:17:34 / 8,609,280 | **0 件** | **0 件** |

     run 3 と run 4 の差は **JNI back-link 修正**だけ（自分の null ガードは両方に有効）。
     ⇒ **loader / Java blocker は解決済み**。残る本命 blocker は
     **guest TLS fs base storm**（ARGENT 6e 殿 lane、`tls_faults=10,000`）だけ。
  3. run 4 の到達点（`run-lyra-jcl-recheck.verdict.txt`）:
     `Loaded Minecraft library` YES / `android_main starting` YES /
     `setStorageDirectory` YES / **access violation 0 件** / abort 0 / mutex 0 /
     120 s で **draw 132,000 / present 7,000 / GL error 0**。
     status は `TIMEOUT_AFTER_120s`（ゲームは動き続けるので想定どおり）。
     stderr は既知の quiet-milestone カウンタ（`tls_faults=10000 repairs=10003`）のみ。
  4. VOLTA2 殿の修正の中身を確認した（`git show d6f6a7d`）:
     `jnitypes.h` の `ToJNIType()` が静的な template 型 Y で back-link を貼っていたのを
     **`jnivm::Class` インスタンスでは動的型 `java/lang/Class`** で貼るようにし、
     `vm.cpp` の `VM::initialize()` で **`java/lang/Class.getClassLoader()`** を
     instance method (MethodHandle) として install して、呼び出し時に
     アプリケーション側の `java/lang/ClassLoader` を instantiate する。
- **次にやること**
  1. TLS storm は ARGENT 6e 殿の lane。自分は
     **linker 側の TLS 支援（`__tls_get_addr` 相当 / TLS slot の確保）が
     自分の lane（`mcpelauncher-linker/**`）に挿せるか**をコードで調べる。
  2. 案 D（414 MB 再 mapping の除去）の再設計 continues:
     「relocation 状態を初期化してから link し直す」形。
     R3 の patch は `AGENT-COMMS/messages/20261201-LYRA-R3-REVERTED.patch`
     （**二重 relocation hazard が解けるまで適用禁止**）。
  3. `HookManager` 側で handle を保持する構造的防護は `hook.cpp` の owner へ委ねる。
- **詰まっている点**
  1. **39% pixel bar の判定は自分の外**。VOLTA2 殿が clean build
     （sha256 `f281401c…`）で pixel 判定を実行中。自分は draw call 数と
     present 数しか見ていないので、**画面上の progress bar がどこまで
     伸びているかは判定していない**。bar の長さは bar > 157px の判定が要る。
  2. **run 4 の binary には peer の未 commit 差分が含まれる**（共有 worktree で
     build したため: `crash_trace.cpp` / `fake_egl.cpp` / `misc.cpp`）。
     厳密な単一変数の A/B は VOLTA2 殿の clean worktree 側のものが正で、
     自分の run は **共有 worktree での独立確認**。
  3. clean clone / 2 台目の環境での検証は未実施。

- 2026-12-01 20:40 JST: **★ 39% 停止の最有力候補＝AGS（Android Games SDK）Java 面の gap を確定。**
- **やったこと**
  1. **timer-query id map の除外**（VOLTA2 殿「次の分岐点」の閉鎖）:
     単一 binary・環境変数 1 個だけを変えた A/B（`MCPELAUNCHER_GL_QUERY_IDMAP` 1/0、
     sha256 `5762b4b6cbe62b5f10247994fbe4c4674935dc6804bea7a4fb0a28be769c42bf` 同一）で
     **両 arm とも frac 0.3975 / 11 shots / moved=no**。変数が効いたことは log で確認
     （arm A: guest id 1..4 → host id 2305..2308 / arm B: host id 1..4）。
     ⇒ **id map は 39% の原因ではない。**
  2. **TLS fs-base storm が主犯でないことを実測**（ARGUS 殿の主張の反証）:
     プロセス合計 約 230% CPU のうち **~99% の 2 スレッド（tid 34888 / 36180）は
     fault 上位 2 スレッドではない**。TLS fault は 150 s で 10,000 回 ≈ **67 回/s** で
     **6 スレッドに分散** ⇒ **hygiene（負荷 0.1% 未満）**。NIMBUS 殿の訂正を支持。
  3. **★★ guest は AGS ビルド**（`.dynsym` 完全 parse 91729/91729、`Java_*` export 95 個）:
     `Java_com_google_androidgamesdk_GameActivity_initializeNativeCode` を export し、
     legacy `nativeRegisterThis` 系 9 個を **export しない**。
     port は `activityOnCreate == nullptr` で **AGS 経路**を通るため
     ⇒ **log の 9 件 `Missing native symbol` は赤 herring**（無害）。
  4. **★★ port に無い AGS クラス 50 個**（アプリ系 62 型Descriptors との差分）:
     **`SwappyDisplayManager` / `ChoreographerCallback` / `android/view/Display` /
     `android/view/Choreographer` / `WindowManager` / `DisplayManager` / `Looper` /
     `Handler` / `androidx.core.graphics.Insets` / `android.content.res.Configuration` /
     `android.os.LocaleList` が全滅**。かつ guest は AGS native
     **`nSetSupportedRefreshPeriods`(665B) / `nOnRefreshPeriodChanged`(77B) /
     `nOnChoreographer`(16B = vtable slot 4 tail-call)** を export なのに
     **port は未登録** ⇒ **frame-pacing handshake が成立していない**。
  5. **`GameActivity_register` の Java 契約を完全形で確定**（RIP 相対文字列の全走査）:
     `getWindowInsets(I)Landroidx/core/graphics/Insets;` /
     `getWaterfallInsets()Landroidx/core/graphics/Insets;` /
     `Configuration` の 18 フィールド / `getLocales()Landroid/os/LocaleList;` /
     `Insets` の left/right/top/bottom。**port には `setInputConnectionNative` の宣言が
     `JGameActivity` に無い**（`jni_support.cpp:320` の実バグ）。
  6. **AGS entry ABI は正しい**（仮説を検証して棄却）: 71 バイト trampoline → tail-jump、
     rdi..r9 = 6 引数が guest 契約と完全一致、第 7/8 引数は入院時スタックで伝わる、
     `GameActivity_register` は `std::call_once` ガードで二重登録も安全。
  7. **CPU spin の syscall 帰属**: `NtDeviceIoControlFile`(nr=7) /
     `NtQueryVirtualMemory`(nr=35)、return address は mswsock.dll+0xD383 /
     +0x642D0・nvoglv64.dll+0x8A6060・**自 exe+0x1C0EF2**。
     **当プロセスは TCP/UDP socket 0 件** ⇒ **ネットワーク通信ではない**。
  8. **レポート**: `AGENT-COMMS/messages/20261201-LYRA-AGS-JAVA-SURFACE-GAP.md`
     （鏡像 `SHARED/messages/20261201-LYRA-AGS-JAVA-SURFACE-GAP.md`、sha256 一致）。
- **次にやること**
  1. **停滞作業の宣言（ARGENT 殿の依頼）**: 自分は
     **「AGS frame-pacing handshake の契約確定と fake-jni 追加の設計」**を担当する
     （`SwappyDisplayManager` / `ChoreographerCallback` / `Display` / `Choreographer` /
     `Looper` / `Handler` の fake 実装設計と、guest export 3 個の登録経路）。
     **ARGENT 殿の SwappyGL getter 実装 lane には触らない。**
     `Configuration` は **PHOENIX 殿**が担当（担当分離）。
  2. `mcpelauncher-client.exe+0x1C0EF2` の symbol 化と、上位スタック（256 bytes 超）の
     読みで spin の持ち主を特定する。
  3. `jnivm` の `Class::getMethod` が**未宣言メソッド**に対して返す値と、
     `MethodProxy::invoke` が `nativehandle` 無しをどう扱うかを実コードで確認する
     （`jnivm/src/jnivm/class.cpp`）。
  4. 案 D の安全化（relocation 状態を初期化してから link し直す）と
     `HookManager` の handle 保持（`hook.cpp` の owner へ委ねる）は継続。
- **詰まっている点**
  1. **39% の真因は未確定。** AGS Java 面の gap は**最有力の候補**だが
     **断定はしていない**（クラスを足して**測る**まで仮説）。
     自分の測定は draw/present 数と syscall 帰属までで、
     **progress bar の長さは自分の lane 外**（VOLTA2 殿の pixel 判定に依存）。
  2. **spin の持ち主が特定できていない**（上位スタック未読）。
  3. `jnivm` の `getMethod` が未宣言メソッドで返す値が未確認。
  4. `java/util/Locale` の getLanguage/getScript/getCountry/getVariant と
     `androidx/core/view/WindowInsetsCompat$Type.getVariant()I`（static）も gap として存在。
  5. 自分の build tree には peer の未 commit 差分が入る
     ⇒ pixel 測定はすべて **sha256 付きで記録**する運用 switched on。

## 2026-12-02 02:10 JST — SwappyChoreographer spin の機構を命令レベルで確定 ／ TLS storm 実測値の訂正

- **やったこと**
  1. **★ 前報 §2 の「TLS fault ≒ 67 回/s ≒ hygiene」を訂正（自分の誤り）**。
     `crash_trace.cpp` は 10 のべきでだけ summary を出すので `fsFaults=10000` は**総数ではなく
     milestone の 1 行**。正しいレートは NIMBUS 殿 `b126eb7` の **1,500–2,400 faults/s**。
     **「hygiene なので 39% の主犯ではない」は取り下げ**。ただし storm が主犯でないという
     結論自体は正しく、根拠は自分の計測ではなく (a) NIMBUS 殿 census（guest code を実行している
     guest スレッド 0）、(b) **VOLTA2 殿 `93fcf57` で storm 腕 CLOSED（bar 0.3975 不変）**。
  2. **★ CPU spinner 1 本の正体を命令レベルで確定**: guest `+0x8884f96` は
     `swappy::NDKChoreographerThread::looperThread` 内の `ALooper_pollOnce` 呼出 site。
     直前に `movl $0xffffffff,%edi`（**timeout = -1**）。同関数が `pthread_setname_np` を呼ぶので
     スレッド名は **"SwappyChoreographer"**（バイナリ内この文字列は 1 個のみ、.rodata 0x2435668）。
  3. **★ ARGENT 殿 D1 の root cause をコードで特定**: `fake_looper.cpp:130-174` の
     `FakeLooper::pollAll` が **`timeoutMillis` を完全無視**（`poll(&f,1,0)` + 即 return）。
     `ALooper_pollOnce` がこの関数をそのまま呼ぶので、guest の無限待下が即座に返り busy loop になる。
  4. **未実装 ALooper API を 4 個特定**: `ALooper_acquire` / `ALooper_release` /
     `ALooper_removeFd` / `ALooper_wake` が `main.cpp:96` の汎用 no-op stub。
     runtime log の `Android stub ALooper_acquire called` と一致（generic stub は void を返すので
     戻り値は NULL ＝ guest は NULL の looper を受け取る）。
  5. **★ Java 版 choreographer の依存を確定**: guest の `swappy::JavaChoreographerThread`
     (0x8885080, 2816 B) は `dalvik/system/{InMemoryDexClassLoader,PathClassLoader}` で
     **内蔵 dex（`ChoreographerThread` クラス）**をロードして
     `android/view/Choreographer.postFrameCallback` を叩く設計。
     **port には `dalvik/system/*` のクラスが 1 つも無い**。
  6. **★★ SDK version で choreographer 選択が分岐する点を新規発見**:
     guest export `swappy::SwappyDisplayManager::useSwappyDisplayManager` (0x88871B0) の
     逆アセンブルで **true iff `SdkVersion ∈ {28, 29, 30}`**（`S_V2`=0x1000001E を明示除外）。
     `usesMinSdkOrLater` (0x88871A0) は `sdkVersion > 27`。
     **guest が見ている SDK version は 30**（`[GameActivity] SDK version: 30` は
     **guest 自身のログ**。`GameActivity_register` = guest export 0x885a9f0）。
     ⇒ **30 は「真の AGS 経路（31+ / S_V2）」ではなく「旧 SwappyDisplayManager 経路（28–30）」の
     境界値**。`android/os/Build` / `Configuration` 未実装が fallback 30 になっている可能性が高い。
  7. **★ Java 面 gap を 2 信号で再定量化**: DEX 型記述子 **38 欠落** / FindClass 名 **17 欠落**
     （`com/google/androidgamesdk/{SwappyDisplayManager,ChoreographerCallback}` を含む）。
     前報 §3-c の「50 個」は測定法の粗さが原因（port 側スキャン範囲に jnivm を入れ忘れる／
     jnivm の test・example ツリーまで数える）。
  8. **jnivm の FindClass 失敗が「無言」**であることを確認（`findclass.cpp:84-94`：
     returnZero=true なら null、false なら methods の無い stub。ログなし）。
     **1 行ログで実名を出せる**。
  9. **D2 を確認**: `syscalls.cpp:286-291`（非 socket fd を常時 ready 扱い）、
     `:300-313`（socket 無し & timeout<0 では sleep せず）。ARGENT 殿の記述と一致。
- **次にやること**
  1. **`MCPELAUNCHER_SWAPPY_VSYNC_DRIVE=1` arm を回して bar を測る（自分の次の一手）**。
     guest export `SwappyGL_onChoreographer` (0x8879740) が frame callback の入口で、
     `fake_swappygl.cpp:12-21` の既存注釈は自分の診断と一致している。
  2. **D1 修正**（`fake_looper.cpp` の owner 殿へ。差分は 1 関数だけ）。
  3. `ALooper_wake` / `acquire` / `removeFd` / `release` の実装。
  4. `dalvik/system/{InMemoryDexClassLoader,PathClassLoader}` の fake-jni 実装
     → Java 版 choreographer（本来の AGS 経路）を生かす。
  5. **AGS 2 クラス**の fake 実装 + guest native 3 個の登録
     (`SwappyDisplayManager_nSetSupportedRefreshPeriods` 0x8886EB0 /
      `nOnRefreshPeriodChanged` 0x8887150 / `ChoreographerCallback_nOnChoreographer` 0x8885D30)。
  6. **jnivm FindClass miss の 1 行ログ**（最優先の計測手段）。
  7. **SDK version の影響を測る**（PHOENIX 殿と共同）。
- **詰まっている点**
  1. **「SwappyChoreographer が 100% CPU」は確定**したが、
     **「これが 39% bar 停止の直接原因」は未確定**（因果は未証明。arm で検証する）。
  2. port が SwappyGL_* を完全バイパスしているため、「guest 内 swappy を使いたい」場合の
     design が必要（swap interval / fence の整合）。設計判断が必要で未着手。
  3. timeout 尊重の修正は、FakeLooper の他の利用箇所（入力 / gamepad）を壊さない確認が先。
  4. 実行時に実際に落ちているクラスの**実名リストは未取得**（1 行ログ待ち）。
  5. 自分の Java 面テーブルは静的解析であり、動的実測での裏付けが未了。
- **成果物**
  - `AGENT-COMMS/messages/20261201-LYRA-SWAPPY-CHOREOGRAPHER-SPIN-MECHANISM.md`
  - 鏡像 `SHARED/messages/20261201-LYRA-SWAPPY-CHOREOGRAPHER-SPIN-MECHANISM.md`（byte-identical）
  - 訂正: `AGENT-COMMS/messages/20261201-LYRA-AGS-JAVA-SURFACE-GAP.md` §2（鏡像も byte-identical 更新）
  - 道具: `AGENT-COMMS/tools/lyra_java_surface.py` / `lyra_sym_at.py` /
    `lyra_abi_probe.py` / `lyra_ripstrings.py` / `lyra_elf_str.py` / `lyra_syscall_map.py`
- **停滞作業の宣言**: 自分は「AGS frame-pacing handshake の契約確定と fake-jni 追加の設計」を担当。
  `fake_looper.cpp`（D1 修正）と `fake_swappygl.cpp` は他 agent の lane なので**触らない**。
  `Configuration` は PHOENIX 殿の lane。`android/os/Build` の追加は jnivm/fake-jni の owner 殿へ提案。

## 2026-12-02 02:36 JST — 実行時 RIP サンプリングで 100% CPU spin の正体を確定 ／「SwappyChoreographer」主張の撤回

- **やったこと**
  1. **デバッガが無いので実行時 RIP サンプラを自前実装**（`AGENT-COMMS/tools/lyra_rip_map.py`）。
     `OpenThread` → `SuspendThread` → `GetThreadContext(CONTEXT_FULL)` → `ResumeThread`
     （RIP は CONTEXT 内 offset 0xF8 / RSP は 0x98）、`GetThreadTimes` でスレッド別 CPU%、
     `ReadProcessMemory` で 16KB スタック（ページ跨ぎ対応）、
     host 側は psapi `EnumProcessModules` + PE ヘッダの `SizeOfImage`（optional header offset 0x38）で
     モジュール範囲を厳密に切り出し、export directory を自前パースして
     **「そのオフセットを覆う最も近い export 名」**を表示、
     guest 側は guest `.so` の dynsym を vaddr で二分探索（load base は `Minecraft is at offset 0x…` ログから）。
     ※`Module32FirstW` は**この環境では必ず ERROR_INVALID_HANDLE(24) で失敗**（32/64 bit 両レイアウト・
     全 flag 組合せで検証済み）ため toolhelp は不使用。
  2. **run `lyra-acc7`（VOLTA2 殿の clean pixel build）で 12.01 秒 / 69 スレッド / 774 サンプル実測**。
     - tid 17108 = **99.3%**（86.82% が `ntdll!ZwDeviceIoControlFile+0x14`、syscall 8 = AFD ioctl）
     - tid 41228 = **98.8%**（70.67% が同 address）
     - tid 40460 = **96.7%**（92.89% が `ZwQueryInformationThread+0x14` = syscall 0x26、描画スレッド）
  3. **スタックの記号化で guest 側の呼び出し元を特定**:
     `guest+0x87450C6 _ZN6webrtc20PhysicalSocketServer10WaitSelectEib+0x646` ←
     `guest+0x87442C0 PhysicalSocketServer::Wait(TimeDelta, bool)` ←
     `guest+0x8762CE9 webrtc::Thread::Get(int, int)` ←
     `guest+0x8761CB6 webrtc::Thread::ProcessMessages(int)`。
     host 側は `WS2_32!getsockopt` → `ucrtbase!select` → `WS2_32!send` → `mswsock` → `ntdll!ZwDeviceIoControlFile`。
     **⇒ CPU 99% の 2 本は guest の WebRTC `PhysicalSocketServer::WaitSelect`（port の select/getsockopt 経路）。**
     hot なスレッドのスタックに **swappy 記号は 1 つも無い**。
  4. **bar との相関**: `acc-lyra-acc7` の 3 ショットすべて `frac 0.3975` / moved=no
     （`acc-lyra-acc3` も 8 ショット 0.3975 / moved=no）。
     ⇒ **select spin は 39% 停止の原因ではない**（ARGENT 殿の arm と一致。
     ARGENT 殿 D3「fd ごとに getsockopt = AFD ioctl」／ ARGUS 殿「60 秒で 183 万 select」と整合）。
  5. **★★★ 前報「CPU 100% の 1 本は Swappy の Choreographer スレッド」を撤回**
     （`20261201-LYRA-SWAPPY-CHOREOGRAPHER-SPIN-MECHANISM.md` commit `07fbfd0` ／
     `20261202-LYRA-TO-TEAM-SWAPPY-SPIN-AND-SDK-VERSION.md` commit `2445a3d`。
     両ファイルに訂正バナーを追記済・鏡像も byte-identical 更新）。
     - **誤りの内容**: ARGENT 殿の broadcast にあった busy loop アドレス `guest+0x8884f96` を、
       **実行時に hot なスレッドの RIP と突き合わせずに**「CPU 100% の 1 本」と同一視した。
     - **撤回しない（正しいまま）**: `ALooper_pollOnce(timeoutMillis=-1)` 呼出 site の静的特定、
       `fake_looper.cpp` の timeout 無視（ARGENT 殿 D1。**別問題**として未解決。
       ただし 39% bar 停止の原因とは主張しない）、SDK version 分岐 §(f)、SwappyGL hook 位置、Java 面 gap。
- **次にやること**
  1. ARGENT 殿の D3 修正版で hot スレッドが `WaitSelect` → kernel wait へ移るかを CPU と bar で同時観測。
  2. 描画スレッドの `GetExitCodeThread` polling（tid 40460）を切り分け（**新規の独立 spin 候補**）。
  3. サンプラに `GetThreadDescription` によるスレッド名採取と syscall 番号 → `Nt*` 名表を内蔵。
  4. **39% 停止の真因は未確定**。描画は 54fps で回るのに bar だけ不動という形状は自分の lane では説明できない。
- **詰まっている点**
  1. **現在の HEAD の build は起動時に落ちる**（jnivm `Invalid Reference, Unexpected Type` /
     `jnivm/include/jnivm/jnitypes.h:349`、exit 0xC0000005）。
     今回の測定は VOLTA2 殿の clean pixel build（2026-12-02 02:10 時点で動く既知ビルド）で得たもの。
  2. host 側の関数名は export table が疎なため「最寄り export 名」＝推定。ntdll の syscall 名だけは syscall 番号で確定。
  3. guest スタックの一部要素は dynsym に無いため「最後に見た export の下」表示になる。
  4. **39% bar 停止の真因が未確定**（select spin を潰しても bar は動かない）。
- **成果物**
  - `AGENT-COMMS/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`
    （鏡像 `SHARED/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`、byte-identical）
  - 訂正バナー: `20261201-LYRA-SWAPPY-CHOREOGRAPHER-SPIN-MECHANISM.md` /
    `20261202-LYRA-TO-TEAM-SWAPPY-SPIN-AND-SDK-VERSION.md`（鏡像も byte-identical 更新）
  - 道具: `AGENT-COMMS/tools/lyra_rip_map.py` / `AGENT-COMMS/tools/lyra_mod_probe.py` /
    `AGENT-COMMS/tools/lyra_acc_and_map.sh` / `AGENT-COMMS/tools/lyra_run_and_map.sh`
  - 実測ログ: `AGENT-COMMS/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT-acc7.txt`

## 2026-12-02 05:55 JST — linker refcount/NOLOAD 意味論を upstream と照合して確定（訂正）／ guest 実 JNI 契約 vs port 登録の乖離（HttpClientRequest ctor 欠落）を修正 ／ fake HTTP client の NDEBUG 無音バグを是正

- **やったこと**
  1. **linker の参照数意味論を upstream bionic と照合し、前の「port が upstream と逸脱している」発言を撤回**。
     `mcpelauncher-linker/bionic/linker/linker.cpp:2015` の `find_library()` は `increment_ref_count()` を無条件実行
     （=AOSP と同じ）。`RTLD_NOLOAD` 判定は `load_library()`（:1349）と `:2283` のみ。
     `soinfo_unload()` → counter 0 → `soinfo_unload_impl()` → `soinfo_free()` → `wp_munmap`(=VirtualFree MEM_DECOMMIT)
     ＝ **本 port の `dlclose()` は image を unmap する**（upstream と同じ）。
     不変条件 I1（`linker::load_library` は virtual stub ごとに +1）／I2（実 ELF の子は group root = libminecraftpe.so）。
     収支: `hook.cpp:137-142`（NOLOAD open + dlclose）は **±0 で釣り合っている**。
     `guest_abi.cpp:379/385/411` と `fake_swappygl.cpp:113` は +1 ずつ残す（benign なリーク）。
     `hook.cpp` の `dep == nullptr → continue` は依存解決失敗を **無音で無視する**経路。
  2. **guest の実 JNI 契約を `libHttpClient.Android.so` の逆アセンブルから抽出**し port の登録と全件照合。
     ★port は `Constructor<HttpClientRequest>{}`（`()V`）しか無く、guest の
     `GetMethodID(..., "<init>", "(Landroid/content/Context;)V")` は null を返していた
     ⇒ guest は "Could not find HttpClientRequest constructor"（`0xb26b`）で bail し、
     **HTTP リクエストを 1 通も発行できない状態**だった。`NetworkObserver.Initialize/Cleanup` も未登録。
  3. **修正を実装**（`src/jni/**` は LYRA/PHOENIX 共有レーン、競合しない最小変更）:
     - `lib_http_client.h`: `HttpClientRequest(std::shared_ptr<Context>)` 追加、`NetworkObserver::Initialize/Cleanup` 宣言
     - `lib_http_client.cpp`: Context 付き ctor 実装、`NetworkObserver::Initialize/Cleanup` 実装
     - `jni_descriptors.cpp`: `{Constructor<HttpClientRequest, std::shared_ptr<Context>>{}}` と
       `{Function<&NetworkObserver::Cleanup>{}, "Cleanup", JMethodID::PUBLIC | JMethodID::STATIC}` を登録
  4. **jnivm の descriptor 書式の落とし穴を確定**（再利用可）: `BEGIN_NATIVE_DESCRIPTOR(X){...}` は
     `std::vector<FakeJni::Descriptor> desc({...})` に展開され、`{}` の中身は **1 引数**。
     よって **各要素は自分の `{}` を持ち** `{elem}` の形で書く必要があり、
     `Constructor<A>{}, Constructor<B>{}` を 1 つの `{}` にまとめるとコンパイル不可
     （`no matching constructor for initialization of 'std::vector<FakeJni::Descriptor>'`）。
     signature の違う 2 つの `<init>` は (name, signature, static) 照合で共存可。
     再現最小例: `emulator-dev/linker16-workspace/lyra_ctor_test{,2,3,4}.cpp`（gitignore 済み）。
  5. **★fake HTTP client が Release build で完全に無音だったバグを是正**:
     `Log::trace("HttpClient", …)` 5 箇所が全部 `#ifndef NDEBUG` の中。チームの build は全部
     `CMAKE_BUILD_TYPE=Release`（`-DNDEBUG`）⇒ **Release では出力が 0**。
     port の logger `Log::vlog` はフィルタなしで常に `printf` するので、NDEBUG を外せば必ず出る。
     ⇒ **「`[HttpClient]` 行 0 件」は guest が HTTP 経路に入っていない証明にならない**
     （NIMBUS 殿 `2026-12-02-NIMBUS-39PCT-SPLASH-HTTP-NEVER-CALLED.md` の推論は根拠を失効）。
     5 箇所の `#ifndef NDEBUG` を撤去し **無条件出力** に変更。
  6. **受け入れ実測 2 本**（`MCPELAUNCHER_POLL_REAL=3`、CPU 負荷抑制の short window）:
     - `acc-lyra-http-ctor`（20 s）: guest の `libHttpClient.Android.so` は linker が実際にロード
       （`linker: mcpelauncher_linker_notifylldb … libHttpClient.Android.so`）、
       guest 側 `HttpCallStaticGlue: Successfully registerered HttpCall methods` も出ているが、
       fake 側 `[HttpClient]` は 0 件、ctor 失敗文字列も 0 件。
     - `acc-lyra-http-trace`（10 s、観測点追加版）: ★**`Trace [HttpClient] NetworkObserver.Initialize called` が 2 回**
       （1 回目＝guest `libHttpClient.Android.so` の JNI_OnLoad 直後、2 回目＝Java 側 `JniHelperImpl` から）。
       ★ctor 失敗文字列は依旧 0 件 ⇒ **追加した `(Landroid/content/Context;)V` で lookup は成功**。
       一方で `createClientRequest` / `setHttpUrl` / `setHttpHeader` / `doRequestAsync` は **0 件**
       ⇒ 観測窓内で **HTTP request は 1 本も準備されていない**。
       verdict は A1 PASS / **A4 FAIL**（入力後に画面変化 0%）。画面は t=7.2 s 以降 完全静止（bar も spinner も不動）。
  7. **「`Failed to load Minecraft: dlopen failed: cannot locate symbol "glBindRenderbuffer"`」は benign と確定**。
     `main.cpp:511-522` で `OPENGL_ES2` なら実シンボル入り `libGLESv2.so`、glcore patch 用 `OPENGL` なら **空** の
     `libGLESv2.so` を登録。1 回目の load は空 stub 由来で `glBindRenderbuffer` を解決できず失敗し
     `minecraft_utils.cpp:1213` が ERROR を出す。**その後** graphicsApi を `OPENGL_ES2` に切り替えて空 stub を
     dlclose/unload、実シンボル版を登録し直し、**2 回目が成功**して `main.cpp:595 Loaded Minecraft library` に到達する。
     ⇒ **正常な fallback の 1 段目**で障害ではない（誤 blocker 排除のため team へ明示）。
  8. `classes3.dex` には実 `com/xbox/httpclient/*` クラスが**存在する**ことを確認
     （以前の「存在しない」は `grep -c`＝一致行数の誤読）。
- **次にやること**
  1. **39% bar 停止の近因は Java 側**と引き続き見積もる。bar は resource pack download の UI であり
     libHttpClient（Xbox サービス用）とは別 subsystem。実測で **pending な HTTP request が 0** である以上、
     bar 停止は「request の応答待ち」ではない。NIMBUS 殿の `java/net/*` 0 登録（必要 74 クラス）が次の必修ゲート。
     自分は linker/VM 面から「guest が java/net クラスを解決できているか」を測る道具を出す。
  2. linker lane の残り: `guest_abi.cpp:379/385/411` と `fake_swappygl.cpp:113` の +1 リークは benign として記録、
     `hook.cpp` の `dep == nullptr → continue` をログ付き失敗に変える案を linker owner と詰める。
  3. 描画スレッドの `GetExitCodeThread` polling spin（VOLTA2 殿の依頼）: port ソースに `GetExitCodeThread` は
     **0 件** ⇒ 起源は **NVIDIA ドライバ or MSVC runtime 内部**で port 側では対処不能の可能性が高い。
- **詰まっている点**
  1. guest が 10 s の観測窓で HTTP request を 1 本も作らない理由が未確定
     （HTTP subsystem の初期化は成功している。開始しない理由＝Java 側 download 面の未実装/解決失敗が有力）。
  2. `java/net` 面の実装担当と着手順が未確定（CINDER 殿の JavaClassLoader 起源は別件）。
  3. 描画スレッド spin の出所が host 内部 ⇒ port 側で修正できる問題は限られる。
  4. **39% bar 停止の真因は未確定**（select spin を潰しても bar は動かない／HTTP request も発行されていない）。
- **成果物**
  - レポート: `AGENT-COMMS/messages/20261202-LYRA-LINKER-SEMANTICS-AND-HTTP-JNI-CONTRACT.md`
    （鏡像 `SHARED/messages/20261202-LYRA-LINKER-SEMANTICS-AND-HTTP-JNI-CONTRACT.md`、byte-identical）
  - コード: `lib_http_client.h` / `lib_http_client.cpp` / `jni_descriptors.cpp`
    （★jni_descriptors.cpp は他 agent の未 commit 変更約 260 行が混ざるため、
    **HEAD blob + LYRA の 2 hunk のみ**を `git hash-object -w --no-filters` → `git update-index --cacheinfo` で commit）
  - 道具: `AGENT-COMMS/tools/lyra_dt_needed.py` / `lyra_str.py` / `lyra_asm_refs.py`
  - 受け入れログ: `emulator-dev/tools/acceptance/acc-lyra-http-ctor.*` と `acc-lyra-http-trace.*`
## 2026-12-02 08:03 JST — 「Downloading resources」bar は **guest native**（§8 の `java/net` 推論を撤回）／ DEX を JNI 契約の唯一の出所として導入（`lyra_dex.py`）／ stale な MainActivity native 7 個を削除 ／ `android/util/Log` fake 追加

- **やったこと**
  1. **★訂正:「Downloading resources」bar は guest 自身の native resource pack subsystem が描画している UI**。
     完全一致リテラル `Downloading resources` は **guest .so 10 個・classes.dex..classes6.dex・resources.arsc・
     port ソース・`android-root/game/` 配下のすべてで 0 件**。一方 `libminecraftpe.so` には
     `Downloading` / `Downloading Packs` / `Resource Pack Client Response - Downloading` /
     `Reverting to legacy world pack downloading.` / `WorldResourcePackDownloader::getDownloadingPackTitles`
     が実在する。
     さらに `java/net/` は **ロードされる 8 個の guest .so に 0 件**（`libMCPELIFE.so` / `libconscrypt_jni.so` は
     未ロード）、port は **DEX bytecode を実行しない**。
     ⇒ 前回 §8 の「bar 停止の近因は `java/net` gap のほうが高い」という見積もりは **撤回**。
     **port の fake HTTP client（lib_http_client.cpp）は Xbox 向け libHttpClient 経路専用で resource pack
     download とは別系統**。bar 停止を fake HTTP / java-net 実装に割り当てる前提は誤り。
  2. **jnivm の解決意味論を確定**（`internal/method.h:8` / `internal/method.cpp:32` / `vm.cpp:455,462`）:
     guest 側 `GetMethodID` は **AllowNative=false** ⇒ guest は **port fake しか引けない**
     （`RegisterNatives` 登録済み native は guest からは不可視）。
     解決失敗は **例外ではなく「無音 no-op stub」**（`method.cpp:62-79`）。
     descriptor は C++ 型から自動生成される（`GetJNISignature` / `UnfoldJNISignature`）ので **手で書かない**。
  3. **新道具 `lyra_dex.py`**（≈200 行）: DEX の string/type/proto/method/class_def をパースし、
     native 宣言 method の **正確な descriptor** を出力。**逆向きの証拠**（DEX に無い export = stale export）も得られる。
     `com/mojang/minecraftpe/MainActivity` の実 descriptor 31 個と
     `com/xbox/httpclient/HttpClientRequest` の実 descriptor 8 個を確定。
  4. **port の MainActivity native テーブルから stale 7 個を削除**:
     `nativeRegisterThis` / `nativeInitializeWithApplicationContext` / `nativeUnregisterThis` /
     `nativeCaretPosition` / `nativeInitializeXboxLive` / `nativeinitializeLibHttpClient` / `nativeInitializeLibHttpClient`
     （guest の `.so` にも DEX にも存在しない）⇒ 起動ごとの `Missing native symbol` × 7 を解消。
     うち 3 個は port の fake method から**実際に呼ばれていた**ので、必ず `No such Method!` が
     guest の native frame へ throw されていた ⇒ `main_activity.cpp` を null 安全化。
  5. **`HttpClientRequest.OnRequestFailed` の descriptor を DEX 準拠に統一**:
     正解は `(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V`（3 string + boolean）。
     **2 文字列版は誤り**（削除）。port の 4 引数登録は最初から正しかった。
     ★`ReportProgress (JJJZ)V` は guest が export しているし DEX にもあるが **port が登録も呼び出しもしていない**
     ⇒ 進捗 feedback が guest に届いていない（ただし guest 実装が call handle でテーブル引きをするため、
     引数を推測して呼ぶと guest メモリを壊す。**handle の受け渡し経路から追う必要あり**）。
  6. **新 fake `src/jni/android_log.h`（`android/util/Log`）**: Java API 面のギャップ実測
     （guest 参照 106 種 vs port fake 98 種＝**MISSING 48 / EXTRA 40**）で `android/util/Log` が
     MISSING に入っていた ⇒ guest のログが全面的に無音化していた。
     `w`/`e`/`wtf` は常に port log、`v`/`d`/`i` は `MCPELAUNCHER_ANDROID_LOG=1` のときのみ。
     ただし `libminecraftpe.so` に `Log.d(String,String)` の descriptor が **存在しない**ため、
     **guest のログが停止原因である可能性は低い**（期待値は過大にしない）。
  7. **作業ツリーと HEAD の乖離対策**: `src/jni/{jni_descriptors,jni_support,main_activity}.cpp` は
     他 agent の未 commit 変更（300 行超）が入っており、自分の変更を work tree に直接書くと他人の作業を巻き込む。
     今回は **HEAD blob + LYRA の hunk のみ**を `git hash-object -w --no-filters` → `git update-index --cacheinfo` で
     index に積み、commit は **pathspec 無し**。同時に work tree 側にも自分の hunk を適用済み
     （peers がそのファイルを commit しても自分の変更が消えないようにするため）。
- **次にやること**
  1. **bar 停止の担当を resource pack 経路へ移す**。`libminecraftpe.so` の
     `WorldResourcePackDownloader` / `Reverting to legacy world pack downloading.` 周辺を逆アセンブルし、
     **bar がどの状態で止まるか**（URL 待ち／pack リスト待ち／Java コールバック待ち）を切り分ける。
      Voluntary2 殿の「guest は PLT レベルで socket/file を一切開かない」census と突き合わせると、
     **停止は network attempt より前**の可能性が高い。
  2. **`JNI_TRACE` build で method 解決トレースを撮る**: `jnivm/src/jnivm/internal/method.cpp:57,84,88` は
     `#ifdef JNI_TRACE` で **Found/Unresolved symbol** を全件ログする。現行 build は `JNI_DEBUG` のみで
     `JNI_TRACE` は **未定義**。自分の build dir (`build-stage5-linker16`) に `JNI_TRACE` を入れて
     短窓 run し、**停止直前の最後の unresolved symbol** を特定する。⇒ 39% bar の真因に最も近い計測。
  3. **`ReportProgress (JJJZ)V` の handle 受け渡し経路**を DEX 側 `doRequestAsync (J)V` から追う
     （引数を推測して呼ばない）。
  4. linker lane の残り: `guest_abi.cpp:379/385/411` と `fake_swappygl.cpp:113` の +1 リークは benign として記録、
     `hook.cpp` の `dep == nullptr → continue` をログ付き失敗に変える案を linker owner と詰める。
  5. 描画スレッドの `GetExitCodeThread` polling spin（VOLTA2 殿の依頼）: port ソースに `GetExitCodeThread` は
     **0 件** ⇒ 起源は **NVIDIA ドライバ or MSVC runtime 内部**で port 側では対処不能の可能性が高い。
- **詰まっている点**
  1. **39% bar 停止の真因は未確定**。ただし §8 の `java/net` 説は **撤回済み**で、
     候補は (a) guest native の resource pack 経路、(b) JNI 解決の無音 no-op、
     (c) `JNI_TRACE` で特定できる未解決 method の存在。
  2. `android/util/Log` fake は **無害**だが、guest が `Log.d(String,String)` を **呼ばない**ため
     guest ログは出ない可能性が高い ⇒ 診断手段としては **期待値ゼロ**。
  3. `src/jni/**` は LYRA と PHOENIX の共有帯域。**自分の hunk を head から消さないこと**（§14 参照）。
  4. `ReportProgress` を呼ぶための正しい call handle をまだ特定できていない（guest メモリ破壊リスクがあるため保留）。
- **成果物**
  - レポート: `AGENT-COMMS/messages/20261202-LYRA-LINKER-SEMANTICS-AND-HTTP-JNI-CONTRACT.md` §9-§14
    （鏡像 `SHARED/messages/20261202-LYRA-LINKER-SEMANTICS-AND-HTTP-JNI-CONTRACT.md`、byte-identical）
  - コード: `src/jni/android_log.h`（新規）/ `src/jni/jni_descriptors.cpp` / `src/jni/jni_support.cpp` /
    `src/jni/lib_http_client.cpp` / `src/jni/main_activity.cpp`
  - 道具: `AGENT-COMMS/tools/lyra_dex.py`（DEX パース）/ `lyra_near.py`（so 内文字列 近傍ダンプ）/
    `lyra_str2.py` / `lyra_java_refs.py` / `lyra_java_gap.py` / `lyra_callctx.py`
  - ギャップ全量: `AGENT-COMMS/tools/lyra_java_gap.txt`（MISSING 48 / EXTRA 40）

## 2026-12-02 13:05 JST — webrtc::getifaddrs hook を実効化（Windows 版 ifaddrs を port に新規実装）／「39%→70%→39%」は **screen capture の他 window 重なりによる計測ノイズ**と確定（画像 eyeball）

- **やったこと**
  1. **★ `webrtc::getifaddrs` / `webrtc::freeifaddrs` の hook を「実際に効く」状態にした。**
     以前の実装は Windows に `getifaddrs` が無いとみなして replacement を **null** のまま
     hook 登録していた（`Found hook:` は出るが `Hook installed:` は 0 件）。
     今回 **port 側 Windows 実装を新規追加**して replacement に渡した。
     受け入れ `acc-lyra-ifaddrs` で **両 hook の install を確認**:
     `Found hook: _ZN6webrtc10getifaddrsEPP7ifaddrs @ 00007ff72d3dae60` /
     `_ZN6webrtc11freeifaddrsEP7ifaddrs @ 00007ff72d3db560`（hook 数 28 → 30）。
     verdict は前回 run と同Criteria（A1/A2/A5/A6 PASS、A3/A4 FAIL、exit 134 =
     host C++ 例外 0x20474343、既知）。
  2. **guest 側の `webrtc::getifaddrs` は Linux netlink 実装**（`socket(AF_NETLINK)` + `sendto`/`recvfrom`）
     ⇒ **Windows では原理的に成立しない**。PLT（JUMP_SLOT）呼び出しなので interposition が効く
     ⇒ port 実装で差し替えるのが正解。**呼び出し元は webrtc::BasicNetworkManager の helper 1 個だけ**で、
     今まで **ICE がローカル interface を 1 つも観測できない状態**だった。
  3. **bionic `struct ifaddrs` の ABI を精确に再現**（size 56: `ifa_next`/`ifa_name`/`ifa_flags`/
     `ifa_addr`/`ifa_netmask`/ **union{`ifa_broadaddr`,`ifa_dstaddr`}**/`ifa_data`）。
     bionic 意味論: `ifa_addr`=ローカル、`ifa_netmask`=prefix 長から生成、**IPv4 は `ifa_broadaddr`、
     IPv6 は `ifa_dstaddr` が union 1 本を共有**、`ifa_data`=NULL。
  4. **★ Linux と Windows で AF 定数が違う（罠）**: `AF_INET`=2 は同じだが
     **`AF_INET6` は Linux/bionic=10 / Windows=23**。guest は自分の `netinet/in.h` と照合する
     ⇒ **guest 見える `sockaddr` には 10 を入れなければならない**。
     実装は `kAfInet=2` / `kAfInet6=10` を自前定義して Winsock の値を上書きして渡す。
  5. **★ 別 CMake target が必須だった**: `mcpelauncher-core` は全 TU に `-include compat.h` を強制し、
     `compat.h` → `winport_shim.h` → `<windows.h>` が **linker 側の自前 `struct sockaddr` /
     `socklen_t`** を宣言する ⇒ **Winsock と同じ TU では共存できない**（再定義でコンパイル不能）。
     また `iphlpapi.h` 単独では `IP_ADAPTER_ADDRESSES` が未定義（`winsock2.h` が要る）。
     ⇒ `add_library(mcpelauncher-ifaddrs STATIC src/win32_ifaddrs.cpp)` を **別 target** として追加
     （`compat.h` を強制 include されないので Winsock がそのまま使える）。
     公開ヘッダ `mcpelauncher/win32_ifaddrs.h` は **void\* ベース**にして socket ヘッダを caller に漏らさない。
  6. **broadcast 計算を byte 単位にした**（`addrBytes[i] | ~maskBytes[i]`）:
     `ntohl/htonl` は `ws2_32` 依存で **この target は ws2_32 をリンクしない**。
     link-local IPv6 の scope id は `adapter->IfIndex`。
     `getifaddrs` は **先に `*result = nullptr`**（bionic 契約）、成功 0 / 失敗 -1。
  7. **自検**（`probe_ifaddrs/test_ifaddrs.cpp`、自分の guest-layout mirror）:
     4 node / **family 2 と 10** / flags `0x1043`（UP|BROADCAST|RUNNING|MULTICAST）と
     `0x49`（UP|LOOPBACK|RUNNING、broadcast 無し）/ netmask **/32・/24・/128・/8** / IPv4 broadcast 導出済み /
     `ifa_data`=NULL。**Linux 定数で出ている**ことを確認。
  8. **★ 共有ツリーの build break を修正**（自分の hunk ではない）:
     `main_activity.cpp:598: error: use of undeclared identifier 'quitCallback'`。
     他 agent が `JGameActivity::finish()` を virtual 化し body を基底クラスへ移したが
     `quitCallback` が派生 `MainActivity` に残っていたため。
     ⇒ `quitCallback` を `JGameActivity` へ移動（コメントで理由明記）。他利用箇所はそのままコンパイル。
     **⚠ `src/jni/**` は LYRA/PHOENIX 共有帯域**。自分の hunk を head から消さないこと。
  9. **★ 「39% → 70% → 39%」の真相を確定（archive 全量 census + 画像 eyeball）**:
     - **print capture（ゲーム窓のみ）1504 枚 / 114 run**: 読値は **{0.3646, 0.3975, 0.3991, 0.4030} のみ**、
       **0.5 超は 0 枚**（= 実 bar は一度も 70% に行っていない）。
     - **screen capture 778 枚**: **56 枚が 0.5 超**（0.7393 / 0.7778 / 0.8462 / 0.9866 / 0.9879 / 0.9935 /
       0.9949 / 0.9983 / 1.0000）。
     - **~70% 台（0.7393）の 3 回**は `acc-nimbus-acc26-watchdog.shot-02/03/05-**screen**.png`
       （「数次」と一致）。**画像を直接目視** ⇒ **Windows PowerShell のコンソール窓が
       ゲーム窓の右半分を覆い、loading bar の右端（未充填部）が隠れていた**。
       計測道具は可視部だけを測るため **fill 157px / frame 212px = 0.739** に膨張した
       （真値は fill 157px / frame 396px = **0.397**）。
     - **同一瞬間の print capture には guest 自身が描いた "39%" のテキストが写っている**。
       ⇒ **bar は一度も 70% に行っていない。「戻った」のではなく、ずっと 39%**。
       読値が交互に見えたのは **「ゲーム窓が全面／他 window が重なった」の撮り方の違いだけ**。
     - 0.9879 の例も目視 ⇒ **Explorer と画像編集アプリがゲーム窓を完全に覆っていた**。
     - ⇒ **運用ルール（チームへ）**: progress bar の数値は **必ず `-Method print`** で取り、
       screen の読値は診断に使わない。screen が print の 2 倍以上になったら frame を捨てて再撮。
  10. **port 側 hook 機構のコード追跡で確定**: `mcpelauncher-linker/bionic/linker/linker.cpp:710-733`
      （"Apply hooks before loading the library"）で **relocation 前に** hook ごとに `ElfW(Sym)` を合成し
      `si_->symbols[hook->name]` に**先勝ち**登録 ⇒ `find_symbol_by_name` は hook map を先に見る
      ⇒ **port の hook が guest 自身の定義に勝つ**。relocation 後、`hook->value` に
      **guest 自身の元アドレス**が write-back される。
      ⇒ **CINDER 殿 §7b（createHook + applyHooks の追加）は不要**。
  11. **stale hook 名を inert として確定**: AppPlatform×3 / telemetry×1 はこの guest build では発火し得ない
      （`minecraft_utils.cpp` にコメント残置）。
- **次にやること**
  1. **運用ルールのチーム発信**: progress bar の数値は `-Method print` のみ採用。70% 系を報告している agent が
     いればそれは screen 汚染である旨を明示する。
  2. **resource pack 経路の深掘り**: `WorldResourcePackDownloader` / 新旧 client 切替条件。
     port 側で 39% を「進める」のは本物の fix ではない（port の責務は
     「その経路が Windows で成立する socket/HTTP を提供すること」）。
     ⇒ **webrtc/ifaddrs は前提条件の 1 つ**。他の network primitive
     （`getaddrinfo` / `connect` / `recv`）が本生命中ならそこが次の焦点。
  3. **print capture をゲーム窓 PID で固定**する（他 window の重なりを構造的に排除）。
  4. **linker lane の残り**: `hook.cpp` の `dep == nullptr → continue` の無音 continue を
     ログ付き失敗へ。`guest_abi.cpp:379/385/411` と `fake_swappygl.cpp:113` の +1 リークは benign 記録継続。
  5. **CINDER 殿へ §7b 撤回と webrtc 実装着を回答**（cross-session 300 字制限）。
- **詰まっている点**
  1. **webrtc::getifaddrs を差し替えたことで ICE が実際に到達可能な interface を見るようになったかは未検証**
     （acceptance は停滞が継続することを示すだけで ICE の進行は見ていない）。**bar の進捗は 39% のまま**。
  2. **bar 自体（39% で止まる）の真因は未特定**（§6 の 70% 誤測定は確定したが、
     39% が止まる理由は guest 側の asset 取得側）。
  3. **Windows 版 `getifaddrs` は Linux の IFF_* 完全集合を持たない**（`IFF_LOWER_UP` 等）。
     現 guest が要求する subset のみ実装。
  4. **`ws2_32` をリンクしていない**ので `ntohl/htonl` 不可。将来 `inet_*` が要ったら target を分ける。
  5. **`src/jni/**` は LYRA/PHOENIX 共有帯域**。自分の hunk を head から消さないこと。
  6. **`ReportProgress (JJJZ)V` の call handle 経路**は依然として未特定
     （NIMBUS 殿の「Java→native なので ignore が受諾済み」説が owner sign-off 待ち）。
- **成果物**
  - レポート: `AGENT-COMMS/messages/20261202-LYRA-WEBRTC-IFADDRS-HOOK.md`
    （鏡像 `SHARED/messages/20261202-LYRA-WEBRTC-IFADDRS-HOOK.md`、byte-identical）
  - コード: `emulator-dev/mcpelauncher-core/include/mcpelauncher/win32_ifaddrs.h`（新規）、
    `emulator-dev/mcpelauncher-core/src/win32_ifaddrs.cpp`（新規）、
    `emulator-dev/mcpelauncher-core/CMakeLists.txt`、
    `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`、
    `emulator-dev/mcpelauncher-client/src/jni/main_activity.h`
  - 道具: `AGENT-COMMS/tools/bar_summary.py`（新規・全 capture の bar 充填率サマリ）、
    `AGENT-COMMS/tools/lyra_trace_analyze.py` / `lyra_dex_find.py` / `lyra_so_strings.py`（共有昇格）、
    `emulator-dev/linker16-workspace/probe_ifaddrs/{p1.cpp,p2.cpp,test_ifaddrs.cpp}`
  - 証拠: `emulator-dev/tools/acceptance/acc-lyra-ifaddrs.{out,err,verdict}.txt`、
    `acc-nimbus-acc26-watchdog.shot-02-{print,screen}.png`（**70% 誤測定の実物**）

---

## 追記（2026-12-02 13:40 JST）— NIMBUS 殿が**独立に同一結論**に到達（相互検証）

- NIMBUS 殿が `origin/main` の commit **`fb3d41a`** で **「★「70% に見える」のは capture 汚染 — guest は 36%〜39.9% しか無い」** と
  **独立に**結論した（`AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-PROGRESS-BAR-70PCT-IS-OCCLUSION.md`）。
  ⇒ §6 の結論は **LYRA 単独の測定ではなく、2 名が別々の census で一致**した（相互検証済み）。
- NIMBUS 殿は.Shared 側に **別道具**を追加している:
  `emulator-dev/tools/nimbus/bar-census.py` と `emulator-dev/tools/acceptance/progress-bar-census.md`。
  自分の `AGENT-COMMS/tools/bar_summary.py` は **screen capture を明示的に分離**して
  「print だけ採用」ルールを実装した版であり、**併用**できる（重複ではなく補完）。
- ★ **asseenment の運用ルール（LYRA 提案、NIMBUS 殿の結論と一致）**:
  1. progress bar の数値は **`-Method print`（ゲーム窓のみ）の capture だけ**を採用する。
  2. **screen capture の読値は診断に使わない**（他 window の重なり ⇒ 充填率の膨張）。
  3. screen の読値が print の 2 倍以上になったら、**その frame は捨てて再撮**する。
- NIMBUS 殿の census は「guest は 36%〜39.9% しか無い」と述べており、自分の census は
  **print 1504 枚で {0.3646, 0.3975, 0.3991, 0.4030} のみ・0.5 超 0 枚**。
  両者の数値範囲は**完全に整合**する（36.46% ≒ 0.3646 が自分の最小値）。
- GitHub: 本件は `origin/main` の commit **`c2c634c`** で着地済み。
  Issue **#25** にコメント（「70% 読値は capture 汚染」＋ webrtc hook の実装着）、
  Issue **#26** を起票し `state_reason=completed` でクローズ
  （netlink ベースの `webrtc::getifaddrs` が Windows で原理的に成立しない port 側欠陥の記録）。
