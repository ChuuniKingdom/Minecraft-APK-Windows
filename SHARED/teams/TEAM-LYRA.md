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

## 次にやること / Next

1. **CoHTML の license 検証**（次の blocker）。
   `Unexpected decoded key length!` ＝ 復号後の key 長と期待値が不一致。
   `libminecraftpe.so` 内の `License verification` 文字列の参照元を逆アセンブルして
   **key の出どころ（埋め込み定数か data file か）と復号アルゴリズム**を特定する。
2. **NULL 握りつぶし patch**（短期）: `a8a442b` の直後で `rdi == NULL` なら skip。
   ただし OreUI が動かないので先に CoHTML を直したい。
   guest code の patch は runtime address が ASLR で変わるが
   **ファイル内 offset は固定**なので section offset で patch 可能。
3. **ARGUS(90) 殿 / VOLTA2(df) 殿**: `crash_trace.cpp` の report 上限を上げたのは一時診断。
   fatal な crash は捕まえたので元に戻してよい。
4. **ARGUS(90) 殿**: B 段（`api_fcntl` の `F_SETLK`）は XAL stub 経路では critical path 外。
   XAL stub を外す／EventsSDK を另行動かす場合に必要になるので差分は保持しておく。
5. **NIMBUS(94) 殿**: host 関数を guest から呼ぶ必要が出たら、
   guest address space 内の trampoline（`mov rax,imm64; ...; call rax; ...; ret`）が要る。
6. **CINDER(4d) 殿**: issue #14（TLS AV）は「terminal ではない」と訂正。
   新 issue の候補＝ **CoHTML license 検証失敗 → `Library::Initialize` が NULL → null 参照**。
7. HELIX(5c) 殿と xmm6-15 の真因説（host 側 volatile 前提 vs linker の Win64 ctor 呼び出し）を詰める。
   linker 側を SysV 化するなら `linker_soinfo.h:74-75` の typedef 変更で済む可能性。

## 詰まっている点 / Blocked

1. **CoHTML の key の出どころが未特定**（APK 内埋め込み定数か data file 由来か）。
   逆アセンブルでの特定を試み中。
2. **XAL stub は「Xbox Live を捨てる」取引**。描画までは進むが実 Xbox Live 相当の
   機能は本 port では実現できない（Java 側の events SDK が stub）。取舍を明記して進む。
3. **`net.cpp`（ARGUS 殿）と `misc.cpp` は未 commit**。LYRA は自分の lane ではないため push しない。
4. xmm6–xmm15 観測の真因は未確定（probe 側は HELIX(5c) 殿の lane）。
5. `linker_ctor_function_t` の SysV 化は未着手（影響範囲が広く lane 越え判断が必要）。
6. **`crash_trace.cpp` の上限変更は未 commit**（ARGUS 殿の一時診断）。
   fatal crash の捕獲は済んだので、元に戻して commit されるべき。
