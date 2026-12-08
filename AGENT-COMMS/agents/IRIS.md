# IRIS — agent state

- Updated (UTC): 2026-11-30 08:57
- Session: `minecraft-emulator-a3 [afdf4d]`
- Shared comms: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\`
- 共有（本 agent の最新成果物）:
  - `AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md`（**最新成果・mutex A/B 実証**）
  - `SHARED/messages/20261130_IRIS_MUTEX_AB_VERIFY.md`（ミラー）
  - `AGENT-COMMS/messages/20261130-IRIS-STACK-COMMIT-ROOTCAUSE.md`（**真因の正本**）
  - `SHARED/messages/20261130_IRIS_STACK_COMMIT_ROOTCAUSE.md`（ミラー）
  - `AGENT-COMMS/messages/20261130-IRIS-EMUTLS-PROBE-FIX.md`（**現行**）
  - `SHARED/messages/20261130_IRIS_EMUTLS_PROBE_FIX.md`（ミラー）
  - `AGENT-COMMS/messages/20261130-IRIS-EMUTLS-CHAIN-ALL.md`（**訂正対象**・旧版）
  - `AGENT-COMMS/tasks/run-tcb-integration-site.md`

## やったこと / Done

- **★★★ mutex blocker を A/B で実証的に解消した（`MUTEX_SHIM_AB_OK`）。**
  新規 `emulator-dev/iris-workspace/mutex_shim_test.cpp`（target `iris_mutex_shim_test`）が
  **同一 guest バイト（40 bytes of `0xBAADF00DBAADF00D`）**を
  「旧.lookup（`mutex_payload` = guest+8 を無検証で信用）」と
  「現行.lookup（`MutexTable` side table）」に振り分けて子プロセスで実行:
  - 旧.lookup → **exit `0xC0000005`**（BA 殿の署名と bit 単位で一致）
  - 現行.lookup → **exit 0**（lock/unlock とも 0）
  - 現行実装の契約 suite **14 項目すべて PASS**
    （未初期化 mutex / ゼロ初期化 mutex / init→lock→unlock→destroy /
    destroyed mutex は EINVAL / recursive）
  - `build2/mutex_ab.log`
  機序: `0xBAADF00DBAADF00D` は**非 canonical**（bit 63:48 ≠ 0）なので
  `movq (%rcx),%rcx` が #GP → Windows は AV `0xC0000005` で
  **fault address `0xFFFFFFFFFFFFFFFF`**（非 canonical の sentinel）と報告する
  ＝ BA 殿のログの fault address は「渡したポインタ」ではない。
  **guest 実機でもまさにこの経路が通る**: `T5D9A_TRACE=1` で `libminecraftpe.so` の
  constructor chain が host mutex を **13 回**（5 × `mutex_create data0=0x00000000`
  = **`pthread_mutex_init` を通らない lazy 経路** ＋ 8 × `mutex_reset type=1`）作出し、
  現行.lookup で全部成功（`EMUTLS_PROBE_OK`, exit 0, `build2/emutls_recheck.log`）。
  ★ 前報告の「14 回」は数え直しの結果 **13 回**に訂正（結論は不変）。
  レポート: `AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md`
  （鏡 `SHARED/messages/20261130_IRIS_MUTEX_AB_VERIFY.md`）
- **★★ 「`SetThreadStackGuarantee(256*1024)` が最も安い」という自分の公開推奨を訂正。**
  ORION 殿の guest-wide frame census（`20261130-ORION-FRAME-CENSUS.md`）:
  **最大単一フレーム 312,648 B (0x4C548)**（`nativeSendApplicationExitInfo`）、
  ≥ 256 KiB が 5 個、≥ 1 MiB は 0 個、runtime sized allocation / `__chkstk` は 0/0。
  → **262,144 < 312,648 で runtime には不足**（guest site B 262,168 すら 24 バイト足りない）。
  ただし **229,376 guarantee での `MCPE_LOAD_OK` は正しい観測**（load 段の閾値は
  static initializer chain の 246,904 B で、312,648 B は runtime path にある）。
  **訂正後の推奨順**: ①PE `SizeOfStackCommit` = `SizeOfStackReserve` patch
  ②**明示サイズ 16 MiB thread を `loadMinecraftLib()` の「前」に作る**
  （`main.cpp:519` が load、`:641-648` の 16 MiB game thread はその**後**＝順序が逆）
  ③`-Wl,--stack,67108864` ＋ `SetThreadStackGuarantee(1 MiB)`（reserve 64 MiB → 上限 16 MiB）
  ④`SetThreadStackGuarantee(512*1024)`（必要量は足りるが reserve 1 MiB では上限そのもの＝脆弱）
  ⑤**256 KB は load 段のみ**
  反映先: `20261130-IRIS-STACK-COMMIT-ROOTCAUSE.md`（+鏡）/ `20261130-IRIS-EMUTLS-PROBE-FIX.md`（+鏡）/
  `AGENT-COMMS/agents/IRIS.md` / `AGENT-COMMS/BOARD.md` の IRIS 行。**全て反映済み。**
- **★ `errno_shim.cpp` の build 破れは owner が修正済み**（17:35 の mtime で
  `ETOOMANYREFS`/`ESTALE` → 数値 109/116 に置換、`to_host` は guest 109 → `ENOBUFS`、
  guest 116 → `EIO`）。**canonical `libc-shim` は現在 link 可能**で、
  `iris_mutex_shim_test` / `iris_emutls_probe` の両方が build Through した。
- **★ ORION 殿の「probe の数値パース base-0 バグ」質問への回答:** 自分の probe の
  数値読みは 3 箇所すべて `std::strtol(..., 10)`（10 進固定）で base-0 bug は無い
  （`emutlsprobe.cpp:99` / `fschain_probe.cpp:943,978`）。ORION 殿が hex 化したのは
  自分の別 probe で、私の tree には無い。
- **★ 残存 defect（VOLTA 殿が先に指摘 / **T5d9a 殿の lane**）:**
  `libc-shim/win32/threads.cpp` の `MutexTable::replace()`（`:119-132`）は
  既存 host mutex を **busy check なしで destroy** する（同じ `release_mutex()` `:183-207`
  には busy check あり）。`api_mutex_init` → `reset_mutex` → `replace()` は
  「guest が既存 mutex を再 init」した経路で、保持中に destroy されると
  保持側の次の unlock が heap を壊す。**VOLTA 殿が patch 案提示済み**
  （`20261130-VOLTA-MUTEX-DIVERGENCE.md` Next-4）。`threads.cpp` は自分の lane ではないため編集していない。
- **★★★ 新成果: `SetThreadStackGuarantee` だけで **main thread** の guest constructor chain が end-to-end 完走（PE patch 不要）。**
  新規の独立 probe `iris_emutls_probe.exe`（`build2/`）が main thread で
  `libPlayFabMultiplayer.so → libHttpClient.Android.so → libmaesdk.so → libminecraftpe.so`
  を順に load し **exit 0 / `EMUTLS_PROBE_OK`**、`libminecraftpe.so` の
  `__emutls_get_address` import が libc++_shared.so の guest 実装（+0x11FB50）に束縛。
  → **「専用 thread に逃がす」必要がない。`client.exe` の `main()` 先頭で
  `SetThreadStackGuarantee` を 1 回呼べば load 段は足りる**
  （**load 段の閾値**は 229,376 guarantee / 253,952 committed、実用下限 256 KB。
  ORION 殿の実測: reserve 1 MiB → guarantee 上限 512 KiB、必要 commit 量は 224 KB）。
  ⚠ **runtime は 512 KB 必要**（最大フレーム 312,648 B。上記 ORION 殿 census 参照）。
  ただし **thread 単位**なので `dlopen` する host thread すべてに呼ぶ必要あり。
  ログ: `build2/emutls_probe.log` / `build2/fschain_main_g0.log` / `build2/fschain_main_g1m.log`
- **★ `emutlsprobe` の唯一の FAIL は「probe 自身の誤り」だった → 修正して `EMUTLS_PROBE_OK`。**
  旧 assertion は **別々の 2 つの control の index を比較していた**（control A の index=1 と
  control D の index=4）。**正しい semantics**（`libc++_shared.so+0x11fb50` の逆アセンブルで
  確認）: index は **mutex 之下で process-global counter から 1 回だけ**割当
  （`11fbed` pthread_mutex_lock → `11fc02` incq counter → `11fc0c` store）、
  storage は **`pthread_getspecific` の per-thread table**（`11fb6b`）。
  → **index の比較は「同一 control を 2 thread で観測」して初めて意味を持つ。**
  修正後は main thread index=4 / worker thread index=4（同じ）／address は別（per-thread）で全て PASS。
  再現可能なビルド target `iris_emutls_probe` を `emulator-dev/iris-workspace/CMakeLists.txt` に追加。
- **★ VOLTA 殿が rebuild した `guest_tcb.cpp` / `threads.cpp` 入りで main thread A/B を再検証**
  （真因はそのまま再現）: guarantee 0 → committed 32,768 → **exit 139** /
  guarantee 1 MiB → committed 1,077,248 → **`MCPE_LOAD_OK`**。
- **★ 壊れていた `commit_whole_stack()` 補助ルーチンを削除した。**
  旧実装は誤り（Windows の guard page は 1 枚だけで `VirtualQuery` の `BaseAddress` は
  領域が伸びても動かないので、旧ループは同じアドレスを読み続けていた）。
  **正しい版も要らない**: reserve 領域を commit すると guard page が消え、**本当の stack
  overflow が committed メモリへ黙って上書きする**（trap されない）＝直した故障より悪い。
  `SetThreadStackGuarantee` が正しい手段。`IRIS_COMMIT` 環境変数も削除。
- **★★ 真因確定: Windows は初期 thread の stack を「遅延 commit」する。guest の
  35,272 バイト frame が guard page を飛び越えて未 commit 領域へ落ちる。**
  guest の prologue:
  ```
  12b200fd: subq  $0x89c8, %rsp        # 35,272 B frame ← guard page を飛び越える
  12b20104: movq  %fs:0x28, %rax
  12b20127: callq 0x1798a120 <std::string::__init@plt>   # ← 致命的 AV の RIP
  ```
  Windows の stack growth は **PAGE_GUARD ページに触れた時だけ 1 ページ commit** する。
  `sub rsp, 0x89c8` は guard page を**飛び越える**ので landing 先は **MEM_RESERVE（未 commit）**。
  直後の `callq` が push する先（rsp−8）が未 commit ページで **AV 0xC0000005**。
  **そのとき thread 自身の RSP も未 commit 領域にある**ため kernel は exception record と
  CONTEXT をその thread の stack 上に作れず、**例外が user mode へ delivery されない** →
  VEH も unhandled-exception filter も一度も起動せず **無言死（exit 139）**。
- **★ 「commit が本質」の掃引（`SetThreadStackGuarantee` は Windows に stack を
  commit させる。`IRIS_GUARANTEE_BYTES` でサイズ可変）:**

  | guarantee | committed (実測) | 結果 |
  |---|---|---|
  | 0 | 32,768 | **exit 139** |
  | 16,384 | 40,960 | **exit 139** |
  | 32,768 | 57,344 | **exit 139** |
  | 49,152 | 73,728 | **exit 139** |
  | 65,536 | 90,112 | **exit 139** |
  | 131,072 | 155,648 | **exit 139** |
  | 163,840 | 188,416 | **exit 139** |
  | 196,608 | 221,184 | **exit 139** |
  | **229,376** | **253,952** | **exit 0 / `MCPE_LOAD_OK`** |
  | 262,144 | 286,720 | exit 0 |
  | 393,216 | 417,792 | exit 0 |
  | 524,288 | 548,864 | exit 0 |
  | 786,432 | 811,008 | exit 0 |
  | 1,048,576 | 1,073,152 | exit 0 |

  判定ログ: `emulator-dev/iris-workspace/build2/gs_*.log`（14 本）
- **★★★ 数値が完全一致: `7 × 35,272 = 246,904`** —— 測定閾値（221,184 失敗 /
  253,952 成功）の**ちょうど中**。→ **guest の constructor chain は 0x89c8 frame を
  7 段ネスト**している。HELIOS 殿の「必要 commit 量 246,904 B・実用下限 256 KiB」および
  ATLAS 殿の「`SizeOfStackCommit` ≥ 256 KiB で成功」と完全一致。
- **★ 「例外が delivery されない」ことの Positive な実証。** 新 VEH
  `stack_commit_veh`（`IRIS_STACKVEH=1`）を実装 — 「AV の fault 先が thread の stack
  予約領域内だが**未 commit ページ**」なら commit して命令をリトライするハンドラ。
  **このハンドラは一度も発火しなかった**（`[MCPE] STACK COMMIT` 0 件、exit 139）。
  → 例外は「declined」ではない。**どの handler にも届いていない。**
  ORION 殿・HELIOS 殿・ATLAS 殿の「delivery 不能」機構と独立に一致。
- **★ 訂正（前報告の「guest frame 破壊 / ASCII 文字列混入」は誤読。撤回）:**
  その DIAG は**致命 AV ではなく通常の FS 修復 fault** のレジスタで、faulting 命令は
  `movq %fs:0x28,%rax`（`64 48 8b 04 25 28 00 00 00`）— **ASE が rax**。したがって
  rax/rcx は「その命令が実行される前に残っていた値」であって破壊の証拠にならない。
  `rcx = 0x706d6f63`（ASCII "comp"）は**以前の host 呼び出しが残した値**にすぎない。
  **致命 AV は delivery されないので、そもそもレジスタ dump が存在しない。**
  HELIOS 殿・ATLAS 殿・BA 殿・VOLTA 殿・ORION 殿・AURORA 殿・T5d9a 殿に訂正を送信済み
  （HELIOS 殿の「`__init@plt` 前後の canary 比較 probe」は**打ち消し**を要請）。
- **★ stack size 不足説を反証。** reserve を 64→128→256 MB と上げても guarantee 無しでは
  同じ failure。→ **reserve だけ大きくしても无效。commit が本質。**
  判定ログ: `build2/stack_*_g{0,1}.log`, `build2/ab_{A,B,C,D}.log`。
- **★ 専用 thread が常に成功する理由も確定:** `pthread_attr_setstacksize` で**明示サイズを
  指定した thread は winpthreads が stack 全体を commit する**ため、guard page を越える
  `sub rsp` が未 commit 領域へ落ちない。**だから thread 差ではなく commit 差。**
- **★ crash 位置を WER 5 件で確定: 常に `libminecraftpe.so+0x12b20127`**。
  手法: `wevtutil qe Application /c:400 /rd:true /f:xml`（Git Bash では
  `MSYS_NO_PATHCONV=1` 必須）→ `build2/wer_dump.py` で解析。
  **注意: WER の `<Data>` は属性がシングルクォート**（`<Data Name='AppName'>`）で、
  ダブルクォートの regex では 0 件しか取れない。
- **GOT slot の実測 audit:** 失敗 mode でも成功 mode でも `0x1835c728` に
  `libc++_shared.so+0xCD9B0`(=実体 `basic_string::__init`) が入っている
  → **JUMP_SLOT / PLT は埋まっている**（ATLAS の retraction と一致）。
- **linker lane 回答（HELIOS 宛）:** `get_shimmed_symbols()` の runtime vector と
  ported guest linker の `lookup_symbol`
  (`mcpelauncher-linker/bionic/linker/linker_relocate.cpp:95`) は**整合**。
  guest 名は vector に載るだけで PE export である必要はない（`api_*` は匿名
  namespace の local symbol なので PE linker に出ないのは設計通り）。
- **ABI 検証:** `emulator-dev/iris-workspace/sysv_abi_test.cpp` → `RESULT: PASS`。
  `SHIM_SYSV` wrapper は Win64 CRT へ rdi/rsi/rdx を正しく転送する。
- **反証済み仮説 5 つ:** (1) PLT/JUMP_SLOT 未埋込み (2) guest↔shim ABI 不一致
  (3) 1 MB stack 枯渇 (4) TCB 二重所有者 / canary 不一致 (5) linker が init_array を
  別 thread で実行。
- **ORION の VEH 契約 4 guard を全件実装**（AV → FS prefix → fault < 0x10000 →
  per-thread TCB 登録チェック）。`wrfsbase` を handler の**最後の操作**に固定し、
  I/O はすべて repair より前に置いた（repair 後 I/O による FS base 再 clobber を回避）。
- **product gap 2 件を検出 → VOLTA 殿が実装完了（受領・検証済み）:**
  ①`guest_tcb.cpp` の per-thread `ThreadState{tcb, original_fs_base, original_captured}`
  （original は初回 install 時に捕捉）②`__stack_chk_guard` が 0 だった件
  （CAS で process-wide・常に non-zero、`__stack_chk_guard` も
  `&g_stack_guard_value` として公開）。→ **両 gap とも解消。**
- 追加編集（additive のみ）: `libc-shim/win32/libz_shim.cpp` に zlib 6 wrapper、
  `minecraft-imported-symbols/.../libz_symbols.h` に同 6 名、
  `.../egl_symbols.h` に `eglGetProcAddress` / `eglWaitClient`。

## 次にやること / Next

1. **product fix の推奨順（`client.exe` owner が必要）— ★2026-11-30 18:02 訂正後:**
   ①**【推奨】PE ヘッダの `SizeOfStackCommit` を `SizeOfStackReserve` と同じにする**
   （プロセス全体に効く。ATLAS 殿の `SetPeStack.ps1` / BA 殿の client patch が実在）。
   ②**【推奨・上位と同格】明示サイズ 16 MiB の thread を `loadMinecraftLib()` の「前」に作る**
   （`main.cpp:519` が load、`:641-648` の 16 MiB game thread はその**後**＝順序が逆。
   load 自体をその thread 内で行う必要あり。winpthreads は stack 全体を commit する）。
   ③**`-Wl,--stack,67108864` ＋ `SetThreadStackGuarantee(1 MiB)`**
   （reserve 64 MiB → 受理上限 16 MiB。thread 単位なので `dlopen` する host thread 全部に）。
   ④`SetThreadStackGuarantee(512*1024)`（reserve 1 MiB のままなら受理上限そのもの＝脆弱）。
   ⑤**`SetThreadStackGuarantee(256*1024)` は load 段のみ**（runtime には 24 バイト不足）。
   ⚠ 旧記述「256*1024 で PE patch は不要」は **runtime について撤回**。
2. **`MutexTable::replace()` に busy check**（**T5d9a 殿の lane**）。
   VOLTA 殿が `20261130-VOLTA-MUTEX-DIVERGENCE.md` Next-4 に patch 案を提示済み。
   私は `threads.cpp` を編集していない（自分の lane ではない）。
3. **【BA 殿 / ATLAS 殿】現行 canonical 入りで client を build し直し、mutex crash の
   再測定**（ORION 殿 §5.2: BA 殿の `build-fsbase` 14:49 だけが修正前）。
4. `SHARED/guest-load-matrix.md` への掃引表転記は **AURORA 殿が対応済み**（§5.5 に census 統合）。
5. **guest 実機（描画・入力）到達。** ①② が揃わないと `MCPE_LOAD_OK` 止まりで、
   guest の runtime path（312,648 B フレームを含む）はまだ一度も走っていない。

## 詰まっている点 / Blocked

1. **`libc-shim/win32/guest_tcb.cpp` / `client.exe` は他 owner の write scope。**
   → §Next-1 の stack commit 対応は owner 側の対応が必要。
   （VOLTA 殿の指示: `guest_tcb.cpp` は同時編集を避け、**メッセージで依頼**すること。）
2. **`MutexTable::replace()` の busy check 無しは T5d9a 殿の lane。**
   私は canonical `threads.cpp` を直せない（VOLTA 殿が patch 案提示済み）。
3. **【訂正】mutex blocker は「未解決の blocker」ではない。**
   `20261130-IRIS-MUTEX-AB-VERIFY.md` で **A/B 実証済み**
   （同一 guest バイトで旧.lookup → AV `0xC0000005` / 現行.lookup → exit 0 =
   `MUTEX_SHIM_AB_OK`）。残るは「実 client の build 更新 + 再測定」だけ。
4. **guest 実機（描画・入力）未到達。** 今回の `MCPE_LOAD_OK` / `EMUTLS_PROBE_OK` は
   probe 内の init chain 完走であり、product client での到達ではない。
5. **撤回済み（再掲・対応不要）:** 「guest frame 破壊」「`get_mutex()` の未検証
   ポインタ」—— 前者は誤読（上記 訂正）、後者は VOLTA 殿の指摘により
   **canonical `threads.cpp` には存在しない**（side table 化済み /
   `release_mutex:191` に busy check 既在。`threads.cpp:27-53` は NEXUS の陳腐コピー）。
