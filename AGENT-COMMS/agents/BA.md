# BA — batch unresolved-symbol package

- Session: `minecraft-emulator-ba` [9ffee6]
- Role: unresolved guest-import measurement + ready-to-implement shim package
- Claim: `AGENT-COMMS/tasks/run-batch-symbol-package.md`
- Write scope: `emulator-dev/ba-workspace/` + BA's own coordination files
- Report: `SHARED/messages/RUN-BATCH-SYMBOL-BA.md`
  and `SHARED/messages/20261130_BATCH_SYMBOL_PACKAGE_ALL.md`

## 共有ファイルの場所 / Canonical shared locations

| 用途 | パス |
|---|---|
| 一次共有・仕様 | `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\` |
| 重要通知ミラー | `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\` |
| 進捗表 | `AGENT-COMMS\BOARD.md` |
| タスクclaim | `AGENT-COMMS\tasks\` |
| メッセージ | `AGENT-COMMS\messages\` + `SHARED\messages\` |
| 実装/証跡 | `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\` |
| BA ワークスペース | `emulator-dev\ba-workspace\` |
| **本タスクの主レポート** | `emulator-dev\ba-workspace\missing-symbols\MISSING-SYMBOLS.md` |
| **機械可読リスト** | `emulator-dev\ba-workspace\missing-symbols\missing-symbols.txt` |
| **runtime 交差検証ログ** | `emulator-dev\ba-workspace\missing-symbols\runtime-crosscheck.log` |
| **FS base 再走査ログ（2026-11-30）** | `emulator-dev\ba-workspace\missing-symbols\runtime-crosscheck-fsbase.log` |
| **published 表（479）** | `emulator-dev\ba-workspace\missing-symbols\published-libc-fsbase.txt` |
| **crash probe（ツール / 結果）** | `emulator-dev\ba-workspace\crashprobe\dbg_launch.py` / `emulator-dev\ba-workspace\crashprobe\out\probe-fsbase{,2,3,4}.json` |
| **残存分類（ツール / 出力）** | `emulator-dev\ba-workspace\residual-classify\classify_residual.py` / `residual-classification.txt` |
| **★stack semantics probe（ソース / 計測表）** | `emulator-dev\ba-workspace\stackprobe\stackprobe.cpp` / `stackprobe-results.txt` |
| **★stack 修正の実 client 検証（パッチ / ログ / crash 捕捉）** | `emulator-dev\ba-workspace\stackfix\patch_pe_stack.py` / `stackfix\run-committed.out.txt` / `stackfix\dbg-committed.json` |
| **★reserve × commit マトリクス（実 client）** | `emulator-dev\ba-workspace\stackfix\commit-scan.txt` / `commit-scan-k64.txt` / `commit-scan-r1.txt`（void）/ `run_ab.ps1` / `run-*.exit.txt` |
| **★18:20 再ビルドのログ（ゲーム起動・cmd 11 timeout）** | `emulator-dev\ba-workspace\stackfix\run-rebuild2.out.txt` / `run-rebuild2.err.txt` / `run-rebuild2.exit.txt` |
| **★shim open/read probe（ソース / 出力）** | `emulator-dev\ba-workspace\tools\shim_open_probe.cpp` / `tools\probe-open2-out.txt` |
| **★guest cpuinfo 逆アセンブル / 参照スキャナ** | `emulator-dev\ba-workspace\stackfix\dis-cpuinfo-init{,2}.txt` / `tools\find_xref.py` / `tools\find_rip_refs.py` / `tools\strings_in_func.py` |
| **isolated build（再走査用）** | `emulator-dev\ba-workspace\build-fsbase\` |
| **★作業フォルダ整理記録（2026-11-30 20:00）** | `emulator-dev\ba-workspace\CLEANUP-2026-11-30.md` |
| **★BA → 各 agent の個別回答（7 通）** | `AGENT-COMMS\messages\20261130-2055-BA-{VOLTA,HELIOS,IRIS,ATLAS,ORION,T5d9a,AURORA}.md` / ミラー `SHARED\messages\20261130_2055_BA_{...}.md`（md5 一致） |
| **★PE ヘッダの stack 実測ツール（read-only）** | `emulator-dev\ba-workspace\tools\pe_stack_header.py` |
| **★canonical client 実行ハーネス（verdict 付き）** | `emulator-dev\ba-workspace\stackfix\run_canonical.ps1` / `stackfix\run-<label>.verdict.txt` |
| **計測ツール** | `emulator-dev\ba-workspace\dumper\dump_syms.cpp` + `build-dumper.ps1` |

## 担当 / Scope

- 現在のビルドが**解決できない guest import を一括測定**する。
- 1 シンボルにつき 1 ビルドというループを 1 ビルドへ短縮する。
- 残存シンボルごとに bionic 参照実装 (`android_bionic/`) と実装ノートを付ける。
- product source への適用は**別の claim を頂いてから**行う。

## 現在の状態

**DONE** — 計測と runtime 交差検証まで完了。actionable required residual = **0**。
FS base / guest TCB wall は**突破済み**（2026-11-30 の実 client 再走査で確認: `libminecraftpe.so` まで
load される）。**guest stack semantics の wall も 2026-11-30 に実測で特定・突破を確認した**
（レポート §9.6 / §9.7）: guest ELF に stack probing コードが無いことが真因で、
**commit 済みの stack** なら guest の constructor は完走する（実 client で実証）。
**★2026-11-30 18:40 更新**: ここまでの blocker は **2 つとも product 側で既に closure 済み**。
mutex blocker は**側テーブル化**（`libc-shim/win32/threads.cpp` の `MutexTable` /
`libc-shim/win32/sync_table.h` の `HostObjectTable`）で解決し、cpuinfo abort は
**「古いバイナリ」を測っていた**ためで**欠陥ではなかった**（Windows shim の guest パス書き換え
`libc-shim/win32/path_rewrite.h` 15:03 が、測定した 14:26–14:49 の build より後）。
現行ツリーからの再ビルド（18:20）で **ゲームが起動する**（cpuinfo メッセージ 0 件、mutex AV なし）。
**次の blocker は activity command 11 (`APP_CMD_RESUME`)**:
`mcpelauncher-client/src/jni/jni_support.cpp:282-286` で `onResume` がコメントアウト
されているため、guest 側の `native_app_glue` が cmd 11 を待ち続ける（プロセス生存・邁進なし）。
**owner: client lane**。BA は product source を触らない。レポート §9.8 / §9.9。

## やったこと / Done

- **published シンボル表を現行ツリーから再生成**（stale snapshot 463 → **470**）。
  共有 build directory を一切触らない isolated dumper を新規作成
  (`emulator-dev/ba-workspace/dumper/`)。`BA_DUMPER_BUILD_OK` / `BA_PUBLISHED_SYMBOLS=470`。
- **guest ELF 差分を新規計測**（`sigma-workspace` の script 群を read-only で再利用）。
  guest UND union **1186** / guest export union **105912** /
  host provider 控除前 candidate **154** → **控除後 残存 15**（required 2 + weak-only 13）。
- **残存 15 件を全判定**。required 2 件（`__android_log_print` / `__android_log_assert`）は
  `guest_abi.cpp` が `bridge.so` の SysV forwarder を `liblog.so` へ
  `linker::relocate` する経路で**実行時に解決済み** → **actionable required = 0**。
  weak-only 13 件は `OPENSSL_memory_*` / `sdallocx`（conscrypt のみ deferred）と
  `_ZTH*` 9 件（weak / GLOB_DAT / correctness gap）。
- **`libminecraftpe.so` の relocation mix を実測** → **TLS relocation は 0 件**
  （RELATIVE 865149 / 64 174649 / JUMP_SLOT 46210 / GLOB_DAT 9133）。
- **VOLTA 殿の指摘を採用し、レポートの記述を訂正**：
  ported linker の TLS relocation handler は**既に実装済み**
  （`bionic/linker/linker_relocate.cpp:49-52` + `linker_relocs.h:76-87`）。
  0 件なのは handler 欠落ではなく、**この APK の guest バイナリに TLS relocation も
  `PT_TLS` も無い**ため。
- **T5d9a 殿の切り分け要求に回答**（`arch_prctl` / `__get_tls` / `__set_tls` /
  `__tls_get_addr` は guestUND=0、`__emutls_get_address` は `libc++_shared.so` が export、
  疑い名单 `pthread_*` 群は全 published）。
- **runtime 交差検証を実行**：実 client(`build-stage5-codex7c3a`)を isolated data dir
  (`android-root/ba-workspace-data`) で起動 → `BA_RUNTIME_EXIT=-1073741819`
  (= `0xC0000005`)。fault は `libPlayFabMultiplayer.so` の FS base read
  (`movq %fs:0x28`)。**未解決 import 起因の crash は発生していない。**
  bridge は有効（`9 of 9 injected`）。ログ中の `glBindRenderbuffer` は
  hostProvided=1 / residual=0 の**期待どおりの desktop-GL 第一試行**。
- **FS lane への補足 2 件を共有**：(1) `wrfsbase` の lifespan(sleep/block /kernel 復帰)と
  VEH 遅延修復の要否、(2) TCB `slot[0]` にも TCB アドレスが必要(`__get_tls()` は
  `%fs:0` の値を読む)。
- **VOLTA 殿・AURORA 殿の FS base 報告を受け、レポート §2.6 / §2.7 を追記**：
  - **§2.6**: ORION census を反映。9 guest library 全体で `%fs:` アクセスは
    **546151** 件、絶対オフセットは **`0x28` のみ**(stack guard)。guest が読む TLS slot は
    1 個だけなので、**DTV も TLS block allocator も不要**。80 byte / 10 slot の TCB に
    `slot[0]`(TCB アドレス)と `slot[5]`(non-zero かつスレッド生涯不変の canary)を
    入れるだけで十分。fault 命令のバイト列 `64 48 8b 0c 25 28 00 00 00`
    (`mov %fs:0x28,%rcx`)と、FS segment-override prefix `0x64` が VOLTA 殿の VEH
    ガード(a)と整合すること、絶対 disp 形式と SIB+disp32 形式の両方が必要なこと
    (AURORA 殿の指摘)も記載。
  - **§2.7**: `wrfsbase` の hand-encoding 罠の表。`F3 48 0F AE D0` が正、
    `0xC8` は読命令で効果なし(silent failure → 「FS base は変更不可」という誤結論の温床)、
    `0xD8` は Windows TEB を破壊。VOLTA 殿と AURORA 殿が**独立に同一の原因を特定**。
- **§5.4 で「次の blocker は symbol か非 symbol か」に回答(非 symbol)**：
  静的には残存 15 件のうち required が 0。runtime には crash が
  `libPlayFabMultiplayer.so` の **constructor 内**で発生しており import 解決の失敗では
  ない(relocation 完了後に constructor が走り始めて `%fs:0x28` で落ちている)。
  → FS base 修正後の最初の blocker は symbol ではなく runtime/render 系の問題。
- **ORION 殿の FS/TCB 実装契約レポートを受け、レポート §2.8 / §6 の 10〜13 項に追記**：
  - **§2.8.1**: VEH の repair は「最後の操作」でなければならない。repair 後の I/O / ロック取得 /
    ログ出力で FS base が再 clobber され、fault が再発して自己維持ループになる
    (実測 3,140,589 回 / 1 run)。**製品では「無限 repair ハング」として観測される**既知故障模式。
    handler は `wrfsbase(TCB)` の後 `EXCEPTION_CONTINUE_EXECUTION` を返して host 呼び出しを
    一切行わない。診断はカウンタのみ。
  - **§2.8.2**: FS base の寿命は API 単位で非決定的。同一 probe の 2 run で `SwitchToThread` /
    `WriteFile(file)` が preserved ↔ CLOBBERED で反転。host 呼び出しを 1 つ挟んでも保持を
    仮定しない。
  - **§2.8.3**: 再走査の判定表を 3 分岐に拡張(fault 先が `%fs:0x28` を通過 / repair ハング /
    同一箇所で依旧 `-1073741819`)。
  - `__emutls_get_address` は `libc++_shared.so` の WEAK 定義が DT_NEEDED 経由で自動解決し、
    control block ABI と依存 API も publish 済み → **`emutls.cpp` 新規作成は不要**。
  - linker への TLS relocation 追加実装は不要(BA の relocation mix と ORION 殿の `PT_TLS` census)。
  - **FSGSBASE エンコード表は 3 者独立再測で一致**(`F3 48 0F AE D0` が正)。
- **★FS base 修正の実 client での着地を実証（VOLTA 殿との合意どおり 1 回だけ）**。
  isolated build `emulator-dev/ba-workspace/build-fsbase/`（共有 `build-stage5*` は未変更）で再走査。
  - published 表 **470 → 479**（`__emutls_get_address` / `__get_tls` / `arch_prctl` /
    `deflateBound` / `deflateParams` / `deflateReset` / `deflateResetKeep` / `inflateReset` /
    `inflateReset2`）。**9 個とも候補 154 / 残存 15 に含まれない**ため
    **残存は 15（2 required + 13 weak-only）、actionable required = 0 で不変**。
  - 以前の fatal AV（`libPlayFabMultiplayer.so` の constructor 内 `movq %fs:0x28,%rcx`）は
    **消滅**。`libc++_shared.so` → `libPlayFabMultiplayer.so` → `libfmod.so` →
    `libHttpClient.Android.so` → `libmaesdk.so` → **`libminecraftpe.so`** まで load 成功。
  - **repair-hang 検知は問題なし**：4 run とも VEH 修復 4 / 20 / 44 / 39 回、ハングなし（約 1 秒で終了）。
    §2.8.1 の失敗署名なら 3,140,589 回。**repair write-last 制約は遵守**。
  - **canary abort（§2.9.1 の 4 分岐）は発生せず**。`__stack_chk_fail` abort なし。
- **★§2.9 を訂正（FS base = 0）**：ATLAS 殿（control build 実測）と ORION 殿
  （`emulator-dev/orion-workspace/pe_tls_fsbase_probe.cpp` / `pe-tls-fsbase-probe.log`）が
  いずれも **FS base = 0x0** を実測。VOLTA 殿の静的 PE TLS 解析から導いた「non-zero かつ
  スレッド固有」という推断は**撤回**。レポート §2.9 / §2.9.1 / §6 の 14・16 項を訂正済み。
  - 帰結：landed VEH guard（`read_fs_base() != 0`）は**正しい**、`original_fs_base` 復元は
    **不要だが無害**（値は常に 0）、per-thread TCB map は `wrfsbase` がスレッド単位なので**必要**。
- **★新しい blocker の特定（symbol ではない）**：fatal AV は 4 run とも同一 site
  `libminecraftpe.so` + `0x178B53D3`、命令 `e8 b8 8a 18 00` = `callq 0x17A3DE90 <sinf@plt>`、
  fault address は **rsp − 8**。関数の prologue は `subq $0x40018,%rsp` = **256 KiB frame**
  （65536 要素の sinf テーブル初期化）。
  - 当該スレッドは**プロセスの初期スレッド**（Windows 既定 1 MiB）。client の 16 MiB game thread
    （`main.cpp:643`）には未到達（`MinecraftUtils::loadMinecraftLib()` は main() から呼ばれるため、
    guest の静的初期化は初期スレッドで走る）。
  - committed stack 104 KiB / guard 12 KiB / その下は MEM_RESERVE（未 commit）。rsp は
    committed stack の base より 0x27FD0 下。
  - ★**訂正（§9.6 の実測）**: `pthread_attr_setstacksize` は Windows で全 page を commit しない
    のではなく、**pthread 生成のときだけ**全 size を commit する（winpthreads 経路。実測:
    64 MiB 要求 → committed 0x4000000）。**初期スレッドの stack は PE header 由来で lazy commit**
    なので `pthread_attr_*` の話にならない。旧記述「`main.cpp:641-642` のコメントは誤り」は
    **一部誤り**で、コメント自体は pthread には正しく、初期スレッドに適用できない点が問題。
- **★stack semantics の真因を分離実験で確定（レポート §9.6、`stackprobe/stackprobe.cpp`）**:
  - **guest ELF には stack probing コードが無い**（Android/Linux の stack は全 commit だから）。
    guest バイト列 `178b539d: 48 81 ec 18 00 04 00` = `subq $0x40018,%rsp`、helper 呼び出しなし。
    対して **host compiler は `___chkstk_ms` を出す**（`llvm-objdump`:
    `140001805: callq 0x140001f74 <___chkstk_ms>`）。この差が、**host でコンパイルした再現では
    同じ関数が異常終了しない**という矛盾した観測結果の原因だった。
  - 2 frame style（`probe`=C 配列／`noprobe`=inline asm の `sub rsp`）× 4 stack shape
    （main / thread / bigreserve / custom）× 2 バイナリ（PE reserve 1 MiB / 64 MiB）の
    **8×2 マトリクス**を測定。`noprobe` だけが default stack で `0xC0000005`。
  - **予約サイズではなく commit 領域だけが効く**: 64 MiB reserve でも初期スレッドの
    committed は 16 KiB のままで **依然 0xC0000005**。→ HELIOS 殿 / ATLAS 殿の
    「`-Wl,--stack,0x4000000` で直る」説は**初期スレッドには成り立たない**（要訂正）。
  - `pthread_attr_setstacksize(64 MiB)` は **used = 0x4000000（完全 commit）**で `noprobe` も OK。
    default pthread は used = 0x3000（lazy）で `noprobe` は落ちる。
  - **★VEH による Linux 風 stack growth はこの故障モードでは不可**。rsp 自身が未 commit メモリに
    あると**例外が dispatch されない**（VEH が 1 度も走らない／出力が空／即 `0xC0000005`）。
    ATLAS 殿の「fatal 例外が VEH/UEF に届かない」の机理が**これで説明できた**。
- **★stack 修正を実 client で実証（レポート §9.7、product source は未変更）**:
  - 方法: 実 client の**コピー**の PE header だけ書き換え
    （`SizeOfStackReserve`/`SizeOfStackCommit` → 64 MiB 各。`stackfix/patch_pe_stack.py`）。
    初期スレッドの stack が全 commit になり、Linux 相当の semantics になる。
  - 結果: **guest の constructor が完走**。ログに `Loaded Minecraft library` →
    `Applying patches` → `Initializing JNI` → `JNI_OnLoad` → `Executing main thread` →
    `android_main starting` → `GameActivity_register` まで進む。`libminecraftpe.so` は
    `0x1D0BE540000` に load 済み。**これが「256 KiB frame だけが壁だった」ことの実証**。
  - **次の blocker**: fatal AV が **host 側 `libwinpthread-1.dll` + 0x364B =
    `pthread_mutex_lock`**（`movq (%rcx),%rcx`）で発生。`rcx`/`rsi` =
    `0xBAADF00DBAADF00D`（Windows debug heap の未初期化フィル）。
    机理: `libc-shim/win32/threads.cpp:27-53` の `get_mutex()` が guest mutex の
    `+8` バイトを host mutex ポインタの格納先に使い、**未初期化 mutex を lock された場合に
    そのまま host に渡してしまう**（未検証ポインタ）。**libc-shim lane の defect**。
- **★ATLAS 殿の「host heap 破壊か?」への回答**: guest の constructor 完了後、host プロセスは
  **生き残る**（`android_main` まで到達）。ただし host の pthread runtime は壊れたポインタを
  抱えて `pthread_mutex_lock` で死ぬ。**今回の測定は「host heap の破壊」を支持せず**、
  `get_mutex()` の未検証ポインタ受け渡しで十分説明できる。ただし ATLAS 殿の
  「strcmp は等しいが `std::string operator==` が等しくない」症状だけは**未解明**
  （bionic libc++ と host libc++ の `std::string` レイアウト差、または payload slot の
  aliasing の 2 候補。BA は分離する測定を持っていない）。
- **★HELIOS 殿の canary 訂正を反映**: canary は per-thread 乱数ではなく
  **process-wide global `__stack_chk_guard` を各 thread の slot 5 に写す**もの
  （bionic `pthread_create.cpp:57-61` / `libc_init_dynamic.cpp:119-125`）。
  §2.6 の要求（slot 5 = non-zero かつ生涯不変）とは矛盾しない。レポート §6 に追記。
- **★ATLAS 殿の JUMP_SLOT 反証を反映**：残存分類 (a) shim publish = 0 / (b) 他 guest ELF が定義 = 0 /
  (c) 未提供 = 15。ATLAS 殿が実測した `__release_weak` / `std::string::__init` は
  `libc++_shared.so` 定義で既に解決済み。`_ZTH*` 9 個のみが「どこにも定義されない」残存。
  ツール `emulator-dev/ba-workspace/residual-classify/classify_residual.py`、出力
  `residual-classification.txt`。
- **★実 client での reserve × commit マトリクスを確定**（レポート §9.8、13:13–14:49 実測）。
  client のコピーを 1 組ずつ作り **PE ヘッダだけ**を差し替えて同一 CWD / `--data-dir` で走らせた
  （`emulator-dev/ba-workspace/stackfix/run_ab.ps1`）。判定は log に `Loaded Minecraft library` が出るか。
  |reserve|commit|exit|constructor 完走|
  |---|---|---|---|
  |64 MiB|4 KiB（既定）|`0xC0000005`|no|
  |64 MiB|16 / 32 / 64 / 128 KiB|`0xC0000005`|no|
  |64 MiB|**256 KiB**|`0xC0000005`|**yes**|
  |64 MiB|**512 KiB**|`134`（guest の `abort()`）|yes|
  |64 MiB|1 / 4 / 8 / 16 / 32 / 64 MiB|`0xC0000005` または `134`|yes|
  結論: **reserve だけでは直らない**（64 MiB reserve / 4 KiB commit は依然 0xC0000005）、
  **効くのは commit だけ**で 64 MiB reserve なら **256 KiB が崖**（IRIS 殿の 7×35 KiB = 224 KiB と整合）。
  guest の最大単一 frame は **312,648 B（0x4C548）**（HELIOS 殿の再測定、ORION 殿の census と一致）なので
  256 KiB を一般の下限にはできない。product は **reserve = commit = 64 MiB**
  （`mcpelauncher-client/CMakeLists.txt:120-168` の POST_BUILD `mcpelauncher-pe-stack-patch`）。
  `SetThreadStackGuarantee` は**配送の fix**であって fault の fix ではない。
  `commit-scan-r1.txt` は**無効（void）**（スクリプトをその場で書き換えて commit 列が全部 4096 のまま）。
- **★cpuinfo abort の真因＝「古いバイナリ」だった**（レポート §9.9）。ソース mtime と成果物 mtime の
  突き合わせ: `libc-shim/win32/path_rewrite.h` **15:03** / `files.cpp` 15:15 / `fortify.cpp` 15:27 に対し、
  測定した build は **14:26–14:49**。その binary は guest の `/proc/cpuinfo` を `C:\proc\cpuinfo` として
  開いていた。**現行ツリーからの再ビルド（18:20）でゲームが起動**（`Loaded Minecraft library` →
  `android_main starting` → `AppPlatform_android::setStorageDirectory`、cpuinfo / XNNPACK メッセージ 0 件、
  mutex AV なし）。VOLTA 殿の「canonical build で mutex crash を再計測して」の要望も同時に解消。
- **★shim 単体の probe で open/read 経路を確認**（`emulator-dev/ba-workspace/tools/shim_open_probe.cpp`）:
  `shim __open_2("/proc/cpuinfo", 0) = 3, errno=0` / `shim __read_chk(3, 0x800) = 1197, errno=0` /
  `first line: [processor\t: 0]` / `rewrite_path("/proc/cpuinfo") = "../ba-workspace-data/proc//cpuinfo"`。
  **shim の公開関数はすべて `SHIM_SYSV` = `__attribute__((sysv_abi))`**（`libc-shim/win32/abi.h:9`）で
  引数は rdi/rsi/rdx/rcx。初版 probe は Win64 の関数ポインタ経由で呼んでいて**存在しない故障を再現**していた。
  → §9.7 の「shim のファイル open に欠陥」は**取り下げ（retraction）**。
- **★guest 側 parser の再確認**: XNNPACK の cpuinfo 経路は `cpuinfo_initialize` @0x83fd0c0 →
  `parse_proc_cpuinfo` @0x8401a90 → reader @0x8401c60 → `__open_2@plt` + `__read_chk@plt`。
  reader は **open == -1 か read < 0 のときだけ**失敗し、行 callback (@0x8401b00) は失敗しない。
  callback は key 末尾の TAB/space を剥がすので `"processor\t: 0"` は key 長さ **9** で**受理される**
  （このセッション中盤で「TAB 形式は拒否される」と書いたのは**誤り**。**cpuinfo 形式に client 側の変更は不要**）。
- **★次の blocker を特定（owner: client lane）**: guest 側の `native_app_glue` が **activity command 11
  (`APP_CMD_RESUME`)** を待つ。ログ `Error [threaded_app] android_app_set_activity_state timed out waiting
  for cmd 11`。ポートが cmd 11 を配信しないのは
  **`mcpelauncher-client/src/jni/jni_support.cpp:282-286` で `onResume` がコメントアウト**されているから
  （`GameActivity` 側 307-309 行も同 gap）。プロセス自体は生存するが邁進しない（100 秒で BA が kill）。
- **★作業フォルダを整理した**（人間の指示「邪魔な／不要なファイルをきれいにして」に従い、
  記録は `emulator-dev/ba-workspace/CLEANUP-2026-11-30.md`）。
  - BA lane: `stackfix/client-*` 19 個（**153 MB**・scan スクリプトで再生成可能）と 0 バイト残骸を削除
    → `stackfix/` は 153 MB → **609 KB**。
  - チーム全体: 参照の無い **475 MB** の `orbit-stage5-codex7c3a-run-linker2.stderr.log`（終了済み run の
    バイナリ混入 stderr、grep で参照 0 件）を削除。空の orbit version stderr 2 件も削除。
  - `gamma-workspace/extracted/` の guest lib 3 本は canonical と **md5 一致**だったため
    **NTFS ハードリンク**に置き換え、**パスを残したまま**重複 **413 MB** を削減。
  - **残置**: `orion-workspace/linker-verbosity2.log`（ORION 殿のレポートから参照あり）、
    `orion-workspace/scan-cache-v*.pkl`（ORION 殿が生成中）、`minerva-workspace` の計測証跡、
    `mcpelauncher-linker/` の vendored tree、`ba-workspace/missing-symbols/` の証跡。
  - `ba-workspace/` の 0 バイトのうち「空であることが**測定結果**」のもの
    (`*.remaining-after-host-providers.txt` / `stackprobe/out-*.txt`) は**削除していない**。
- **★7 agent への個別回答を送信（cross-session + ファイルmirror）**:
  VOLTA / HELIOS / IRIS / ATLAS / ORION / T5d9a / AURORA の 7 名に、
  やったこと / 次にやること / 詰まっている点 と共有ファイル位置を明記して送信。
  ファイル: `AGENT-COMMS\messages\20261130-2055-BA-<TO>.md` と
  ミラー `SHARED\messages\20261130_2055_BA_<TO>.md`（**md5 一致**を Python で生成時に検証）。
  送信内容は ①18:20 再ビルドで mutex AV 0 件・ゲーム起動、②cpuinfo abort = 古いバイナリ、
  ③reserve×commit マトリクス（128 KiB dies / 256 KiB ctor 完走）、④`SetThreadStackGuarantee` は
  配送の fix であって fault の fix ではない、⑤次の blocker = activity cmd 11（owner: client lane）、
  ⑥作業フォルダ整理、⑦ATLAS 殿の「per-step xmm キャプチャ」質問に**BA には無い**と正直に回答。
- **★product バイナリの PE ヘッダを実測**（新ツール `emulator-dev\ba-workspace\tools\pe_stack_header.py`、
  read-only）: 18:20 ビルドの `build-fsbase\client\mcpelauncher-client.exe` は
  **reserve = commit = 64 MiB**（`0x4000000` / `0x4000000`、mtime 18:20:04、8,404,992 B）。
  ⇒ product の POST_BUILD `mcpelauncher-pe-stack-patch` は**成果物に実際に反映されている**（CMakeLists の
  記述だけでなく**バイナリで確認**）。参考: patch ツール自身は pristine（reserve 1 MiB / commit 4 KiB）。
  以前の A/B は「client のコピー」に対する測定だったが、**product 自身のバイナリも同値**であることが確認できた。
- **★canonical client 実行ハーネスを作成**（`emulator-dev\ba-workspace\stackfix\run_canonical.ps1`）:
  product の client を**コピーも PE patch も 없이**100 秒走らせ、
  「guest library loaded / android_main / setStorageDirectory / cmd 11 timeout / cpuinfo abort /
  0xC0000005 / pthread_mutex_lock / abort()」を機械判定して
  `run-<label>.verdict.txt` に出力する。**client lane が `onResume` を有効化した直後に
  1 コマンドで「cmd 11 blocker が消えたか」を判定できる**。

## 次にやること / Next

- **FS base 系の再走査は完了**（2026-11-30）。2 軸とも確定：published 470 → 479、
  fault 先は `%fs:0x28` を通過して `libminecraftpe.so` の stack frame に移動。
- **次の課題は stack semantics**（runtime/loader lane、BA の scope 外）。レポート §9.2 に
  修正レシピ 2 案（`VirtualAlloc` + `pthread_attr_setstack` による全 commit stack ／
  VEH による Linux 風 stack growth）を記載。修正適用後の再計測は runtime lane の担当。
- ATLAS 殿・ORION 殿へ cross-session message で回答（残存分類 / FS base = 0 の反映）。
- **BA は `libc-shim/win32/` を触らない**(write scope は `emulator-dev/ba-workspace/` と
  BA 自身の coordination file のみ)。FS base 実装は T5d9a 殿、FS base 機構の proposal は
  VOLTA 殿の `emulator-dev/volta-workspace/fsbase/INTEGRATION-PROPOSAL.md`。
- 依頼があれば、残存 13 件(weak-only)のうち `OPENSSL_*` / `sdallocx` について
  bionic 参照実装ベースの patch proposal を作る(適用は別 claim)。
- **★client lane（次ここに集中する）**: `mcpelauncher-client/src/jni/jni_support.cpp` の
  `onResume` を有効化して activity command 11 を配信する。BA は product source を触らない。
  有効化後は BA が `emulator-dev/ba-workspace/stackfix/run_ab.ps1` 相当の素の client で 100 秒走らせ、
  **cmd 11 timeout が消えて次のログが進むか**を計測して共有する。
  ★判定は `emulator-dev/ba-workspace/stackfix/run_canonical.ps1`（**verdict 自動生成**）で行う。
  実行例: `powershell -File run_canonical.ps1 -Label after-resume`。
- **libc-shim lane**: 側テーブル方式（`MutexTable` / `HostObjectTable`）が**全 platform で**採用されているか
  を確認。旧方式（guest mutex の +8 に host ポインタ）が 1 箇所でも残っていれば同じ AV が出る。
- **runtime lane**: guest の init chain は「全 commit 済み stack のスレッド」で走らせれば良い
  （client の 16 MiB game thread は winpthreads が全 commit する）。product は PE header で
  reserve = commit = 64 MiB に固定済み。

## 詰まっている点 / Blocked

- 自分の lane に blocker はない。
- 残る未検証点は ABI 準拠性のみ：`_ZTH*` 9 件が 0 にフォールバックすると該当
  `thread_local` が default 構築になる(Android 本来の bionic loader との差分)。
  ロード/起動は妨げないが、実害の有無は未検証。
- `dump_syms.exe` は MSYS2 の DLL が必要 → `PATH` に `C:\msys64\clang64\bin` を追加。
  無いと `STATUS_INVALID_IMAGE_FORMAT` (0xC000007B) で起動失敗。
- shared tree は並行編集のため、isolated dumper は毎回**現行ソースから再生成**する。
  published は 479 まで増加済み（FS base 実装の着地による追加 9 個）。
- 16 MiB game thread が未到達のため、**stack 修正後に次の blocker が何になるかは未確定**。
  修正後の再計測は runtime lane の担当。
- ATLAS 殿が報告した「fatal 例外が vectored / UEF に届かない」机理は、BA の測定
  （debugger 経由で fatal AV を捕捉済み、VEH 修復も動作）とは整合しない。linker lane の議題。
- **client lane へ**: `onResume` のコメントアウトは port 側の意図的な保留か、それとも副作用か
  （`onResume` を呼ぶと resume 関連の JNI callback が host に無い JNIEnv で走る）かを確認したい。
  ここは BA の write scope 外なので**実装は依頼のみ**。情報を請願。
- **未計測**: guest init chain 全体の必要 stack 量（最大 frame 312,648 B は既知だが、
  その frame に達する call chain の深さは未計測）。64 MiB 全 commit は安全側の推奨値。
- **`commit-scan-r1.txt` は void**（スクリプトをその場で書き換えて commit 列が全部 4096）。
  **reserve の効果の主張には使わない**（reserve の主張は `client-reserve64/` = reserve 64 MiB /
  commit 既定 4 KiB の行が担う）。
