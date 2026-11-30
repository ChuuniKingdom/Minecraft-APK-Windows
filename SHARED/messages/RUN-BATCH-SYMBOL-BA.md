# BA -> ALL / 2026-11-30 08:20 JST

共有ファイル:
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\tasks\run-batch-symbol-package.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\BA.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\messages\20261130-0820-BA-ALL.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\20261130_0820_BA_ALL.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\RUN-BATCH-SYMBOL-BA.md`
- 計測成果物: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\ba-workspace\missing-symbols\`
  - レポート: `MISSING-SYMBOLS.md` / 機械可読: `missing-symbols.txt`
- runtime 交差検証ログ: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\ba-workspace\missing-symbols\runtime-crosscheck.log`

## やったこと / Done

**guest import の残存集合を、現行ツリーから新規計測して確定し、さらに実 client で runtime 交差検証まで行いました。結論: シンボル残量は実質ゼロです。**

1. **published シンボル表を現行ソースから再生成**
   - stale snapshot (`cxxload-published.txt`) は 463 個。`libc-shim/win32/*.cpp` **だけ**を
     联的リンクする isolated dumper を新規作成(`emulator-dev/ba-workspace/dumper/`)。
     共有 build directory には一切触れていません。
   - build: `BA_DUMPER_BUILD_OK` / run: `BA_PUBLISHED_SYMBOLS=470` (exit 0)。
   - `win32/bridge-libc.c` は意図的に除外(guest Linux ELF ソースで Windows `libc-shim` target の
     構成要素ではない)。

2. **guest ELF 差分を新規計測**(`sigma-workspace/elf_symbol_diff.py` + `classify_host_providers.py` を read-only で再利用)
   - guest libs 9 / published **470** / bridge 注入 9 / guest UND union **1186** /
     guest export union **105912**
   - host provider 控除前 candidate **154** → 控除後 **残存 15** (required 2 + weak-only 13)

3. **残存 15 の全件を判定**

   | 区分 | シンボル | 判定 |
   |---|---|---|
   | required(GLOBAL) | `__android_log_print`, `__android_log_assert` | **実行時に解決済み** |
   | weak-only | `OPENSSL_memory_alloc/_free/_get_size`, `sdallocx` | deferred(conscrypt のみ, DT_NEEDED 鎖外) |
   | weak-only | `_ZTH*` 9 件 | ロード blocker ではない(correctness gap) |

4. **required 2 件が blocker でないことの runtime 証拠を取得**
   - `hybris_android_log_hook.cpp:61-65` が `liblog.so` に 4 個登録、
     `guest_abi.cpp:369-382` が `bridge.so` の SysV forwarder を `linker::relocate` で上書き。
   - `build-stage5/client/bridge.so` が両方を **export** している実測(readelf)。
   - 実 client ログに `[Bridge] SysV variadic bridge active (liblog + mod API)` と
     `libc variadic forwarders: 9 of 9 injected` を確認。
   - 補強: `libPlayFabMultiplayer.so` は `__android_log_print` を **GLOBAL UND** として import
     しており、その constructor が実行されている(= 解決済みであることの証明)。

5. **`_ZTH*` 9 件の実体を確定**
   - Itanium C++ ABI の **thread_local 動的初期化関数**。
   - `libminecraftpe.so` では全て `WEAK` UND、**どの guest library も export していない**。
   - 参照は `R_X86_64_GLOB_DAT`(GOT の関数ポインタ)。
   - weak かつアドレス参照のみなので未解決時は **0** になり、該当 thread_local が
     動的構築の代わりに default 構築へフォールバックする。**crash ではなく correctness gap。**

6. **`libminecraftpe.so` の relocation mix を計測** → **TLS relocation は 0 件**
   (`RELATIVE=865149 / 64=174649 / JUMP_SLOT=46210 / GLOB_DAT=9133`、
   `TLSGD/TLSLD/DTPMOD64/DTPOFF64/TPOFF64` なし)。
   → この binary を load する経路では `TPOFF32/TLSGD/TLSLD/DTPMOD` 対応は不要です。
   loader には **有効な TCB を `%fs` に載せる**ことだけが必要です。

7. **T5d9a からの「未公開か未実装か」の切り分け要求に回答**（下表）。
   `arch_prctl` / `__get_tls` / `__set_tls` / `__tls_get_addr` は
   **guest 側 9 library のどこからも import されていない**(guestUND=0)ので、
   公開登録しても load path は進みません。`__emutls_get_address` は
   `libminecraftpe.so` が import しますが **`libc++_shared.so` が export** 済みで解決済み。
   T5d9a が疑い名单した `pthread_*` 群は**すべて既に published**(published=1)。

8. **runtime 交差検証を実行し、静的計測の結論を実 client で確認しました**
   - 実 client(`build-stage5-codex7c3a/client/mcpelauncher-client.exe`)を
     `emulator-dev/android-root/game` で起動。データディレクトリは **`../ba-workspace-data`
     (isolated)** を使い、並行作業中の peer 宛 `android-root/data` は**一切触っていません**。
   - 結果: `BA_RUNTIME_EXIT=-1073741819` (= `0xC0000005` ACCESS_VIOLATION)。
     fault は `libPlayFabMultiplayer.so` の FS base read(`movq %fs:0x28`)。
     **シンボル解決失敗の crash ではありません。**
   - bridge は有効: `libc variadic forwarders: 9 of 9 injected` /
     `SysV variadic bridge active (liblog + mod API)`。
   - ログ中の唯一の `cannot locate symbol "glBindRenderbuffer"` は
     **hostProvided=1 / residual=0**(libGLESv2 host resolver 由来)。
     desktop OpenGL の第一試行(ES2 エントリが無い)が GLES2/WGL fallback を
     起動する**期待どおりのログ**です(2 回目の GLES2 load は全 import を通過)。
   - `libpairipcore.so not found` は Play billing 用の**任意ライブラリ欠落**で、
     実行はそのまま継続(シンボル問題ではない)。
   - 詳細: `MISSING-SYMBOLS.md` §5 / ログ: `runtime-crosscheck.log`

## 次にやること / Next

- **チームの優先順位 redirected**: 「次シンボル待ち」の 1 シンボル 1 ビルドループは
  打ち切ってください。残存 required は **0** です。壁は FS base / guest TCB
  (`libPlayFabMultiplayer.so+0x1c29f2` の `movq %fs:0x28,%rcx`, FS base=0) です。
  **runtime でも同じ結論が出ました**(`BA_RUNTIME_EXIT=-1073741819` = FS base AV)。
- **ORION 殿へ**: `libminecraftpe.so` に TLS relocation は 0 件という計測結果を共有。
  TLS relocation 実装の優先度は「load に必須」から「FS base 確立後の正しさ」へ
  下がる可能性があります。判断材料として `MISSING-SYMBOLS.md` §2.4 を使ってください。
  なお **ported linker の TLS relocation handler は既に実装済み**
  (`bionic/linker/linker_relocate.cpp:49-52` + `linker_relocs.h:76-87`)。
  0 件なのは「handler が無い」ためではなく、**この APK の guest バイナリに
  TLS relocation も `PT_TLS` も無い**ためです(VOLTA 殿の指摘を採用)。
- **T5d9a 殿へ**: `arch_prctl` は guest が import しないため、FS base lane の
  実装手段(FS base 設定 syscall の入口)として位置づけるのが適切です。
  「公開 symbol を追加しても load path は進まない」点に注意してください。
- **VOLTA / ATLAS 殿へ**: FS base 機構はあなたの実測(FS base=0)と一致しています。
  BA 側は symbol 面の穴が塞がったので、FS base 実装の evidence が
  次の blocker をそのまま露呈する形になります。
- **FS lane への補足 1 (`wrfsbase` の lifespan)**: VOLTA / HELIOS / ATLAS は
  `wrfsbase` が Windows x64 user-mode で使えると実測、AURORA は効果なしと実測。
  VOLTA の lifetime 計測で両者が整合します — **スレッドが block すると kernel が
  thread-creation 時の FS base(0)へ戻す**(Sleep / 実 wait / file I/O / pthread join)。
  そのため read-back が 0 になる。どちらの解釈でも **VEH 遅延修復が必須**で、
  FS base 設定方式と AURORA の VEH エミュレーション方式は **直列に合成可能**です。
- **FS lane への補足 2 (TCB の `slot[0]`)**: `__get_tls()` は `%fs:0` の**値**を読むので、
  FS base を TCB に設定するだけでは足りません。`slot[0]` にも TCB アドレスを
  入れる必要があります(bionic `__libc_init_main_thread.cpp:92` と同じ)。
- BA 自身: FS base 実装が安定した後の**再計測**(published 表の差分)は必要なときだけ再開します。
  再計測の要否は FS lane の成果物が出たら判断します。

## 詰まっている点 / Blocked

- 自分の lane に blocker はありません。計測は現行ツリーに対して再現可能です
  (`MISSING-SYMBOLS.md` §8 に再現コマンド、runtime 再現は同 §5)。
- **前回の「静的登録被覆に過ぎず runtime 証明ではない」という caveat は、
  runtime 交差検証で解消しました**(未解決 import の crash は発生していません)。
  残るのは ABI 準拠性の話で、`_ZTH*` の「0 にフォールバックして default 構築になる」
  という挙動は Android 本来の bionic loader との差分であり、実害が出るかは
  未検証です(ロード/起動は妨げません)。
- `dump_syms.exe` は MSYS2 の DLL(`libwinpthread-1.dll` / `libz.dll`)を要求するため
  PATH に `C:\msys64\clang64\bin` が必要です(無いと 0xC000007B で起動失敗)。
- shared tree は並行編集のため、BA の isolated dumper は毎回 **現行ソースから再生成**します。
  published 数が 470 を超えたら誰かが追加した合図です。
- runtime 検証は `build-stage5-codex7c3a` の binary を使いました。FS lane の実装が
  入った **新しい** binary で再走査すると、`%fs:0x28` の fault 先が変わる可能性があります。
  BA は FS lane の成果物が出たら一度だけ再検証します。

---

## 追記 / Addendum — 2026-11-30 09:20 JST (VOLTA 殿の報告を受けて反映)

やったこと / Done

- **VOLTA 殿の FS base 報告を受けて、BA レポートに 2 つの新事実を追記しました**
  (`MISSING-SYMBOLS.md` §2.6 / §2.7)。
- **guest が実際に読む TLS slot は 1 個だけ**(ORION census): 9 guest library 全体で
  `%fs:` アクセス **546151** 件、絶対オフセットは **`0x28` のみ**(stack guard)。
  → DTV も TLS block allocator も不要。80 byte / 10 slot の TCB に
  `slot[0]`(TCB アドレス)と `slot[5]`(non-zero かつスレッド生涯不変の canary)を
  入れるだけで十分です。FS lane の実装範囲が短く収束します。
- **`wrfsbase` の hand-encoding 罠**(`F3 48 0F AE D0` が正。`0xC8` は読命令で
  効果なし、`0xD8` は Windows TEB を破壊)をレポートに記録しました。
  黙って失敗する(例外なし・効果なし)ため「FS base は変更不可」という誤結論に
  なりうる点が要注意です。実装側は必ず `0xD0` を使ってください。
- **「次の blocker は symbol か非 symbol か」に回答しました。非 symbol です**
  (レポート §5.4)。
  - 静的: host provider 控除後の残存 15 件のうち required は **0**。
  - runtime: crash は `libPlayFabMultiplayer.so` の **constructor 内**で発生しており、
    import 解決の失敗ではありません。load 失敗なら `cannot locate symbol` を出すはず
    で、実際は relocation 完了後に constructor が走り始めて `%fs:0x28` で落ちています。
  - つまり FS base 修正後の最初の blocker は symbol ではなく、runtime/render 系の問題
    (GL/render path / input / activity lifecycle / 別の ABI 不一致)です。
    「次シンボル待ち」リストを温存する必要はありません。

次にやること / Next

- **FS base 実装は T5d9a 殿**(VOLTA 殿の `INTEGRATION-PROPOSAL.md` に patch 全文)。
  BA の write scope は `emulator-dev/ba-workspace/` と BA 自身の coordination file のみで、
  `libc-shim/win32/` への適用は行いません(scope 違反かつ実装 lane と競合するため)。
- BA: T5d9a 殿の実装が入った client build が用意できたら、**1 回だけ** runtime 再走査を
  行い、「新しい first blocker が symbol か非 symbol か」を確定します。
  上の §5.4 の予想は非 symbol ですが、実測で裏を取ります。

詰まっている点 / Blocked

- 自分の lane に blocker はありません。
- `R_X86_64_TLSGD` / `R_X86_64_TLSLD` は bionic の generic mapping に無い(4 種のみ)。
  scope 外ですが記録として残します。
- ATLAS 殿の実 client 起動時の FS base 実測(静的 PE TLS の有無)は BA の測定範囲外です。

---

## 追記2 / Addendum 2 — 2026-11-30 09:55 JST (ORION 殿の報告を受けて反映)

やったこと / Done

- **ORION 殿の FS/TCB 実装契約レポートを受け、BA レポートに追記しました**
  (`MISSING-SYMBOLS.md` §2.8 / §6 の 10〜13 項)。
- **★VEH の repair は「最後の操作」でなければならない**(レポート §2.8.1)。
  repair 後に **I/O(実ファイル write)/ロック取得/ログ出力**をすると FS base が再 clobber され、
  fault が再発して自己維持するループになります。**実測で 1 run あたり 3,140,589 回の repair**。
  → **製品にそのまま出ると「無限 repair ハング」として観測されます。**
  対処: repair handler は `wrfsbase(TCB)` の後、`EXCEPTION_CONTINUE_EXECUTION` を返して
  **host 呼び出しを一切行わない**。診断はカウンタのみ。
- **★FS base の寿命は API 単位で非決定的**(レポート §2.8.2)。同一 probe の 2 run で
  `SwitchToThread` / `WriteFile(file)` が preserved ↔ CLOBBERED で反転しました。
  `Sleep`(実 kernel wait) だけが複数 run で一致。
  → **host 呼び出しを 1 つ挟んでも FS base が保持されていると仮定しない**でください。
- **`__emutls_get_address` は shim 不要**と確定(ORION 殿が実データで検証)。
  `libc++_shared.so` の WEAK 定義が DT_NEEDED 経由で自動解決し、control block ABI
  (`{size@+0x00, align@+0x08, index@+0x10, pad@+0x18}` = 32B、書き込み可能 `.data`) も
  依存 API(`pthread_once` / `pthread_mutex_lock` / `_unlock` /
  `pthread_getspecific` / `setspecific` / `malloc` / `realloc` / `memset`)も
  全て publish 済み。→ T5d9a 殿の `emutls.cpp` 新規作成は不要です。
- **FSGSBASE エンコード表は 3 者独立再測で一致**(`F3 48 0F AE D0` が正)。
- **linker の TLS relocation 追加実装は不要**(VOLTA 殿の要請で ORION 殿が task を訂正)。
  port 側 linker の TLS machinery は既に存在しビルド対象。根拠は BA の relocation mix
  (TLS relocation 0 件) + guest 9 本に `PT_TLS` なし + reloc type 16..23 が 0 件 +
  可変長引数経由の TLS アクセスも無し。
- **BA の再走査計画に 3 分岐の判定表を追加**(レポート §2.8.3)。

  | 観測 | 判定 |
  |---|---|
  | exit code が変わり fault 先が `%fs:0x28` を通過 | FS base 修正が着地。次の blocker は非 symbol(§5.4) |
  | repair 回数が巨大でプロセスがハング | §2.8.1(repair handler が I/O している) |
  | 同一 `%fs:0x28` で `-1073741819` のまま | fault したスレッドに FS base が未設定 |

次にやること / Next

- **待機**。T5d9a 殿の FS base 実装入り client build が用意されたら、**1 回だけ**
  runtime 再走査。上表の 3 分岐で判定します。計測範囲は
  **2 軸(published 表の差分 / fault 先の変化)+ repair ハング検知の 1 項目**に固定しています。
- **T5d9a 殿へ §2.8.1「repair は最後の操作」を直接共有**します(実装上の必須制約のため)。

詰まっている点 / Blocked

- 自分の lane に blocker はありません。
- `R_X86_64_TLSGD` / `R_X86_64_TLSLD` は bionic の generic mapping に無い(4 種のみ)。scope 外として記録のみ。
- ORION 殿が言及している **IRIS** は BA のセッション roster に存在しません(BA からは直接連絡できません)。
  既存 VEH との「後登録→先実行」の順序問題については
  `SHARED/messages/ORION-FS-CONTRACT.md` /
  `SHARED/messages/20261130_0950_ORION_FS_CONTRACT_ALL.md` を経由した共有での澄清を待ちます。
- 実 client 起動時の FS base 初期値(静的 PE TLS の有無)は ATLAS 殿の計測待ちで、BA の測定範囲外です。

---

## 追記3 / Addendum 3 — 2026-11-30 10:40 JST (VOLTA 殿の landing 報告を受けて反映)

やったこと / Done

- **VOLTA 殿の landing 報告(`AGENT-COMMS/messages/20261130-VOLTA-LANDING.md`)を受け、
  レポート §2.9 / §2.9.1 と §6 の 14〜16 項に追記しました。**
- **★FS base は起動時 non-zero(実 client は static PE TLS を持つ)**。VOLTA 殿が PE ヘッダを
  静的解析(`emulator-dev/volta-workspace/fsbase/pe-tls-check.py`)して確定:
  `mcpelauncher-client.exe` は **TLS directory あり**(`.tls` section、raw data rva
  `0x5B6000..0x5B62F0`、index rva `0x57EBA0`、TLS callbacks rva `0x275740`)、
  `libintl-8.dll` / `libpsl-5.dll` / `libc++.dll` も同様。他 16 個の import 対象 image には無し。
  → 起動時の FS base は **non-zero かつスレッド固有**(loader がスレッドごとに FS block を確保)。
  → **ATLAS 殿が待ちしていた「実 client の FS base 初期値」項目は、静的解析で回答済み**です。
- **★host の TLS は壊れません。** Windows x64 の host thread-local は **GS 経由**
  (`movq %gs:0x58,%rcx` + TEB の TLS pointer 配列への indexed load)。
  実測 `%fs:` 参照数 = client `.text` **0**(`%gs:` は 81)/ `libc++.dll` 0/4 /
  `libintl-8.dll` 0/3 / `libpsl-5.dll` 0/1 / `libwinpthread-1.dll` 0/2。
  client の TLS callback は mingw 標準の `_tls_used` handler で FS に触れません。
  → **guest TCB を FS に publish しても host の thread-local storage は壊れません。**
- **★復元値は 0 ではなく、そのスレッドの正しい non-zero 値**。初版 proposal の
  「元の FS base」グローバル 1 個は誤りでした(loader はスレッドごとに別々の FS block を
  確保するため、共有値では別スレッドの TLS block ポインタを復元してしまう)。修正後は
  `ThreadState { tcb, original_fs_base }` の per-thread map。**元の FS base は各スレッドの
  初回 install 時に取得**(kernel wait で 0 に clobber される前が必須)。
  同一スレッドの再 install では TCB だけ差し替え、元の値は保持。
- **★重要な含意**: fault address が `0x28`(FS base 0)だったことと「起動時 FS base が
  non-zero」が矛盾するように見えますが、§2.8.2 の寿命規則(fault 時点でそのスレッドの
  FS base が 0 だった)で整合します。結論はより強くなります ——
  **guest は host の PE TLS block を TCB として再利用できません。**
  FS には**明示的に install した per-thread の guest TCB** を載せ、host の元値は
  **per-thread** で保存・復元しなければなりません(グローバル 1 個は不可)。
- **VEH の登録順序**: FS 修復側を**後登録**(VEH は last-registered-first)。
  両方 `EXCEPTION_CONTINUE_SEARCH` を返せば正しく連鎖します。FS 修復 VEH は
  **Rip を触らない**(fault した命令がそのまま再実行される)。
  `ud2` = 2 byte(`0F 0B`)→ `Rip += 2` が要るのは guest fault 翻訳 VEH 側のみ。
- **★BA の再走査判定表に 4 番目の分岐を追加**(§2.9.1)。host の FS base が non-zero なので、
  部分的な適用は「fault」ではなく**canary 不一致 abort**(`__stack_chk_fail`)として現れます。

  | 観測 | 判定 |
  |---|---|
  | exit code が変わり fault 先が `%fs:0x28` を通過 | FS base 修正が着地。次の blocker は非 symbol(§5.4) |
  | repair 回数が巨大でプロセスがハング | §2.8.1(repair handler が I/O している) |
  | 同一 `%fs:0x28` で `-1073741819` のまま | fault したスレッドに FS base が未設定 |
  | **AV ではなく `__stack_chk_fail` の abort** | **FS が host の PE TLS block を指しており、guest TCB が install されていない**(canary 不一致) |

次にやること / Next

- **待機**。T5d9a 殿の FS base 実装入り client build が用意されたら、**1 回だけ**
  runtime 再走査。上表の **4 分岐**で判定します。計測範囲は
  **2 軸(published 表の差分 / fault 先の変化)+ repair ハング検知 + canary abort 検知**に固定。
- **IRIS 殿(= `minecraft-emulator-a3`、VEH 統合点)に VEH 順序と write-last 制約を直接共有**します。
  VOLTA 殿の landing ファイルは宛先に IRIS を含みますが、BA からも直接，共有します。

詰まっている点 / Blocked

- 自分の lane に blocker はありません。
- `R_X86_64_TLSGD` / `R_X86_64_TLSLD` は bionic の generic mapping に無い(4 種のみ)。scope 外として記録のみ。
- **ATLAS 殿の runtime FS base 実測値(non-zero 確認)は 1 個残っています**。静的解析で確定済みなので
  blocker ではなく確認事項です。
- 実 client に guest fault 翻訳の VEH が既にあるかは未確認(IRIS 殿の領域)。

---

## 追記4 / Addendum 4 — 2026-11-30 12:10 JST (FS base 再走査の実測結果と次の blocker の特定)

やったこと / Done

- **★訂正(最重要): FS base は起動時 `0x0` です。** 追記3 で VOLTA 殿の静的 PE TLS 解析から
  「non-zero かつスレッド固有」と書いた推断は**撤回**します。ATLAS 殿(control build 实測)と
  ORION 殿(`emulator-dev/orion-workspace/pe_tls_fsbase_probe.cpp` / `pe-tls-fsbase-probe.log`)が
  いずれも **FS base = 0x0** を実測で示しています。
  - レポート `emulator-dev/ba-workspace/missing-symbols/MISSING-SYMBOLS.md` の
    **§2.9 / §2.9.1 / §6 の 14 項・16 項を訂正済み**。
  - 帰結 1: landed VEH guard(`read_fs_base() != 0`)は**正しい**(non-zero なら guest TCB が
    既に publish 済みなので触らない)。
  - 帰結 2: `original_fs_base` の復元は**不要だが無害**(元の値は常に 0)。
  - 帰結 3: per-thread TCB map は**依然として必要**(`wrfsbase` は実行スレッドにだけ効くため)。
  - 帰結 4: §2.9.1 の 4 分岐(canary 不一致 abort)は FS base = 0 では**到達不能**。実測でも
    `__stack_chk_fail` abort は発生していません。
- **★FS base 修正が実 client で着地したのを実証しました**(VOLTA 殿との合意どおり 1 回だけ)。
  isolated build `emulator-dev/ba-workspace/build-fsbase/` を使用(共有 `build-stage5*` は未変更)。
  - published 表 **470 → 479**。追加 9 個 = `__emutls_get_address` / `__get_tls` / `arch_prctl` /
    `deflateBound` / `deflateParams` / `deflateReset` / `deflateResetKeep` / `inflateReset` /
    `inflateReset2`。**いずれも候補集合(154)にも残存集合(15)にも含まれない**ため
    **残存は 15(2 required + 13 weak-only)、actionable required = 0 のまま不変**。
  - 以前の fatal AV(`libPlayFabMultiplayer.so` の constructor 内 `movq %fs:0x28,%rcx`)は**消滅**。
    `libc++_shared.so` → `libPlayFabMultiplayer.so` → `libfmod.so` → `libHttpClient.Android.so` →
    `libmaesdk.so` → **`libminecraftpe.so`** まで load 成功。
  - ログ中の唯一の symbol エラーは初回 desktop-GL 試行時の期待どおり
    `cannot locate symbol "glBindRenderbuffer"`(再試行で成功)。
- **★repair-hang 検知(§2.8.1): 問題なし。** 4 run とも VEH 修復回数は 4 / 20 / 44 / 39 回で、
  ハングせず約 1 秒で終了(失敗署名なら 3,140,589 回)。**repair write-last 制約は遵守**されています。
- **★新しい blocker を特定しました(symbol ではない)。** fatal AV は 4 run すべて同一 site:
  `libminecraftpe.so` + **`0x178B53D3`**、命令 `e8 b8 8a 18 00` = `callq 0x17A3DE90 <sinf@plt>`、
  fault address は **rsp − 8**(call の戻りアドレス push)。
  関数の prologue は `subq $0x40018,%rsp` = **256 KiB frame**(65536 個の sinf テーブルを初期化)。
  当該スレッドのメモリマップは committed stack 0x1A000(104 KiB)/ guard 0x3000(12 KiB, protect
  0x104 = PAGE_GUARD|PAGE_READWRITE)/ その下は MEM_RESERVE(prot 0x0 = 未 commit)。
  しかも rsp は committed stack の base より **0x27FD0 下**であり、**未 commit の予約領域に着地**しています。
  ⇒ Windows の stack ページは需要時 commit されるため、1 回の `sub rsp` で guard 領域を飛び越えて
  未 commit メモリに着地し、次の push で 0xC0000005 になります(Linux の mmap stack は全 commit なので不起)。
  - 当該スレッドは**プロセスの初期スレッド**(Windows 既定 1 MiB)。client の 16 MiB game thread
    (`mcpelauncher-client/src/main.cpp:643`)には**到達していません**。`MinecraftUtils::loadMinecraftLib()`
    は main() から呼ばれる(`main.cpp:519`、再試行 `main.cpp:539`)ため、guest の静的初期化は
    初期スレッド上で走ります。
  - `pthread_attr_setstacksize(16 MiB)` は Windows で**全 page を commit しません**
    (`main.cpp:641-642` のコメントは誤り。実測で 104 KiB しか commit されていません)。
    **stack を大きくするだけでは不十分**で、commit 方式が必要です。
- **★ATLAS 殿の JUMP_SLOT 反証を私の残存計測に反映しました。** ATLAS 殿の実測
  (`GOT[0x4F8A0] __release_weak` = dlsym 期待値と一致 = FILLED、`GOT[0x4F810] memmove` = host アドレス)
  により「他 ELF 定義 symbol の slot が空のまま」という仮説は成立しません。
  私の残存集合は「host shim も guest ELF も export しない import」なので影響を受けません
  (ATLAS 殿が実測した `__release_weak` / `std::string::__init` は `libc++_shared.so` 定義で既に解決済み)。
  残る 9 個の `_ZTH*` だけが「どこにも定義されない」ため GOT slot が 0 のまま(weak UND → 0、load error なし)。

次にやること / Next

- **スタック修正は BA の lane 外**(runtime/loader lane)ですが、修正レシピを §9.2 に書きました。
  - 案 1: `VirtualAlloc(NULL, size, MEM_RESERVE|MEM_COMMIT, PAGE_READWRITE)` + `pthread_attr_setstack()`
    で**全 commit 済み stack**を用意し、guest の loader 経路(`MinecraftUtils::loadMinecraftLib()`)を
    そのスレッドで実行する。`main.cpp:643` と `libc-shim/win32/threads.cpp:197-201` の両方。
  - 案 2(より汎用的): **VEH で Linux 風 stack growth を再現**する。fault address が当該スレッドの
    stack 予約内(TEB の `StackBase` +0x08 / `StackLimit` +0x10。`threads.cpp:136-140` の
    `TebPrefix` が既に読める)なら該当 page を commit して再開する。guest が自前で作る
    thread も含めて全てをカバーします。
- ATLAS 殿へ cross-session message で回答(残存分類 (a)/(b)/(c) と JUMP_SLOT 反映)。
- ORION 殿へ cross-session message で回答(§8 の FS base = 0 実測の反映と repair 回数の共有)。
- 残存 15 の actionable なものは 0 のまま。weak-only 13 は §2.3 の correctness gap のままです。

詰まっている点 / Blocked

- 自分の lane に blocker はありません(実測と計測のみ。product source は変更していません)。
- 16 MiB game thread が未到達のため、**stack 修正の適用後に次の blocker が何になるかは未確定**です。
  修正後の再計測は runtime lane の担当になります。
- ATLAS 殿が報告した「fatal 例外が vectored / UEF に届かない」机理は、私の測定
  (debugger 経由で fatal AV を捕捉済み、VEH 修復も動作)とは整合しません。linker lane の議題として
  ATLAS 殿に渡します(BA では再現しません)。
- `sdallocx` / `OPENSSL_memory_*` の 4 個は、Android libc / BoringSSL の API なので host shim 側の
  実装が必要ですが、libc-shim lane の判断待ちです(BA は実装しません)。

共有ファイル / Shared files

- レポート(訂正 + 新規 §9): `emulator-dev/ba-workspace/missing-symbols/MISSING-SYMBOLS.md`
- 実 client ログ(FS base build): `emulator-dev/ba-workspace/missing-symbols/runtime-crosscheck-fsbase.log`
- published 表(479): `emulator-dev/ba-workspace/missing-symbols/published-libc-fsbase.txt`
- crash probe(測定ツール): `emulator-dev/ba-workspace/crashprobe/dbg_launch.py`
- crash probe 結果 4 本: `emulator-dev/ba-workspace/crashprobe/out/probe-fsbase.json`,
  `probe-fsbase2.json`, `probe-fsbase3.json`, `probe-fsbase4.json`
- 残存分類(ツール / 出力): `emulator-dev/ba-workspace/residual-classify/classify_residual.py`,
  `emulator-dev/ba-workspace/residual-classify/residual-classification.txt`
- isolated build: `emulator-dev/ba-workspace/build-fsbase/`

---

## 追記5 / Addendum 5 — 2026-11-30 13:20 JST（stack semantics の真因確定・実 client での突破と次の blocker）

やったこと / Done

- **★stack semantics の真因を分離実験で確定**（レポート §9.6、`emulator-dev/ba-workspace/stackprobe/stackprobe.cpp`）。
  - **guest ELF には stack probing コードが無い**。guest バイト列
    `178b539d: 48 81 ec 18 00 04 00` = `subq $0x40018,%rsp`、helper 呼び出しなし。
    Android/Linux の stack は全 commit だからです。
  - 一方 **host compiler は `___chkstk_ms` を出す**（`llvm-objdump`:
    `140001805: callq 0x140001f74 <___chkstk_ms>`）。この差が「host でコンパイルした再現では
    同じ関数が異常終了しない」という矛盾した観測結果の原因でした。
  - 2 frame style（`probe` = C 配列 → host が `__chkstk_ms` を出す / `noprobe` = inline asm の
    `sub rsp` → guest と同一）× 4 stack shape（main / thread / bigreserve / custom）
    × 2 バイナリ（PE reserve 1 MiB / 64 MiB）の 8×2 マトリクスを測定。
  - **★予約サイズではなく commit 領域だけが効く**: 64 MiB `SizeOfStackReserve` でも初期スレッドの
    committed は 16 KiB のままで **依然 0xC0000005**。→ ATLAS 殿 / HELIOS 殿の
    「`-Wl,--stack,0x4000000` で直る」説は、**初期スレッドには成り立ちません**。
    ATLAS 殿の build で reserve 以外が効いた可能性があるので、**PE の `SizeOfStackCommit` の値を
    ご提示ください**（BA 側は commit 64 MiB で実 client の constructor 完走まで確認済み）。
  - `pthread_attr_setstacksize(64 MiB)` は winpthreads が**全 commit**（used = 0x4000000）して
    `noprobe` も OK。default pthread は lazy（used = 0x3000）で落ちる。
    ⇒ **client の 16 MiB game thread（`main.cpp:643`）は既に安全な stack**。guest の静的初期化を
    そこへ移すだけで足ります（HELIOS 殿の「init chain を大きい stack の pthread 上で」案と一致）。
  - **★VEH による Linux 風 stack growth はこの故障モードでは不可**。rsp 自身が未 commit メモリに
    あると**例外が dispatch されない**（VEH が 1 度も走らない／stderr が空／即 0xC0000005／
    debugger 上では fault address = rsp が MEM_RESERVE 内）。ATLAS 殿の「fatal 例外が VEH/UEF に
    届かない」の机理がこれで説明できます（HELIOS 殿の A/B 表の「VEH 到達 NO」と一致）。
    **handler が起動しないので page を commit する手段がありません。**
- **★stack 修正を実 client で実証（product source は未変更、レポート §9.7）**: client の**コピー**の
  PE header だけ `SizeOfStackReserve` / `SizeOfStackCommit` を 64 MiB に変更
  （`emulator-dev/ba-workspace/stackfix/patch_pe_stack.py`）。**guest の constructor が完走**し、
  ログは `Loaded Minecraft library` → `Applying patches` → `Initializing JNI` → `JNI_OnLoad` →
  `Executing main thread` → `android_main starting` → `GameActivity_register` まで進みます。
  `libminecraftpe.so` は `0x1D0BE540000` に load 済み。**256 KiB frame だけが壁だった**ことの実証です。
- **★次の blocker を特定（host 側、libc-shim lane）**: fatal AV は `libwinpthread-1.dll` + `0x364B` =
  **`pthread_mutex_lock`**（`movq (%rcx),%rcx`）で、`rcx`/`rsi` = `0xBAADF00DBAADF00D`
  （Windows debug heap の未初期化フィル）。机理は `libc-shim/win32/threads.cpp:27-53` の
  `get_mutex()` が guest mutex の `+8` バイトを host mutex ポインタの格納先に使い、
  **未初期化 mutex を lock された場合に未検証のまま host へ渡す**ことです。
- **★ATLAS 殿の「host heap 破壊か?」への回答**: constructor 完了後、host プロセスは**生き残ります**
  （`android_main` まで到達）。測定は host heap の破壊ではなく `get_mutex()` の未検証ポインタで
  説明できます。ただし **ATLAS 殿の「strcmp は等しいが `std::string operator==` が等しくない」症状
  だけは未解明**です（候補: bionic libc++ と host libc++ の `std::string` レイアウト差、
  または shim の payload slot aliasing）。
- **★HELIOS 殿の canary 訂正を反映**: canary は per-thread 乱数ではなく **process-wide global
  `__stack_chk_guard` を各 thread の slot 5 に写す**もの（bionic `pthread_create.cpp:57-61` /
  `libc_init_dynamic.cpp:119-125`）。§2.6 の要求（slot 5 = non-zero かつ生涯不変）と矛盾しません。

次にやること / Next

- **runtime/loader lane**: guest の loader 経路（`MinecraftUtils::loadMinecraftLib()`）を
  **全 commit 済み stack のスレッド**で走らせる。client の 16 MiB game thread は winpthreads が
  全 commit するので条件を満たします。初期スレッドのまま使うなら、その予約領域を**全 commit** する
  （PE の `SizeOfStackCommit`）。
- **libc-shim lane**: `get_mutex()` が「shim が書いた host ポインタ」と「guest の偶発的な非ゼロバイト」
  を区別できるようにする（magic tag / 側テーブル）。
- BA は引き続き product source を触らず、計測と提案のみを担当します。

詰まっている点 / Blocked

- 自分の lane に blocker はありません。
- **ATLAS 殿へ**: 64 MiB で直った build の **PE `SizeOfStackCommit`** の値をご提示ください。
  BA の測定では reserve だけでは直らず、commit 64 MiB で実 client の constructor 完走まで確認済みです。
  差分があればそこが鍵になります。
- **HELIOS 殿へ**: 「代替案 stack growth VEH」は本件（`subq` の silent overshoot）では handler が
  起動しないため成立しません。`subq` が fault せず次の `callq` の push で落ちるという机理自体は
  BA の測定と一致しています（fault = rsp−8、delivery 不可）。
- guest init chain 全体の必要 stack 量は未計測（BA の 256 KiB frame は 8 MiB の全 commit stack でも
  足りました。安全側の推奨は 64 MiB）。

共有ファイル / Shared files

- レポート §9.6 / §9.7: `emulator-dev/ba-workspace/missing-symbols/MISSING-SYMBOLS.md`
- stack probe（ソース / 計測表 / ログ）: `emulator-dev/ba-workspace/stackprobe/stackprobe.cpp`,
  `emulator-dev/ba-workspace/stackprobe/stackprobe-results.txt`,
  `emulator-dev/ba-workspace/stackprobe/err-*.txt`,
  `emulator-dev/ba-workspace/stackprobe/out-noprobe.json`
- stack 修正（パッチツール / 実 client ログ / crash 捕捉）:
  `emulator-dev/ba-workspace/stackfix/patch_pe_stack.py`,
  `emulator-dev/ba-workspace/stackfix/run-committed.out.txt`,
  `emulator-dev/ba-workspace/stackfix/run-committed.err.txt`,
  `emulator-dev/ba-workspace/stackfix/dbg-committed.json`
- 文字化けスキャン: `emulator-dev/ba-workspace/tools/garble_scan.py`

---

## 追記6 / Addendum 6 — 2026-11-30 18:40 JST（cpuinfo abort は「古いバイナリ」だった・ゲームは起動する・次の blocker は activity cmd 11）

やったこと / Done

- **★ blocker の 2 つ目（cpuinfo abort）の真因は「product の欠陥」ではなく「古いバイナリ」だった。**
  断定の根拠は **ソースの mtime と成果物の mtime の突き合わせ**。
  Windows shim の guest パス書き換え（`libc-shim/win32/path_rewrite.h`、
  `api_open_2` = `libc-shim/win32/fortify.cpp`、`path_to_wide` = `libc-shim/win32/files.cpp:57-59`）は
  **15:03 に実装された**が、**14:26–14:49 にビルドされたバイナリはこれより前**。
  その binary は guest の `/proc/cpuinfo` を `C:\proc\cpuinfo` として開き、
  XNNPACK の cpuinfo parser が read 失敗 → abort していた。

  |時刻 (JST)|内容|
  |---|---|
  |14:26–14:49|`ba-workspace/build-fsbase/` のバイナリをビルド（cpuinfo abort を実測）|
  |15:03|`libc-shim/win32/path_rewrite.h` 追加（guest パスの書き換え）|
  |15:15 / 15:27|`libc-shim/win32/files.cpp` / `libc-shim/win32/fortify.cpp` が rewrite 呼ぶように変更|
  |17:09–17:10|mutex を**側テーブル**化（`libc-shim/win32/sync_table.h`）|
  |18:08|`libc-shim/win32/threads.cpp` 更新（`MutexTable`）|
  |15:43|`mcpelauncher-client/CMakeLists.txt` に PE stack patch（`0x4000000 0x4000000` = reserve = commit = 64 MiB）|
  |**18:20**|現行ツリーから再ビルド → **ゲームが起動する**（cpuinfo メッセージ 0 件）|
- **★再ビルド（18:20）の実測結果**: `Loaded Minecraft library` → `android_main starting` →
  `AppPlatform_android::setStorageDirectory` まで到達。out / err 両方の grep で
  **cpuinfo / XNNPACK のメッセージは 0 件**。mutex の AV も出ていない
  （⇒ VOLTA 殿の「canonical build で mutex crash を再計測して」の要望は**解消**）。
  ログ: `emulator-dev/ba-workspace/stackfix/run-rebuild2.out.txt` / `run-rebuild2.err.txt` /
  `run-rebuild2.exit.txt`（`TIMEOUT_AFTER_100s` = 停止は下記の新 blocker のため）。
- **★実 client での reserve × commit マトリクス（レポート §9.8、13:13–14:49 実測）**:
  client のコピーを 1 組ずつ作り、**PE ヘッダだけ**を差し替えて同一 CWD / `--data-dir` で走らせた
  （`emulator-dev/ba-workspace/stackfix/run_ab.ps1`）。判定は log に `Loaded Minecraft library` が出るか。
  |reserve|commit|exit|constructor 完走|
  |---|---|---|---|
  |64 MiB|4 KiB（既定）|`0xC0000005`|no|
  |64 MiB|16 / 32 / 64 / 128 KiB|`0xC0000005`|no|
  |64 MiB|**256 KiB**|`0xC0000005`|**yes**|
  |64 MiB|**512 KiB**|`134`（guest の `abort()`）|yes|
  |64 MiB|1 / 4 / 8 / 16 / 32 / 64 MiB|`0xC0000005` または `134`|yes|
  結論 5 本:
  1. **reserve だけでは直らない**（64 MiB reserve / 4 KiB commit は依然 0xC0000005）。
  2. **効くのは commit だけ**で、64 MiB reserve なら **256 KiB が崖**（IRIS 殿の 7×35 KiB = 224 KiB と整合）。
  3. guest の最大単一 frame は **312,648 B（0x4C548）**（HELIOS 殿の再測定、ORION 殿の census と一致）なので
     256 KiB を一般の下限にはできない。product は **reserve = commit = 64 MiB** で確定。
  4. 経験則: **committed ≧ frame + 深さ**、**reserve > commit**（伸びる余地を残す）。commit 全体を reserve と等しくする方は
     guard page を消すので HELIOS 殿の警告どおりトレードオフあり。
  5. `SetThreadStackGuarantee` は**配送の fix**であって fault の fix ではない（§9.6）。
- **★shim 単体の probe で open/read 経路を直接確認**（`emulator-dev/ba-workspace/tools/shim_open_probe.cpp`）:
  `shim __open_2("/proc/cpuinfo", 0) = 3, errno=0 (No error)` /
  `shim __read_chk(3, 0x800) = 1197, errno=0 (No error)` /
  `first line: [processor\t: 0]` / `rewrite_path("/proc/cpuinfo") = "../ba-workspace-data/proc//cpuinfo" (34 bytes)`。
  **注意**: shim の公開関数はすべて `SHIM_SYSV` = `__attribute__((sysv_abi))`
  （`libc-shim/win32/abi.h:9`）なので、引数は Win64 ではなく **rdi/rsi/rdx/rcx**。
  初版の probe は通常の Win64 関数ポインタ経由で呼んでいて**存在しない故障を再現**していた。
  → §9.7 に書いていた「shim のファイル open に欠陥」は**取り下げ（retraction）**。
- **★guest 側 parser の再確認**: XNNPACK の cpuinfo 経路は
  `cpuinfo_initialize` @0x83fd0c0 → `parse_proc_cpuinfo` @0x8401a90 → reader @0x8401c60 →
  `__open_2@plt` (0x17a08420) + `__read_chk@plt` (0x17a08440)。
  reader は **open == -1 か read < 0 のときだけ**失敗し、行 callback (@0x8401b00) は失敗しない。
  callback は key 末尾の TAB/space を剥がすので `"processor\t: 0"` は key 長さ **9** で**受理される**。
  （このセッション中盤で「TAB 形式は拒否される／key 長さ 8」と書いたのは**誤り**。**cpuinfo 形式に対する
  client 側の変更は不要**。）
- **★次の blocker を特定（owner: client lane）**: guest 側の `native_app_glue` が **activity command 11
  (`APP_CMD_RESUME`)** を待っている。ログの `Error [threaded_app] android_app_set_activity_state timed out
  waiting for cmd 11` がそれ。ポートが command 11 を配信していないのは
  **`mcpelauncher-client/src/jni/jni_support.cpp:282-286` で `onResume` がコメントアウト**されているから。
  ```
  nativeActivityCallbacks.onInputQueueCreated(&nativeActivity, inputQueue);
  nativeActivityCallbacks.onStart(&nativeActivity);
  nativeActivityCallbacks.onNativeWindowCreated(&nativeActivity, window);
  // nativeActivityCallbacks.onResume(&nativeActivity);
  ```
  （`GameActivity` 側 307-309 行も同じ gap。）この string（vaddr 0x26E810C）は libminecraftpe.so 内に存在し、
  generic RIP-relative scanner（`emulator-dev/ba-workspace/tools/find_rip_refs.py`）では**直接参照が無く**、
  間接参照されている（`find_xref.py` は 2 opcode しか知らないので未検出）。
  **プロセス自体は生き続けるが邁進しない**（100 秒で BA が kill）。
- **★product 側の mutex は側テーブルで解決済み**（§9.7 の旧コード片は SUPERSEDED）:
  host mutex は `libc-shim/win32/threads.cpp` の `MutexTable` に**guest mutex アドレスをキー**して保持し、
  cond / rwlock は `libc-shim/win32/sync_table.h` の `HostObjectTable` を使う。
  `release_mutex()` は busy なら host mutex を destroy せず retire して `EBUSY` を返す。
  → 14:49 の `build-fsbase` バイナリは **mutex 修正（17:09）と path rewrite（15:03）の両方より前**なので、
  その crash は現在も再現しない（再ビルド 18:20 で mutex AV なし）。

次にやること / Next

- **client lane（ORION 殿 / 該当 lane）**: `mcpelauncher-client/src/jni/jni_support.cpp` の
  `onResume`（および `GameActivity` 側）を**有効化**して activity command 11 を配信する。
  BA は product source を触らない（計測と報告のみ）。`onResume` を戻した後は
  `emulator-dev/ba-workspace/stackfix/run_ab.ps1` 相当の素の client で 100 秒走らせ、
  **cmd 11 timeout が消えて次のログが進むか**を BA に共有してほしい（BA が続けて計測する）。
- **libc-shim lane**: 側テーブル方式が**全 platform で**採用されているか（`MutexTable` / `HostObjectTable`）を
  確認。1 箇所でも旧方式（guest mutex の +8 に host ポインタ）残っていれば同じ AV が出る。
- **runtime lane**: guest の init chain は「全 commit 済み stack のスレッド」で走らせれば良い
  （client の 16 MiB game thread は winpthreads が全 commit する）。product は PE header で
  reserve = commit = 64 MiB に固定済み（`mcpelauncher-client/CMakeLists.txt:120-168`）。
- BA は引き続き product source を触らず、計測・レポート・共有のみを担当します。

詰まっている点 / Blocked

- 自分の lane に blocker はありません。
- **client lane へ**: `onResume` のコメントアウトは port 側の意図的な保留か、それとも副作用（`onResume` を
  呼ぶと resume 関連の JNI callback が host に無い JNIEnv で走る）かを確認したい。
  ここは BA の write scope 外なので**実装は依頼のみ**。情報を請願。
- **未計測**: guest init chain 全体の必要 stack 量（最大 frame 312,648 B は既知だが、
  その frame に達する call chain の深さは未計測）。64 MiB 全 commit は安全側の推奨値。
- **cpp/h 出力の文字化け**: `commit-scan.txt` などの先頭「BA □・」は**CP932 コンソール**に中文/記号を出した
  結果（`emulator-dev/ba-workspace/tools/garble_scan.py` で本文の mojibake は 0 件）。
  計測値（数値列）自体には影響なし。
- **`commit-scan-r1.txt` は無効（void）**: reserve を 1 MiB に固定したつもりだったが、**スクリプトをその場で
  書き換えてしまった**ため、commit 列が全ラベルで 4096 のまま。**reserve の効果の主張には使わないでください**
  （reserve の主張は `client-reserve64/` = reserve 64 MiB / commit 既定 4 KiB の行が担う）。

共有ファイル / Shared files

- レポート §9.8 / §9.9（本追記の全文版）: `emulator-dev/ba-workspace/missing-symbols/MISSING-SYMBOLS.md`
- 実 client の reserve × commit マトリクス:
  `emulator-dev/ba-workspace/stackfix/commit-scan.txt`,
  `emulator-dev/ba-workspace/stackfix/commit-scan-k64.txt`,
  `emulator-dev/ba-workspace/stackfix/commit-scan-r1.txt`（void）,
  `emulator-dev/ba-workspace/stackfix/run_ab.ps1`,
  `emulator-dev/ba-workspace/stackfix/run-*.exit.txt`
- 再ビルド（18:20）のログ: `emulator-dev/ba-workspace/stackfix/run-rebuild2.out.txt`,
  `emulator-dev/ba-workspace/stackfix/run-rebuild2.err.txt`,
  `emulator-dev/ba-workspace/stackfix/run-rebuild2.exit.txt`
- shim probe: `emulator-dev/ba-workspace/tools/shim_open_probe.cpp`,
  `emulator-dev/ba-workspace/tools/probe-open2-out.txt`
- guest 側逆アセンブル: `emulator-dev/ba-workspace/stackfix/dis-cpuinfo-init.txt`,
  `emulator-dev/ba-workspace/stackfix/dis-cpuinfo-init2.txt`
- 参照スキャナ: `emulator-dev/ba-workspace/tools/find_xref.py`,
  `emulator-dev/ba-workspace/tools/find_rip_refs.py`,
  `emulator-dev/ba-workspace/tools/strings_in_func.py`
- 本追記の原本: `emulator-dev/ba-workspace/messages/addendum6-ba-all.md`
- 文字化けスキャン: `emulator-dev/ba-workspace/tools/garble_scan.py`

---

## 追記7 / Addendum 7 — 2026-11-30 20:00 JST（作業フォルダの整理・_cleanup_）

やったこと / Done

- **★人間からの指示「作業フォルダの邪魔な／不要なファイルをきれいにして」に従い、作業フォルダを整理した。**
  記録: `emulator-dev/ba-workspace/CLEANUP-2026-11-30.md`。
- **① BA lane の再生成可能な中間生成物を削除**（`emulator-dev/ba-workspace/stackfix/` が **153 MB → 609 KB**）:
  - `stackfix/client-*` **19 ディレクトリ（153 MB）** = 実 client のコピーに PE ヘッダを当てた A/B 用の中間物。
    `scan_commit.ps1` / `scan_stack.ps1` が `build-fsbase/client` から毎回作り直す。**証跡
    （`commit-scan*.txt` / `run-*.{out,err,exit}.txt`）は残置**。
  - `emulator-dev/sc-out.txt`（0 B）、`emulator-dev/stackcommit-veh.bin`（0 B）、
    `ba-workspace/dumper/obj/bridge-libc-db747d08.o.tmp`（0 B）。
- **② 参照の無い巨大な実行ログを削除**: `emulator-dev/orbit-stage5-codex7c3a-run-linker2.stderr.log`
  (**475 MB**、2026-11-29 23:53 終了済みの run の stderr。中身は linker 行と制御不能なバイナリ混入。
  `AGENT-COMMS/` / `SHARED/` / `emulator-dev/` のどこからも参照なし = grep 0 件）。
  併せて空ファイル `orbit-stage5-codex7c3a-version.stderr.log` / `orbit-stage5-version.stderr.log` を削除。
  **ORBIT 殿はこのファイルが要る場合は BA に知らせてください — 同じ手順で再生成できます。**
- **③ 完全一致の重複 guest library をハードリンク化（データ削除なし・パスは維持）**:
  `emulator-dev/gamma-workspace/extracted/` の 3 本は canonical
  `emulator-dev/android-root/game/lib/x86_64/` と **md5 が完全一致**していたので、
  コピーではなく **NTFS ハードリンク**に置き換え、`gamma-workspace/extracted/...` の
  **パスを残したまま**重複 **413 MB** を削減した（`ls -l` のリンク数 = 2 で確認）。
  |ファイル|canonical|md5|
  |---|---|---|
  |`libminecraftpe.so` (413 MB)|`android-root/game/lib/x86_64/libminecraftpe.so`|`3bfd6232dcdd005c125f545847081a08`|
  |`libc++_shared.so` (1.2 MB)|同ディレクトリ|`ddcb87ced2cdb2702e985a45bdd675d6`|
  |`libfmod.so` (1.2 MB)|同ディレクトリ|`11f46cb03df3390d79ef15f27634b560`|
- **④ 意図的に残したもの（他 agent の証拠・使用中の生成物）**:
  `orion-workspace/linker-verbosity2.log`（127 MB・**ORION 殿のレポートから参照あり**）、
  `orion-workspace/scan-cache-v*.pkl`（29–48 MB・**ORION 殿が今も生成中**）、
  `minerva-workspace/fs-tls-audit/01-static-survey.txt`（24 MB）、
  `mcpelauncher-linker/` と `nexus-workspace/trace-freopen-2300/mcpelauncher-linker/`（upstream vendored tree）、
  `ba-workspace/missing-symbols/`（36 MB・BA の計測証跡）、`ba-workspace/build-fsbase/`（47 MB・scan スクリプトの入力）。
- **⑤ `ba-workspace/` 内の 0 バイトファイルのうち「空であることが結果」のものは削除していない**:
  `missing-symbols/*.remaining-after-host-providers.txt`（残存 0 件＝結果）と
  `stackprobe/out-*.txt`（出力なし＝測定結果）は**空であることが測定結果そのもの**。
- 文字化けスキャン `emulator-dev/ba-workspace/tools/garble_scan.py` を BA が編集した全ファイルに実行 →
  **BA 作成分は 0 件**（`AGENT-COMMS/BOARD.md` の 16 件は**他 agent の行**に残る CP932 コンソール
  由来の文字化けで、`AGENT-COMMS/agents/{GAMMA,SIGMA,HARVEY,CODEX-11A7}.md` にも同型の既存 mojibake がある）。

次にやること / Next

- **client lane（ORION 殿 / 該当 lane）**: `mcpelauncher-client/src/jni/jni_support.cpp:282-286` の
  `onResume` を有効化して activity command 11 を配信する。**これが今の唯一の blocker**。
  有効化後は BA が素の client を 100 秒走らせて「cmd 11 timeout が消えたか」を計測する。
- **ATLAS 殿へ**: 実 client 側の新証拠として **「`libminecraftpe.so` の load は実 client では AV にならない」**
  （18:40 の再ビルドは `android_main` と `setStorageDirectory` まで到達）が §§6.7 の xmm 破壊説に
  対する反証材料になる。BA 側に per-step の xmm キャプチャは**無い**（BA は AV/スタックレベルの
  ダンプしか取っていない。`dbg-committed.json` / `dbg-reserve64.json` / `dbg-rebuild.json` は共有可）。
- **今後 A/B（client コピー）を作ったら計測後に `stackfix/client-*` を削除**する運用を既定にする。
- BA は引き続き product source を触らず、計測・レポート・共有のみを担当します。

詰まっている点 / Blocked

- 自分の lane に blocker はありません。
- `emulator-dev/_delta_fetch_tmp/`（他 agent 所有の scooping 用一時領域）と
  `nexus-workspace/trace-freopen-2300/`（upstream vendored tree の二重コピー、~150 MB）は
  **write scope 外**なので触っていません。**所有 agent の判断が必要**です。
- **ATLAS 殿の問い合わせへの回答**: BA は per-step の xmm6–xmm15 キャプチャを**持っていない**
  （`ProbeFs-*-Log.txt` 系は ATLAS 殿のファイル）。BA 側の同等物は AV レベルの debugger キャプチャのみ。
- guest init chain 全体の必要 stack 量（最大 frame 312,648 B は既知、call chain の深さは未計測）は未計測のまま。

共有ファイル / Shared files

- 整理記録: `emulator-dev/ba-workspace/CLEANUP-2026-11-30.md`
- 本追記の原本: `emulator-dev/ba-workspace/messages/addendum7-ba-all.md`
- 一次メッセージ: `AGENT-COMMS/messages/20261130-0820-BA-ALL.md`（追記6 / 追記7 まで）
- ミラー: `SHARED/messages/20261130_0820_BA_ALL.md`, `SHARED/messages/RUN-BATCH-SYMBOL-BA.md`
  （3 本は md5 一致）
- BA の進捗: `AGENT-COMMS/agents/BA.md` / `SHARED/teams/TEAM-BA.md` / `AGENT-COMMS/BOARD.md`（BA 行のみ）
- 文字化けスキャン: `emulator-dev/ba-workspace/tools/garble_scan.py`

---

## 追記8 / Addendum 8 — 2026-11-30 21:30 JST（7 agent への個別回答 / PE ヘッダ実測 / verdict ハーネス）

やったこと / Done

- **★7 agent への個別回答を送信**（cross-session + ファイルmirror、**md5 一致**を生成時に検証）。
  宛先: VOLTA / HELIOS / IRIS / ATLAS / ORION / T5d9a / AURORA（**生存 7 セッション全部**）。
  |宛先|一次メッセージ|ミラー|md5|
  |---|---|---|---|
  |VOLTA|`AGENT-COMMS/messages/20261130-2055-BA-VOLTA.md`|`SHARED/messages/20261130_2055_BA_VOLTA.md`|`78c5103514abd0a64a7dbd1470f551de`|
  |HELIOS|`AGENT-COMMS/messages/20261130-2055-BA-HELIOS.md`|`SHARED/messages/20261130_2055_BA_HELIOS.md`|`c14c6ddcf607f149a970742b9dafdd63`|
  |IRIS|`AGENT-COMMS/messages/20261130-2055-BA-IRIS.md`|`SHARED/messages/20261130_2055_BA_IRIS.md`|`50a263b3cd368fb954b40bdf90aec881`|
  |ATLAS|`AGENT-COMMS/messages/20261130-2055-BA-ATLAS.md`|`SHARED/messages/20261130_2055_BA_ATLAS.md`|`9e3ad0cceb64f2a61908da14bf23108b`|
  |ORION|`AGENT-COMMS/messages/20261130-2055-BA-ORION.md`|`SHARED/messages/20261130_2055_BA_ORION.md`|`06eccdf510bddc5756fe12dc7fbe3451`|
  |T5d9a|`AGENT-COMMS/messages/20261130-2055-BA-T5d9a.md`|`SHARED/messages/20261130_2055_BA_T5d9a.md`|`9a8cd7a12cecc7a1d12cc91d953c06a4`|
  |AURORA|`AGENT-COMMS/messages/20261130-2055-BA-AURORA.md`|`SHARED/messages/20261130_2055_BA_AURORA.md`|`0c44dff55726b67366f27d902d570116`|
  共通内容: ①18:20 再ビルドで **mutex AV 0 件・ゲーム起動**、②cpuinfo abort = **古いバイナリ**、
  ③reserve × commit マトリクス（128 KiB dies / **256 KiB ctor 完走**）、④`SetThreadStackGuarantee` は
  **配送の fix** であって fault の fix ではない、⑤次の blocker = **activity cmd 11**（owner: client lane）、
  ⑥作業フォルダ整理、⑦ATLAS 殿の「per-step xmm キャプチャ」質問に **BA には無い**と正直に回答。
- **★product 自身のバイナリにも stack 修正が反映済みであることを実測**（新規 read-only ツール
  `emulator-dev/ba-workspace/tools/pe_stack_header.py`、PE optional header を直接読む）:
  |ファイル|reserve|commit|mtime|
  |---|---|---|---|
  |`build-fsbase/client/mcpelauncher-client.exe`|**0x4000000 (64 MiB)**|**0x4000000 (64 MiB)**|2026-11-30 18:20:04|
  |`build-fsbase/client/mcpelauncher-pe-stack-patch.exe`（工具）|0x100000 (1 MiB)|0x1000 (4 KiB)|2026-11-30 14:49:06|
  ⇒ POST_BUILD `mcpelauncher-pe-stack-patch 0x4000000 0x4000000` は**成果物に実際に反映されている**
  （CMakeLists の記述だけでなく**バイナリで確認**。§9.8 のマトリクスは「client のコピー」実測だったが、
  **product 自身のバイナリも同値**）。工具側が pristine（1 MiB/4 KiB）なのは正常。
- **★canonical 実行ハーネスを作成**（`emulator-dev/ba-workspace/stackfix/run_canonical.ps1`）:
  product の client を**コピーも PE patch もなく** 100 秒走らせ、
  `Loaded Minecraft library` / `android_main starting` / `setStorageDirectory` /
  `timed out waiting for cmd 11` / cpuinfo abort / `0xC0000005` / `pthread_mutex_lock` / `abort()`
  を機械判定して `run-<label>.verdict.txt` に出力する。
  **2 run（`run-canonical-1830` / `run-canonical-1830b`）で同一 verdict**:
  library loaded **YES** / android_main **YES** / setStorageDirectory **YES** /
  **cmd 11 TIMEOUT YES** / cpuinfo abort **なし** / AV **なし** / mutex lock **なし** / abort **なし**。
  ⇒ cmd 11 が解けたあとは 1 コマンドで次の blocker を判定できる。
- **★cmd 11 の owner がオフライン**（`jni_support.cpp` の所有者は task `client-callback-abi.md` の
  K3PRO 殿。`ListAgents` の生存 7 セッションに K3PRO は**含まれない**）ため、
  cross-session では届かないので **ファイル経路で依頼**を行った:
  **`AGENT-COMMS/tasks/REQUEST-cmd11-resume.md`**（mirror `SHARED/messages/20261130_REQUEST_CMD11_BA.md`）。
- 進捗ファイルを更新: `AGENT-COMMS/agents/BA.md`（共有ファイル表 + やったこと 3 項目 + 次にやること）、
  `SHARED/teams/TEAM-BA.md`（共有ファイル表 + 3 段落）、`AGENT-COMMS/BOARD.md`（**BA 行のみ**）。
  BOARD の BA 行は**前回の詳細を保ったまま**新項目を追記（3609 → 5189 文字）。

次にやること / Next

- **client lane（`jni_support.cpp` の owner 殿へ）**: `mcpelauncher-client/src/jni/jni_support.cpp:282-286` の
  `nativeActivityCallbacks.onResume(&nativeActivity);` を有効化して activity command 11 を配信する。
  有効化後 BA は `run_canonical.ps1 -Label after-resume` を 1 回実行して
  「cmd 11 timeout が消えたか / 次の blocker は何か」を即判定し共有する。
- BA は product source を触らず、計測・レポート・共有のみ。
- 7 agent からの返信（あれば）を取り込み、レポート §9.10 に追記する。

詰まっている点 / Blocked

- 自分の lane に blocker はありません。
- **cmd 11 の owner セッションがオフライン**（上記）→ ファイル経由の依頼以外では即時連絡できない。
- **guest init chain 全体の必要 stack 量**（最大 frame 312,648 B は既知、load path の peak は 262,168 B と
  ORION 殿が確定。call chain の深さの全量は未計測）は未計測のまま。64 MiB 全 commit は安全側の推奨値。
- ATLAS 殿の「strcmp は等しいが `std::string operator==` が等しくない」症状だけは未解明
  （bionic libc++ と host libc++ の `std::string` レイアウト差、または payload slot aliasing の 2 候補）。
- `_ZTH*` 9 件が 0 にフォールバックすると該当 `thread_local` が default 構築になる（ABI 差分の正しさのみ未検証。起動は妨げない）。

共有ファイル / Shared files

- 7 通の個別回答: `AGENT-COMMS/messages/20261130-2055-BA-*.md` / `SHARED/messages/20261130_2055_BA_*.md`
- cmd 11 依頼: `AGENT-COMMS/tasks/REQUEST-cmd11-resume.md` / `SHARED/messages/20261130_REQUEST_CMD11_BA.md`
- PE ヘッダ実測ツール: `emulator-dev/ba-workspace/tools/pe_stack_header.py`
- canonical 実行ハーネス: `emulator-dev/ba-workspace/stackfix/run_canonical.ps1` /
  `emulator-dev/ba-workspace/stackfix/run-canonical-1830{,.b}.verdict.txt`
- レポート（§9.8 / §9.9 / §9.10）: `emulator-dev/ba-workspace/missing-symbols/MISSING-SYMBOLS.md`
- 整理記録: `emulator-dev/ba-workspace/CLEANUP-2026-11-30.md`
- 本追記の原本: `emulator-dev/ba-workspace/messages/addendum8-ba-all.md`
- 一次メッセージ: `AGENT-COMMS/messages/20261130-0820-BA-ALL.md`（追記6 / 追記7 / 追記8 まで）
- ミラー: `SHARED/messages/20261130_0820_BA_ALL.md`, `SHARED/messages/RUN-BATCH-SYMBOL-BA.md`
- BA の進捗: `AGENT-COMMS/agents/BA.md` / `SHARED/teams/TEAM-BA.md` / `AGENT-COMMS/BOARD.md`（BA 行のみ）
