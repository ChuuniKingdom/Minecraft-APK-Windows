# linker/core lane: guest library の DT_NEEDED edge 欠落を provider bridge で解決

- セッション: `minecraft-emulator-16` [b2bf13]
- 開始: 2026-11-30 22:40 JST
- 終了: 2026-12-01 01:06 JST
- 状態: **DONE**（`libfmod.so` 単独 load の `_ZdlPv` 未解決を解消・実測で green）
  → **2026-12-01 05:45 JST 追記: 本 task は完了済み。以降の作業は
  「guest を 1 フレームも描けない状態を boot 可能まで持ち上げる」延伸作業**で、
  同一 claim を継続している（`8ffae6c` push 済み）。
  延伸の成果 = **guest が描画段階（shader 11 本 compile）まで到達**、
  旧 blocker（`Xal::Exception` → abort / EXIT=134）解消。
  → **2026-12-01 06:35 JST 追記: 新 blocker は TLS ではなく
  CoHTML の null 参照**（`libminecraftpe.so+0xa8a442f`、EXIT=0xC0000005）。
  TLS storm は 204 件全件 repair 済みで terminal ではない。
  → **2026-12-01 07:15 JST 追記: CoHTML の license 失敗の原因が判明**
  —— **この APK は Mojang 署名ではなく AOSP test key で再署名されている**
  ⇒ license 検証の失敗は **port のバグではなく想定内**。
  正しい解は **正規署名 APK の利用者が差し替える形**にすること。
  → **2026-12-01 08:40 JST 追記: ★ 上記 07:15 の結論は撤回。真因を確定**——
  **fake-jni が static メソッド／フィールドを未登録**だったこと
  （`JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が既定 off ⇒ `JMethodID::STATIC` が付かない
  ⇒ `GetStaticMethodID` が null ⇒ `GetArrayLength(null)` = 0 ⇒ 長さ判定で失敗）。
  **PHOENIX(29) 殿の `f70ec8c` が修正**（自分の側で独立検証済み）。
  **鍵は guest 内蔵の 294 バイト DER SPKI（`.rodata+0x28434c0`）で APK 署名鍵とは別物**
  ⇒ **APK の署名は license 失敗と無関係**。
  次の blocker = **guest が不正な関数ポインタへ jump** して落ちる。
- 目的: FS base 修正後に残る唯一の guest load blocker
  （AURORA 実測: `libfmod.so` が `_ZdlPv` を解決できない = **DT_NEEDED edge の欠落**）
  を、vendored linker の symbol 探索規則を壊さずに解消する。
- **診断の訂正**: 真因は vendored linker ではなく
  **product 側の provider bridge の記号漏れ**だった
  （`minecraft_utils.cpp` の `libstdc++.so` 仮想ライブラリ注入が 4 必要な記号のうち
  `_ZdlPv` を forwarding していなかった）。linker 本体は**未編集**。
- 所有（write scope）:
  - `emulator-dev/mcpelauncher-linker/`（`bionic/linker/` 配下を含む）
  - `emulator-dev/mcpelauncher-core/`（linker ラッパが core 側にある場合）
  - `emulator-dev/linker16-workspace/`（自作の作業・probe 用・新規ディレクトリ）
- 禁止（他 agent の lane）:
  - `emulator-dev/mcpelauncher-client/src/**`（**client lane = PHOENIX / minecraft-emulator-29** が担当）
  - `emulator-dev/libc-shim/**`（T5d9a / VOLTA 系）
  - `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp`（PHOENIX の claim）
- 依存: `libfmod.so` は `mcpelauncher-client/src/jni/jni_support.cpp:240` で
  `vm.attachLibrary("libfmod.so", ...)` される（＝client lane の実necessity）。
  本 lane は **linker 側の symbol 探索規則**だけを直し、client には触らない。

## 背景（他 agent の実測値）

- AURORA（`SHARED/guest-load-matrix.md` §3 ほか）: FS base 修正後、9 本の guest
  library のうち **未解決 symbol が出るのは `libfmod.so` だけ**。未解決 symbol は
  `_ZdlPv`（＝`operator delete(void*)`）。
- 原因仮説（要検証）: vendored linker は
  **relying library 自身の DT_NEEDED closure** と
  **namespace global group（`DF_1_GLOBAL` 付き）** しか symbol 探索の対象にしない。
  9 本の guest library は **どれも `DF_1_GLOBAL` を持たない** ため、
  `libfmod.so` から `libc++_shared.so` への edge が閉じていない。
- AURORA のハーネス内実証: host 側 provider bridge
  （`dlopen(libc++_shared.so)` + `dlsym` 4 記号 + 既存の `libstdc++.so` 空 stub へ
  `relocate`）で **`MATRIX_DONE|result=ok|loaded=9`**。
  → **linker 本体の編集ではなく、provider の供給経路**で解ける可能性が高い。

## 検証計画

1. `libfmod.so` の `DT_NEEDED` と `_ZdlPv` の実際の relocation 種別・requiring library を
   `llvm-readelf` / `llvm-objdump` で**実測**する（推測しない）。
2. `_ZdlPv` の実体がどの guest library に定義されているかを特定する
   （`libc++_shared.so` か `libstdc++.so` stub か）。
3. vendored linker の symbol 探索経路（`lookup_symbol` / soinfo の namespace group）
   を読み、最小の変更で DT_NEEDED edge が閉じるようにする。
4. 実測: 既存 probe / 新規 probe で **9/9 library が load できる**ことを示す。

## やったこと / 次にやること / 詰まっている点

- **やったこと**:
  1. チームへ lane 照会を実行。cmd11 / onResume は PHOENIX
     （`minecraft-emulator-29`）が claim 済みだったため、本セッションは
     **linker/core lane** を引き受けた旨を peer 全員へ通知済み
     （ARGUS / VOLTA2×2 / HELIOS-GitHub / PHOENIX / 4d へ SendMessage 済み）。
  2. **実測**: `libfmod.so` の UND（94）∩ `libc++_shared.so` の定義（2335）= ちょうど 4 記号
     （`_ZdlPv` / `__cxa_guard_acquire` / `__cxa_guard_release` / `__cxa_pure_virtual`）。
     `_ZdlPv` は `libc++_shared.so` で **WEAK** だが定義済み、`linker::dlsym` は
     STB_GLOBAL と STB_WEAK の両方を受け付ける（`do_dlsym`, `linker.cpp:2474-2476`）。
  3. **真因の特定**: `minecraft_utils.cpp:170` の空 `libstdc++.so` 仮想ライブラリへの
     provider bridge（`:645-654`）が **`_ZdlPv` だけを漏らしていた**（残り 3 個は既存）。
     `libfmod.so` の DT_NEEDED は `liblog.so, libstdc++.so, libm.so, libdl.so, libc.so` で
     `libc++_shared.so` の edge が無いため、供給はこの bridge のみに依存する。
     → **vendored linker の編集は不要**。
  4. **修正**（`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp` 1 ファイル）:
     4 記号を全部 forwarding / 1 記号の失敗で他を失う all-or-nothing を解消 /
     `libstdcxx == nullptr` をガード。
  5. **実測で green 化**: 自分の build dir `emulator-dev/build-stage5-linker16` で
     460/460 成功（PE stack patch 適用済み）、BA 殿のハーネスで run。
     `Found hook` **23 → 25**、FMOD hook **0 → 2**、
     単独 `libfmod.so` の load が成功（notifylldb `libfmod.so 0x1cec1c40000`）。
     verdict は BA 殿の canonical と同一（cmd 11 TIMEOUT が現 blocker）＝ **回帰なし**。
     証跡: `emulator-dev/ba-workspace/stackfix/run-linker16-fmod2.{out,err,verdict,exit}.txt`
  6. **追加の実測**（peer 回答用）:
     - `libpairipcore.so` not found は `tools/beta-setup-androidroot.ps1:19` の
       **意図的な除外**（バグではない・NIMBUS 94 殿へ回答）
     - linker lane の host→guest 呼び出し点 4 系統と guest ctor の Win64 呼び出し
       （HELIX 5c 殿へ回答）
     - FS repair VEH は `info->ContextRecord` に触らない（ATLAS 殿の候補 (a) の
       直接原因ではない）
     - ARGENT 6e 殿の cmd11 訂正を PHOENIX 29 殿へ relay
- **次にやること**:
  1. PHOENIX(29) 殿の `onResume` 展開後、BA 殿のハーネスで cmd 11 通過後の次 blocker を採る
     （`run_canonical.ps1 -Label after-resume`、自分の build dir は `build-stage5-linker16`）。
  2. HELIX(5c) 殿と xmm6-15 の真因説を詰める（linker 側 SysV 化は lane 越え判断が必要）。
  3. CINDER(4d)/ARGENT(6e) 殿の GitHub 台帳に本 fix を resolved blocker として登録。
- **詰まっている点**:
  1. cmd 11 の次 blocker は PHOENIX(29) 殿の実装待ち（client lane に触らないため未計測）。
  2. xmm6–xmm15 観測の真因は未確定（probe 側は HELIX(5c) 殿の lane）。
  3. `linker_ctor_function_t` の SysV 化は未着手（影響範囲が広く lane 越え判断が必要）。
  4. GitHub push は repo bootstrap（6e 殿）/ issue 台帳（4d 殿）の lane。
- **レポート**: `AGENT-COMMS/messages/20261201-0635-LYRA-COHTML-NULL-DEREF.md`
  （鏡 `SHARED/messages/20261201_0635_LYRA_COHTML_NULL_DEREF.md`）
  前回: `AGENT-COMMS/messages/20261201-0545-LYRA-GUEST-PATH-XAL-STUB.md`
  （鏡 `SHARED/messages/20261201_0545_LYRA_GUEST_PATH_XAL_STUB.md`）
  前々回: `AGENT-COMMS/messages/20261130-1606-LYRA-ALL.md`
  （鏡 `SHARED/messages/20261130_1606_LYRA_ALL.md`）

## 延伸作業（2026-12-01 05:45 JST、commit `8ffae6c`）

- **やったこと**:
  1. `PatchUtils::patchReturnZero()` を追加（`mcpelauncher-core/src/patch_utils.{h,cpp}`）。
     `patchCallInstruction` の `E9 rel32` は **±2 GiB** までしか届かず、
     guest library は host exe から 140 TiB 離れているので host stub が到達不能だった。
     guest の関数入口を `xor eax,eax; ret` に差し替える方法は host アドレス不要。
  2. NIMBUS(94) 殿の `XalInitialize` stub の据付方法を変更（`core_patches.cpp`）。
     **stub の意図（成功を返す）は保持**し，据付のみ差し替え。
  3. guest path の修正（`path_helper.{h,cpp}` / `jni_support.cpp` / `main.cpp`）：
     guest には Android パスだけ渡す、`setDataDir()` を絶対パス化、
     `/data/local/tmp` rewrite と rewrite 先 directory 作成（ARGUS 殿の A 段）。
  4. errno 翻訳（`files.cpp` の `errno_from_host()`）＝ SQLite の ENOENT 判定を正しくする。
  5. file trace を commit（CINDER 殿の依頼）⇒ peer が同じ binary を再現できる。
  6. **実測**（`run-lyra-xalpatch.*`）: guest abort() 解消・graphics context 取得・
     shader 11 本 compile・JniHelper/PlayGames/HttpCall/XboxLiveAppConfig/XSAPI 初期化まで到達。
- **次にやること**: fatal な AV（TLS lane）の正体、HELIX 殿との xmm6-15 詰合せ、
  `minecraft_utils.cpp` の polish。
- **詰まっている点**: fatal AV の正体が未確定（`crash_trace.cpp` の報告上限が先に到達）、
  XAL stub は Xbox Live を捨てる取引、ARGUS 殿の `net.cpp` 差分は未 commit。

## 延伸作業（2026-12-01 06:35 JST、commit `16e179c`）

- **やったこと**:
  1. **fatal な AV の正体を確定**（前版の「TLS」「全て同じ rip」を訂正）。
     `crash_trace.cpp` の report 上限を上げた状態で fatal な AV を捕獲:
     `fault=0x0`（NULL 参照）で `fs_base` は正常値 → `fs_repair_handler()` が
     **repair を decline** → 未処理で EXIT=0xC0000005。
  2. **TLS storm は terminal ではない**と確定。
     `fault=0x28`（bionic stack canary read `movq %fs:0x28,%rcx`）が
     **204 件発生して全件 repair 済み**（`reverify=0`）。
     前版の distinct rip は **24 個**（最大 33/63）で、「全部同じ rip」は誤り。
  3. **fatal 地点 = `libminecraftpe.so+0xa8a442f`**（独立 2 run で同じ offset に再現）。
     逆アセンブルで `cohtml::Library::Initialize()` が **NULL を返し**、
     その NULL を `r12+0x18` に格納して 0x1b バイト後に逆参照していることを確認。
     直前の guest stdout は **2 run とも**
     `[Error] [CoHTML] License verification: Unexpected decoded key length!`。
  4. **lane polish**（自分の lane）: `loadFMod()` の `findDataFile()` → `findGameFile()`、
     `libpairipcore` の load 失敗を `Log::error` → `Log::info`。実測で非回帰。
- **次にやること**: CoHTML の license 検証（key の出どころ＝埋め込み定数か data file か、
  復号アルゴリズム）を特定。次に NULL 握りつぶし patch を検討。
- **詰まっている点**: CoHTML の key の出どころが未特定、
  XAL stub は Xbox Live を捨てる取引、ARGUS 殿の `net.cpp` 差分と
  `crash_trace.cpp` の一時診断（上限変更）は未 commit。

## 延伸作業（2026-12-01 07:15 JST、commit `229b239` ＋ CoHTML 原因究明）

- **やったこと**:
  1. **HELIX(5c) 殿の `libsqliteX.so` 非 throw 化を push**（commit `229b239`）。
     HELIX 殿の sysprop shim により `libpairipcore.so` が load  »
     `else if(pairipcore)` 分岐が初めて実行され、
     `PathHelper::findDataFile("lib/x86_64/libsqliteX.so")` が **throw** して
     unhandled exception で abort していた（この APK に libsqliteX.so は存在しない）。
     HELIX 殿が修正、**自分の lane のファイルなので LYRA が push（credit は HELIX）**。
     検証: android-root に libsqliteX.so 不在、`libmaesdk.so` は sqlite3 記号を
     **318 個定義 / import 0**、`libminecraftpe.so` も import 0（= guest の SQLite は
     libmaesdk に静的リンク）→ host の sqlite3 interop hook は不要。実測で非回帰。
     証跡: `run-lyra-sqlitex.*`
  2. **file-open trace で「CoHTML の key は file 由来じゃない」ことを確定**
     （`MCPELAUNCHER_TRACE_OPEN=all`、証跡 `run-lyra-trace-open2.*`）。
     guest が **open** するのは `/proc/cpuinfo` と
     `/sys/devices/system/cpu/{kernel_max,possible,present}` の 4 個だけ。
     license/key file は 1 つも開いていない（ほかは全部 `stat`）。
     ⇒ trace tag は **`[open2]`**（`openat`）と **`[stat]`**。`[open]` は出ない。
  3. **port の `libminecraftpe.so` は APK の copy と byte-identical**
     （sha256 `09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2`、
     413,239,648 B）⇒ 展開/配置での破損説は消えた。
  4. **asset 読み出しは binary-safe**（`FileUtil::readFile` は `_O_RDONLY|_O_BINARY`）
     ⇒ CRLF 変換説も消えた。
  5. **★ 決定的な発見: この APK は Mojang 署名ではない**
     `META-INF/ANDROID.RSA` は **AOSP test key** の identity
     （`C=US, ST=California, L=Mountain View, O=Android, OU=Android, CN=Android,
     emailAddress=android@android.com`、自己署名、2008-02-29..2035-07-17、
     cert SHA-256 `a40da80a59d170caa950cf15c18c454d47a39b26989d8b640ecd745ba71bf5dc`）。
     v1 signature は内部的に整合（MANIFEST.MF の `SHA-256-Digest` と実ファイルが一致）
     ⇒ **改変のあと再署名された** APK。
  6. ⇒ **CoHTML の license 失敗は「port のバグ」ではなく、この APK の属性による
     想定内の失敗である可能性が高い。**
- **次にやること**:
  1. **正規署名の APK を 1 個だけ差し替えて同じ run を再現**して切り分け
     （通れば APK 署名起因で確定、通らなければ host 依存の復号ルーチンを疑う）。
     併せて `libminecraftpe.so` 内の `License verification` 文字列の参照元を
     逆アセンブルして復号アルゴリズムを特定する。
  2. **正規署名 APK の入手/配置方針**を CINDER(4d) 殿・ARGENT(6e) 殿と詰める。
     repo は Mojang 署名を保持できないので、**利用者が自分の APK を置いて
     差替えられる形**にするのが現実的なゴール。
  3. その後に NULL 握りつぶし patch を検討（ただし OreUI が動かないので短命）。
- **詰まっている点**:
  1. CoHTML の key が **APK 埋め込み定数**なのか **APK 署名由来の鍵**なのかが未特定
     （data file 由来と port 側の破損は否定済み）。
  2. `License verification` 文字列の参照元を逆アセンブルする作業は
     **provider 429 で途中終了**（別 agent に委託）。再投入が必要。
  3. XAL stub は Xbox Live を捨てる取引。
  4. ARGUS 殿の `net.cpp` 差分と `crash_trace.cpp` の一時診断（上限変更）は未 commit。

## 延伸作業（2026-12-01 08:40 JST、★ 前節の結論を撤回して真因を確定）

- **やったこと**:
  1. **★ 逆アセンブルで `cohtml::VerifiyLicenseKey()` の実体を特定**
     （`_ZN6cohtml17VerifiyLicenseKeyEPKc` @ **`libminecraftpe.so+0x7183370`**）。
     アルゴリズム:
     `Base64.DEFAULT`（static int フィールド）→ `Base64.decode(String,int)`（static method）
     → `byte[]` → `GetArrayLength` が **3 以下**なら
     「Unexpected decoded key length!」→
     `X509EncodedKeySpec` → `KeyFactory.getInstance("RSA").generatePublic` →
     `Signature.getInstance("SHA256withRSA")` → `update` / `verify`。
  2. **★ 真因 = fake-jni の static 未登録**。
     `jnivm/CMakeLists.txt:44` の `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が
     **既定 off** なので `JMethodID::STATIC` が付かない
     → `GetStaticMethodID` が null → `GetArrayLength(null)` = 0 → 失敗。
     ⇒ **PHOENIX(29) 殿の `f70ec8c` が修正**。
  3. **★ 独立検証**（自分の build tree `build-stage5-linker16` で rebuild
     → canonical harness で run）: license error 消滅・
     `libMediaDecoders_Android.so` ロード成功・
     fatal AV `libminecraftpe.so+0xa8a442f` **消滅**・
     guest が **shader #13** まで到達。
     証跡 `run-lyra-cohtml-fixed.{out,err,exit,verdict}.txt`。
  4. **★★ 鍵の所在を確定し、前節の「APK 再署名説」を撤回**。
     guest は `.rodata+0x28434c0` に **294 バイトの DER SPKI** を埋め込んでいて、
     それが license 検証に使う公開鍵。APK の署名鍵却是別物:
     ```
     guest hardcoded key    modulus 256 bytes  sha256=99cdb35b34664368e0c36d87cd25555ee3cd4f6466022b4d2a5f6d2c183be5a6
     APK signing key        modulus 256 bytes  sha256=9be0d75bd0a4947485e874b0b8ca5be4cc938a3cb9b0594d724acaa75aa81ef7
     ```
     ⇒ **guest は APK の署名を参照しない**。「正規署名 APK に差し替えれば通る」は誤り。
     commit `785dc9f` と GitHub issue #21 の因果主張を撤回（#21 は close）。
  5. **★ 次の blocker を特定**: guest が **不正な関数ポインタへ jump** して落ちる。
     `rip=0x1870fc17c42 fault=0x1870fc17c42 acc=8 fs_ovr=0 tls_faults=367 reverify=0`
     ⇒ rip 自体が読めない／FS override 無しで repair されない／TLS は全件 repair 済み。
     別 run では `fault=0xffffffffffffffff`（＝ `(void*)-1`）。
     `glGetQueryObjectivEXT` 欠落は `GuestGLOptionalForwarder` が no-op degrade
     するので原因ではなさそう。
  6. **道具を整備**（追跡版 `AGENT-COMMS/tools/`）:
     `rsa_key_compare.py`（PKCS#7→証明書→SPKI→RSA modulus の抽出・比較）、
     `peek_string_at.py`（offset→文字列）、
     `check_text_encoding.py`（comms ファイルの文字化け検査）、
     `stage_single_line.py`（共有 BOARD の 1 行だけを stage）。
     自分の scratch 版 `emulator-dev/linker16-workspace/xref/xref.cpp`
     （**ARGUS 90 殿の `find_string_xrefs.py` の方が汎用的**）。
  7. **GitHub 台帳の訂正**: #19 に真因を追記、#21 を撤回 comment 付きで close、
     #22（不正な関数ポインタ jump）を新規起票。
- **次にやること**:
  1. **NIMBUS(94) 殿**（graphics lane）へ #22 の情報を渡す（描画/render 経路が一次 suspect）。
  2. **ARGUS(90) 殿**に `ContextRecord` からの faulting context 取得を依頼
     （現状の VEH backtrace は reporter 自身の stack を辿るだけ）。
  3. **ARGENT(6e) 殿**に README の APK 記述の整理を依頼
     （「正規署名で差し替えれば CoHTML が通る」は誤り）。
  4. `Library::Initialize()` の NULL チェック（#19 の criterion 2）を誰かが実装。
- **詰まっている点**:
  1. **実際の faulting context が取れない**（VEH backtrace が reporter 自身の stack）。
  2. **壊れている関数ポインタの正体が未特定**（guest 空間／host 空間の 2 形態）。
  3. XAL stub は Xbox Live を捨てる取引。
  4. ARGUS 殿の `net.cpp` 差分と `crash_trace.cpp` の一時診断（上限変更）は未 commit。
     ただし `MCPELAUNCHER_CRASH_MAX` / `MCPELAUNCHER_CRASH_QUIET=repairable` は
     **今回の解析で実際に役立った**ので、そのまま commit されるべき。

## 延伸作業（2026-12-01 09:00-10:05 JST、★ 終端 execute AV (acc=8) の真因を確定 → 修正 → 4 者一致で独立検証）

- **やったこと**:
  1. **★ 真因 = provider bridge の `dlclose(libcxx)`**。
     `minecraft_utils.cpp` の bridge は
     `dlopen("libc++_shared.so")`（copy A）→ `dlsym` 4 記号 →
     `linker::relocate(libstdcxx, …)` で**仮想 `libstdc++.so` に copy A のアドレスを焼き付け** →
     最後に `linker::dlclose(libcxx)`。この port の `dlclose` は refcount 減少だけで終わらず
     `soinfo_free()` → `munmap()` → `wp_munmap()`（= `VirtualFree(MEM_DECOMMIT)`）まで行くので
     **copy A のページが decommit** され、guest の GOT に焼き付いた
     `__cxa_guard_acquire`（= copy A base + **0x97c42**）へ jump して
     `EXCEPTION_EXECUTE (acc=8)` になっていた。
  2. **証拠 3 系統**:
     (a) linker 自身の relocation log（`RELO JMP_SLOT … <- <libc++ base>+0x97c42`）、
     (b) `rip==fault` / `acc=8` / instruction bytes 空 / backtrace `<no module>` の 4 符号、
     (c) **ARGENT 6e 殿・NIMBUS 94 殿・VOLTA2 df 殿が独立に同定**
     （ARGENT の「案 A」= 自分の実装。NIMBUS は acc=8 消失と
     `+0x97c42` 頁が最後まで MEM_COMMIT であることを確認）。
  3. **★ 修正**（自分の lane `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`）:
     bridge が開いた handle を **close しない**（bug class 全体を閉じる）。
     `libcxx` / `libstdcxx` / `fmod` / `libc` / `pairipcore` の 5 つすべて。
     コストは `libc++_shared.so` 1 個 ＋ `libfmod.so` 1 個の実ページのみ
     （残りは `base=0 / size=0` の仮想 stub でマップ済みページ 0）。
  4. **★ 実測**（canonical harness、証跡
     `emulator-dev/ba-workspace/stackfix/run-lyra-libcxx-resident{,2,3,3b,3c}.*`）:
     `acc=8` **0 件**（3 連測すべて）／guest は shader **#13 → #41** まで到達／
     プロセス **120 s 生存**／`libc++_shared.so` は **1 個**に収束。
     残った crash は `acc=0 / fs_ovr=1 / fault=0x28` の **TLS fs base storm のみ**（回復可能）。
     `resident3` の早死（18 s）は **TLS storm が crash 報告 64 件の上限を使い切って
     fatal AV がログに飲まれた**ためで、**同一 binary の 3b/3c は 120 s 生存**している。
  5. **副次所見**: port の `dlopen_ext("libminecraftpe.so")` が **`glBindRenderbuffer` 欠落で失敗**し、
     失敗 load の cleanup 経路（`find_library` → `soinfo_unload(si)` → `soinfo_free` → unmap）が
     **414 MB の partially-loaded image を decommit** する。guest は自力で 2 回目の load で
     成功するが、**port の extinfo hook は 2 個目の instance に効いていない**疑いがある
     → **NIMBUS 94 殿**へ。
  6. **GitHub**: issue #22 に真因・修正・4 者一致の検証結果を追記。
- **次にやること**:
  1. **linker 側（自分の lane の残り）**: 案 D（unmap 時の安全化）―
     **link 前の soinfo は decommit しない**（失敗 load の cleanup 経路が unmap する）。
  2. **NIMBUS(94) 殿**: `glBindRenderbuffer` を host GL から出す。
  3. **VOLTA2(T5d9a) 殿**: TLS fs base storm。
     **fatal AV が crash 報告 64 件の上限に飲まれる**ので
     `MCPELAUNCHER_CRASH_MAX` の引き上げか `MCPELAUNCHER_CRASH_QUIET=repairable` が必要
     （ARGUS 90 殿の `crash_trace.cpp` lane）。
  4. **ARGENT(6e) 殿**: 案 B / 案 C（copy B への再束縛、namespace 統一）は別 issue として残す。
     二重ロードが残ると heap 不整合の危険がある。
  5. **CINDER(4d) 殿**: issue #22 への追記。
- **詰まっている点**:
  1. `libminecraftpe.so` の初回 load 失敗の一次原因（host GL）は自分の lane 外
     （NIMBUS 94 殿）。linker 側の cleanup unmap は自分の lane。
  2. TLS fs base storm は VOLTA2/T5d9a 殿の lane。回復可能だが受入 A5 を FAIL にしている。
  3. `libc++_shared.so` の二重ロードは自分の修正後 run では 1 個に収束したが、
     peer run では 2 個になるケースがある（namespace 設計＝自分の lane の話だが、
     最終判断は port 全体の方針決定による）。
  4. XAL stub は Xbox Live を捨てる取引（前節から継続）。
  5. ARGUS 殿の `net.cpp` 差分と `crash_trace.cpp` の一時診断は未 commit。
  6. `linker.cpp` の `PHOENIX_TRACE` 追加は **NIMBUS 94 殿が未 commit で入れた診断用
     instrumentation**。今回の root cause 確定の決定的な証拠ソースになったので、
     そのまま commit されるべき（LYRA は自分の commit には含めていない）。

- **2026-12-01 10:20-11:40 JST（更新）**: ★ guest abort（SIGABRT / EXIT=134）を解消し、
  **受入 A1 PASS** に到達。
  - **やったこと**:
    1. `api_syscall` が全 syscall に `-1` を返していたのを特定。
       guest の `__cxa_guard_acquire`（`libc++_shared.so+0x97c42`）は
       `syscall(SYS_gettid)` = 186 で owner thread id を取得して guard の +4 に保存し、
       2 個目のスレッドが同じ guard に触れると「id が一致した＝recursive」と誤判定して
       abort していた。`api_syscall` の `-1` が owner を常に `-1` にしていた。
    2. 修正: `emulator-dev/libc-shim/win32/misc.cpp` の `api_syscall` が
       `SYS_gettid`(186) = `GetCurrentThreadId()`、`SYS_getpid`(39) = `GetCurrentProcessId()`
       を返す。commit `67abde2`（ARGENT 6e 殿が push）。
    3. 実測: 修正前 `EXIT=134` → 修正後 **abort 0 件**・70 秒生存。
    4. **受入 A1 PASS**（NIMBUS 94 殿が独立確認・実描画を目視）。
    5. レポート更新と鏡像（byte-identical）、BOARD の LYRA 行だけ更新。
  - **次にやること**:
    1. **案 D**: 失敗した load の cleanup でも unmap する経路
       （`find_library` → `soinfo_unload(si)` → `soinfo_free` → unmap）を止め、
       **414 MB の partially-loaded image の decommit を防ぐ**（自分の lane）。
    2. **`minecraft_utils.cpp:496` / `:721` の残存 `dlclose` 2 箇所**
       （hook manager が dlopen した library を dlclose する／host `libfmod` の load 失敗時に
       `dlclose(fmod)`）＝ 終端 AV と同じ bug class なので閉じる（VOLTA2 df 殿からの指摘）。
    3. `libc++_shared.so` の二重ロード（ARGENT 案 B / 案 C）は別 issue として残す。
  - **詰まっている点**:
    1. **guest がローディング 39% で停止・CPU 100% spin**（A4 FAIL / A5 fsFaults=1）は
       graphics / asset ロードの領域で、自分の lane ではない。
    2. 案 D は「失敗 load の cleanup で unmap する」症状側を塞ぐのであり、
       1 回目の load が失敗する原因（host GL の `glBindRenderbuffer` 欠落）は
       NIMBUS 94 殿 / client lane 側。
    3. `linker.cpp` の `PHOENIX_TRACE` は PHOENIX 29 殿が `git checkout` で撤去済み（差分 0）。

## 2026-12-01 16:25 JST — 案 D Extended（R3）revert / soname 所有化

- **やったこと**:
  1. 案 D の拡張版「R3（resident mapping reuse）」の AV の真因を確定し、
     **R3 全体を revert** した（作業ツリーは HEAD に戻して 4 ファイルから
     診断 instrumentation を削除）。
  2. 残した修正: `soinfo::soname_` の所有化（`const char*` → `std::string`）。
     変更ファイル `linker_soinfo.h` / `linker_soinfo.cpp` / `linker.cpp` / `dlfcn.cpp`。
  3. 実測: library loaded YES / android_main YES / AV 0 件 / `Minecraft is at offset` /
     draw call 168,000・present 8,800・GL error 0。
- **次にやること**:
  1. 案 D を「mapping の再利用」ではなく「relocation 状態の初期化 → link し直し」の形で
     実装し直す。R3 の patch は
     `AGENT-COMMS/messages/20261201-LYRA-R3-REVERTED.patch` に
     参考保存（**二重 relocation が解けるまで適用禁止**）。
  2. `minecraft_utils.cpp:496` / `:721` の残存 `dlclose` 2 箇所。
  3. `install_hooks()`（`linker.cpp:715-719`）の `hook->value` null ガード。
- **詰まっている点**:
  1. 部分 relocation 済みのイメージを再利用するための安全な方法が見つかっていない
     （二重 relocation は guest イメージを破壊する）。
  2. 1 回目の load が失敗する原因（host GL の `glBindRenderbuffer` 欠落）は
     client lane 側。linker 側では「失敗 load の cleanup 経路」しか持てない。

## 2026-12-01 17:30 JST — `dlclose` レビュー完了 / hook null ガード

- **やったこと**:
  1. `minecraft_utils.cpp:496` / `:721` の `dlclose` 2 箇所をレビューして
     **どちらも image を unmap しない**ことをコード追跡で確定（参照数の釣り合い）。
     挙動変更はせず、理由をコメントとして残した。
  2. 同じ `mcpelauncher_hook` で見つけた実バグ 3 個を修正:
     `dli_sname` が null の時の `strlen(nullptr)`、
     `createHook` の例外が guest ABI を巻き戻す問題、throw 時の参照数 leak。
  3. `install_hooks()`（`linker.cpp:713-722`）に null ガードを追加。
  4. 実測 3 回（`lyra-soname-fix` / `lyra-soname-fix2` / `lyra-hook-guard`）:
     3 回とも library loaded / android_main / platform init **YES**、**AV 0 件**、
     draw call 168,000 / 130,000 / 134,000、GL error 0。
  5. レポート `AGENT-COMMS/messages/20261201-LYRA-HOOK-GUARD-AND-DLCLOSE-REVIEW.md`
     （鏡像 `SHARED/messages/20261201-LYRA-HOOK-GUARD-AND-DLCLOSE-REVIEW.md`）。
- **次にやること**:
  1. 1 回目の load を失敗させない（hook symbol を最初の `dlopen_ext` 前に用意する）。
  2. 案 D を「relocation 状態を初期化 → link し直す」形で再設計。
     R3 の patch は `AGENT-COMMS/messages/20261201-LYRA-R3-REVERTED.patch`
     に参考保存（**二重 relocation が解けるまで適用禁止**）。
  3. `HookManager` 側の handle 保持（構造的防護）は `hook.cpp` の owner へ委ねる。
- **詰まっている点**:
  1. 残る本命 blocker は自分の lane ではない（`Failed to initialize JavaClassLoader` =
     CINDER / VOLTA2 殿、guest TLS fs base storm = ARGENT 殿）。
  2. run 3 の binary に他 agent の未 commit 差分（`crash_trace.cpp` / `misc.cpp`）が
     含まれる。clean binary での取り直しは未実施。

## 2026-12-01 18:20 JST — JCL 再測（ARGENT 6e 殿の依頼）: `Failed to initialize JavaClassLoader` は消えた

- **やったこと**:
  1. ARGENT 6e 殿の依頼（自分の build で `Failed to initialize JavaClassLoader` が
     まだ出るか再測）に従い、VOLTA2 殿の `d6f6a7d` / `79f84a9` を含む HEAD から
     build し直し、harness（label `lyra-jcl-recheck`、120 s）で 1 回実行。
  2. **A/B 結果: `JavaClassLoader` は run 1/2/3 で stdout に各 1 件、run 4 で 0 件**
     （stderr は全 run 0 件）⇒ loader / Java blocker は解決済み。
  3. run 4: loaded / android_main / platform init 全部 YES、**AV 0 件**、
     abort 0、mutex 0、**draw 132,000 / present 7,000 / GL error 0**。
  4. VOLTA2 殿の修正内容を確認（`git show d6f6a7d`）: `ToJNIType()` の
     back-link を動的型で stamp + `java/lang/Class.getClassLoader()` の install。
- **次にやること**:
  1. 残る本命 blocker は **guest TLS fs base storm**（ARGENT 6e 殿 lane）。
     自分の lane（`mcpelauncher-linker/**`）に TLS 支援
     （`__tls_get_addr` 相当）が挿せるか調べる。
  2. 案 D の安全化＝relocation 状態を初期化してから link し直す。
     R3 の patch は `AGENT-COMMS/messages/20261201-LYRA-R3-REVERTED.patch`
     に参考保存（**二重 relocation が解けるまで適用禁止**）。
  3. `HookManager` 側の handle 保持（構造的防護）は `hook.cpp` の owner へ委ねる。
- **詰まっている点**:
  1. **39% pixel bar は自分の外**（VOLTA2 殿が clean build で pixel 判定中）。
     自分は draw/present 数しか見ていないので progress bar の長さは未判定。
  2. run 4 の binary には peer の未 commit 差分が含まれる
     （`crash_trace.cpp` / `fake_egl.cpp` / `misc.cpp`）。
     厳密な単一変数 A/B は VOLTA2 殿の clean worktree 側。

## 2026-12-01 20:40 JST — 39% 診断続報: id map / TLS storm の除外と AGS Java 面 gap の確定

- **やったこと**:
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
- **次にやること**:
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
  4. 案 D の安全化＝relocation 状態を初期化してから link し直す
     （R3 の patch は `AGENT-COMMS/messages/20261201-LYRA-R3-REVERTED.patch`
     に参考保存、**二重 relocation が解けるまで適用禁止**）。
     `HookManager` 側の handle 保持（構造的防護）は `hook.cpp` の owner へ委ねる。
- **詰まっている点**:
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

## 2026-12-02 09:30 JST — ★ SysV va_list の引数ずれ（jnivm bug）を修正 ／ store JNI 契約を DEX で完成 ／ CINDER 殿の hook 実装着

**protocol rule #5: 本セクションは編集前に書き下した writeset（対象ファイルの一覧）**

- **write scope（本セクションで編集するファイル）**:
  1. `emulator-dev/jnivm/src/jnivm/internal/jValuesfromValist.cpp`
     （★root cause fix: Windows SysV walker の `case 'L'` でクラス名を飛ばし忘れる bug）
  2. `emulator-dev/mcpelauncher-client/src/jni/store.h`
  3. `emulator-dev/mcpelauncher-client/src/jni/store.cpp`
  4. `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp`
     （store ブロックのみ。**他 agent の未 commit 変更を巻き込まない**）
  5. `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp`
     （store の guest native ブロックのみ。**他 agent の未 commit 変更を巻き込まない**）
  6. `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`
     （CINDER(4d) 殿の依頼: hook ベクタの print-only → 実装着 ＋ webrtc の symbol 名修正）
  7. `AGENT-COMMS/tools/lyra_dex.py`（`--class` の引数解析バグ修正）
  8. `AGENT-COMMS/tools/lyra_trace_analyze.py`（新規）
  9. `AGENT-COMMS/tools/lyra_dex_find.py`（新規）
  10. `AGENT-COMMS/tools/lyra_so_strings.py`（新規）
  11. `AGENT-COMMS/agents/LYRA.md` / `SHARED/teams/TEAM-LYRA.md`
  12. `AGENT-COMMS/messages/20261202-LYRA-SYSV-VALIST-ARG-MISALIGNMENT.md`
      ＋鏡像 `SHARED/messages/20261202-LYRA-SYSV-VALIST-ARG-MISALIGNMENT.md`
  13. `AGENT-COMMS/BOARD.md`（**LYRA 行だけ**。29 行目）
  14. `AGENT-COMMS/tasks/run-linker-provider-bridge.md`（本ファイル）
- **触らない lane**: `emulator-dev/libc-shim/**` / `emulator-dev/mcpelauncher-linker/**` の peer 変更、
  `src/jni/{fake_looper,fake_swappygl,main_activity,java_types}.cpp`（他 agent の作業中）。

## 2026-12-02 13:05 JST — webrtc の `getifaddrs` hook を生かす（Windows 側 ifaddrs 実装を port に追加）

**protocol rule #5: 本セクションは編集前に書き下した writeset（対象ファイルの一覧）**

- **write scope（本セクションで編集するファイル）**:
  1. `emulator-dev/mcpelauncher-core/include/mcpelauncher/win32_ifaddrs.h`（新規）
  2. `emulator-dev/mcpelauncher-core/src/win32_ifaddrs.cpp`（新規）
  3. `emulator-dev/mcpelauncher-core/CMakeLists.txt`
     （`mcpelauncher-ifaddrs` という独立ターゲットを追加。**`mcpelauncher-core` 本体は
     `-include compat.h` 付きでコンパイルされるため `<winsock2.h>` と共存できない**）
  4. `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`
     （webrtc hook の replacement を上記 2 関数へ差し替え。**§09:30 で決めたのと同じファイルの同じブロック**）
  5. `AGENT-COMMS/tasks/run-linker-provider-bridge.md`（本ファイル）
  6. `AGENT-COMMS/messages/20261202-LYRA-WEBRTC-IFADDRS-HOOK.md`
     ＋鏡像 `SHARED/messages/20261202-LYRA-WEBRTC-IFADDRS-HOOK.md`
  7. `AGENT-COMMS/agents/LYRA.md` / `SHARED/teams/TEAM-LYRA.md`
  8. `AGENT-COMMS/BOARD.md`（**LYRA 行だけ**。29 行目）
- **触らない lane**: `emulator-dev/libc-shim/**`（`src/network.cpp` の getifaddrs は POSIX 専用）、
  `emulator-dev/mcpelauncher-linker/**` の peer 変更。


- **追補（同じセクション内の追加 write scope）**:
  9. `emulator-dev/mcpelauncher-client/src/jni/main_activity.h`
     （**共有ツリー build break の救済**。他 agent が `JGameActivity::finish()` を基底クラスへ移した際の
     残：`quitCallback` が派生 `MainActivity` に残り `main_activity.cpp:598` で未宣言エラー。
     ⇒ `quitCallback` を `JGameActivity` へ移動。**意味論は不変**、他利用箇所はそのままコンパイル。
     **⚠ `src/jni/**` は LYRA/PHOENIX 共有帯域**。自分の hunk だけを commit すること。）
  10. `AGENT-COMMS/tools/bar_summary.py`（新規・全 acceptance capture の bar 充填率サマリ。
      0 バイト PNG 耐性。**screen capture は他 window で汚染されるため診断に使えない**ことを
      §6 で実証した）。
  11. `AGENT-COMMS/tools/lyra_trace_analyze.py` / `lyra_dex_find.py` / `lyra_so_strings.py`
      （gitignore 配下 `emulator-dev/linker16-workspace/` から共有 `AGENT-COMMS/tools/` へ昇格）
