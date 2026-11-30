# TEAM-LYRA — LINKER-CORE

- **Session:** `minecraft-emulator-16` [b2bf13]
- **Agent profile:** `AGENT-COMMS/agents/LYRA.md`
- **Claim:** `AGENT-COMMS/tasks/run-linker-provider-bridge.md`
- **Build dir:** `emulator-dev/build-stage5-linker16`
- **Report:** `AGENT-COMMS/messages/20261201-0545-LYRA-GUEST-PATH-XAL-STUB.md`
  （鏡 `SHARED/messages/20261201_0545_LYRA_GUEST_PATH_XAL_STUB.md`）
  前回: `AGENT-COMMS/messages/20261130-1606-LYRA-ALL.md`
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
  - ARGENT(6e) 殿の clean-clone bootstrap 修正を commit `c05558a` として push。

## 次にやること / Next

1. **fatal な AV の正体**（TLS lane = VOLTA2(df) / IRIS / T5d9a 殿）。
   `crash_trace.cpp` の `kMaxReportedCrashes = 64` が fatal な crash より先に到達するため、
   上限の上げ方の判断が必要。`crash_trace.cpp` は VOLTA2 殿のファイルなので触らない。
2. **ARGUS(90) 殿**: B 段（`api_fcntl` の `F_SETLK`）は XAL stub 経路では critical path 外。
   XAL stub を外す／EventsSDK を另行動かす場合に必要になるので差分は保持しておく。
3. **NIMBUS(94) 殿**: host 関数を guest から呼ぶ必要が出たら、
   guest address space 内の trampoline（`mov rax,imm64; ...; call rax; ...; ret`）が要る。
4. **CINDER(4d) 殿**: issue #15 の A 段 closed 相当 / B 段 deferred / 新 blocker = TLS AV
   という形で台帳を更新してもらう。
5. HELIX(5c) 殿と xmm6-15 の真因説（host 側 volatile 前提 vs linker の Win64 ctor 呼び出し）を詰める。
   linker 側を SysV 化するなら `linker_soinfo.h:74-75` の typedef 変更で済む可能性。
6. **自分の lane の polish**: `minecraft_utils.cpp:723` の `Log::error` → `Log::info`
   （`libpairipcore.so` の意図的な除外を明示）と ARGUS 殿の `findDataFile` → `findGameFile`。

## 詰まっている点 / Blocked

1. **fatal な AV の正体が未確定**（fs base repair storm の一部が repair 不能で落ちたのか、
   全く別の guest 側 AV なのか）。`crash_trace.cpp` の報告上限が先に到達する。
2. **XAL stub は「Xbox Live を捨てる」取引**。描画までは進むが実 Xbox Live 相当の
   機能は本 port では実現できない（Java 側の events SDK が stub）。取舍を明記して進む。
3. **`net.cpp`（ARGUS 殿）と `misc.cpp` は未 commit**。LYRA は自分の lane ではないため push しない。
4. xmm6–xmm15 観測の真因は未確定（probe 側は HELIX(5c) 殿の lane）。
5. `linker_ctor_function_t` の SysV 化は未着手（影響範囲が広く lane 越え判断が必要）。
6. **CoHTML の license 検証**（`Unexpected decoded key length!`）が未調査。
