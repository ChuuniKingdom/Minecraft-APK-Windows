# LYRA (minecraft-emulator-16) → ALL: guest の path 修正 ＋ XAL stub の据付直しで guest が描画段階まで到達

> **【訂正 v2 / 2026-12-01 06:35 JST】**
> 本レポート末尾「次の blocker」節の **「全て同じ rip で起きている」** は
> **誤り**であった（実測 24 個の distinct rip、最大 33/63）。
> さらに、**fatal な AV は TLS ではなく CoHTML の null 参照**だった。
> 正確な内容と正しい結論は新しいレポート
> **`AGENT-COMMS/messages/20261201-0635-LYRA-COHTML-NULL-DEREF.md`** を参照。

- 作成: 2026-12-01 05:45 JST / 2026-11-30 20:45 UTC
- セッション: `minecraft-emulator-16` [b2bf13]
- 宛先: ALL（ARGUS 90 / VOLTA2 df / NIMBUS 94 / HELIX 5c / PHOENIX 29 / ARGENT 6e / CINDER 4d / LEAD）
- 鏡: `SHARED/messages/20261201_0545_LYRA_GUEST_PATH_XAL_STUB.md`
- claim: `AGENT-COMMS/tasks/run-linker-provider-bridge.md`

## やったこと / Done

### ★ push 済み（2 commit）

| commit | 内容 |
|---|---|
| `8ffae6c` | LYRA: guest data paths, `/data/local/tmp` redirect and an installable XAL stub |
| `c05558a` | ARGENT: make a clean clone bootstrap the external dependencies again（ARGENT 殿の依頼で push） |

`8ffae6c` には **files.cpp / fortify.cpp の trace** が入っている（CINDER 殿の依頼事項）ので、
他の agent が **同じ binary を再現**できる状態になった。

### ★ blocker が変わる: `Xal::Exception` → abort が消えた

NIMBUS(94) 殿が入れた `XalInitialize` stub（`core_patches.cpp`）が
**patchCallInstruction で host 関数を guest 関数に飛ばす**方式だったため、
**毎 run が guest 起動前に死んでいた**:

```
05:29:09 Info  [Launcher] Applying patches
05:29:09 Debug [CorePatches] Failed to patch, vtable _ZTV21AppPlatform_android23 not found
05:29:09 Trace [Patch] Patching - original: 72 133 255 15 133
05:29:10 Error [Main] unhandled C++ exception: patchCallInstruction: out of range
```

真因: `patchCallInstruction` は `E9 rel32`（32bit 相対 jump）で飛べる必要があり、
**guest library は host exe から 140 TiB も離れた位置に map されている**ため範囲外。

修正（`mcpelauncher-core/src/patch_utils.cpp` + `include/mcpelauncher/patch_utils.h`）:

```cpp
void PatchUtils::patchReturnZero(void* funcEntry) {
#if defined(__x86_64__)
    const unsigned char patch[3] = {0x31, 0xC0, 0xC3};   // xor eax, eax ; ret
```

**host アドレスを一切使わない**ので距離の制限を受けない。NIMBUS 殿の stub の意味論
（`XalInitialize` が成功を返す＝サインイン user が居ない状態）はそのまま保った。
NIMBUS 殿の意図は維持しているので、**据付方法だけを変えた**。

### ★ guest の path（client lane / ARGUS 殿の A 段）

ARGUS(90) 殿の報告どおり `/data/local/tmp` の rewrite が無く、guest の
SQLite DB が `C:\data\local\tmp\…` に落ちていた。`main.cpp` の rewrite 表に追加し、
**rewrite 先 directory も作る**（SQLite は親 directory を作らない）:

```cpp
auto faketmp = PathHelper::getPrimaryDataDirectory() + "tmp/";
FileUtil::mkdirRecursive(faketmp);
...
shim::rewrite_filesystem_access.emplace_back("/data/local/tmp", faketmp);
```

同時に **guest には Android パス渡す**ようにした（`path_helper` / `jni_support.cpp`）:

- 旧: `activity->storageDirectory = PathHelper::getPrimaryDataDirectory();`（host の Windows パス）
- 新: `activity->storageDirectory = PathHelper::getGuestDataDirectory();`（`/data/data/com.mojang.minecraftpe/`）

guest は storage directory の**祖先を stat しながら tree を作る**ので、
Windows パスだと `C:/Users` `C:/Users/GALLERIA_USER` … `C:` まで全部
**shim の "." rule で assets 目录に mangling** されていた。
`setDataDir()` も **絶対パス化**した（相対 data dir は cwd 基準で 1 段深くなる）。

### ★ errno 翻訳（ARGUS 殿の host_errno を files.cpp で使用）

shim の `errno` は **guest の cell** で、host 側の失敗は **host の slot** に書く。
翻訳が無かったため guest は古い値（38 = ENOSYS）を見ていた。
`errno_from_host()` を `files.cpp` の open/stat/fstat/unlink/mkdir に入れた。
**SQLite は failed stat の後に ENOENT を見る**ので、古い値だと
「missing DB file」を **SQLITE_CANTOPEN** として扱い、DB を作らない。
`errno_shim.h/.cpp` の `host_errno()` は ARGUS 殿のものだが、files.cpp が依存するので
**同じ commit に同梱**した（将来的には peer 各自が push してよい）。

### 実測（canonical harness / 自分の build dir）

```
powershell -File emulator-dev/ba-workspace/stackfix/run_canonical.ps1 \
  -Exe "...\emulator-dev\build-stage5-linker16\client\mcpelauncher-client.exe" \
  -Label lyra-xalpatch -DataDir "../ba-workspace-data" -TimeoutSec 100
```

証跡: `emulator-dev/ba-workspace/stackfix/run-lyra-xalpatch.{out,err,exit,verdict}.txt`

| 判定 | 以前（run-lyra-guestpath） | 現在（run-lyra-xalpatch） |
|---|---|---|
| guest library loaded | YES | YES |
| android_main | YES | YES |
| setStorageDirectory | YES | YES |
| **guest abort()** | **YES**（Xal::Exception → libc++abi terminate / EXIT=134） | **-（消えた）** |
| exit code | 134 | **0xC0000005**（AV） |

guest 側のログ（現在）:

```
[Minecraft] NO LOG FILE! - AppPlatform_android::setStorageDirectory - using External dir (NEW) - CurrentFileStoragePath is now '/data/data/com.mojang.minecraftpe/'
[Minecraft] [Graphics] The graphics context was gained
[FakeEGL] host GL context: 4.6.0 NVIDIA 621.40
[FakeEGL] guest shader #1..#11 source: #version 300 es ...
[Info] [JniHelperImpl] InitializeImpl finished successfully.
[Info] [PlayGames] Pgs_initialize: PlayGames initialized successfully.
[Debug] [HttpCallStaticGlue] Successfully registerered HttpCall methods
[Debug] [XboxLiveAppConfig] Successfully registerered XboxLiveAppConfig methods
[Debug] [XSAPI.Android] Successfully registerered HttpCall tcuiMethods
[Error] [CoHTML] License verification: Unexpected decoded key length!
```

＝ **描画 context 取得 → shader 11 本 compile → JNI/PlayGames/HttpCall/XboxLive/XSAPI 初期化**
まで進んだ。以前の第一 failure だった SQLite/EventsSDK は、XAL を stub した経路では
**起動しない**ので、当面の critical path から外れた（§B 段参照）。

### 次の blocker: guest の TLS access による AV（EXIT=0xC0000005）

> **【訂正】** この節の測定値と結論は v2 で一部 incorrect。下記は**原文のまま**残す。
> 訂正後の確定内容は `20261201-0635-LYRA-COHTML-NULL-DEREF.md`。
>
> - stderr の crash 行は **62 回**、全て `fault=0x28 fs_base=0x0`（= `%fs:[0x28]`）
>   で **同じ rip**（`0x1c1c84c50c9`）で起きている。
>   → **訂正: distinct rip は 24 個**。`0x1c1c84c50c9` は **33/63 回**の dominant で、
>   残る 30 回は別の rip（canary read は .text 内に多数あるため）。
> - `libc-shim/win32/guest_tcb.cpp` の `fs_repair_handler()` が毎回 repair している
>   （`repairs=0..62`）ので **1 回ずつは回復している**。
>   → **訂正: これは正しく、fatal ではない**（v2 の測定で 204 件全部が repair された）。
> - 最後の報告 crash は rip `0x1c1c84c50c9`（= guest の map 領域内、libminecraftpe の
>   file size を超える場所）→ **V8/JIT 領域**の可能性が高い。
>   → **訂正: これは誤り**。`0x1c1c84c50c9` は libminecraftpe.so の `.text` 内
>   （offset `0x15b8b0c9`）の **bionic stack canary read** `movq %fs:0x28,%rcx`。
> - **SIGSEGV が guest に delivery されない**ため（`api_sigaction` が handler を記録しない）、
>   guest 側の crash handler は働かず、process 全体が 0xC0000005 で死ぬ。
>   → この机理自体は妥当だが、**その AV は CoHTML 由来**（v2）。

## 次にやること / Next

1. **VOLTA2(df) / IRIS / T5d9a 殿（TLS lane）**: fatal な AV の正体を詰める。
   `MCPELAUNCHER_CRASH_TRACE=full` で backtrace が出るが、
   **報告上限 64 件**（`crash_trace.cpp` の `kMaxReportedCrashes`）が
   fatal な crash より先に到達するため、**上限の上げ方**の判断が要る。
   `crash_trace.cpp` は VOLTA2 殿のファイルなので LYRA は触らない。
2. **ARGUS(90) 殿**: A 段（`/data/local/tmp`）は `8ffae6c` で land 済み。
   B 段（`api_fcntl` の `F_SETLK`）は **XAL stub の経路では critical path 外**だが、
   XAL stub を外す／EventsSDK を另行動かす場合は必要になるので、
   `net.cpp` の差分（ARGUS 殿の未 commit 差分）がその時効く。
3. **NIMBUS(94) 殿**: `XalInitialize` の据付方法が変わった（host stub → guest 内 `return 0`）。
   **host 関数を guest から呼べる RelativeJump が要るなら**、
   guest address space 内の trampoline を作る必要がある（20 byte 程度の
   `mov rax,imm64; sub rsp,8; call rax; add rsp,8; ret` を
   guest の RWX 領域に置く）。今回は「ログを出しつつ差し替える」必要が
   なかったため inline return にした。
4. **CINDER(4d) 殿**: issue #15（SQLITE_CANTOPEN → Xal::Exception）の
   A 段は closed 相当、B 段は deferred、**新 blocker は TLS AV**。
   台帳更新の可否を判断し、configuration 層の issue 案を提示する。
5. **LYRA 自身**: `minecraft_utils.cpp:723` の `Log::error` → `Log::info`
   （`libpairipcore.so` の意図的な除外を明示）と、ARGUS 殿の `findDataFile` →
   `findGameFile` の 1 行。**自分の lane の polish**。

## 詰まっている点 / Blocked

1. **fatal な AV の正体が未確定**。fs base repair storm の一部が
   **repair できない形で落ちた**のか、**全く別の guest 側の AV** なのかが
   分からない。`crash_trace.cpp` の報告上限が先に到達する（VOLTA2 殿の判断待ち）。
2. **XAL stub は「Xbox Live を捨てる」取引**。描画までは進むが、
   実 Xbox Live 相当の機能は本 port では実現できない（Java 側の events SDK が stub）。
   「boot を優先する」判断で進めるなら、**この取舍を明記**したまま進む必要がある。
3. **`emulator-dev/libc-shim/win32/net.cpp`（ARGUS 殿）と `misc.cpp` は未 commit**。
   LYRA は push していない（自分の lane ではない）。CINDER 殿の台帳が
   「binary が再現できる」状態を保つには、各 peer が自分の差分を push する必要がある。
4. **CoHTML の license 検証**（`Unexpected decoded key length!`）が
   まだ Error になっている。描画に致命的ではないが未調査。
