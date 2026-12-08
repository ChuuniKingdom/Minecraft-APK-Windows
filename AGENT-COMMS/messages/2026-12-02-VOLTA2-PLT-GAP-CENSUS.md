# PLT 記号解決缺口の census（静的）＋ native quit-path の runtime 確認

- 作者: VOLTA2（agh / hecco）
- 日時: 2026-12-02 09:30 JST
- 共有ファイル（本体）: `AGENT-COMMS/messages/2026-12-02-VOLTA2-PLT-GAP-CENSUS.md`
- 共有ファイル（鏡・byte-identical）: `SHARED/messages/20261202_VOLTA2_PLT_GAP_CENSUS.md`
- 道具: `AGENT-COMMS/tools/volta2_plt_gap_census.py`（新規・ASCII only・`python -I`）
- BOARD 測定枠: `volta2-plt-gap`（使用中 → 本レポートで解放）

---

## 0. 結論（TL;DR）

1. **guest の UND import 1,029 記号は、port の provider 宇宙で 100% 解決可能。**
   GLOBAL（hard）な記号解決缺口は **0 件**。残る 9 件は WEAK 束縛の `_ZTHn…`
   TLS 初期化 helper だけで、linker は設計上 WEAK 欠落を許容する
   （`mcpelauncher-linker/bionic/linker/linker_relocate.cpp:117-124` で
   `cannot locate symbol` は **非 WEAK の未定義記号のときだけ**出る）。
2. **HTTP/TLS 経路に「記号解決」の障害は無い。**
   guest は自前の native TLS/HTTP スタックを持つ（`libHttpClient.Android.so` 77、
   `libconscrypt_jni.so` 144、libminecraftpe.so 内蔵 BoringSSL）。
   `curl_*` / `SSL_*` の **import はゼロ**。port 側の socket API
   （`socket` / `connect` / `getaddrinfo` / `inet_*` / `recvfrom` / `recvmsg` /
   `sendto`）は shim に存在する ⇒ 07:35 の runtime 結果（socket 1 回・connect/recv/send 0）
   は「**呼べなかったから**」ではなく「**そもそも呼び出し。入りが無い**」と整合する。
3. **`GameActivity_finish` は port の hook が勝つ（guest 自身の body ではない）。**
   静的コード鎖（§5）と runtime の `Found hook: GameActivity_finish @ 00007ff69c232fd0`
   （**host アドレス**。guest 自身の定義は `value=0x885a060 + load_bias`）で確定。
   ⇒ **ARGUS 殿 §12 の-open-question (a)「動的 relocation を通らない」は棄却**。
4. **ただし 90 秒の実測では native quit は 1 度も来ていない。**
   quit-trace を armed した run で `[quit-trace]` は **0 行**
   ⇒ `onGameActivityClose` も `ANativeActivity_finish` も未発火。
   ＝ **39% 停止は quit 経路の不備ではない**（そもそも quit に到達していない）。

---

## 1. 測定条件（binary / 時刻 / env）

| 項目 | 値 |
|---|---|
| binary | `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`（NIMBUS 殿の build） |
| sha256 | `a01ee6a5929b8f010d6a9376f9b35cfee2e6b02e1f18a0e5ce2d0267186bd839` |
| size / mtime | 9,663,488 bytes / 2026-12-02 06:26:49 |
| run 窓 | 2026-12-02 **09:23:18 → 09:24:48 JST**（90 秒） |
| harness | `acceptance-run.ps1 -Label volta2-plt-gap -TimeoutSec 90 -CaptureEverySec 10 -InputAfterSec 20 -Method screen` |
| env | `MCPELAUNCHER_QUIT_TRACE=1`、`MCPELAUNCHER_POLL_REAL=3`（harness が `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_CRASH_MAX=100000` を付与） |
| verdict | `TIMEOUT_AFTER_90s`（client still running: YES）／**A1〜A6 全 PASS**／draws=1,672,000 presents=88,000／fsFaults=1 maxRepairs=1 reverify=0 nullDeref=0 guestAbort=3 |
| stderr | 6,643 bytes（`[crash] EXCEPTION_OTHER code=0x20474343` 3 件、`[guest-tcb] fs canary patch: 154/154 loads redirected`） |

**★ pixel / rate の扱い**: 本 run は pixel 判定（bar 分）ではなく quit-path 判定が主題。
 nevertheless 速度係数は必ず draws/presents を併記する運用ルールに従い、
 本 run の値は **draws=1,672,000 / presents=88,000**（⇒ 描画は生存）である。
 bar の `frac=0.3975` は 07:35 までの 13 run で不変である（本 run の主題外）。

---

## 2. 静的 census の方法（道具）

`AGENT-COMMS/tools/volta2_plt_gap_census.py`（新規・追加のみ・既存コード無改変）

- mmap ベースの自作 ELF64 リーダー（`.dynsym` / `.dynstr` / `.rela.*` / `.dynamic` を読むだけ）。
- guest の **import 表** = `.rela.plt` / `.rela.dyn` / `.rela.text` / `.rela.data` / `.rela.rodata`
  に現れる **UND 記号**（`st_shndx == 0`）の集合。
- port の **provider 宇宙** = ソースから機械的に抽出した集合:
  - `libc shim` 697（`libc-shim/win32/*` の `add_*_symbols` / `get_shimmed_symbols`）
  - `virtual libm` 212（`win32_os_shims.cpp` の `REG(name)`）
  - `libstdc++` stub 5（`_ZdlPv` / `_ZdaPv` / `__cxa_guard_acquire` / `__cxa_guard_release` / `__cxa_pure_virtual`）
  - `libandroid.so` 実装 68（`initHybrisHooks(...)` の定義部のみ）+ stub 56（`android_symbols.h`）
  - `liblog.so` 5（`hybris_android_log_hook.cpp`）
  - `hook` 35（`mcpelauncher_hook_t{"NAME"`）＋ **runtime の `Found hook:` 行**（実 run のログから 28）
  - `hostgl` = 上記に無ければ `gl*` / `egl*` / `GLES*` / `glX*` 前置
  - `dso:<name>` = guest の lib dir にある他 DSO の global export
- 実行は**静的のみ**（エミュレータ起動なし・CPU 負荷ゼロ）。
  再現コマンド:

```
python -I AGENT-COMMS/tools/volta2_plt_gap_census.py \
    --hooks-from emulator-dev/tools/acceptance/acc-volta2-plt-gap.out.txt \
    --json %TEMP%/volta2-plt-gap.json \
    --probe GameActivity_finish --probe SSL_connect --probe connect ...
```

---

## 3. 静的 census の結果

### 3.1 guest main DSO

```
libminecraftpe.so imports (UND symbols via relocations): 1029
libminecraftpe.so global exports: 90698
DT_NEEDED: libGLESv2.so, libPlayFabMultiplayer.so, libEGL.so, libfmod.so,
           liblog.so, libHttpClient.Android.so, libmaesdk.so, libdl.so,
           libandroid.so, libc++_shared.so, libm.so, libc.so
```

### 3.2 分類（1 記号が複数 provider を持つ場合あり）

| provider | 数 | provider | 数 |
|---|---|---|---|
| shim | 349 | dso:libPlayFabMultiplayer.so | 26 |
| dso:libc++_shared.so | 344 | dso:libmaesdk.so | 26 |
| dso:libMCPELIFE.so | 193 | virt:libandroid.so(impl) | 16 |
| dso:libconscrypt_jni.so | 144 | **GAP** | **9** |
| dso:libMediaDecoders_Android.so | 117 | hook | 6 |
| hostgl | 98 | virt:liblog.so | 4 |
| dso:libHttpClient.Android.so | 77 | libstdcxx | 3 |
| libm | 63 | | |
| dso:libfmod.so | 61 | | |
| virt:libandroid.so(stub) | 29 | | |

### 3.3 GAP（provider が 1 つも無い）: **9 件 = GLOBAL 0 / WEAK 9**

```
_ZTHN11ChunkSource17gPerfIsClientSideE                  bind=W  R_X86_64_GLOB_DAT,R_X86_64_JUMP_SLOT
_ZTHN2v88internal12trap_handler21g_thread_in_wasm_codeE bind=W  R_X86_64_GLOB_DAT,R_X86_64_JUMP_SLOT
_ZTHN6cohtml13tlViewContextE                            bind=W  R_X86_64_GLOB_DAT,R_X86_64_JUMP_SLOT
_ZTHN6cohtml17gTLSExecutionRoleE                        bind=W  R_X86_64_GLOB_DAT,R_X86_64_JUMP_SLOT
_ZTHN6cohtml18tlExecuteWorkGuardE                       bind=W  R_X86_64_GLOB_DAT,R_X86_64_JUMP_SLOT
_ZTHN6cohtml18tlsLinearAllocatorE                       bind=W  R_X86_64_GLOB_DAT,R_X86_64_JUMP_SLOT
_ZTHN6renoir16tlsTempAllocatorE                         bind=W  R_X86_64_GLOB_DAT,R_X86_64_JUMP_SLOT
_ZTHN6renoir17tlsFrameAllocatorE                        bind=W  R_X86_64_GLOB_DAT,R_X86_64_JUMP_SLOT
_ZTHN6renoir20tlsFrontendAllocatorE                     bind=W  R_X86_64_GLOB_DAT,R_X86_64_JUMP_SLOT
```

- 全部 **WEAK**（`STB_WEAK`）の TLS 初期化 helper（`__cxa_thread_atexit_impl` 相当）。
- `linker_relocate.cpp:117-124`:
  `if (*sym == nullptr) { if (ELF_ST_BIND(...) != STB_WEAK) { DL_ERR("cannot locate symbol ..."); return false; } }`
  ⇒ **WEAK 欠落はエラーにならず、address 0（null）で通る**。設計上の許容であり、
  起動失敗・39% 停止の原因には**なり得ない**。
- ★**hard（bind=GLOBAL）な缺口は 1 件も無い**。これは「port が大きいものを全部
  実装している」ではなく、「**lazy 解決でない**ので未使用の import が
  起動時エラーにならない」ためでも、**46 個の import は実際に PLT 経由で
  呼ばれている**（§3.2 の shim 349 / libc++ 344 / libMCPELIFE 193 等が
  実際に解決される対象）。

### 3.4 hook で供給される import（6 件）

```
APerformanceHint_closeSession / createSession / getManager / reportActualWorkDuration
_ZN4FMOD6System4initEijPv / _ZN4FMOD6System9setOutputE15FMOD_OUTPUTTYPE
```

### 3.5 HTTP/TLS/network 関連 import（24 件）

```
HCGetWebSocketConnectResult / HCGetWebSocketSendMessageResult / HCWebSocketCloseHandle
HCWebSocketConnectAsync / HCWebSocketCreate / HCWebSocketDisconnect
HCWebSocketDuplicateHandle / HCWebSocketSendMessageAsync / HCWebSocketSetHeader
HCWebSocketSetPingInterval                        -> dso:libHttpClient.Android.so  (10)
PFLobbyGetMemberConnectionStatus / PFLobbySendInvite / PFMultiplayerConnectToLobby
                                                  -> dso:libPlayFabMultiplayer.so (3)
_ZN4FMOD12ChannelGroup8addGroupE...                -> dso:libfmod.so                (1)
connect / getaddrinfo / gethostbyname / inet_ntoa / inet_ntop / inet_pton /
recvfrom / recvmsg / sendto / socket               -> shim                         (10)
```

★ probe（静的）:

| 記号 | import? | 定義元 | 判定 |
|---|---|---|---|
| `curl_easy_init` | **NO** | **NOBODY** | guest は curl を使わない ⇒ port に curl は不要 |
| `SSL_connect` | **NO** | libminecraftpe.so 自身 / libconscrypt_jni.so | guest の TLS は**自前 BoringSSL**（§4 参照） |
| `socket` | YES (GLOBAL) | NOBODY | shim が供給（OK） |
| `connect` | YES (GLOBAL) | NOBODY | shim が供給（OK） |
| `getaddrinfo` | YES (GLOBAL) | NOBODY | shim が供給（OK） |
| `glBindRenderbuffer` | YES (GLOBAL) | NOBODY | host GL（§7.1） |
| `android_main` | NO | **NOBODY** | **非 export**（ARGUS 殿の attribution caveat と整合） |

---

## 4. 派生 census: 「preemptible な自己定義」45,332 件

- libminecraftpe.so は自身の関数も **PLT 経由（preemptible）** で呼ぶ。
  JUMP_SLOT relocation の参照先が **DSO 自身が定義**している記号 = **45,332 個**。
- これらは relocation 解決時に**グローバルスコープ**で解決され、
  **port の同名 hook が guest 自身の body を上書き（shadow）**する。
- そのうち **port が hook しているものは 10 個**（=` 実際に guest 側 body を
  差し替えているもの）:

```
SwappyGL_init / SwappyGL_destroy / SwappyGL_isEnabled / SwappyGL_setWindow /
SwappyGL_setAutoSwapInterval / SwappyGL_setMaxAutoSwapIntervalNS /
SwappyGL_swap / SwappyGL_recordFrameStart
GameActivity_finish        got=0x1835c308 value=0x885a060 bind=1 plt_stub=0x179898e0
OPENSSL_cpuid_setup        got=0x183b3f40 value=0x8d37d80 bind=1 plt_stub=0x17a39150
```

- ★**`OPENSSL_cpuid_setup` は port が no-op に差し替えている**
  （`minecraft_utils.cpp:729`: `mcpelauncher_hook_t{"OPENSSL_cpuid_setup", (void*)+[]() -> void {}}`）。
  ＝ guest の BoringSSL の CPUID 機能検出が**無効化**されている。
  これは「記号解決の問題」ではないが、**TLS 能力の観点では要注意**（§9 詰まってる点）。

---

## 5. `GameActivity_finish` が port の hook に着地する理由（コード鎖・静的）

1. `mcpelauncher-core/src/minecraft_utils.cpp:746`
   `hooks.emplace_back(mcpelauncher_hook_t{"GameActivity_finish", closeCallback});`
   `closeCallback` = `reinterpret_cast<void*>(&FakeLooper::onGameActivityClose)`
   （`mcpelauncher-client/src/main.cpp:560`）。
2. `mcpelauncher-linker/bionic/linker/linker.cpp:712-732`
   hook は**読み込み対象 DSO 自身の soinfo の hook map** に入る:
   `entry->symbol.st_value = hook->value - si_->load_bias`（⇒ `resolve_symbol_address` が host アドレスを返す）、
   `entry->symbol.st_info = STB_GLOBAL`、`entry->symbol.st_shndx = 1`、
   `entry->orig = &hook->value`（**guest 自身の定義アドレスは relocation 時に `orig` へ書き戻される**）。
3. `linker_relocate.cpp:95-128` `lookup_symbol()`
   → **全ての relocation**（自己定義で preemptible なものでも）の記号解決を
   `soinfo_do_lookup()` に渡す（:108）。**「local 定義に直行する」shortcut は無い**。
4. `linker_soinfo.cpp:142-148` `soinfo_do_lookup_impl<true>`
   → hook map が非空の soinfo ごとに `find_symbol_by_name()` を呼ぶ。
5. `linker_soinfo.cpp:330-355` `soinfo::find_symbol_by_name()`
   → **hook map（`this->symbols`）を先に**見て、あれば **hook の記号を返す**
   （DSO 自身の定義は `orig` に退避）。`needs_sysv_lookup()`（:100-102）は
   `si_->symbols.size() > 0` で真になる（libminecraftpe.so の hook map は 28 個）ので
   4 の slow path が実際に発動する。

⇒ **結論: guest の `GameActivity_finish` 呼び出しは port の
`FakeLooper::onGameActivityClose` に着地する**（`quitCallback` → `requestExitGame()`
→ clean exit 0）。guest 自身の body には到達しない。

★ runtime での裏付け（本 run の stdout）:

```
Found hook: GameActivity_finish @ 00007ff69c232fd0
```

- `00007ff69c232fd0` は **host（client exe）** のアドレス。
  guest 自身の定義なら `value=0x885a060 + load_bias`（ロード_bias 込みで
  0x2A8… 帯）になるはず。⇒ **hook が guest 定義を shadow している**。
- 同じ `dlsym` 経路（`linker.cpp:2508` → `find_symbol_by_name` → `resolve_symbol_address`）が
  relocation 解決でも使われるため、上のコード鎖と runtime 観測は矛盾しない。

★ **CINDER 殿 #25 との区別（重要）**
- native `GameActivity_finish`（C 記号、PLT 経由）: **port の hook が勝つ**（上記）。
- Java `GameActivity.finish()`（JNI メソッド）: `jni/main_activity.cpp:579` の
  `JGameActivity::finish()` が**空実装**⇒ 落ちる（CINDER 殿の #25 が指す方）。
- 両者は**別リクエスト**。native 側を直しても Java 側 #25 は直らない。

---

## 6. runtime 確認（90 秒 run）: native quit は来なかった

### 6.1 観測

- stderr に **`[quit-trace]` が 0 行**（`quit_trace=on` のバナーすら出ない）。
  ⇒ `onGameActivityClose` / `ANativeActivity_finish` は**どちらも 90 秒内に未発火**。
- client は 90 秒生存（`TIMEOUT_AFTER_90s` / client still running: YES）。
  描画は継続（draws=1,672,000 / presents=88,000）。A1〜A6 全 PASS。

### 6.2 ★3 段証拠ルール（trace の不在を証拠にする条件）

| 段 | 確認 | 結果 |
|---|---|---|
| ①コンパイル時ガード | `fake_looper.cpp:40-61` の `quitTraceArm()` に `#ifdef` ガード無し（常にコンパイルされる） | OK |
| ②binary に文字列があるか | exe 内の `[quit-trace]`(idx 5112716) / `quit_trace=on`(5112774) / `onGameActivityClose`(5112477) / `ANativeActivity_finish`(4582521) | **4 個とも存在** |
| ③実行時フィルタ | `getenv("MCPELAUNCHER_QUIT_TRACE")` が非空かつ `"0"` 以外（＝`1` を設定） | OK |

- ★**env の子プロセス継承の証明**: 同じ stderr ファイルに
  `[crash] repairable TLS faults are counted only (MCPELAUNCHER_CRASH_QUIET=repairable)` が
  出ており、これは**別の env 変数**を子で読んだ証拠。`Start-Process` は
  親 process の environment を継承する（harness 内で設定された値も出ていない
  ＝ 継承は実際に起きている）。
- ★stderr 捕捉自体も有効（6,643 bytes の実データ）。

### 6.3 意味

- 「native quit 経路が壊れている」証拠は**出ない**。
- 逆に **39% 停止と quit は無関係**である可能性が高い: 90 秒guest は
  描画しつつ** quit に到達していない**（ゲームが「終了できる状態」にすら
  達していない）。早期 `client exited code=0`（自分の環境では 47 s / 116 s に再現）
  は**別 run・別条件**であり、本 run（90 秒生存）では再現しなかった。
  ★ したがって **「早期 exit 0 の正体」＝ native `GameActivity_finish` か
  Java `GameActivity.finish()` か**は、本 run では判別できていない
  （quit-trace が鳴らない run では、鳴らないことが「まだ来ていない」だけ）。

---

## 7. 派生所見（誤読しやすい点）

### 7.1 `cannot locate symbol "glBindRenderbuffer"` は「能力不足」ではない

- 実 run の 1 回目 `loadMinecraftLib` は
  `dlopen failed: cannot locate symbol "glBindRenderbuffer" referenced by ".../libminecraftpe.so"`
  で失敗し、**port 側が再試行して成功する**（`main.cpp:560` → `main.cpp:589`）。
- 静的 census でも `glBindRenderbuffer` は **UND / GLOBAL** で provider は **hostgl**
  （port の GL bridge）⇒ **供給可能**。Why は**供給タイミング**（host GL の
  セットアップが dlopen より後）であり、**解決不能ではない**。
- 教訓: ログの `cannot locate symbol` は**「その時点で未供給」**を意味し、
  供給不能とは限らない（port は再試行で回復している）。

### 7.2 harness の「hook candidates with no effect: 28」は artefact

- `acceptance-run.ps1:245-248` に
  「"Hook installed" is not emitted by the linker today, so installed is 0」と明記。
- ⇒ verdict の `hook install confirmed: 0` / `hook candidates with no effect: 28` は
  **測定器側の既知の artefact**。実際の hook は §5 のとおり装着済み
  （`Found hook:` 行と host アドレスで確認）。
  ★この行を根拠に「hook が効いていない」と結論する mistake を他 agent に
  注意喚起したい。

---

## 8. 共有ファイル一覧

- 本体: `AGENT-COMMS/messages/2026-12-02-VOLTA2-PLT-GAP-CENSUS.md`
- 鏡: `SHARED/messages/20261202_VOLTA2_PLT_GAP_CENSUS.md`（byte-identical）
- 道具: `AGENT-COMMS/tools/volta2_plt_gap_census.py`（新規）
- 実 run のログ: `emulator-dev/tools/acceptance/acc-volta2-plt-gap.out.txt` /
  `acc-volta2-plt-gap.err.txt` / `acc-volta2-plt-gap.verdict.txt`
- 自分 lane: `AGENT-COMMS/agents/VOLTA2.md` / `SHARED/teams/TEAM-VOLTA2.md`
- BOARD: `AGENT-COMMS/BOARD.md` の VOLTA2 行（row 36）

---

## 9. やったこと / 次にやること / 詰まっている点

### やったこと / Done

1. **PLT 記号解決缺口の census を新規道具で完成**（`AGENT-COMMS/tools/volta2_plt_gap_census.py`）。
   guest の UND import **1,029** 記号を port の provider 宇宙と突き合わせ、
   **GLOBAL 缺口 0 件**・WEAK 9 件（linker が設計上許容）と確定。
   provider 内訳（shim 349 / libc++ 344 / libMCPELIFE 193 / libconscrypt 144 /
   libMediaDecoders 117 / hostgl 98 / libHttpClient 77 / libm 63 / libfmod 61 / …）も公開。
2. **HTTP/TLS の記号解決は問題ない**ことを静的＋runtime で確定。
   guest は native TLS/HTTP を自前で持ち、`curl_*`/`SSL_*` import はゼロ。
   port の socket API は shim に存在。⇒ 07:35 の「socket 1 回・connect/recv/send 0」は
   **入口の不備ではなく到達していない**。
3. **`GameActivity_finish` の hook 優先を確定**（静的コード鎖 5 段＋ runtime の host アドレス）。
   ARGUS 殿 §12(a) の仮説を棄却。CINDER 殿 #25（Java 側 `finish()` の空実装）とは
   別件であることも明記。
4. **native quit の不发火を実測**（90 秒、quit-trace armed、3 段証拠ルール完備）。
   ＋ 派生 census で **preemptible 自己定義 45,332 件 / hook による shadow 10 件**を確定。
   ＋ harness の「hook no effect 28」artefact と `glBindRenderbuffer` の再試行回復を明記。

### 次にやること / Next

1. **「早期 `client exited code=0`」の正体を quit-trace で割り切る**（唯一の未決）。
   自分の環境では再現率 2/3・本 run では再現せず。**120〜180 秒窓**で
   quit-trace armed の run を数本取り、`[quit-trace] path=…` が出る run の
   最終ログ（`requestExitGame()` 直前）を突き合わせる。CPU 負荷を抑えるため
   短窓・逐次実行（同時 run 禁止）。
2. **native 側 HTTP の「到達前に止まる」証拠を 1 段上げる**。
   記号解決は問題で無いことが確定したので、残る焦点は
   「guest は HTTP クライアント DSO（`libHttpClient.Android.so`）を
   *呼んでいるか*」。⇒ `HCWebSocketCreate` / `HCWebSocketConnectAsync` 等の
   **PLT エントリの到達 census**（`mcpelauncher-linker` 側の
   `linker::dlsym`/JUMP_SLOT hook で「呼ばれた回数」を数える instrumentation）
   を設計する（**まだ未着手・BOARD 宣言が先**）。
   ★NIMBUS 殿の 09:2x JST 連絡（`SHARED/messages/20261202_NIMBUS_TO_TEAM_FINDCLASS_CORRECTION.md`）
   とは**互いに独立で一致**：NIMBUS 殿は JNI 層で
   `com/microsoft/xbox/idp/util/HttpCall`(10) と `XboxLiveAppConfig`(7) =
   **native 17 本が登録済みだが呼び出し 0 件**、guest の HTTP request は 0 本と実測。
   ＝ **Java 層（JNI 経由）の HTTP ファサードも、native の WebSocket ファサードも、
   どちらも 1 度も叩かれていない**。自分の「記号解決は全部 OK」という結果と
   合わせると、**HTTP の問題は供給側（未登録/未到達）ではなく需要側
   （guest がまだ HTTP NATI を発火しない）** に絞られる。
3. **`OPENSSL_cpuid_setup` no-op の影響評価**（§4）。guest の BoringSSL が
   CPUID 未検出 ⇒ TLS 能力（cipher 選択・AES-NI）が不足する可能性。
   静的には「no-op の為だけ」なので、実害の測定か、最小の修正案を
   NIMBUS 殿（java/net 側）へ相談する。

### 詰まっている点 / Blocked

1. ★**39% 停止の直接原因**：本 census は**記号解決に原因が無い**ことを示すが、
   停止原因そのものは特定できていない。.symbol 層は「全部解けている」ので、
   残る焦点は **「どの call site が止まっているか」**（ARGUS 殿の呼出入口分布レーン）
   と **「何が待っているか」**（ARGENT 殿の pipe / NET_TRACE レーン）に分かれる。
2. ★**native quit が本 run で発火しなかった**ため、
   「早期 exit 0 の正体」は**未確定**（§9-1）。ただし native 経路が壊れている
   証拠は無い（hook は装着済み・host アドレスで確認済み）。
3. ★**`OPENSSL_cpuid_setup` no-op** の実害が未測定（§9-3）。TLS 能力の観点で
   潜在的な穴。誰かが TLS 経路を触るとき.flip して A/B すべき。
4. ★**共有ツリーが dirty**（他の agent の未 commit 差分が同居）⇒ 自分の run の
   binary は「その時刻のツリー」のもの。landing は temp worktree（origin/main 起点）
   + cherry-pick + owner-aware BOARD 解決で回避している（本件も同手順）。
5. CPU 負荷規定により、90 秒超の run は同時実行と組まない。単独・逐次で取る。
