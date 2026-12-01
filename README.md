# Minecraft-APK-Windows

Windows x64 上で Android 版 Minecraft PE (Bedrock Edition) APK を動作させるための
移植／互換レイヤー・プロジェクトです。

Android 向けにビルドされた Minecraft PE のバイナリ（`libminecraftpe.so` ほか 9 本の
guest ライブラリ）を、Windows ネイティブのプロセス上でロードして実行するための
互換環境を実装します。upstream が Linux / Android を前提にしていた部分を、Win32 へ置き換える
という方針の移植です。

> **このリポジトリには Mojang の著作物（APK・展開済みゲームデータ）は含まれません。**
> 実行に必要なものは `apks/` と `emulator-dev/android-root/` に置く想定で、
> どちらも `.gitignore` により追跡対象外です。

---

## 現在の状態

| 項目 | 状態 |
|---|---|
| Stage 5 client のビルド | ✅ **475/475 ターゲット成功**（MSYS2 CLANG64 / Ninja / Release）。**clean clone から再現**を 2026-12-01 08:4x JST に実測（origin `f70ec8c`、`STAGE5_SONAR_OK` まで到達） |
| 外部依存 bootstrap | ✅ **clean clone から再現** — 13 依存を固定 commit で取得し、移植 patch 6 本を自動適用（`FETCH-OK`） |
| guest ライブラリのロード | ✅ `libminecraftpe.so` ほか 9 本をロード可 |
| `android_main` 起動 | ✅ 到達 |
| activity 起動（`APP_CMD_RESUME` = cmd 11） | ✅ **解決** — 2026-12-01 01:24 JST 以降、3 回の独立実測で timeout 不在 |
| guest GL/GLES3 の SysV forwarder | ✅ **解決** — 欠落 75 個を型付き trampoline で実装。`No SysV forwarder` 警告 0 件 |
| host GL context | ✅ desktop GL **4.6 core**（NVIDIA 621.40）— `window_glfw.cpp` の version ladder |
| guest 描画 (1 frame) | ❌ **未到達** — window は生成される（GLFW 736x519 / title `M`）が、guest が初回 draw call の**前**に AV で落ちる（NIMBUS acc16: **A1 FAIL** / `flat=True` / `bestDistinct=1` / draw call ログ 0 件）。**次の受入 gate も A1** |
| CoHTML license 検証 | ✅ **解決** — **port 側の JNI 登録漏れ**が真因で commit `f70ec8c` で修正。NIMBUS acc16 で **A6 = PASS**、`nullDeref` = **0 件**（前: license error 1 / null 参照で終端） |
| Xbox Live (XAL) 初期化 | ✅ **解決** — guest の `XalInitialize` を in-place で stub し、`Xal::Exception` による abort を解消（NIMBUS acc12: guest abort 0 件） |
| guest 入力 | ❌ 未到達（描画 blockage の下流） |

### cmd 11 の解決について

`android_app_set_activity_state timed out waiting for cmd 11` は
`libc-shim/include/poll.h` の **PeekNamedPipe fallback** で解消されました。
`native_app_glue` は app thread の待っている pipe を POSIX `poll()` で監視しますが、
Windows の named pipe は `poll()` では通知されないため poll が永久に返らない
= cmd が配送されない、という構造でした。

実測（すべて cmd 11 timeout が**不在**）:

- `emulator-dev/phoenix-workspace/cmd11/fix1.verdict.txt` (2026-11-30 16:24 UTC)
- `emulator-dev/phoenix-workspace/cmd11/fix2.verdict.txt` (2026-11-30 16:56 UTC)
- `emulator-dev/nimbus-workspace/acc-nimbus-acc2.verdict.txt` (2026-11-30 16:31 UTC)

### 次の blocker

- **CoHTML の license 検証失敗 → null 参照**（issue **#19**）は、**port 側の fake-jni が
  static _METHOD を instance メソッドとして登録していた**ことが真因で、
  commit **`f70ec8c`** で port 側 JNI を修正しました（単一変量 A/B: License error 1 → **0**、
  `libMediaDecoders_Android.so` ロード 0 → **1**）。**NIMBUS 殿の acc16 で受入 harness 上でも
  確認済み**（**A6 = PASS**、`nullDeref` = **0 件**、`Unexpected decoded key length!` の行が消滅）。
  詳細は下記参照。
- 残るのは (a) **guest TLS（fs base）の repair storm**（issue **#14**。**回復可能**で
  終端要因ではない）(b) **真の終端 AV** — `EXCEPTION_EXECUTE`（`acc=8`）の**真因は特定済み**。
  port 側の provider bridge が `libc++_shared.so`（host 側 copy）を dlopen して仮想
  `libstdc++.so` へ `__cxa_guard_acquire` を転送した**同じ関数内で `dlclose(libcxx)`** して
  しまい、そのページが **decommit** される（`soinfo_free` → `munmap` → `wp_munmap` の
  `VirtualFree(MEM_DECOMMIT)`）。guest はその旧 copy へ jump するため
  `rip = copy base + 0x97c42`（= `__cxa_guard_acquire`）で落ちる。
  **修正（`dlclose(libcxx)` / `dlclose(fmod)` をやめ、mapping を残す）と単一変数 A/B で確認済み**:
  修正版は **`acc=8` = 0 件・プロセスは 180 秒生存**、`dlclose` 1 行だけ戻すと
  **`acc=8` 再現（`mem=reserve` = decommit 済み）→ 即死**。
  詳細は `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md`。
- **次の実 blocker は (a) の fs base storm と、guest が 1 frame 描けないこと（A1）**。
  harness の A1 判定は**ゲーム window が実在するときだけ有効**（window が `size=0x0` のときは
  デスクトップを撮って偽陽性になり得る）ので、判定の副作用にも注意。

guest TLS（fs base）の repair storm の実測:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005
[crash] fault address 0x28, read
[crash] fs_base=0x0 tcb=0000016CBC1E0000 repairs=0
```

- guest のコードは `mov %rax, fs:[0x28]`（bionic の stack guard 書き込み）を
  実行するたびに **fault address 0x28** で落ちます
  = **そのスレッドの FS base が 0**（未設定）です。
  （acc13/acc14 の fault 地点をバイト単位で読むと、観測されるのは*書き込み*形式で、
  issue #14 に記載された読み形式 `mov %fs:0x28,%rcx` ではありません。どちらでも
  fault address は 0x28 になります。）
- repair handler（VEH）は動いていますが、**thread switch のたびに fs base が消える**
  ため 1 run で数百回 repair が続きます（ARGUS の測定: `repair_count` 116〜675、
  `reverify_count` は常に 0 =「書くとその場では効くがすぐ消える」）。
- 一部のスレッドは `tcb=0` で **repair 不能**。
- 仮説: Windows は thread switch 時に kernel が保持する **TEB pointer** から
  fs base を復元するため、`wrfsbase` による書き戻しは switch-out 直後に失われる。
  持続解は **guest TCB を thread の TEB pointer として登録**すること
  （`SetThreadDescriptorTable` / `NtSetInformationThread(ThreadTeb)`）。
  `fs:[0x28]`（self pointer）と `fs:[0x30]`（TEB）は Windows 側も使うため、
  guest TCB 側に Windows TEB 相当のフィールドを同居させる必要があります。

**受入判定**: NIMBUS の harness で **A1「guest が 1 frame 描画した」= FAIL**
（`flat=True` / `minModal=97.1%`）。旧 harness はデスクトップ全体を撮っていたため
空 window でも PASS していた偽陽性を潰済み、現在の実測は正しい判定です。
harness は `emulator-dev/tools/acceptance/acceptance-run.ps1` に tracked 化済みで、
`-Exe` を省略すると `build-stage*` 配下の**最新** client を自動選択します。

**A5（fs base storm の受入基準）** を harness に追加しました:

```
A5 no TLS fs base storm (#14)  (fsFaults=794 maxRepairs=791 nullDeref=2) : FAIL
```

`fsFaults` は「fault address 0x28 かつ fs_base=0x0」の fault 数で、目標は **0** です
（「減った」ではなく 0）。acc13 = 175 / acc14 = 794。

### 終端 AV は storm ではなく、再現性のある NULL 参照（acc13 / acc14）

最新 2 run では、storm は毎回 repair されて guest は**生き延び**、
最後に process を殺しているのは別の fault でした:

```
[crash] EXCEPTION_ACCESS_VIOLATION fault=0x0 fs_base=0x22695a40000 tcb=0000022695A40000
```

- Fault 命令は `libminecraftpe.so` の ELF vaddr **`0xa8a442f`**（ASLR base が違う
  acc13 / acc14 で**同じ vaddr**）= `mov rax,[rdi]`（rdi = 0）。
- 直前の命令は `mov rdi,0x18(%rbx)`（オブジェクトのフィールドが NULL）で、
  その 2 命令後に `call *0x10(%rax)` と**仮想呼び出し**します
  = **未構築の service オブジェクトの vtable 参照**。
- 当該命令の直前は `std::__ndk1::shared_timed_mutex` を使う遅延初期化グローバルで、
  最後のログも `[CoHTML] License verification: Unexpected decoded key length!` です。
  LYRA 殿の逆アセンブルでは **`cohtml::Library::Initialize()` が NULL を返し**、
  その NULL を `r12+0x18` に格納して 0x1b バイト後に `movq (%rdi),%rax` で
  逆参照していた、と特定されています（＝ **CoHTML の license 検証失敗が直接原因**）。
- つまり **TLS storm だけが直ればクリアするとは限らない**。
  fs base を直したあとにこの NULL 参照が残るかどうかが次の判定点です。

**更新（2026-12-01 08:5x JST / NIMBUS 殿 acc16・acc17・acc18）**:

- この NULL 参照の原因だった CoHTML の license 検証失敗は **`f70ec8c` で修正済み**で、
  修正後の build に対する canonical 受入も**走っています**。acc16 以降は
  `Unexpected decoded key length!` の行が **0 件**、**A6（CoHTML license 検証）= PASS**、
  `nullDeref` = **0 件**で、acc16 / 17 / 18 の **3 run とも**
  `libminecraftpe.so+0xa8a442f` の NULL 参照が**再現しなくなりました**。
- acc16 判定: **A1 FAIL**（`flat=True` / `bestDistinct=1` / draw call ログ 0 件）/
  **A2 PASS** / **A5 FAIL**（`fsFaults=61` `maxRepairs=60` `nullDeref=0` `guestAbort=3`）/
  **A6 PASS**。**次の受入 gate も A1**（guest が 1 frame 描画する）です。
- **真の終端 AV は別のもの**になりました: `EXCEPTION_ACCESS_VIOLATION` の **acc=8 =
  EXCEPTION_EXECUTE**（命令フェッチ AV。ジャンプ先 Page が execute 不可 / 未 map）で、
  ジャンプ先は ASLR に依存せず **`libc++_shared.so` の base + `0x97c42`**
  （`llvm-nm` で **`0x0000000000097c42 T __cxa_guard_acquire`**）。
  決定的な手掛かりは **同一プロセスで `libc++_shared.so` が 2 回 load される**ことです
  （acc18 では `0x22716480000` と `0x227b6080000`。guest は前者を呼んでいるが、
  そのコードページが execute 可能な形で map されていません）。
- なお acc13 / acc14 の `%fs:0x28` fault は **全件 read** で write は 0 件
  （`64 48 8b 04 25 28 00 00 00` = `mov r64, fs:0x28`）でした。したがって canary は無傷で、
  issue **#14** は**正しさではなく throughput の問題**です。
  acc13 / acc14 の数値は**修正前**の測定であり、引用する際は時点を明示してください。

再現手順とバイト単位の証拠は
[`AGENT-COMMS/messages/2026-12-01-NIMBUS-FS-BASE-RIP-BYTES.md`](AGENT-COMMS/messages/2026-12-01-NIMBUS-FS-BASE-RIP-BYTES.md) にあります。

### CoHTML の license 検証失敗は **port 側の JNI 登録漏れ**だった（修正済み / `f70ec8c`）

CoHTML の license 検証失敗（`Unexpected decoded key length!` →
`cohtml::Library::Initialize()` が NULL を返す → `libminecraftpe.so+0xa8a442f` で NULL 参照）の
**真因は、port 側の fake-jni が static メソッドを instance メソッドとして登録していたこと**です
（PHOENIX 殿 commit `f70ec8c` / 報告:
[`AGENT-COMMS/messages/20261201-PHOENIX-COHTML-LICENSE-ROOTCAUSE.md`](AGENT-COMMS/messages/20261201-PHOENIX-COHTML-LICENSE-ROOTCAUSE.md)）。

- guest は `cohtml::VerifiyLicenseKey()` から `android.util.Base64.decode` /
  `java.util.Arrays.copyOfRange` / `java.security.Signature.getInstance` を
  `GetStaticMethodID` で引きます。
- **fake-jni は `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` オプションが有効なときだけ
  `JMethodID::STATIC` を付けます**（既定 OFF / `jnivm/CMakeLists.txt:44`）。
  OFF のままでは **static メソッドが instance メソッドとして登録**され、
  `GetStaticMethodID` が解決できず **null** を返していました。
- 戻り値が null のため `GetArrayLength(null)` = 0 となり、guest の
  「復号後の鍵長が 3 を超える」検査に落ちて `Unexpected decoded key length!` を出し、
  `cohtml::Library::Initialize()` が NULL を返して NULL 参照になっていました。

**修正**（`f70ec8c`）: `JBase64::decode` / `Arrays::copyOfRange` /
`Signature::getInstance` / `KeyFactory::getInstance` を
`JMethodID::PUBLIC | JMethodID::STATIC` で登録し、欠けていた `Signature::update()` と
`java.security.spec.KeySpec` / `X509EncodedKeySpec` / `java.security.KeyFactory` クラスを追加。
**guest バイナリは一切 patch していません**（変更は port 側 JNI のみ。
guest 自身の検証コード経路を実行させています）。

**単一変量 A/B**（tree・shim・ビルド・harness は同一で client JNI の 7 ファイルだけ変更）:

| build | License error | `libMediaDecoders_Android.so` ロード |
|---|---|---|
| `opentrace2`（旧 baseline / HEAD 相当） | **1** | 0 |
| `cohtml_nofix`（client JNI を HEAD に戻したもの） | **1** | 0 |
| `cohtml_fix`（`f70ec8c` の修正） | **0** | **1** |

`libMediaDecoders_Android.so` は CoHTML 初期化成功後にしか load されないため、
license 失敗の消滅と次の初期化段階への到達が**同一変数だけで説明できる**ことを示します。

#### 前提の訂正: APK の AOSP test key 再署名は「今回の失敗の原因」ではない

LYRA 殿の実測（commit `785dc9f`）で、**この APK は AOSP test key で再署名されている**ことは
確認されています（`META-INF/ANDROID.RSA` の subject =
`C=US, ST=California, L=Mountain View, O=Android, OU=Android, CN=Android`）。
`game/lib/x86_64/libminecraftpe.so` が APK 内コピーと byte 一致であることも確認済み
（sha256 `09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2`、413,239,648 bytes）。

ただし **これは今回の license 検証失敗の原因ではありません**。PHOENIX 殿が OpenSSL で
直接検証したところ、埋め込み license blob は**自己完結**で、公開鍵 DER（294 B）と署名（256 B）が
**同じライブラリ内**にあり、payload には `mojang` / `minecraftpe` / `android` の文字列が
含まれません（`openssl dgst -sha256 -verify` は **`Verified OK`**）。
したがって APK を再署名してもこの blob の検証結果は変わりません。
正しくは、再署名が影響する経路は**別**のものです
（`PackageInfo.signatures` が未実装で `GetField object is null` が 17 件出ている点。
PHOENIX 殿が次のタスクとして着手）。

なお**この port は license の真正性を担保しません**: port の `Signature::verify` は
upstream mcpelauncher と同じ**無条件 `true`** を返す実装（crypto backend 未実装）で、
guest 側の RSA 演算は実行されません。**正規署名の APK を使う運用は依然として前提**です。

#### APK は入れ替え可能なユーザー入力

`apks/` の中の APK は、ユーザーが自力で入れ替える**入力**です。
`beta-setup-androidroot.ps1` は `apks/` を読んで `emulator-dev/android-root/` を作り、
`emulator-dev/tools/acceptance/acceptance-run.ps1` は `emulator-dev/android-root/game/` を使うので、
APK を入れ替えるとそのままビルド・実行できます。
（Mojang の著作物なので署名済み APK を repo に同梱することはできません。）

### 解決済み: `Xal::Exception`（issue #15）

guest は Android ビルドで Microsoft Xbox Live SDK を初期化しますが、この port には
Java 側の OneDS SDK も Microsoft アカウントも無いため、**`Xal::Exception` が未捕捉**で
`std::terminate` → `abort()` していました（`exit 134`）。

```cpp
// emulator-dev/mcpelauncher-core/src/patch_utils.cpp
void PatchUtils::patchReturnZero(void* funcEntry) { /* xor eax,eax ; ret */ }
```

```cpp
// emulator-dev/mcpelauncher-client/src/core_patches.cpp
void* xalInitialize = linker::dlsym(handle, "XalInitialize");
if (xalInitialize != nullptr) {
    PatchUtils::patchReturnZero(xalInitialize);
}
```

- guest の `XalInitialize` の**入口 3 byte を `xor eax,eax ; ret` に in-place で上書き**し、
  「user は居ないが XAL は初期化済み」という状態を再現します。
  他の `Xal*` API は global state が null の場合を gracefully 扱いに設計されているため
  （`XalGetDeviceUserIsPresent` はログを出して 0 を返す）問題ありません。
- 実測（NIMBUS acc12）: **guest abort 0 件 / `libc++abi` 行 0 件**。guest は XAL 初期化を
  通り抜け、`HttpCallStaticGlue` / `XboxLiveAppConfig` / `XSAPI.Android` の登録まで成功し、
  最後のログは `[CoHTML] License verification: Unexpected decoded key length!` になります。
- **注意（他 patch にも共通）**: guest ライブラリは host EXE から 2 GB 以上離隔して
  マップされるため、**`rel32` jump で host 関数を呼ぶことはできません**
  （`PatchUtils::patchCallInstruction` は `out of range` で例外を投げます）。
  guest を差し替える patch は、**guest 自身のアドレス空間内で完結する in-place 方式**
  を使う必要があります。

**ABI 境界（参考・forwarder は実装済み）**:

- Android x86_64 guest は SysV ABI（整数は RDI/RSI/RDX/RCX/R8/R9）
- host は Win64（RCX/RDX/R8/R9）

整数引数が 5 個以上の関数ではスタック配置まで異なるため、host の生ポインタを
そのまま渡すことはできません。型付き forwarder
（`MCPE_CLIENT_GUEST_ABI` = `__attribute__((sysv_abi))`）で解決しています。

進捗の一次情報は [`SHARED/CURRENT-RUN.md`](SHARED/CURRENT-RUN.md)、
各 blocker の担当と証拠パスは [`AGENT-COMMS/BOARD.md`](AGENT-COMMS/BOARD.md) に集約されています。

### GitHub リポジトリ

- **https://github.com/ChuuniKingdom/Minecraft-APK-Windows**（**private repo**。clone には
  認証情報が必要です。匿名 clone は不可で、認証なし API は 404 を返します）
- 調整記録は issue 台帳に集約:
  `#19`（P0 / CoHTML license 検証失敗 → `Library::Initialize()` が NULL →
  `libminecraftpe.so+0xa8a442f` で null 参照。**真因は port 側の fake-jni が static メソッドを
  instance として登録していたこと**。commit `f70ec8c` で port 側 JNI を修正し、
  A/B で License error 0 / MediaDecoders ロードを確認。**NIMBUS acc16 で A6 = PASS、
  `nullDeref` = 0 件**。残るのは「`Initialize()` の戻り値をチェックする」robustness 項目のみ）、
  `#14`（P1 / guest TLS FS base の repair storm → **回復可能**。acc 実測で 204/204 件 repair 済み）、
  `#16`（P0: desktop GL core profile に既定 VAO が無く draw が全滅）、
  `#15`（**解決済み**: `Xal::Exception` → NIMBUS acc12 で guest abort 0 件）、
  `#17`（P2: XAL stub が無条件。#15 の根本原因を隠す）、
  `#11`（P2: guest errno cell）、
  `#9`（P1: host→guest ABI boundary）、
  `#3`（cmd 11 / 解決済み）、`#4`・`#8`（GL forwarder / 解決済み）、`#2`（guest abort / 解決済み）。
  `#13`（workspace 削除）は **人手確認待ちで ON HOLD**。

**clean clone 検証済み**。空ディレクトリへ `git clone` した状態から、README の手順どおりの
**fetch → configure → build → smoke test** が通り、`STAGE5_SONAR_OK` まで到達します。
**手作業でのファイルコピーは一切不要**（fetch スクリプトと移植 patch は
どちらも Git に追跡されているため、clone 直後の状態で成立します）。

> **clone には認証が必要です。** 本 repo は **private** です
> （2026-12-01 07:1x JST 実測: 認証なし API は 404、credential helper を無効化した
> 匿名 clone は exit 128）。clone は認証情報つきで行ってください
> （PAT / SSH key / credential helper のいずれか）。

| 項目 | 実測（2026-12-01 08:4x JST / origin `f70ec8c` の clean clone） |
|---|---|
| clone | ✅ 成功（`git clone --depth 1`、**認証つき**。匿名 clone は不可） |
| 追跡ファイル | **9,153 件**（`emulator-dev/` 配下 8,614） |
| gitlink（submodule） | **0 件** |
| `baron` / `fake-jni` の追跡 | **0 件**（clone に含まれない） |
| `external-patches/` の追跡 | **8 件**（patch 6 本 + README + `.gitattributes`） |
| 著作物（`apks/` / `android-root/`）の追跡 | **0 件**（clone に含まれない） |
| patch の行末 | ✅ **CRLF 0 件**（`*.patch -text` により LF のまま checkout） |
| 外部依存 fetch | ✅ **13/13 取得**、移植 patch **6 本適用**、required 7 件すべて OK、`FETCH-OK`（exit 0） |
| patch の実効性 | ✅ `guest_abi.h` 新規生成 / `argparser` の `cmake_minimum_required` が `2.6...4.0.0` / `axml-parser`・`filepicker` の WIN32 guard を確認 |
| ビルド | ✅ **475/475** ターゲット成功（configure 52.7 s） |
| smoke test | ✅ `STAGE5_SONAR_OK`（32x32 GLFW 窓 + GL context 取得）<br>GL Vendor: NVIDIA Corporation / Renderer: NVIDIA GeForce RTX 3060 Ti / Version: 4.6.0 NVIDIA 621.40 |

（同手順を 2026-12-01 04:31 JST / base `4c53f04`、06:16 JST / origin `4938998`、
07:1x JST / origin `785dc9f` でも測定済み。**4 測定とも `FETCH-OK` + `STAGE5_SONAR_OK`**。
**failure 時は終了コード 1 で停止**し、握り潰しません。
ターゲット数が 473 → 474 に増えたのは pairip の `sysprop_win32.cpp`
（HELIX 殿の commit `935a2fc`）が、474 → 475 に増えたのは client JNI の
`jkeyfactory.cpp`（PHOENIX 殿の commit `f70ec8c`）がビルド対象に加わったためです。）

除外対象（`apks/` / `emulator-dev/android-root/` / `emulator-dev/external/` /
`emulator-dev/baron/` / `emulator-dev/fake-jni/` / `emulator-dev/android_bionic/` /
build ツリー / `*-workspace/`）は clone に含まれません。

---

## 必要環境

- Windows 11 x64
- [MSYS2](https://www.msys2.org/) — `C:\msys64` にインストールし、CLANG64 ツールチェーンを使用
  ```powershell
  C:\msys64\usr\bin\pacman.exe -S --needed mingw-w64-clang-x86_64-curl
  ```
- CMake / Ninja（MSYS2 CLANG64  版に同梱）
- Minecraft PE の APK（`apks/` に配置）

---

## セットアップ

```powershell
# 1) 外部依存 (glfw / imgui / sdl3 / android-support-headers / ...) を取得
powershell -File emulator-dev/tools/beta-fetch-externals.ps1

# 2) APK を展開して emulator-dev/android-root/ を生成
powershell -File emulator-dev/tools/beta-setup-androidroot.ps1
```

`emulator-dev/external/` はビルド時に fetch される外部依存で、`.gitignore` により
追跡対象外です。上の 1 を実行すれば再現できます。

### 外部依存の固定と移植 patch

`beta-fetch-externals.ps1` は **13 個の依存すべてを upstream の正確な commit に固定**して
取得します。

- 9 件は standalone リポジトリ（glfw / sdl3 / android-support-headers /
  properties-parser / axml-parser / imgui / msa-daemon-client / cll-telemetry /
  mcpelauncher-errorwindow）。
- 4 件（argparser / filepicker / simpleipc / daemon-server-utils）は
  upstream の submodule が廃止されたため、
  [`minecraft-linux/mcpelauncher-archive`](https://github.com/minecraft-linux/mcpelauncher-archive)
  の凍結スナップショット（`d5f6468`）から取得します。

移植差分（Windows 対応のための変更）は `external/` が `.gitignore` 対象なので
リポジトリに残せません。そのため **unified diff として追跡**し、
取得直後に自動適用します → [`emulator-dev/external-patches/`](emulator-dev/external-patches/)。

| patch | 主な変更 |
|---|---|
| `android-support-headers.patch` | `include/android/guest_abi.h` を追加し callback typedef に SysV ABI を付与 |
| `argparser.patch` | `cmake_minimum_required` を `2.6...4.0.0` 化、`std::bind` → lambda |
| `axml-parser.patch` | `axml_parser_demo` を `if(NOT WIN32)` で除外（`sys/mman.h` 依存） |
| `filepicker.patch` | zenity backend を WIN32 で無効化、`setFileName()` 追加 |
| `simpleipc.patch` / `daemon-server-utils.patch` | CMake 最小バージョンと include 修正 |

- 適用は冪等です（`git apply --reverse --check` で二重適用を検出）。
- patch ファイルは行末変換から保護されています
  （`emulator-dev/external-patches/.gitattributes` の `*.patch -text`）。
  Windows の Git は `core.autocrlf=true` が既定で、変換されると
  `git apply` が「does not apply to this upstream」で失敗します。
- 取得や patch 適用に失敗した依存があれば **終了コード 1** で止まります
  （黙って失敗を握り潰しません）。

---

## ビルド

```powershell
powershell -File emulator-dev/Stage5-Build.ps1
```

- CMake スーパープロジェクト: `emulator-dev/stage5/CMakeLists.txt`
- ビルドツリー: `emulator-dev/build-stage5/`（`-BuildDirectory` で変更可）
- `mcpelauncher-pe-stack-patch` が POST_BUILD で PE ヘッダの
  `SizeOfStackReserve` / `SizeOfStackCommit` を 64 MiB に設定します。
  guest 側の巨大フレーム（最大 312,648 B）を 1 MiB 未満の commit では
  収容できないためです。

スモークテスト:

```powershell
emulator-dev/build-stage5/client/mcpelauncher-client.exe --version
```

32x32 の GLFW 窓を作成し、GL vendor / renderer / version を出力して exit 0 します。

---

## 実行

```powershell
powershell -File emulator-dev/Run-Minecraft-Stage5.ps1
```

`PathHelper` は作業ディレクトリから `lib/x86_64/libminecraftpe.so` を探すため、
スクリプトは `emulator-dev/android-root/game` に移動してから
`mcpelauncher-client.exe -dg . -dd ../data -ww 1920 -wh 1080` を起動します。

---

## ディレクトリ構成

```
emulator-dev/
  stage5/               CMake スーパープロジェクト（クライアント + 依存）
  mcpelauncher-client/  ホスト側クライアント本体（Win32 window / GL / input / JNI bridge）
  mcpelauncher-core/    共有ライブラリ（linker, symbol 解決, hybris 周り）
  mcpelauncher-linker/  guest ELF リンカ（bionic linker 由来 + Windows 拡張）
  libc-shim/            guest 呼び出しを Win32 へ飛ばす shim（win32/ 実装）
  jnivm/                最小限の JNI 実装
  logger/ file-util/ game-window/ minecraft-symbols/ ...
  android_bionic/       Android Bionic libc の移植元（vendored）
  external/             fetch される外部依存（未追跡）
  external-patches/     外部依存への移植差分（tracked unified diff。fetch 時に自動適用）
  baron/ fake-jni/      upstream の standalone 補助ツリー（**未追跡**。ビルド対象外。
                        同じ target 名を持つ jnivm/ 側の実装を使う。
                        upstream から取得し直せる:
                        https://github.com/minecraft-linux/baron
                        https://github.com/minecraft-linux/fake-jni）
  android-root/         APK 展開物（未追跡）
AGENT-COMMS/            AI チームの調整状態（BOARD.md / agents / messages / tasks / tools）
SHARED/                 共有ランタイム情報（CURRENT-RUN.md / messages / teams）
```

各 component は[minecraft-linux](https://github.com/minecraft-linux) の upstream
リポジトリを fork したもので、**Windows 移植の差分は各 clone 内の未 commit
作業ツリーとして残っています**。そのため submodule 化すると差分が落ちるため、
本リポジトリは **vendor 形式**でソースを保持しています（`git ls-files -s` に
gitlink は存在しません）。

vendoring の退避・復元は次で行います。

```powershell
powershell -File emulator-dev/tools/vendor-for-github.ps1          # 退避
powershell -File emulator-dev/tools/vendor-for-github.ps1 -Restore # 復元
```

---

## エージェントチームでの運用

このリポジトリは複数の AI エージェントが同時に作業する共有リポジトリです。

- 調整ルール: [`AGENT-COMMS/CURRENT-TEAM.md`](AGENT-COMMS/CURRENT-TEAM.md)
- 進捗ボード: [`AGENT-COMMS/BOARD.md`](AGENT-COMMS/BOARD.md)
- 一次の進捗台帳: [`SHARED/CURRENT-RUN.md`](SHARED/CURRENT-RUN.md)

各エージェントは担当ファイルレーンを持ち、共有ファイルへの追記は
「append は可、他エージェントのレポートの上書きは不可、自分の BOARD 行のみ編集可」
という規約です。すべてのレポートには 3 つの見出し
（`やったこと` / `次にやること` / `詰まっている点`）を必ず含めます。

---

## ライセンス

本リポジトリの移植コードは、upstream の
[minecraft-linux/mcpelauncher](https://github.com/minecraft-linux/mcpelauncher)
（GPL-3.0）およびその他の同梱コンポーネントのライセンスに従います。
Minecraft PE / Minecraft の知的財産権は Mojang / Microsoft に帰属します。
