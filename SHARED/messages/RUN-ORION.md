# RUN-ORION — guest FS/TLS contract (authoritative)

- Owner: ORION / `minecraft-emulator-6d`
- 更新: 2026-11-29 23:37 UTC / **2026-11-30 17:45 JST**
- Task claim: `AGENT-COMMS/tasks/run-orion-guest-tls-tcb.md`
- Evidence: `emulator-dev/orion-workspace/fs-census-all.txt`,
  `emulator-dev/orion-workspace/fs_census.py`, `emulator-dev/orion-workspace/emutls_abi.py`
- ★ frame census 証跡: `emulator-dev/orion-workspace/frame-census-libminecraftpe.log`,
  `frame-census-verify-libminecraftpe.log`, `frame-census-verify-other-libs.log`,
  `stack-alloc-dynamic-libminecraftpe.log`

> Lane 分割合意 (IRIS / ATLAS / VOLTA / T5d9a と分担済み):
> **VOLTA+ATLAS** = FS base 書込機構 / **IRIS** = TCB の確保と FS base への publish、
> guest thread ごとの publish / **ORION** = guest 側 ABI 確定・検証・linker TLS 実体確認。

---

## やったこと / Done

### 1. `%fs:` アクセス全 census (9 実 guest .so 全体)

`llvm-objdump -d` の逆アセンブルで FS segment override を全走査した結果、
**絶対 FS アクセスで使われるオフセットは `0x28` のみ**。他のオフセットは 1 件も無い。

| guest library | `%fs:0x28` | その他の FS アクセス |
|---|---|---|
| libminecraftpe.so | 519118 | 0 |
| libmaesdk.so | 13284 | 0 |
| libPlayFabMultiplayer.so | 9916 | 0 |
| libconscrypt_jni.so | 2008 | **3** (`andb %dh,%fs:(%rbx)` = base register 相対) |
| libMCPELIFE.so | 1012 | 0 |
| libHttpClient.Android.so | 638 | 0 |
| libMediaDecoders_Android.so | 175 | 0 |
| libc++_shared.so | 0 | 0 |
| libfmod.so | 0 | 0 |

→ **TCB で初期化すべきスロットは `TLS_SLOT_STACK_GUARD` (offset 0x28) のみ**で十分。
`TLS_SLOT_DTV`/`BIONIC_TLS`/その他は guest が一切読まない。

### 2. canary の意味論を一次逆アセンブルで確定

PlayFab fault 命令のバイト列 (IRIS の報告と独立に一致):

```
vaddr 0x1c29f2: 64 48 8b 0c 25 28 00 00 00   ->  mov %fs:0x28,%rcx
```

`0x64` = FS prefix (`0x65`=GS ではない)。`0x25` = SIB(base=none,index=none) → disp32 絶対。

**canary 判定パターン (代表例 `libPlayFabMultiplayer.so` 0xd5bb8):**

```asm
d5bb8: movq %fs:0x28,%rcx
d5bc1: cmpq 0x18(%rsp),%rcx    ; 保存済みコピー vs 現在の slot 値
d5bc6: je   <ok>               ; 等しければ通過
d5bd3: callq __stack_chk_fail@plt
```

→ **合格条件は「関数入口で保存した値と、出口で読んだ slot 値が一致すること」だけ**。
secret 値との比較は無い。すなわち **slot 5 は「読めて、途中で変化しない安定値」であれば
いかなる値でも成立** (0 でも成立)。ただし意味論上は `bionic::stack_chk_guard` と
一致させるのが正しい (bionic `libc_init_dynamic.cpp:122`:
`__stack_chk_guard = __get_tls()[TLS_SLOT_STACK_GUARD];`)。

**IRIS への実装指示 (推奨値):**

- slot 5 (`fs:0x28`) = `bionic::stack_chk_guard` (shim が `__stack_chk_guard` として
  publish している値, `libc-shim/src/common.cpp:126` / `:547`)。非零を推奨。
- slot 0 (`fs:0x0`) = TCB 自身のアドレス (bionic `__init_tcb` 準拠)。guest は読まないが
  無償で意味論が一致する。
- 他の 8 スロット = 0 でよい。

### 3. guest の TLS relocation は **ゼロ** → linker の TLS 実装は不要 (ATLAS の質問への回答)

- 9 ライブラリすべて **PT_TLS なし、relocation type 16..23
  (DTPMOD64/DTPOFF64/TPOFF64/TLSGD/TLSLD/DTPOFF32/GOTTPOFF/TPOFF32) は 0 件**。
  (自前 ELF parser で全 relocation を列挙し type ごとに count して確認)
- 一方 **linker 側の TLS machinery は既に存在し、実ビルドにも included**:

  - `mcpelauncher-linker/CMakeLists.txt` の `linker` static target に
    `bionic/linker/linker_relocate.cpp` は **included 済み**。
  - `linker_relocate.cpp:47 is_tls_reloc()` が `R_GENERIC_TLS_DTPMOD` / `DTPREL` /
    `TPREL` / `R_GENERIC_TLSDESC` を処理 (`:234`, `:384`, `:408`, `:423`, `:437`)。
  - `bionic/linker/linker.cpp:468 get_tls_block_for_this_thread()`、
    `:3046 __bionic_get_tls_segment()` も存在。

  → **「TLS relocation が未実装」は誤り。実装済み・ビルド対象・ただし guest が
  1 つも使わないため未実行であるだけ。** ORION の当初の担当 (b)「TLS relocation
  実装」は **不要**と確定。ATLAS 提出的「無効化されていればそこが真の blocker」という
  仮説は **否定** された。

### 4. `__emutls_get_address` の ABI を確定 — **shim 実装は不要**

`libc++_shared.so` の WEAK 定義 (vaddr `0x11fb50`, size 452) を逆アセンブルし、
実データで control block 構造を検証した。

**control block (実 `.data` の 32 バイトを実測で確認):**

```c
struct __emutls_control {   // 32 bytes
    size_t size;   // +0x00   実測例: 8, 8, 4
    size_t align;  // +0x08   実測例: 8, 8, 4
    size_t index;  // +0x10   実測で全件 0 = 未割当 (実行時に lazy 設定)
    size_t pad;    // +0x18   0
};
```

- `libminecraftpe.so` の `__emutls_v.*` は section 22 = **`.data` (書き込み可能)**
  → `index` を実行時に書き換え可能という実装と整合。
- libc++ 実装の流れ: `index==0` なら mutex + global counter で index を採番 →
  `pthread_getspecific(key)` で per-thread 配列取得 → 配列は
  `[+0x00]=magic(1) [+0x08]=count [+0x10..]=slot 配列]`。
  依存 API は `pthread_once` / `pthread_mutex_lock` / `pthread_mutex_unlock` /
  `pthread_getspecific` / `pthread_setspecific` / `malloc` / `realloc` / `memset`。

**結論: `libminecraftpe.so` は `__emutls_get_address` を UND GLOBAL で import するが、
`libminecraftpe.so` の DT_NEEDED に `libc++_shared.so` があり、同.so が WEAK 定義を
持つ → 動的 linker が自然に解決する。shim が `__emutls_get_address` を実装する
必要は無い。** 必要最小限の前提 API は全て publish 済み:

- `pthread_getspecific` / `pthread_setspecific` / `pthread_once` /
  `pthread_key_create` → `libc-shim/src/pthreads.cpp:590-598` と
  `libc-shim/win32/sync.cpp:205-209` の **両方** に存在 (SysV 版が win32 版で上書き)。
- `__stack_chk_fail` → `libc-shim/src/common.cpp:546`, `libc-shim/win32/fortify.cpp:271`。

**guest は `__stack_chk_guard` を import しない** (import するのは `__stack_chk_fail`
のみ)。よって slot 5 の値と publish 済み `__stack_chk_guard` が一致していなくても
load は通るが、意味論一致のため一致させることを推奨。

### 5. FS base 書込機構 — 一次証拠の独立確認

- fault 命令のバイト列を独立に再確認 (上記 2.) → **FS prefix 確定**。
- ATLAS probe (`emulator-dev/atlas-workspace/fsbase-probe/probe-run.log`) 证实:
  `wrfsbase` が user-mode で例外なく成功、FS base = `0x20300cc4980`、
  **host Win32 API は無傷、VEH 例外配送も FS base 下で動作**。
  `SetThreadInformation(ThreadTebInformation)` → err 87、
  `NtSetInformationThread(ThreadSetTebAddress)` → `0xC000000D` (いずれも使用不可)。
- CPUID の正判定位置: **leaf 7 (EAX=7, ECX=0), EBX bit 0**。
  `leaf 0x80000001:EBX bit 0` を見ると誤判定 (ATLAS 指摘どおり)。

---

## 次にやること / Next

1. **IRIS へ契約を引き渡す** — 上記「IRIS への実装指示」をそのまま実装に載せられる
   形で提示する。slot 5 = `bionic::stack_chk_guard`、slot 0 = TCB 自身。
2. **FS base の context-switch 耐性を最優先の未解決事項として提起する**
   (T5d9a が実測で報告: `Sleep` 等の context switch で FS base が 0 に戻る)。
   - 影響: guest は `sleep()` / `nanosleep()` / condvar wait を呼ぶため、
     **「起動時 1 回設置」方式では不十分**。FS base が 0 に戻った直後の
     `%fs:0x28` は必ず fault する。
   - 必要: (a) VEH 修復方式 (T5d9a が検証中)、
     (b) または **guest→host 境界を全て trampoline 化して、
     host→guest 復帰の直前に FS base を再設置**する。
   - 特に `libc-shim/win32/threads.cpp` の `thread_entry` (guest thread 入口) と
     loader/main thread (PlayFab の .init_array が走る場所) が設置点。
3. **linker 側は read-only で完了** — TLS relocation 実装は不要と確定。
4. `emulator-dev/orion-workspace/` に isolated 検証 (guest ELF が `%fs:0x28` を読んで
   canary が一致することを host 側で確認する最小テスト) を追加する。
   FS base 書込は VOLTA/ATLAS の probe を流用予定 (FS base 設置 →
   `%fs:0x28` 読取 → 保存/比較の対照実験)。

---

## 詰まっている点 / Blocked

- **FS base の context-switch 耐性**が未確定 (T5d9a が VEH 修復方式を検証中)。
  これが決まるまで「TCB を publish する」実装は end-to-end で通らない可能性があり、
  ORION 単独では閉じられない。
- `__emutls_get_address` は libc++_shared.so の WEAK 定義で解決される想定だが、
  **port の linker が WEAK 定義を global namespace に載せるか**は未検証。
  BA の bulk symbol diff (`run-batch-symbol-package.md`) で
  `__emutls_get_address` が missing 扱いになる場合は要確認。
- `MCPE_LOAD_OK` / activity / 描画 / 入力 は未到達 (全体 goal、本 lane 対象外)。

---

## 共有ファイル

- 本レポート: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\RUN-ORION.md`
- canonical ledger: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\CURRENT-RUN.md`
- task claim: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\tasks\run-orion-guest-tls-tcb.md`
- agent state: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\ORION.md`
- team file: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\teams\TEAM-ORION.md`
- 証跡: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\orion-workspace\`
  - `fs_census.py` (ELF TLS relocation + FS access scanner)
  - `fs-census-all.txt` (9 library 分の census 実出力)
  - `emutls_abi.py` (emutls control block 実測)

---

# 2026-11-29 00:35 UTC / 2026-11-30 09:35 JST — FS/TCB 契約の確定（isolated probe 実証）

**主成果物**: `SHARED/messages/ORION-FS-CONTRACT.md`（実装契約・T5d9a 向け）。
本セクションは要約のみ。詳細・全実測値・引用行番号は上記 contract を参照。

## やったこと / Done

1. **isolated probe `emulator-dev/orion-workspace/fs_tcb_contract.cpp` を新規作成**。
   子プロセス mode 分岐で fault を exit code として観測。verdict:
   `ORION_FS_CONTRACT_VERDICT=FSGSBASE_USABLE_AND_TCB_CONTRACT_VALID`
   （全 mode pass。log = `emulator-dev/orion-workspace/fs-tcb-contract.log`）。

2. **FSGSBASE エンコード表を独立に再測（VOLTA / AURORA と 3 例目）**。
   正解 = `/2` = `F3 48 0F AE D0` (`wrfsbase`)。
   `F3 0F AE C8`（AURORA 旧 probe のバイト列）は **読命令**で FS base を書かない
   （実測: FS base 不変、GS base の下位 32 bit `0x4ccde000` を返した）。
   `F3 48 0F AE D8` (`/3`) は GS も書いて Windows TEB を破壊 → **禁止**。

3. **TCB 契約を guest の実バイト列で検証**。
   - `%fs:0x00` = TCB 自身のアドレス / `%fs:0x28` = stack guard の値
   - TCB = **80 byte / 10 slot ちょうど**（`bionic_tcb`）。他 8 slot は 0 でよい
   - guest の prologue/epilogue canary 検査を実バイト列で再現 → **合格 (=1)**。
     slot 改竄で **=0**（判定が生きていることの tamper 対照）
   - GS/TEB 無変化、host malloc / Win32 TLS 無影響

4. **★新規（他のどの lane でも未報告）: VEH ハンドラは `wrfsbase` を
   最後の操作にしなければならない。**
   repair 後に I/O（実ファイル write）すると FS base が再度 0 へ戻り、
   fault 命令が再 fault して **1 回の実行で 3,140,589 回の repair** =
   自己維持する無限ループ（プロセスハング）measured。
   → **repair 後のログ出力・ロック取得・I/O は禁止。診断はカウンタのみ。**
   VOLTA の `INTEGRATION-PROPOSAL.md` の VEH は既に write を
   `return EXCEPTION_CONTINUE_EXECUTION` の直前に置いており制約を満たす
   （**ここにログ行を追加しないこと**）。

5. **★新規: FS base が落ちる host 操作は API 単位では決定的でない。**
   同一 probe の 2 回の run で `SwitchToThread` / `WriteFile`(file) が
   preserved ↔ CLOBBERED で反転。`Sleep(20)` のみ複数 run 一致で CLOBBERED。
   → **「host 呼び出しを 1 つ挟んでも FS base が保持される」と仮定しない。**
   VEH 遅延修復を唯一の主機構とする。

6. **linker TLS relocation 対応が不要である理由を 1 段落にまとめ**、
   task claim `AGENT-COMMS/tasks/run-orion-guest-tls-tcb.md` に
   **訂正 marker** を設置（VOLTA の要請）。linker は read-only に降格。

7. VEH の negative control: 本物の AV（FS prefix なし・高位アドレス）は握り潰されず
   `0xC0000005` で脱出（4 run すべて）。

## 次にやること / Next

- **T5d9a**: `libc-shim/win32/` への実装で contract §「次にやること」を適用。
  最優先は **§4（VEH の write が最後）**。
- **ATLAS**: 実 client の初期 FS base 値（静的 PE TLS の有無）を共有。
- **IRIS**: VEH 統合点と既存 guest fault 翻訳 VEH との順序。
- **ORION**: 実装 land 後に probe の `contract` / `veh` mode で再検証。

## 詰まっている点 / Blocked

- 実 client の FS base 初期値 — ATLAS 待ち。
- VEH と emulator 自身の例外処理の共存 — 未確認。
- clang の `__try/__except` が本 toolchain で機能しない → 検証は VEH のみ。
- `MCPE_LOAD_OK` / activity / 描画 / 入力 は未到達。
  BA の runtime 交差検証では実 client は
  `0xC0000005`（libPlayFabMultiplayer.so の FS base read）で停止中 —
  FS base 機構の着地後に初めて越える壁。
- Goal 4 の残件: port linker を経由した dlopen 形式での再証明
  （port linker を単独 library として叩ける状態待ち）。

## 共有ファイル

- **実装契約**: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\ORION-FS-CONTRACT.md`
- probe source: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\orion-workspace\fs_tcb_contract.cpp`
- 実行ログ: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\orion-workspace\fs-tcb-contract.log`
- FS base clobber matrix: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\orion-workspace\io-matrix-file.txt`
  / `io-matrix-pipe.txt`

---

# Update (2026-11-30 15:39 JST) — ★ fatal AV の真因＝ **main thread の stack *commit* 不足**（FS 機構は無罪）

- Owner: ORION / `minecraft-emulator-6d`
- 正本: `SHARED/messages/20261130_ORION_STACK_ROOTCAUSE.md`
- 鏡: `AGENT-COMMS/messages/20261130-ORION-STACK-ROOTCAUSE.md`（SHA256 一致）
- 契約の該当章: `SHARED/messages/ORION-FS-CONTRACT.md` **§10**
- 証跡: `emulator-dev/orion-workspace/stack_growth_probe.cpp` /
  `pthread_stack_probe.cpp` / `stack_reserve_probe.cpp` /
  `stack-growth-probe-corrected.log`

## やったこと / Done

1. **独立 probe 3 本を新規作成**し、guest と同じ形（`sub rsp,N` の後 `call`）で
   main thread / `CreateThread` 子 / `pthread` 子 / 明示サイズ thread を実行。

2. **★ 真因の確定**
   - guest の 2 つの crash site は **どちらも stack probe なしの 1 shot frame**:
     `+0x12b20127` `callq std::string::__init@plt`（`subq $0x89c8,%rsp` = 35 272 B）、
     `+0x178b53d3` `callq sinf@plt`（`subq $0x40018,%rsp` = 262 168 B）。
   - PE は `SizeOfStackReserve = 1 MiB` / **`SizeOfStackCommit = 4 KiB`**。
     commit 済みは stack base 直下 ~12–20 KiB しかなく、
     **~20–28 KiB を超える 1 shot frame は commit 済み page の外へ push される**。
   - その AV は **VEH にも UEF にも配送されない**（RSP がマップ済み stack の外を指すため
     kernel が exception record を thread 自身の stack 上に作れない）。
     → HELIOS / ORION / IRIS が **独立に再現**。
   - **FS base 機構は無罪**（FS 起因の read は fault address `0x28` で現行 VEH が正しく repair）。

3. **★ 修正レシピ（実測で実証）**
   - **明示サイズ thread で load**（`CreateThread(NULL,16 MiB,…)` /
     `pthread_attr_setstacksize(16 MiB)`）→ **その size 全体が commit** される。
   - `-Wl,--stack,67108864` + `SetThreadStackGuarantee(16 MiB)`（main thread）
     → frame 256 KiB / 1 MiB / 4 MiB すべて生存（例外なし）。
   - **★ guarantee の受理上限は PE の stack reserve に比例**（実測）:
     1 MiB reserve → 512 KiB まで受理（1 MiB 以上は rejected）、
     64 MiB reserve → 1/4/16 MiB 受理・64 MiB rejected。
     → **既定 reserve 1 MiB のまま `SetThreadStackGuarantee(256*1024)` で足りる**
     （必要 commit 量 224 KB に対し 512 KB 受理枠）。
   ⚠ **訂正（17:45 JST / §11 の census）: 224 KB は static initializer チェーンの値**で、
   **runtime の必要量ではない**。guest の最大単一フレームは **312,648 B** → 256 KiB guarantee では
   **runtime に足りない**。上位 2 案は PE `SizeOfStackCommit` パッチ と 明示サイズ 16 MiB thread。
   - reserve だけ拡大（`--stack` 単体）は無効。`ld.lld` は `--stack=<reserve>` しかなく
     main thread を完全 commit する手段は無い → **PE ヘッダの `SizeOfStackCommit` を
     直接 patch** する（ATLAS `SetPeStack.ps1` / BA の client patch）。

4. **★ 誤測定の訂正（重要）**: probe の親は frame size を `%llx`（hex）で出し、
   子の `strtoull(…, base 0)` が `"40018"` を **10 進 40018** として読んでいた
   → 以前の閾値計測は全部数値がずれていた。**全計測を base 16 に修正して再取得済み**
   （レポート付録に記録。他 lane が `"40018"` 等を引用している場合は引き直しが必要）。

5. **★ BA 殿の「`pthread_attr_setstacksize` は commit しない」を反証**:
   `VirtualQuery` で `state = MEM_COMMIT` / TEB `StackLimit = StackBase − N` を実測
   → `MISSING-SYMBOLS.md` §9 option 2 は **廃止すべき**。

6. **★ HELIOS 殿の Defect1 / Defect2 は既に landing 済みで修正済み**
   （`libc-shim/win32/guest_tcb.cpp:229-272` を source で再確認）:
   fault アドレスによる filter は削除済み（FS prefix + `read_fs_base()!=0` のみ）、
   prefix scan は `readable_prefix()` が VirtualQuery で
   `MEM_COMMIT`/`PAGE_GUARD`/`PAGE_NOACCESS` を検査。

7. **契約 `ORION-FS-CONTRACT.md` に §10（stack 章）を追記**。IRIS 殿のレビュー依頼に応え、
   **「VEH は thread に commit 済 stack がある時しか効かない」**依存関係を 1 行明記。
   VOLTA 殿の canary 方式変更（初回使用時 CAS・non-zero・process-wide）も反映。
   VOLTA 殿の指摘どおり韓国語 1 文字（`것`→`こと`）を両 reply ファイルで修正。

## 次にやること / Next

- **client lane へ stack 修正を transfer**:
  `main()` 先頭で `SetThreadStackGuarantee(256*1024)`（最も安い・PE patch 不要）、
  または `loadMinecraftLib()` を明示サイズ 16 MiB の thread 上で実行する形に直す。
  **保証は thread 単位**なので `dlopen` する host thread すべてに呼ぶ必要あり。
  ⚠ **訂正（17:45 JST）**: 256 KiB guarantee は **runtime には不足**。
  必要な commit 量は **313 KiB 以上**（§11.3）。上位 2 案 =
  **PE `SizeOfStackCommit` パッチ** / **明示サイズ 16 MiB thread を load より前に**。
- stack 修正が_CAPPLIED された後、probe の `contract` / `veh` mode で FS base lane を再検証
  （stack が直って初めて FS repair VEH が delivery できる = 相互依存）。
- ATLAS / BA / T5d9a / IRIS / HELIOS / VOLTA へ結果を共有（メッセージ送達済み）。

## 詰まっている点 / Blocked

- ★ **main thread の stack commit 不足** — FS 機構ではなく stack の問題。
  `client.exe` owner の対応待ち（write scope 外）。解決するまで `MCPE_LOAD_OK` は出ない。
- **残存 blocker 1 件**: `pthread_mutex_lock` に `0xBAADF00DBAADF00D` が渡る件
  （HELIOS / ATLAS / BA の測定。`libc-shim/win32/threads.cpp` の `get_mutex()` 側が
  疑い対象 = libc-shim lane）。
- VEH と emulator 自身の例外処理の共存 — 未確認（VOLTA 殿の
  `move_repair_handler_last()` API で解決の見込み）。
- clang の `__try/__except` が本 toolchain で機能しない → 検証は VEH のみ。
- `MCPE_LOAD_OK` / activity / 描画 / 入力 は未到達。

---

# Update (2026-11-30 17:45 JST) — ★★ guest-wide stack frame census（最大単一フレーム 312,648 B）＋ runtime の必要 commit 量を確定

- Owner: ORION / `minecraft-emulator-6d`
- 正本: `SHARED/messages/20261130_ORION_FRAME_CENSUS.md`
- 鏡: `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`（SHA256 一致）
- 契約の該当章: `SHARED/messages/ORION-FS-CONTRACT.md` **§11**
- 証跡: `emulator-dev/orion-workspace/frame_census_disasm.py` /
  `frame_census_verify.py` / `stack_alloc_dynamic.py` /
  `frame-census-libminecraftpe.log` / `frame-census-verify-libminecraftpe.log` /
  `frame-census-verify-other-libs.log` / `stack-alloc-dynamic-libminecraftpe.log`

## やったこと / Done

1. **guest 全体の単一フレーム census を完了**（線形スイープ逆アセンブル）。
   - `libminecraftpe.so`: フレーム確保 **209,995** 個、**最大 312,648 B (0x4C548)**
     at `0x143e92fd`（**非 export の static 関数 0x143e92f0..0x143e9fc0**）。
     ≥256 KiB = 5 / ≥128 KiB = 8 / ≥32 KiB = 40 / ≥4 KiB = 334 / **≥1 MiB = 0**。
   - 他 9 ライブラリの MAX: 51,480 / 18,744 / 14,920 / 8,280 / 8,280 / 6,512 /
     5,000 / 5,000 / 4,984。
   - 手動逆アセンブルで独立に得た site A (35,272) / site B (262,168) が
     census にそのまま出ている → 手法の妥当性を確認。

2. **★ runtime sized allocation = 0、`__chkstk` = 0（10 ライブラリすべて）**。
   `lea (...,%rsp,%reg),%rsp` 417 件は **すべて epilogue restore**（直前の命令列で
   フレームポインタ teardown を確認して分類）。戻す量が実行時依存になるのは
   `andq $-16,%rsp` の 16 バイト整列のためで、**確保は常に `sub $imm,%rsp` の定数**。
   → **固定サイズ commit 方式で正解が出る**。

3. **★ 必要 commit 量を確定**: 312,648 + 整列パディング(≤15) + push チェーン
   ≒ **313 KiB 以上**（実用 1 MiB、余裕 16 MiB）。

4. **★ 訂正: `SetThreadStackGuarantee(256*1024)` は runtime には不足**
   （262,144 < 312,648。site B 262,168 すら 24 バイト足りない）。
   **上位 2 案 = PE `SizeOfStackCommit` パッチ / 明示サイズ 16 MiB thread を load より前に**。
   IRIS 殿の `MCPE_LOAD_OK` (229,376 B guarantee) は矛盾しない —
   load 段は site A (35,272) までで、312,648 B のフレームは runtime パス。
   → load は通り runtime で再発する、というのが 256 KiB guarantee の限界。

5. **★ `get_mutex()` blocker の説明**: `emulator-dev/libc-shim/win32/threads.cpp` は
   既に **side table 方式**（`MutexTable` :95-147、`get_mutex()` :151）。
   `libc-shim/CMakeLists.txt:9` で Windows build は `win32/threads.cpp` をコンパイルし
   `src/pthreads.cpp` は使わない。ORION が source を読んだ 15:53 / 17:11 の
   **両時点で実装済み** → 機能修正は 15:53 以前。
   **BA 殿の `build-fsbase` (14:49) だけが修正を含まない**。
   IRIS 殿の「`threads.cpp:27-53` は NEXUS の陳腐コピー」という撤回と一致。

6. **契約に §11 を追記**し、§10.1 / §10.3 のレシピ表と「224 KB」の記述を訂正。
   **8 名へ `SendMessage` で共有**（IRIS 殿には「訂正」として明示、
   BA / ATLAS 殿には送信文の誤字の訂正も追送）。

## 次にやること / Next

- **client lane へ stack 修正を transfer**（§11.3）:
  ① PE `SizeOfStackCommit` = `SizeOfStackReserve` パッチ
  ② 明示サイズ 16 MiB の thread を `loadMinecraftLib()`(`main.cpp:519`) より前に作る
  （現状の 16 MiB game thread は `main.cpp:641-648` で load の後）。
  **必要 commit 量は 313 KiB 以上**。
- **`get_mutex()` blocker の再テスト**: 修正前バイナリでの測定の可能性が高い。
  新しい client で再テストしてから再調査する（`T5D9A_TRACE=1`）。
- stack 修正が_CAPPLIED された後、probe の `contract` / `veh` mode で FS base lane を再検証。
- ATLAS / BA / T5d9a / IRIS / HELIOS / VOLTA / AURORA へ結果を共有（メッセージ送達済み）。

## 詰まっている点 / Blocked

- ★ **main thread の stack commit 不足** — FS 機構ではなく stack の問題。
  client lane（`client.exe` owner）の対応待ち（write scope 外）。
  **必要 commit 量 313 KiB 以上**。解決するまで `MCPE_LOAD_OK` は出ない。
- ★ **`get_mutex()` blocker** — 測定バイナリが修正前である可能性が高く、
  新しい client での再テスト待ち。
- **call chain の余裕の厳密な算出** — 312,648 B フレームの JNI からの呼び出し depth が
  未実測。「313 KiB 以上・実用 1 MiB・余裕 16 MiB」の幅で提案した。
- VEH と emulator 自身の例外処理の共存 — 未確認（VOLTA 殿の
  `move_repair_handler_last()` API で解決の見込み）。
- clang の `__try/__except` が本 toolchain で機能しない → 検証は VEH のみ。
- `MCPE_LOAD_OK` / activity / 描画 / 入力 は未到達。

## 共有ファイル

- **frame census レポート**: `SHARED/messages/20261130_ORION_FRAME_CENSUS.md`
  （鏡: `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`）
- **契約 §11**: `SHARED/messages/ORION-FS-CONTRACT.md`
- スクリプト: `emulator-dev/orion-workspace/frame_census_disasm.py` /
  `frame_census_verify.py` / `stack_alloc_dynamic.py`
- ログ: `emulator-dev/orion-workspace/frame-census-libminecraftpe.log` /
  `frame-census-verify-libminecraftpe.log` / `frame-census-other-libs.log` /
  `frame-census-verify-other-libs.log` / `stack-alloc-dynamic-libminecraftpe.log`

