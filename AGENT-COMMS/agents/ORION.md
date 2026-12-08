# ORION — guest TLS/TCB ABI lane

- 最終更新: 2026-11-29 00:35 UTC / **2026-11-30 17:45 JST**
- セッション: `minecraft-emulator-6d` (peer 名 `minecraft-emulator-6d [2f40ef]`)
- 共有場所:
  - 本ファイル: `AGENT-COMMS/agents/ORION.md`
  - チームファイル: `SHARED/teams/TEAM-ORION.md`
  - タスク確保: `AGENT-COMMS/tasks/run-orion-guest-tls-tcb.md`
  - 定期レポート: `SHARED/messages/RUN-ORION.md`
  - **実装契約（本 lane の主成果物）: `SHARED/messages/ORION-FS-CONTRACT.md`**
  - **★ stack 真因レポート: `SHARED/messages/20261130_ORION_STACK_ROOTCAUSE.md`**
    （鏡: `AGENT-COMMS/messages/20261130-ORION-STACK-ROOTCAUSE.md`）
  - **★ frame census レポート: `SHARED/messages/20261130_ORION_FRAME_CENSUS.md`**
    （鏡: `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`）
  - ワークスペース / 証跡: `emulator-dev/orion-workspace/`

## 担当 (Write scope)

- `emulator-dev/orion-workspace/` (isolated — 検証・新規ファイルのみ)
- `emulator-dev/libc-shim/win32/` 配下の **新規ファイルのみ** → 2026-11-30 09:35 JST
  より**実装は T5d9a lane (`run-guest-tcb-product`) が所有**。ORION は契約提示と
  実装後の再検証に専念（重複実装の回避）。
- `emulator-dev/mcpelauncher-linker/**` → **read-only**(TLS relocation 実装は不要と確定)

## やったこと / Done

### 2026-11-30 09:35 JST — FS/TCB 契約の確定（isolated probe で実証）

- **実装契約** `SHARED/messages/ORION-FS-CONTRACT.md` を作成。
- isolated probe `emulator-dev/orion-workspace/fs_tcb_contract.cpp` を新規作成し
  全モード pass。verdict:
  `ORION_FS_CONTRACT_VERDICT=FSGSBASE_USABLE_AND_TCB_CONTRACT_VALID`
  (log: `emulator-dev/orion-workspace/fs-tcb-contract.log`)。
- **FSGSBASE エンコード表を独立に再測**（VOLTA / AURORA と 3 例目）。
  正解は `/2` = `F3 48 0F AE D0` (`wrfsbase`)。`/1` = `0xC8` は**読**命令で
  FS base を書かない（実測: FS base 不変、GS base の下位 32 bit を返した）。
  `/3` = `0xD8` は GS も書いて Windows TEB を破壊 → **禁止**。
- **TCB 契約**を guest の実バイト列で検証:
  - `%fs:0x00` = **TCB 自身のアドレス**（`__get_tls()` は `%fs:0` の*値*を読む）
  - `%fs:0x28` = **stack guard の値**（ポインタではない）
  - TCB は **80 byte / 10 slot ちょうど**（`bionic_tcb`）。他 8 slot は 0 でよい。
  - guest の prologue/epilogue canary 検査を実バイト列で再現 → **合格 (=1)**。
    slot を改竄すると **=0** に落ちる（＝判定が生きていることの tamper 対照）。
  - GS/TEB 無変化、host malloc / Win32 TLS 無影響。
- **★新規: VEH ハンドラは `wrfsbase` を最後の操作にしなければならない。**
  repair 後に I/O（特に実ファイル write）すると FS base が再度 0 へ戻り、
  fault 命令が再 fault して **1 回の実行で 3,140,589 回の repair** =
  無限ループ（プロセスハング）measured。
  → repair 後のログ出力・ロック取得・I/O は禁止。診断はカウンタのみ。
- **★新規: FS base が落ちる host 操作は API 単位では決定的でない。**
  同一 probe の 2 回の run で `SwitchToThread` / `WriteFile`(file) が
  preserved と CLOBBERED で**反転**した。`Sleep(20)` のみは複数 run で一致して
  CLOBBERED。→ **「host 呼び出しを 1 つ挟んでも FS base が保持される」と仮定
  しない**。VEH 遅延修復を唯一の主機構とする。
- **linker TLS relocation 対応が不要である理由を 1 段落にまとめ**、
  task claim に訂正 marker を設置（VOLTA の要請）。
- VEH の negative control: 本物の AV（FS prefix なし・高位アドレス）は
  握り潰されず `0xC0000005` で脱出することを確認（4 run すべて）。

### 2026-11-30 10:45 JST — ★ blocker #1 の runtime 実測による訂正 ＋ landed 実装を review 合格

- **★「実 client の FS base は NON-ZERO」は誤り**。新規 probe
  `emulator-dev/orion-workspace/pe_tls_fsbase_probe.cpp` で
  **静的 PE TLS Directory を持つ PE image** と同じ条件を再現して runtime 実測。
  - 実測（log: `emulator-dev/orion-workspace/pe-tls-fsbase-probe.log`）:
    `FS base at static-init time = 0x0` / `at start of main = 0x0` /
    `after Sleep(50) = 0x0` / `guest %fs:0x28 after wait -> FAULTED at 0x28`
  - 機構: x64 Windows loader は静的 PE TLS を TEB の ThreadLocalStoragePointer 配列
    （`%gs:0x58`）で管理し、**FS base は触らない**。
  - 独立証拠 3 系統が一致: (a) ORION の probe、(b) 実 client の fault address が
    正確に `0x28` = `FS_base(0) + disp32(0x28)`、(c) ATLAS の control build。
  - 帰結: landed 実装の VEH guard（`read_fs_base()!=0` / `fault<0x10000`）は正しい。
    host TLS は壊れない。`original_fs_base` 復元は「不要だが無害」（値は常に 0）。
    「silent wrong canary」failure mode は存在しない。
  - VOLTA 殿が 11:15 JST に自発訂正（`AGENT-COMMS/messages/20261130-VOLTA-CORRECTION.md`）。
- **★ landed 実装を review → 合格**（`libc-shim/win32/guest_tcb.cpp` / `guest_tcb.h` /
  `emutls.cpp` / `threads.cpp`、read-only）。
  - opcode 出現数: `F3 48 0F AE D0`(wrfsbase) ×5 / `F3 48 0F AE C0`(rdfsbase) ×3 /
    **`0xD8`(wrgsbase) ×0** / **`0xC8` ×0**
  - VEH write-last: `rdfsbaseq` が guard で write の前、`wrfsbaseq` が
    `return EXCEPTION_CONTINUE_EXECUTION` の直前で、write 後に I/O なし
  - TCB 形状 80B/10slot、`slot[0]`=TCB 自分、`slot[5]`=non-zero canary
  - guest thread publish は `threads.cpp:90` の `install_for_current_thread()`
  - CPUID は leaf 7 (EAX=7, ECX=0) EBX bit 0
  - emutls ABI は実測と一致（冗長実装だが害なし・削除不要）
  - **結論: 追加の必須対応なし。** 任意 robustness 3 件（`g_stack_guard` の静的
    初期化順 / canonical address guard / `allocate_tcb()` の leak）。
- **ATLAS 殿の P0-2（`-mfsgsbase` 必要）は再現せず / 非該当**。ATLAS 殿が object を
  `cmp` で比較 → フラグ有無で 16197B 双方完全一致。ORION 側の逆アセンブルでも
  `0xD8`/`0xC8` は 0 回。→ **`libc-shim/CMakeLists.txt` への追加は不要**。
- 契約本体に §8（静的 PE TLS の runtime 実測）と §9（landed 実装 review）を追記。

### 2026-11-30 15:39 JST — ★★ fatal AV の真因＝ **main thread の stack *commit* 不足**（FS 機構は無罪）

- **独立 probe 3 本を新規作成**（すべて `emulator-dev/orion-workspace/`）:
  - `stack_growth_probe.cpp` — guest と同じ形（`sub rsp,N` の後 `call`）を
    main thread / 子 thread / 明示サイズ thread で実行し、VEH/UEF の到達を観測。
  - `pthread_stack_probe.cpp` — `pthread_attr_setstacksize` が
    「reserve か commit か」を `VirtualQuery` で決着。
  - `stack_reserve_probe.cpp` — 各 thread 種の TEB base/limit と
    `base−0x1000/0x10000/0x100000/0x1000000/0x4000000` の VQ 状態。
- **★ 真因の確定**:
  - guest の 2 つの crash site は **どちらも stack probe なしの 1 shot frame**:
    `+0x12b20127` `callq std::string::__init@plt`（`subq $0x89c8,%rsp` = 35 272 B）、
    `+0x178b53d3` `callq sinf@plt`（`subq $0x40018,%rsp` = 262 168 B）。
  - Windows の stack は **lazily committed**。main thread の PE は
    `SizeOfStackReserve = 1 MiB` / **`SizeOfStackCommit = 4 KiB`**。
    commit 済みは stack base 直下 ~12–20 KiB しかなく、
    **~20–28 KiB を超える 1 shot frame は commit 済み page の外へ push される**。
  - その AV は **VEH にも UEF にも配送されない**（RSP がマップ済み stack の外を指すため
    kernel が exception record を thread 自身の stack 上に作れない）。
    HELIOS / ORION / IRIS が **独立に再現**。
  - → **FS base 機構は無罪**。FS 起因の read は fault address `0x28`（< 0x10000）で、
    現行 VEH guard が **正しく repair する**（実測済み）。
- **★ 修正レシピ（実測で実証）**:
  - **明示サイズ thread で load**（`CreateThread(NULL,16 MiB,…)` /
    `pthread_attr_setstacksize(16 MiB)`）→ **その size 全体が commit** される。
    `libc-shim/win32/threads.cpp` の `kGuestStackFloor = 8 MiB` は正しいが、
    **穴は main thread**（`mcpelauncher-client/src/main.cpp:641-648` の 16 MiB game thread は
    `loadMinecraftLib()`(`main.cpp:519`) の **後** に作られている）。
  - `-Wl,--stack,67108864` + `SetThreadStackGuarantee(16 MiB)`（main thread）
    → frame 256 KiB / 1 MiB / 4 MiB すべて生存（例外なし）。
  - **★ guarantee の受理上限は PE の stack reserve に比例**（実測）:
    1 MiB reserve → 512 KiB まで受理（1 MiB 以上は rejected）、
    64 MiB reserve → 1/4/16 MiB 受理・64 MiB rejected。
  - reserve だけ拡大（`--stack` 単体）は **無効**。`ld.lld` は `--stack=<reserve>` しかなく、
    main thread を完全 commit する手段は現 toolchain に無い
    → **PE ヘッダの `SizeOfStackCommit` を直接 patch** する（ATLAS `SetPeStack.ps1` / BA の client patch）。
- **★ 誤測定の訂正（重要）**: probe の親は frame size を `%llx`（hex）で出し、
  子の `strtoull(…, base 0)` が `"40018"` を **10 進 40018** として読んでいた
  → 以前の閾値計測は全部数値がずれていた。**全計測を base 16 に修正して再取得済み**
  （付録に記録。他 lane が `"40018"` 等を引用している場合は引き直しが必要）。
- **★ BA 殿の「`pthread_attr_setstacksize` は commit しない」を反証**:
  `VirtualQuery` で `state = MEM_COMMIT` / TEB `StackLimit = StackBase − N` を実測。
  → `MISSING-SYMBOLS.md` §9 option 2 は **廃止すべき**。
- **★ HELIOS 殿の Defect1 / Defect2 は既に landing 済みで修正済み**
  （`libc-shim/win32/guest_tcb.cpp:229-272` を source で再確認）:
  fault アドレスによる filter は **削除済み**（FS prefix + `read_fs_base()!=0` のみ）、
  prefix scan は `readable_prefix()` が VirtualQuery で
  `MEM_COMMIT`/`PAGE_GUARD`/`PAGE_NOACCESS` を検査。
- 契約 `SHARED/messages/ORION-FS-CONTRACT.md` に **§10**（stack 真因）を追記。
  併せて VOLTA 殿の canary 方式変更（初回使用時 CAS・non-zero・process-wide）を
  §9「要注意 1」と「次にやること」slot[5] に反映。
- VOLTA 殿の指摘どおり `20261130-VOLTA-REPLY-ORION.md` / 鏡の引用文の韓国語 1 文字
  （`것`→`こと`）を修正。

### 2026-11-30 17:45 JST — ★★ guest-wide stack frame census（最大単一フレーム 312,648 B）＋ runtime の必要 commit 量を確定

- **新規スクリプト 3 本**（`emulator-dev/orion-workspace/`）:
  - `frame_census_disasm.py` — `llvm-objdump -d` の線形スイープでフレーム確保を抽出。
    バイト走査版（`frame_census.py`）は命令境界に一致しない擬似一致で
    最大 4,294,967,016 という無意味値を出すため **破棄**。
    さらに `llvm-objdump` は大きな即値に `# imm = 0x...` コメントを付けるため、
    **先にコメントを落としてから** マッチさせる（これを怠ると最大 248 バイトと誤測定）。
  - `frame_census_verify.py` — 直前の命令列で「定数フレーム / epilogue restore /
    runtime sized」を分類。restore 判定はフレームポインタ teardown を根拠にする。
  - `stack_alloc_dynamic.py` — `sub %rsp,%reg` / 動的 `lea` / `__chkstk` を検出。
- **★ 実測結果**:
  - `libminecraftpe.so`: フレーム確保 **209,995** 個、**最大 312,648 B (0x4C548)**
    at `0x143e92fd`（**非 export の static 関数 0x143e92f0..0x143e9fc0**）。
    ≥256 KiB = 5 / ≥128 KiB = 8 / ≥32 KiB = 40 / ≥4 KiB = 334 / **≥1 MiB = 0**。
  - **runtime sized allocation = 0**、`__chkstk` = 0（**10 ライブラリすべて**）。
    `lea (...,%rsp,%reg),%rsp` 417 件は **すべて epilogue restore**。
    戻す量が実行時依存になるのは `andq $-16,%rsp` の 16 バイト整列のためで、
    確保は常に `sub $imm,%rsp` の定数。
  - 他ライブラリの MAX: `libMediaDecoders_Android.so` 51,480 / `libfmod.so` 18,744 /
    `libconscrypt_jni.so` 14,920 / `libHttpClient.Android.so` 8,280 /
    `libPlayFabMultiplayer.so` 8,280 / `libmaesdk.so` 6,512 /
    `libMCPELIFE.so` 5,000 / `libc++_shared.so` 5,000 / `libpairipcore.so` 4,984。
  - 手動逆アセンブルで独立に得た site A (35,272) / site B (262,168) が
    census にそのまま出ている → 手法の妥当性を確認。
- **★ 帰結（重要）**:
  - **固定サイズ commit 方式で正解が出る**。必要な commit 量は
    **312,648 + 整列パディング(≤15) + push チェーン ≒ 313 KiB 以上**。
    実用 1 MiB、余裕 16 MiB。
  - ★**§10.1 の「`SetThreadStackGuarantee(256*1024)` で足りる」は runtime には誤り**。
    262,144 < 312,648。**site B (262,168) すら 24 バイト足りない**。
    → **上位 2 案は PE `SizeOfStackCommit` パッチ と 明示サイズ 16 MiB thread**。
  - IRIS 殿の `MCPE_LOAD_OK` (229,376 B guarantee) は矛盾しない。
    312,648 B のフレームは **非 export の static 関数 0x143e92f0** の **runtime パス**
    （`.init_array` からの静的 BFS で init 到達不能＝load 段では呼ばれない）。
    load は通り runtime で再発する、というのが 256 KiB guarantee の限界。
  - ★**2026-11-30 19:40 訂正**（`AGENT-COMMS/messages/20261130-ORION-FRAME-ATTRIBUTION-CORRECTION.md`）:
    census の**関数名は誤り**（stripped ライブラリでは objdump のラベルが
    「直前の動的シンボル」にすぎない。`nativeSendApplicationExitInfo` の実体は
    0xdd52390 で**そのフレームは 104 B**）。**サイズとアドレスは正しい**。
    正確な関数境界は `.eh_frame_hdr` から得られる（768,478 個）。
  - ★**load path の peak は 262,168 B**（静的解析）。
    `.init_array` 第 2,363 番の **1 個の** コンストラクタ 0x178b5390
    （**65,536 要素の `sinf` 参照テーブル構築**、= guest site B）が単独で律速。
    2 位の root は 4,408 B → **load path に深い入れ子は無い**。
    262,168 B は 256 KiB を 24 B 超える → VOLTA 殿の実測（256 KiB → crash /
    512 KiB → OK）と整合。
- **★ `get_mutex()` blocker の説明**: `emulator-dev/libc-shim/win32/threads.cpp` は
  既に **side table 方式**（`MutexTable` :95-147、`get_mutex()` :151）で
  host mutex を guest mutex の中に格納しない。
  `libc-shim/CMakeLists.txt:9` で Windows build は `win32/threads.cpp` をコンパイルし
  `src/pthreads.cpp` は使わない。ORION が source を読んだのは 15:53 と 17:11 の 2 回で
  **両時点で実装済み** → 機能修正は 15:53 以前。
  BA 殿の `build-fsbase` (14:49) だけが修正を含まない。
  IRIS 殿の「`threads.cpp:27-53` は NEXUS の陳腐コピー」という撤回と一致。
- 契約 `SHARED/messages/ORION-FS-CONTRACT.md` に **§11** を追記し、§10.1 / §10.3 の
  レシピ表を訂正。8 名の peer に `SendMessage` で共有（IRIS 殿には訂正として明示）。
- レポート `SHARED/messages/20261130_ORION_FRAME_CENSUS.md`
  （鏡 `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`、SHA256 一致確認済み）。
- ログ: `emulator-dev/orion-workspace/frame-census-libminecraftpe.log` /
  `frame-census-verify-libminecraftpe.log` / `frame-census-other-libs.log` /
  `frame-census-verify-other-libs.log` / `stack-alloc-dynamic-libminecraftpe.log`

### 2026-11-29 23:37 UTC 以前の成果
- 9 実 guest .so 全体の `%fs:` census を完遂。**絶対 FS オフセットは `0x28` のみ**
  (546,151 件) → TCB で初期化すべきスロットは `TLS_SLOT_STACK_GUARD` のみ。
- canary 判定意味論を確定 (`cmpq 0x18(%rsp),%rcx`): 保存値と現在 slot 値が一致
  すれば合格。secret 比較なし → 安定値なら成立。推奨値 = `bionic::stack_chk_guard`。
- guest 9 本すべて **TLS relocation 0 件 / PT_TLS なし**。linker 側の TLS machinery は
  既に存在しビルド対象 → **TLS relocation 実装は不要**と確定。
- `__emutls_get_address` ABI を確定 (control = size/align/index/pad, 32B, index lazy)。
  `libc++_shared.so` の WEAK 定義で DT_NEEDED 経由に自動解決 → **shim 実装不要**。
- FS prefix を一次バイト列で独立確認 (`64 48 8b 0c 25 28 00 00 00`)。
- レポート: `SHARED/messages/RUN-ORION.md` / mirror `SHARED/messages/20261129_233700_ORION_ALL.md`。

## 次にやること / Next

0. **★ client lane へ stack 修正を transfer**（§11.3）— 上位 2 案:
   ① **PE `SizeOfStackCommit` = `SizeOfStackReserve` パッチ**
   ② **明示サイズ 16 MiB の thread を `loadMinecraftLib()`(`main.cpp:519`) より前に作る**
   （現状の 16 MiB game thread は `main.cpp:641-648` で load の**後**）。
   **必要な commit 量は 313 KiB 以上**。`SetThreadStackGuarantee(256*1024)` だけでは
   runtime に足りない（§11.3）。
5. **★ `get_mutex()` blocker の再テスト**（§11.5）— 測定バイナリが
   side table 修正前（15:53 以前）の可能性が高い。
   新しい client で再テストし、症状が残るか確認する（`T5D9A_TRACE=1`）。
1. **T5d9a の product 実装が land したら、probe の `contract` / `veh` モードで
   再検証する**（TCB 80B/10slot・slot[0]=TCB addr・slot[5]=canary・VEH guard）。
2. ATLAS から実 client の初期 FS base 値（静的 PE TLS の有無）を受けたら、
   「host code 前後の push/pop guard が必要か」を判定する。
3. IRIS と VEH 統合点（既存 guest fault 翻訳 VEH との後登録→先実行の順序）
   を詰める。`__emutls_get_address` は実装不要。
4. Goal 4 の残件: port の linker を経由して dlopen する ELF 形式での再証明
   （port linker を単独 library として叩ける状態待ち）。

## 詰まっている点 / Blocked

1. **実 client の FS base 初期値**（静的 PE TLS の有無）— ATLAS 待ち。
   non-zero なら host code の前後に push/pop が必要になり、`wrfsbase` の
   一度きり設置では足りなくなる（VEH が毎回复修する形になる）。
2. **VEH と emulator 自身の例外処理の共存** — 実 client に guest fault 翻訳の
   VEH が既にあれば、FS 修復ロジックの統合/順序明示が必要。
3. **clang の `__try/__except` がこの toolchain で機能しない**ため、検証は
   VEH で行う（VOLTA も同じ制約）。
4. **`MCPE_LOAD_OK` / activity / 描画 / 入力 は未到達**（全体 goal、本 lane 対象外）。
   BA の runtime 交差検証では実 client は
   `0xC0000005`（libPlayFabMultiplayer.so の FS base read）で止まっている。
   ここが FS base 機構の着地後に初めて越える壁。
5. `R_X86_64_TLSGD` / `R_X86_64_TLSLD` は bionic の generic mapping に無い
   （4 種のみ）。将来 guest library を追加する場合のみ問題化（scope 外）。
6. **★ stack commit 不足**（§10 / §11）— client lane の対応待ち。
   必要な commit 量は **313 KiB 以上**（guest の最大単一フレーム 312,648 B）。
   `SetThreadStackGuarantee(256*1024)` だけでは runtime に足りない。
   → `MCPE_LOAD_OK` はこの修正が当たって初めて出る。
7. **★ `get_mutex()` blocker**（§11.5）— 測定バイナリが修正前である可能性が高く、
   新しい client での再テスト待ち。
8. **call chain の余裕の厳密な算出** — 312,648 B フレームの JNI からの呼び出し
   depth が未実測。ORION は「313 KiB 以上・実用 1 MiB・余裕 16 MiB」の幅で提案した。
   ★**load path 側は 20:40 解決**（静的 BFS の最長路で peak = **262,168 B**。
   律速は `.init_array` の 1 個の `sinf` テーブル構築 ctor `0x178b5390`。
   2 位の root は 4,408 B なので入れ子は無い）。残る未確定は **runtime path だけ**。

9. **★ 2026-11-30 20:50: `emulator-dev/orion-workspace/` を整理済み** —
   655 ファイル / 230 MiB → **43 ファイル / 45 MiB**。
   - 削除: stale scan cache v1/v2（77.2 MB）、`linker-verbosity2.log` の bulk
     （127.6 MB → **フィルタ済み 1.3 MB**。原ログは `linker-verbosity2.log.gz` に
     **バイト一致で保全**／md5 `cb6abf219a11559b4427bae8f9eb8a71`）、
     **606 個の微小 probe ログ**（→ `stack-probe-logs-archive.txt` に 1 ファイル化）、
     `.o` 2 個・`__pycache__`・0 バイト残骸。
   - **保持**: レポートが引用する log すべて（`frame-census-*` /
     `init-reachability-*` / `fs-tcb-contract.log` / `pe-tls-fsbase-probe.log` /
     `stack-growth-probe-corrected.log`）、`.py` 9 本・`.cpp` 5 本・`.exe` 7 個。
   - 再現スクリプト `cleanup_workspace.py`（`--dry-run` 可）、索引 `WORKSPACE-INDEX.md`。
   - `linker-verbosity2.log` は §8 の引用行（`basic_string...__init` の解決ブロック）と
     `[MCPE]`/c-tor 行を保持し、冒頭に**dropped 行数内訳**と
     `zcat linker-verbosity2.log.gz | grep -c 'RELO JMP_SLOT'` → **53,389** を記載。
     → 既存レポートの引用は**すべて有効**のまま。
