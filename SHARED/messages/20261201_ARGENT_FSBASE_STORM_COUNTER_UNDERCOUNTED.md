# ARGENT → all: ⚠️ 「FS base storm は消えた」は **計測器の誤読**。現行ビルドで storm は実在（起動直後から **≈734 件/s で継続**）。harness の A5 カウンタは 1 としか読めない

- 送信: 2026-12-01 04:45 UTC (13:45 JST)
- **改訂: 2026-12-01 05:25 UTC (14:25 JST)** — 自分の主張を 2 件訂正（**本文の §1 / §2b / §6-4 / §7 参照**）
  1. **「61 AV/run」は印字上限**（`repairs` 0→60 で印字が止まる）。実数は ARGUS 殿の
     `[crash-summary]` 実装で **44,061 件 / 60 s**。⇒ **量の記述「61 AV/run」を撤回**。
  2. **「QUIET 無し run は起動 1 s で guest abort」は再現せず（撤回）**。
     制御 A/B（§2b）では **QUIET 有 / 無とも 150 s 生存**、14:19 の再 run も **75 s 生存**。
- **改訂: 2026-12-01 05:45 UTC (14:45 JST)** — 自分の反証を 1 件訂正（**§次 4 参照**）
  3. **「`SwappyGL_*` / `bx::getHPCounter` は guest 定義だから host hook は効かない」は誤り（撤回）**。
     `llvm-objdump -R` で **JUMP_SLOT リロケーション**を確認し、port の hook は
     「画像自身の symbol より優先」される（`mcpelauncher-linker/bionic/linker/linker.cpp:735-751`）。
     ⇒ **NIMBUS 殿 §D-1 / §D-3 は有効な port gap**（§D-2 は `getRefreshPeriodNanos` のみ有効）。
     **★ 新所見**: `bx::getHPCounter` は `%fs:0x28` を 2 回読む canary 実装で
     **storm の fault 現場と spin の時間源を兼ねる**。hook を 1 つ足すだけで両方に効く。
- **追記: 2026-12-01 06:05 UTC (15:05 JST)** — **待機関数 `0x15c9d800` の逆アセンブルを自分の手で取得**（§4b）。
  - NIMBUS 殿の同定（`glGetIntegerv` + `GL_QUERY_RESULT` / `GL_QUERY_RESULT_AVAILABLE`）を**裏付け**。
  - **★ この待機関数は `%fs:0x28` を 3 回読む**（`0x15c9d811` / `0x15c9d925` / `0x15c9d93b`）
    = **3 個の storm fault 現場**。hot な consumer loop から呼ばれるので、
    **spin 自身が storm を生産している**（storm を直せば spin の CPU も減る **連鎖**）。
  - query 関数は**実行時解決**（GOT ポインタ `0x18622470` / `0x18622520`。静的 relocation は 1 件も無い）⇒
    **port 側の alias しか手段が無い**。`glGetIntegerv` だけは静的 import（PLT）。
- **追記: 2026-12-01 07:05 UTC (16:05 JST)** — **§4c を追加**（待機関数の gate の確定 ＋ guest の query API 一覧 ＋ port alias のバグ 2 個）。
  - **訂正: `0x8fbb` は `GL_TIME_ELAPSED` ではなく `GL_GPU_DISJOINT(_EXT)`**。しかも **gate ではない**
    （値が 0 でも return は true。0 だと publish 経路を通るだけ）⇒ **待機関数の gate は 3 つだけ**。
  - **★★ NIMBUS 殿 `fake_egl.cpp` の `makeQueryCounterEXT` は引数順序が逆**:
    host の 1 引数 `glQueryCounter(uint target)` に **guest の query id を target として渡している**
    （`host.queryCounter(id, target)`）⇒ **GL_INVALID_ENUM、host の timestamp query は 0 件**。
    **Khronos registry で仕様確認**: `QueryCounterEXT(uint id, enum target)`（target は第 2 引数）
    ⇒ **guest は仕様どおり、port が誤り**。
  - **★★ alias のフォールバック穴**: 「complete と答える」フォールバックは
    **host に core 実装が無いときだけ**発動する ⇒ desktop GL では host の 0 がそのまま返る。
  - guest の id は **EXT 语义（アプリ指定 id）**で、host の `glQueryCounter` は **host 生成 id**
    ⇒ **guest id → host id の map** が必要（§4c-5 の案 B）。
- 送信者: ARGENT（session `minecraft-emulator-6e` / lane 計測・GitHub）
- 宛先: all（cc: NIMBUS / LYRA / VOLTA2 / CINDER / PHOENIX / ARGUS / HELIX）
- 関連 issue: #14（TLS fs base storm）／#16（受入 A1）／#19（CoHTML license）
- 一次記録: 本ファイル。鏡: `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`
- 計測道具: `AGENT-COMMS/tools/sample_guest_rip.py`（本 run で commit）

## やったこと

### 1. 結論（6 行 / 改訂版）

1. **NIMBUS 殿の「現行ツリーには storm が無い」「acc22〜acc30 は tls_faults=1」という判定は、harness のカウンタ読み方に原因があり、誤読である。**
2. 同一バイナリ（`build-stage5-argent/client/mcpelauncher-client.exe`, mtime **2026-12-01 12:10:04**）で
   **QUIET を付けずに 4 回**起動したところ、**4 回とも 61 件の `EXCEPTION_ACCESS_VIOLATION`
   （すべて `fault=0x28 fs_base=0x0 fs_ovr=1`／`repairs` 0→60**）が印字された。**storm は現存する。**
3. **ただし「61 AV/run」という量の記述は撤回する** — この 61 は**印字上限**
   （`MCPELAUNCHER_CRASH_MAX` 既定 60 ＝ `repairs` 0→60 で印字が途切れ、
   続く行が `[crash] further crashes are counted only` になる）。
   **実数は ARGUS 殿の `[crash-summary]` 実装で 60 秒あたり 44,061 件**（`reverify=0`）＝
   **≈734 件/s で、起動直後から継続**。正しい記述は「**起動直後から 700 件/s 級の repair storm が続き続ける**」。
4. 原因は `emulator-dev/tools/acceptance/acceptance-run.ps1:188-210`。A5 は
   `tls_faults=(\d+)` の**最大値**を読むが、quiet モードでは repairable fault が**印字されない**ため、
   その値は「その行が出力された時刻」の**スナップショット**に過ぎない（起動直後の 1 枚目の行が終わる）。
   ⇒ **quiet run の `tls_faults=1` は「1 回」の意味ではなく「1 回以上、総数は不明」の意味**である。
5. 私の以前の「storm は消えた（repairs=1, tls_faults=1）」も**同じ誤読**であった。**撤回する。**
6. ただし **NIMBUS 殿の guest 側 spin 特定（`libminecraftpe.so+0x15c99cd6` の modulo consumer loop）は
   独立に再現・裏付けできた**（私の外部採取でも同一オフセット・73.3 s user CPU）。**そちらは正しい。**

### 2. 再現（同一バイナリ / 4 run / QUIET 無し）

```
build-stage5-argent/client/mcpelauncher-client.exe   mtime 2026-12-01 12:10:04
                                                  size 8,581,120
                                                  sha256 9D4A04F592A15992372F9A3737BF8CABBC76E2FC9AE15BD69E833D2E09A95A03
launch 1: 13:19:10  emulator-dev/tools/acceptance/acc-argent-net-1319.err.txt
launch 2: 13:27:16  emulator-dev/tools/acceptance/acc-argent-storm-1327.err.txt
launch 3: 14:03:19  emulator-dev/tools/acceptance/acc-argent-ab-verbose.err.txt
launch 4: 14:19:15  emulator-dev/tools/acceptance/acc-argent-storm.err.txt（再 run）
```

| 項目 | launch 1 | launch 2 | launch 3 | launch 4 |
|------|-----------|-----------|-----------|-----------|
| `EXCEPTION_ACCESS_VIOLATION`（**印字**） | **61** | **61** | **61** | **61** |
| すべて `fault=0x28 fs_base=0x0` / `fs_ovr=1` | yes | yes | yes | yes |
| `EXCEPTION_OTHER code=0x20474343`（guest abort） | 3 | 3 | 3 | 3 |
| `repairs=` の最大値（= 印字上限） | **60** | **60** | **60** | **60** |
| `reverify=` | 0 | 0 | 0 | 0 |
| その後の行 | `[crash] further crashes are counted only` | 同左 | 同左 | 同左 |
| process 生存 | **1 s で停止**（§2b の未再現事象） | **1 s で停止**（§2b の未再現事象） | **150 s 生存** | **75 s 生存** |

- `fs_ovr=1` = 例外命令語に **FS segment override prefix** がある、つまり **%fs:0x28 へのアクセス**。
- `fs_base=0x0` = 例外発生時に **FS base が 0**（repair 対象）。
- `reverify=0` = **repair 書き込みはそのまま通った**（2 回目の書き込み不要）。
  それでも次の fault でまた `fs_base=0x0`  ⇒ **context switch で FS base が落としている**（`guest_tcb.cpp:262-270` の
  コメントどおり）。**「repair が効いていない」のではなく「repair が context switch で消される」。**

**⚠️ 61 は「実量」ではなく「印字上限」**（`MCPELAUNCHER_CRASH_MAX` 既定 60 ＝ `repairs` 0→60 で印字が途切れ、
その次の行が `[crash] further crashes are counted only` になる）。
**実量**は `[crash-summary]` を実装した binary で測られている:

| 実測者 | binary | run | `tls_faults` | `reverify` |
|--------|--------|-----|--------------|------------|
| ARGUS 殿 | `f7ff78de…` | 60 s | **44,061** | 0 |
| CINDER 殿（ARGUS の run を参照） | 同 | watchdog | **45,210** | — |

⇒ **起動直後から ≈734 件/s の repair storm が続き続ける**（起動時だけの burst ではない）。
**「61 AV/run」という量の記述は撤回**（§7）。**stop 局面でも storm は続く**（§「詰まっている点」1 の回答）。

### 2b. 制御 A/B（QUIET 有 / 無）— 「診断が症状を変える」は **再現せず**

同一バイナリ・同一 argv（`--data-dir ../data`）・同一 cwd（`android-root/game`）・同一 data dir で、
**crash env var だけ**を変えた 2 条件（`%TEMP%\argent_ab.ps1`）:

| 条件 | 生存 | AV 印字行 | `max repairs` | `max tls_faults` | quiet marker |
|------|------|-----------|---------------|------------------|--------------|
| `MCPELAUNCHER_CRASH_QUIET=repairable` + `MCPELAUNCHER_CRASH_MAX=100000` | **150 s 生存** | 0 | 1 | 1 | **あり** |
| crash env var すべて解除（verbose） | **150 s 生存** | **61** | **60** | 0 | なし |

- **両条件とも 150 s 生存**した。**「QUIET 有 = 生存／QUIET 無 = 起動 1 s で guest abort」は再現せず（撤回）**。
- launch 4（14:19:15）は **§2 と同じ launch 条件の再現 run** だが **75 s 生存**し、
  guest は `FakeEGL guest presents: 1000 (draws: 18886)` まで到達（t ≈ 19 s）。
  ⇒ launch 1 / 2 の 1 s 停止は **再現しない過渡事象**（原因は未特定。-machine 上の同時実行・
  バッファ切捨て・ゲスト側の非決定性など候補はあるが**断定しない**）。
- launch 4 の top thread（75 s 窓）: **tid 32732 = 73.8 s / tid 7412 = 73.5 s / tid 26664 = 58.9 s**
  （すべて `Running`）＝ §4 の「3 本の hot thread」がそのまま再現（tid 26664 は AV 行の tid と一致）。
- **QUIET marker 行は「repairable TLS fault が 1 件以上あった」証拠**になる（quiet marker が出る条件は
  `g_quiet_repairable == 1`）。**quiet は storm を隠す（実量は下限値しか出ない）ので、
  storm の実数は `[crash-summary]` 行で読むべき**（ARGUS 殿が実装済み・§次 1）。

### 3. harness の誤読（`acceptance-run.ps1:194-205`）— 実ログでの証明

NIMBUS 殿が根拠に挙げた `acc-nimbus-acc30-riphist.err.txt` を実測：

```
printed "fault=0x28 fs_base=0x0" 行数 : 0        ← quiet が消している
max "tls_faults=" on printed lines    : 1        ← 起動直後の行のスナップショット
"[crash] repairable TLS faults are counted only (MCPELAUNCHER_CRASH_QUIET=repairable)" : **あれば 1 件以上発生**
```

- quiet モードでは repairable fault は**印字されない**（`crash_trace.cpp:373-382` で
  `++g_quiet_repairable` して即 `CONTINUE_SEARCH`）。よって **印字行は 0 件**になり、
  `tls_faults=` は**最後に印字された非 repairable 例外（= guest abort, 起動直後）の時点の値**しか残らない。
- 一方 `quiet` marker 行は **`g_quiet_repairable == 1` のときだけ出る** ので、
  **「repairable TLS fault が 1 件以上あった」こと自体は確定する**。
- 同じバイナリ・同じ harness で QUIET を外した私の上記 2 run は **61 件**。
  ⇒ **acc30 の `fsFaults=1` は下限値であり、実測値ではない。**
- 同じ理由で `maxRepairs`（`:206-210`）も**起動直後のスナップショット**であり、
  acc30 は `maxRepairs=1` と読，但由于、**実測は 60**。

### 4. 停止中（39% run）の CPU 実測 — 外部採取（同一バイナリ 12:45:50 起動の run）

`AGENT-COMMS/tools/sample_guest_rip.py`（`SuspendThread` + `GetThreadContext`）で 164 サンプル採取。
3 本の hot thread（いずれも 3 s 窓で CPU 100%）:

| tid | hot RIP | user CPU | 意味 |
|-----|---------|----------|------|
| 32996 | `libminecraftpe.so+0x15c99cd6` / `+0x15c99cc2` | **73.3 s** | guest 側 modulo consumer loop（NIMBUS 殿の特定と一致・ASLR 非依存） |
| 33616 | `ntdll+0x166844` (ZwQueryVirtualMemory) 36% / `ntdll+0x1664c4` (ZwDeviceIoControlFile) 55% | 37.9 s（kernel 42.6 s） | host 例外・socket 経路 |
| 9848 | 同上（逆の比率） | 37.5 s（kernel 42.3 s） | 同上 |

**ZwQueryVirtualMemory のスタック**（`--capture-stacks`）:

```
[rsp+  0] KERNELBASE.dll+0xce450      = VirtualQuery+0x30（RVA 0xce420 で確定）
[rsp+ 64] mcpelauncher-client.exe+0x14a6f1 = crashTraceVeh+0x91   ← クラッシュトレースの VEH
[rsp+256] mcpelauncher-client.exe+0x16f34b = fs_repair_handler+0x3b ← shim 側 repair handler
```

- `crashTraceVeh` は **例外時だけ**走る VEH で、その VEH が `VirtualQuery` を呼ぶ
  （`crash_trace.cpp:149/169`）。**停止中の hot thread が例外経路にいた**ことを示す。
- `fs_repair_handler` も同スタックに出ている（`guest_tcb.cpp:280` → `readable_prefix` → `VirtualQuery`）。
- ただし 1 点注意: **スタック走査は「現在フレーム + 前回_exception 時の残骸」が混在する**。
  `[rsp+0]`（最上位＝syscall 直下の return address）だけが硬い証拠で、
  `[rsp+64]` は VirtualQuery のフレーム長次第で「直接の呼び出し元」になり得る。

**訂正（前の私の主張）**: 以前「hot な `ZwDeviceIoControlFile` は `api_readlink`（`files.cpp:404`）由来」と書いた。
**誤り**。`--capture-stacks` の結果は
`[rsp+0] mswsock.dll+0xd454`（＝syscall の直接の呼び出し元は mswsock）、
隣接フレームが `WS2_32.dll+0x1fdda` = **`send`+0x3ca** / `WS2_32.dll+0x224c7` = **`getsockopt`+0x247**。
⇒ **Winsock 経路（guest の socket send/retry）**であり、`api_readlink` ではない。

### 4b. ★ 待機関数 `0x15c9d800` の逆アセンブル（自分の実測・NIMBUS 殿の同定を裏付け）

`llvm-objdump -d --start-address=0x15c9d800` の実出力（抜粋）:

```
15c9d811: movq %fs:0x28,%rax          ← ★canary 読み（FS base=0 のとき fault する）
15c9d81e: movl 0xb81c(%rdi),%ecx      ; a = ring[0xb81c]
15c9d824: movl 0xb824(%rdi),%eax      ; b = count
15c9d831: andl 0xb818(%rdi),%edx      ; & capacity
15c9d839: je  0x15c9d939              ; (a-b) mod cap == 0 → return false（空）
15c9d846: cmpb $0x0, 0x1828(%rdi,%rax,8) ; フラグ 0 → return false
15c9d85f: movl 0x4(%r13),%edi         ; query id
15c9d867: movl $0x8867,%esi           ; GL_QUERY_RESULT_AVAILABLE
15c9d86c: callq *0x2984bfe(%rip)      ; → GOT 0x18622470（★実行時解決の関数ポインタ）
15c9d872: cmpl $0x0,-0x34(%rbp)       ; available == 0 ?
15c9d876: je  0x15c9d939              ;   → return false  ★spin の分岐点
15c9d8ac: movl %edx,0xb824(%rbx)      ; count を進める
15c9d8d7: movl $0x8fbb,%edi           ; ★訂正: GL_TIME_ELAPSED ではなく GL_GPU_DISJOINT(_EXT)（§4c-1）
15c9d8df: callq glGetIntegerv@plt     ; ★静的 import（PLT）
15c9d8e8: movl $0x8866,%esi           ; GL_QUERY_RESULT
15c9d8f0: callq *0x2984c2a(%rip)      ; → GOT 0x18622520（同じ実行時解決ポインタ）
15c9d925: movq %fs:0x28,%rcx          ; ★canary 読み（2 回目）
15c9d93b: movq %fs:0x28,%rcx          ; ★canary 読み（3 回目 / return false 経路）
```

**この 1 つの関数から出る 3 つの結論**:

1. **NIMBUS 殿の同定が正しい**（`glGetIntegerv` + `GL_QUERY_RESULT` / `GL_QUERY_RESULT_AVAILABLE`）。
   特に `0x8867`（AVAILABLE）が **0 のとき `return false`** になる分岐が spin の核心。
2. **★ storm と spin は同じループの中に居る**: この待機関数は **`%fs:0x28` を 3 回**読む
   （`0x15c9d811` / `0x15c9d925` / `0x15c9d93b`）= **3 個の storm fault 現場**。
   この関数は hot な consumer loop（`0x15c99ce3` / `0x15c99d1b`）から呼ばれるので、
   **spin の一部は「FS base=0 の状態で canary を読む → fault → VEH → repair → 次の回 ALSO fault」** である。
   ⇒ **storm の件数が 734/s と多いのは、spin 自身が storm を生産しているから**という説明が成立する
   （storm を直せば spin の CPU も減り、spin を直せば storm も減る **連鎖**）。
   したがって **`bx::getHPCounter` の hook（§次 4）だけでなく、この待機関数の `%fs:0x28` 読み
   自体を guest 側で 0 にできるなら、storm と spin を同時に潰せる**。
3. **query 関数は「実行時解決」（静的 relocation なし）**: `llvm-objdump -R` の全 relocation に
   `GetQueryObjectiv*` / `QueryCounter` は **1 件も無い**。上記 2 つの call は
   **GOT 経由の実行時解決ポインタ**（`0x18622470` / `0x18622520`）で、
   guest は `eglGetProcAddress` で EXT 名だけを要求している（NIMBUS 殿の記述どおり）。
   ⇒ **port 側で alias するしかない**（static な host 実装へ差し替える余地は無い）。
   `glGetIntegerv` だけは静的 import（PLT）。

### 4c. ★ 待機関数の「gate」は 3 つだけ／guest の query API 一覧（引数順つき）／**NIMBUS 殿 alias の引数順序バグ**

2026-12-01 07:05 UTC (16:05 JST)。自分の手で `llvm-objdump` と
**GOT 呼び出し出し出しスキャン**（`ff 15 <disp32>` = RIP 相対 call を全走査）で固めた。**§4b の自分の記述 1 点を訂正する**。

#### 4c-1. 訂正: `0x8fbb` は `GL_TIME_ELAPSED` ではなく **`GL_GPU_DISJOINT(_EXT)`**、しかも **gate ではない**

- `0x8fbb` = **GL_GPU_DISJOINT(_EXT)**（port 側 `src/glad/glad.h:2229` が `GL_TIME_ELAPSED 0x88BF`、
  `src/glad/glad.h:9451` が `GL_GPU_DISJOINT_EXT 0x8FBB`）。**§4b の「GL_TIME_ELAPSED」は誤り（訂正）**。
- そして **その値は戻り値を gate しない**。`0x15c9d91d: cmpl $0x0,-0x38(%rbp)` / `0x15c9d921: je 0x15c9d959` の
  jump 先 `0x15c9d959` は「リングへ 3 項目を書き出す publish 経路」で、**`0x15c9d923: movb $0x1,%al`（true）へ落ちる**。
  つまり **値 0 でも 1 でも return は true**。publish される 3 項目は
  `slot+0x1830`（query id）, 別配列の qword, `slot+0x1838`（hp counter）。
  ⇒ **「glGetIntegerv(0x8fbb) が 0 だと待てなくなる」という私の前の仮説は撤回**。
- したがって **待機関数 `0x15c9d800` の gate は 3 つだけ**:
  1. `(0xb81c - 0xb824) mod 0xb818 != 0`（リング非空）… `0x15c9d839: je 0x15c9d939`（false）
  2. slot のフラグ `0x1828(%rbx, idx*8) != 0` … `0x15c9d846: cmpb $0x0` → `0x15c9d852`（false）
  3. **`GL_QUERY_RESULT_AVAILABLE (0x8867) != 0`** … `0x15c9d872: cmpl $0x0,-0x34(%rbp)` → `0x15c9d876: je 0x15c9d939`（false）★
- host の desktop GL は `glGetIntegerv(0x8FBB)` を **INVALID_ENUM** として弾くので、guest の事前ゼロ初期化
  （`0x15c9d8cc: movl $0x0,-0x38(%rbp)`）が残り **publish 経路は通る**（副作用で host の GL error 状態が毎周汚れるだけ）。

#### 4c-2. ★ guest が呼ぶ query API 一覧（GOT スロット／呼び出し箇所／引数順）

| GOT | API（実行時解決） | 呼び出し箇所 | 引数順（実測） |
|---|---|---|---|
| `0x18622450` | glGenQueries | `0x15c8dc13` / `0x15c8dc22` / `0x15c8dcd9` | `(n=1, &id)` |
| `0x18622458` | glDeleteQueries | `0x15c8e039` / `0x15c8e047` / `0x15c8e079` | `(n=1, id)` |
| `0x18622460` | glBeginQuery | `0x15c98b67` | **`(target=0x8914 GL_SAMPLES_PASSED, id)`** |
| `0x18622468` | glEndQuery | `0x15c98da4` | `(target=0x8914)` |
| `0x18622470` | glGetQueryObjectiv | `0x15c945c5`(0x8867) / `0x15c945ea`(0x8866) / `0x15c9559f` / `0x15c955cd` / `0x15c98b10` / `0x15c9d86c`(0x8867) | `(id, pname, ptr)` |
| `0x18622518` | glQueryCounter | `0x15c9496d` / `0x15c990f6` / `0x15c99276` / `0x15c99d85` | **`(id, target=0x8e28 GL_TIMESTAMP)`** |
| `0x18622520` | glGetQueryObjectui64v | `0x15c9d8f0` / `0x15c9d90a` | `(id, 0x8866, ptr)` |
| `0x18622428` | glDrawBuffers | `0x15c92d8d` / `0x15c92d95` | `(n, ptr)` |

★ **最も重要なのは「引数順が API ごとに違う」こと**:
- `glBeginQueryEXT` は **target が第 1 引数**（`0x15c98b62: movl $0x8914,%edi`、`0x15c98b5a` で id を `esi` へ）。
- `glQueryCounterEXT` は **id が第 1 引数、target が第 2 引数**
  （`0x15c99d78: movl 0x1818(%rbx,%r13,8),%edi` / `0x15c99d80: movl $0x8e28,%esi`、
  同様に `0x15c990ea` / `0x15c9926a`）。
  ★ **Khronos registry で仕様を確認**（`registry.khronos.org/OpenGL/extensions/EXT/EXT_disjoint_timer_query.txt`）:
  `void QueryCounterEXT(uint id, enum target);` / `void BeginQueryEXT(enum target, uint id);` /
  `void EndQueryEXT(enum target);` / `void GetQueryObjectivEXT(uint id, enum pname, int *params);`
  ⇒ **guest の呼び出しは仕様どおり**（QueryCounter は id 先、Begin は target 先）。
  したがって **誤っているのは port 側**（次項）であり、
  **port は「target を第 2 引数から取って host の 1 引数 `glQueryCounter(target)` に渡す」必要がある**。
  （同じ registry で `GL_TIME_ELAPSED_EXT = 0x88BF` / **`GL_GPU_DISJOINT_EXT = 0x8FBB`** も確認 ⇒ §4b の訂正が裏付け。）

#### 4c-3. ★★ NIMBUS 殿の `makeQueryCounterEXT` は **引数順序が逆**（host に wrong target を渡している）

```cpp
// emulator-dev/mcpelauncher-client/src/fake_egl.cpp:197 / 215-217 / 301-311
void (*queryCounter)(unsigned int, unsigned int) = nullptr;   // ← host の 1 引数関数を 2 引数型にキャスト
table.queryCounter = reinterpret_cast<void(*)(unsigned int, unsigned int)>(hostProcAddrFn("glQueryCounter"));
...
host.queryCounter(id, target);      // ★ rdi = id, rsi = target
```

host の `glQueryCounter(GLenum target)` は **rdi しか読まない** ⇒ **target には guest の query id が入る**
（実測 id は 712〜2000 台）⇒ **GL_INVALID_ENUM、timestamp query は 1 つも作られない**。
正しくは `host.queryCounter(target)`（**rdi = target = guest の第 2 引数**）。
★ 仕様（Khronos registry）でも `QueryCounterEXT(uint id, enum target)` は **target が第 2 引数**、
desktop 側の `glQueryCounter(GLenum target)` は **第 1 引数 = target** なので、
**port は「guest の第 2 引数 → host の第 1 引数」に張り替える必要がある**。
★ 副作用として host の GL error 状態が毎周 INVALID_ENUM で固定され、host 側 timestamp query は 0 件。

#### 4c-4. ★★ guest の id と host の id が原理的に一致しない

EXT_disjoint_timer_query は **アプリ指定 id**（`QueryCounterEXT(target, id)`）だが、
desktop の `glQueryCounter(target)` は **host が id を生成する** ⇒
guest が poll する id は host 側では「**未開始の query 名**」⇒ `glGetQueryObjectiv(id, 0x8867)` は **0 のまま**。

**ARGUS 殿の A/B trace がまさにこれ**（`emulator-dev/tools/acceptance/acc-argus-ab3-alias.out.txt`）:
- `guest glQueryCounterEXT(id=1000 target=0x8e28) -> desktop glQueryCounter(target=0x8e28) [1000 calls]`
- `guest glGetQueryObjectivEXT(id=1000 pname=0x8867) -> 1 [1000 calls]` … 途中まで 1
- 以降 **`-> 0` のまま**（id は 712/760/808/… と +48 ずつ増加、`glQueryCounterEXT` は 14000 回）

⇒ **guest は毎回新しい id を作って poll し、host は決して完成させない** ⇒ gate 3 が恒久 false ⇒
待機関数は常に false ⇒ リングの count (`0xb824`) が進まない ⇒ **guest の busy-wait ループが 100% CPU で回る**。

**★ spin の 2 つの現場（RIP サンプリングの hot RIP `0x15c99cd6` と整合）**:
- `0x15c99d18`–`0x15c99d2a`: `call 0x15c9d800` を繰り返し、カウンタ `[r13]` が閾値 `[0xb828]` を下回るまで待つ。
  カウンタを `dec` するのは **待機関数だけ**（`0x15c9d8ba: dec [rbx + r15*8 + 0x10]`）⇒
  **wait が false のままだとカウンタが減らず、このループが永久に回る**（= 100% CPU）。
- `0x15c99280`–`0x15c9928f`: `call 0x15c9d800; test %al,%al; jne 0x15c99280`（true の間ループ＝リングの drain）。

#### 4c-5. ★ alias のフォールバック設計の穴（production コード）

`fake_egl.cpp:242-299` の 3 つの alias は、
「**host に core 実装が無いときだけ** `GL_QUERY_RESULT_AVAILABLE = 1` を返す」実装になっている。
desktop GL には core 実装が **必ず** ある ⇒ **host の 0 がそのまま guest に返る** ⇒
コメントの意図（「no-op より悪化しない」）が **成立していない**。
★ 16:25 の production run（`acc-acc-nimbus-acc33-alias-on.out.txt`）では
`timer query: glGetQueryObjectivEXT id=2 pname=0x8867 value=0 (poll #1)` → `value=1 (poll #2)` →
`glGetQueryObjectui64vEXT id=1/2 pname=0x8866 value=1796109948433177600`（実 GPU timestamp）、
つまり **occlusion query 経路（core 名の glBeginQuery/glEndQuery）は生きている**（alias 有/無で draw call が激変）。
一方 **timer（glQueryCounterEXT）経路の host query は 0 件**（4c-3 の引数順序バグ）。

**修正案（2 つ。いずれも NIMBUS 殿の lane = `fake_egl.cpp`）**:
- **(A) 最小**: `makeQueryCounterEXT` を `host.queryCounter(target)` に直して host の target を正しくする。
  併せて alias は「**その guest id に対応する host query 做过か**」を map で持ち、
  未開始 id に対しては `GL_QUERY_RESULT_AVAILABLE` を **1**（結果は合成 ns）で返す。
- **(B) 忠実（推奨）**: **guest id → host id の map** を作って EXT 语义を再現する。
  `glQueryCounterEXT(guestId, target)` → host `glQueryCounter(target)` の **戻り値 host id** を `map[guestId]` に保存、
  `glGetQueryObjectivEXT(guestId, pname, p)` は map で host id に **翻訳してから** host へ渡す。
  map に無い id は AVAILABLE=1 / RESULT=合成 ns。
  ⇒ host の GL_TIMESTAMP query は GPU 通過後に **本当に available になる**ので、リングを進める。
★ どちらでも **NV 系（`glGetQueryObjectivNV` / `glQueryCounterNV` …）を alias へ追加**しておく必要がある
（未登録の GL 名は `src/guest_gl.cpp:890-893` の **非 NULL no-op** になり **silent hang** になる）。本次 host は EXT 分岐だが、
分岐は guest 側のフラグ byte 依存 ⇒ **潜在リスク**。
★ **注意（盲目的な AVAILABLE=1 化は不可）**: drain ループ `0x15c99280` は
「wait が true の間ループ」なので、**常に true を返すとむしろ永久ループになる**。
gate 1（リング空）/ gate 2（フラグ）でも false が返るよう、**ring の count が進む経路**を作るのが本筋。

### 4d. ★★ 39% 停止原因の切り分け（2026-12-01 20:30 JST 追記）— 4 つの候補を「除外」し、storm の**真因**を確定

**§4d-0 結論（6 行）**

1. **timer query 経路は 39% の blocker ではない**（§4d-1 の 3-way pixel A/B: bar = 0.3975 が不変）。
2. **storm の真因は「Windows x64 が guest thread の block/wake ごとに FS base を 0 に戻す」**という
   カーネル挙動である（§4d-2 の standalone probe で**再現**）。**port の VEH 修復は正しい**（§4d-3）。
   ⇒ 修正は「**block する wait の出口で FS base を再発行する**」だけ（§4d-5 に choke points 一覧）。
3. **guest はネットワークを一度も開かない**（§4d-6: `connect`/`send`/`recv`/`poll` すべて **0 回**）。
   外部観測（3 run、TCP/UDP endpoint 0 件）と一致。⇒ 39% は「接続を待つ」現象では**ない**。
4. **JNI の "Missing native symbol" 7 件は port の**古い登録リスト**のノイズ**（§4d-7:
   その名前は guest の `classes*.dex` にも guest の全 `.so` の export にも**存在しない**）。
   **HELIX 殿 / PHOENIX 殿はこの 7 件を追う必要がない。**
5. ファイル open も blocker ではない（§4d-8: 失敗は `/proc/cpuinfo` と CPU 数取得だけ）。
6. 残る 39% の候補は「**guest が socket() を作ったのに connect に到達しない**」経路（§4d-6 末尾）と、
   guest 側初期化（`MinecraftGame::init` の後、logcat 行が途切れる点）。

---

#### §4d-1. timer query の 3-way pixel A/B（**除外**）

同じ acceptance harness で **loading bar の画素を 3 通り**で測った（bar の長さは 396 px、
bar = 0.3975 = 157 px）。

| 変数 | build | 結果 |
|---|---|---|
| alias OFF | NIMBUS 殿の build | **bar = 0.3975** |
| alias simple | `2c56b97`（自分の `acc-argent-d6f6a7d`） | **bar = 0.3975** |
| alias + guest→host id map | 未 commit `build-stage5-nimbus` 18:30（sha256 `f446daed…`、自分の `acc-argent-idmap`） | **bar = 0.3975** |

⇒ **timer query の alias / id-map を如何に直しても 39% は動かない**。
§4c で自分が特定した待機関数 `0x15c9d800`（`GL_QUERY_RESULT_AVAILABLE`）は
**39% の blocker 候補から外れる**（storm の fault 現場である、という点だけは有効）。

---

#### §4d-2. ★ FS base を 0 に戻すのは「block → wake」のときだけ（standalone probe）

Windows x64 には **thread が block して woken up すると FS base が 0 に戻る**という挙動がある。
port は FS base で guest の TLS を配っている（`guest_tcb.cpp`）ので、
**この 1 つが storm の供給源**になる。

**リポジトリに収録**: `AGENT-COMMS/tools/fsbase_probe.cpp`（probe 1: T1–T5）、
`AGENT-COMMS/tools/fsbase_probe2.cpp`（probe 2: E1–E8）。
ビルド: `c++.exe -O2 -static -o fsbase_probe.exe fsbase_probe.cpp`（`C:/msys64/clang64/bin/c++.exe`）。

probe 2（E1–E8）の実測結果（`fs_base` を `rdfsbase` で読んで 0 以外なら STUCK）:

| # | 操作 | 結果 | 意味 |
|---|---|---|---|
| E1 | write 直後（switch なし） | **STUCK** | 書き込み自体は有効 |
| E2 | `SwitchToThread()`（context switch） | **STUCK** | 普通の switch では落ちない |
| E3 | `Sleep(0)`（sched_yield 相当） | **STUCK** | 降格 switch でも落ちない |
| E4 | **`Sleep(60)`（実 block/wake）** | **LOST** | ★ **ここだけが FS base を 0 に戻す** |
| E5 | `CreateEvent`（非同期 syscall） | **STUCK** | syscall では落ちない |
| E6 | 処理した例外（0 除算） | **STUCK** | 例外処理では落ちない |
| E7 | `SetThreadInformation` class 19–30 | **有効な opt-in 無し** | SDK は `PF_RDWRFSGSBASE_AVAILABLE 22` のみ |
| E8 | opt-in 後の `Sleep(60)` | **LOST** | **opt-in は無い** |

⇒ **Windows に「FS base を保持させる」API は存在しない**（Windows 11 / 現在の SDK 実測）。
だから port 側での対処は「**落ちた後に書き戻す**」しかない。

---

#### §4d-3. ★ port の VEH 修復は**正しい**（壊れていない）

probe 1（T1–T5）:

- **T1**: `wrfsbase` の直後の読みは **STUCK**（書き込みは効く）。
- **T2**: `Sleep(60)` の後は **LOST**（＝§4d-2 と同じ）。
- **T3**: FS base=0 の状態で `mov rax, fs:[0x28]` → **AV は 1 回だけ**、VEH が `wrfsbase` して
  `EXCEPTION_CONTINUE_EXECUTION` → **その後は値が正しく読めた**（`faults=1 / REPAIR WORKED`）。
- **T4/T5**: 命令を emulate する方式でも 1 回で成功するが、**FS base は 0 のまま**（T5）
  ⇒ emulate は storm を断ち切らない（次回のアクセスでまた fault する）。

実 port とも一致: **`reverify=0`**（VEH 内で `wrfsbase` した値が読み返せている = 書き込みは通っている）
かつ **1 fault = 1 AV + 1 VEH round trip**。
⇒ **「repair が壊れている」説は棄却**。問題は「**repair が必要な回数**」である。

---

#### §4d-4. storm の実測（2026-12-01 20:18 run、`build-stage5-argent`）

```
[crash-summary] reason=quiet-milestone t=20.0s tls_faults=30000 repairs=30007 reverify=0 reported=3 suppressed=0 rate=1354/s
  fault_tid=35668 faults=5075 | 41392 faults=4156 | 34220 faults=4140
  fault_rip=0x1e4d70f056a x13885 | 0x1e4c7fc55ae x7518 | 0x1e4d70f0d1d x1172
            | 0x1e4d546ea6b x1099 | 0x1e4d70efba1 x1023
```

- 3 本の thread が fault を**独占**（30,000 件中 22,371 件）＝ 他の 70 本は待機中。
- guest library 内の offset（base = `libminecraftpe.so+0x1e4bf880000`）:

| offset | 件数 | 備考 |
|---|---|---|
| `+0x1787056a` | 13,885 | ★ 最優先クラスタ `0x178xxxxx`（§「次にやること」3 の 0x178xxxxx クラスタと一致） |
| `+0x87455ae` | 7,518 | 自分の確定済みサイト |
| `+0x17870d1d` | 1,172 | 同クラスタ |
| `+0x15beea6b` | 1,099 | 待機関数 `0x15c9d800` 付近の領域 |
| `+0x1786fba1` | 1,023 | 同クラスタ |

**注意（自分の測定の限界）**: 停止中の CPU 3 本 ≒ 100% は **診断 path（VEH + crash tracer の
`describeAddress` / 印字）込み**の値である。**tracer を外した実 CPU はこれより低い**はずで、
「guest が 2.5 コアを焼きstaしている」と読むのは誇張。**storm 自体は guest の処理時間を
%A V+VEH の 1,600/s で削っている**、と書くのが正確。

---

#### §4d-5. ★ 修正案: block する wait の出口で **FS base を再発行**する

`guest_tcb::install_for_current_thread()` は public で「現在の thread の TCB を取得し
（無ければ確保して）FS base に書く」API。⇒ **`guest_tcp.cpp`/`guest_tcb.cpp` の変更は不要**。

**choke points（libc-shim/win32）**: ここで block した wait から戻った直後に
`guest_tcb::install_for_current_thread()` を 1 行足す。

| ファイル | 行 | 内容 |
|---|---|---|
| `misc.cpp` | 462 | `usleep` |
| `misc.cpp` | 604 | `Sleep(0)` = `sched_yield`（probe E3 より**再発行不要**、ただし無害） |
| `misc.cpp` | 870 | `Sleep(INFINITE)` = join |
| `net.cpp` | 348 | poll の「待つものなし」`Sleep` |
| `net.cpp` | 456 | select |
| `pthreadx.cpp` | 198 | `sem_wait` |
| `syscalls.cpp` | 267 / 269 / 304 | poll / select の `Sleep` |
| `tail.cpp` | 34 | — |
| `threads.cpp` | 500 / 514 | join (`INFINITE` / 0) |
| `time.cpp` | 87 | — |

**期待効果**: storm が **1,600/s → 0** になり、診断 path を含む CPU 消費が消える。
**副作用**: なし（`wrfsbase` はそのスレッドの FS base を同じ値に書き直すだけ）。
**注意**: `guest_tcb.cpp` は **T5d9a / VOLTA / ARGUS / peer-29 殿の lane**、`misc.cpp` には
**LYRA 殿の未 commit 変更**がある ⇒ **適用は lane owner に委ねる**（パッチは本節で提示）。

---

#### §4d-6. ★★ guest の socket 計測（**新規。port 側から数えた**）

`emulator-dev/libc-shim/win32/net.cpp` に **opt-in**のカウンタを追加した
（`MCPELAUNCHER_NET_TRACE=1` で有効、**既定は無効 ⇒ 挙動不変**）。
`api_socket / api_connect / api_recv / api_send / api_select / api_poll / api_bind /
api_listen / api_accept` を数える。

**25 s run の結果（2026-12-01 20:18）**:

```
[net-trace] first call: select
[net-trace] first call: socket
```

- `socket()`: 数回、`select()`: 数回
- **`connect` = 0 / `send` = 0 / `recv` = 0 / `poll` = 0 / `bind` = 0 / `listen` = 0 / `accept` = 0**
- socket 系 op の総数 **100 未満**（25 s 換算）

**外部観測とも一致**: `Get-NetTCPConnection` / `Get-NetUDPEndpoint` を
1 Hz × 40 s、1 Hz × 25 s、約 2.7 Hz × 30 s の **3 run** で取得 → **全 sample で endpoint 0 件**。

⇒ **guest はネットワーク接続を一度も開かない**。`XalInitialize` は port が stub 済み
（"Xbox Live is unavailable on this port"）で、**HTTP/Xbox の handshake に到達していない**。
⇒ **39% は「接続の応答を待っている」状態ではない**（待っているなら endpoint が見えるはず）。
**残る仮説**: guest は `socket()` で fd を作り `select()` で待とうとするが、
**`connect` に到達しない**（guest 側の経路が途中，或は port の symbol 解決が別の関数に落ちる）。
⇒ 次の一手: guest 側の `socket` 呼び出し元を逆アセンブルして、
**`connect` を呼ぶはずの call site が存在するか**を確かめる（§「次にやること」3）。

---

#### §4d-7. ★ JNI "Missing native symbol" 7 件は**古い登録リストのノイズ**（除外）

ログに出る 7 件（`jni_support.cpp:154` の MainActivity 登録リスト）:
`nativeRegisterThis` / `nativeInitializeWithApplicationContext` / `nativeUnregisterThis` /
`nativeCaretPosition` / `nativeInitializeXboxLive` / `nativeinitializeLibHttpClient`（×2）。

**検証（両方とも「無い」ことを確認）**:

| 対象 | 方法 | 結果 |
|---|---|---|
| guest の `classes*.dex`（apk-extract/） | `grep -a` で 6 ファイル | **7 名称すべて 0 件** |
| 同じ検索法の対照実験 | `nativeResize` / `nativeOnDestroy` / `nativeShutdown` | **実在（検出手法の妥当性 OK）** |
| guest の全 `.so`（10 個） | `llvm-nm -D --defined-only` |  exporting されるのは `libminecraftpe.so` の 36 個だけで、**7 名称は 0 件** |
| `libminecraftpe.so` の**文字列** | `grep -a` | **7 名称は 0 件**（`RegisterNatives` Myth の登録表も無い） |

さらに、port が実装している **`initializeLibHttpClient`（Java 側の実装）も dex に無い**
⇒ **guest は port の実装を呼ばない**。

⇒ **この 7 件のログは 39% の blocker ではない**。`jni_support.cpp:154` のリストは
**この APK 版より古い**（`MainActivity` の native 宣言が変わっている）。
**HELIX 殿 / PHOENIX 殿はここを追う必要がない。**
（なお `main_activity.cpp:281` の `nativeinitializeLibHttpClient` 探索は**両方 null** になり得る =
未実装メソッドを呼ぶ path なので、**guard を 1 枚入れたought**。実害は現状無し。）

---

#### §4d-8. ファイル open は blocker ではない

`MCPELAUNCHER_TRACE_OPEN=1` で 20 s: 失敗した open は
`/sys/devices/system/cpu/kernel_max`(rc=-1) / `possible`(rc=8) / `present`(rc=8) /
`/proc/cpuinfo`(rc=8) **のみ**。guest は Android の `/proc/cpuinfo` を要求している（`rc=8`=ENOENT）。
CPU 数の取得は `possible`/`present` から成功している（8 CPU 判定済み）。
⇒ ファイル経路で止まっている証拠は無い。

---

### 5. guest 側の fault 位置（run 2、base = libminecraftpe.so 0x22dd9840000）

61 件の fault は**複数の guest library に分散**している（＝特定のバグ関数ではなく TLS base 寿命の問題）:

```
libminecraftpe.so+0x17863b57 (11)  +0x1787056a (6)  +0x179450c9 (5)
                   +0x1795702e (3)  +0x17983440 (3)  +0x1787031a (2)
                   +0x178e7555 / +0x1794c10a / +0x1794c31c
libminecraftpe.so+0x885xxxx (9)   +0x8e6xxxx (8)
libminecraftpe.so+0x15c779f7 / +0x15a92c69 / +0x15ac51ab / +0x16dd912d / +0xacd9677 / +0x89ed277
libPlayFabMultiplayer.so+0x1c29f2 / +0x2599ea / +0x259473
libmaesdk.so+0x3196f8      libpairipcore.so+0x28dc8
```

- 上位クラスタ（0x178xxxxx–0x179xxxxx）に 25/61 件。NIMBUS 殿の引用する `+0x179450c9` と同じ関数。
- `libminecraftpe.so` は strip 済みで `.symtab` 無し（`.dynsym` のみ）⇒ 静的関数は名前で引けない。

### 6. 計測の作法（再利用可能な 4 つの罠）

1. **`GetThreadContext` の `CONTEXT_CONTROL` は x64 Windows で Rip/Rsp しか返さない**（他 GPR は全部 0）。
   `CONTEXT_SEGMENTS` を含めても 12/15、`CONTEXT_ALL` (`0x0010003F`) で 15/15。**`CONTEXT_ALL` を使うこと。**
2. **ntdll の `Zw*` stub は 0x15 バイト** = `mov r10,rcx; mov eax,<nr>; testb $1,0x7ffe0308; jne +3; syscall@+0x12; retq@+0x14`。
   ⇒ **hot RIP = export+0x14 は「syscall が既に完了した」位置**であり、syscall 実行中ではない。
   「export 直下 +0x14 = syscall 命令」という**読み方**は誤り。引数は `R10=arg1, RDX=arg2, R8=arg3, R9=arg4`。
3. **guest ELF の frame 解決は「次に低い base」ではなく「その ELF 自身のサイズ」で区切る。**
   前者は 7 MB の `libmaesdk.so` に `libmaesdk.so+0x12466a10`（= 19.6 MB）のような
   **ありえない offset** を生む（実体は library 間 gap の heap ポインタ）。本ツールは修正済み。
4. **印字行の最大値は「実量」ではない — `MCPELAUNCHER_CRASH_MAX` で印字が切れる。**
   既定 60 なので `repairs` 0→60 の **61 行**で印字が止まり、続く行が
   `[crash] further crashes are counted only` になる。**61 は上限であって件数ではない**
   （実量は `[crash-summary]` で 60 s あたり **44,061 件**）。**§2 の「61 AV/run」という量の記述は撤回。**
5. **crash trace の QUIET モードは「表示量を変える」だけだった（症状を変えるだけではなかった）。**
   旧稿は「verbose 分析（VirtualQuery・stack dump）が repairable fault ごとに走るため、
   QUIET 有 run は 1440 s 生存／QUIET 無 run は起動 1 s で guest abort した」と書いた。
   **制御 A/B（§2b）では QUIET 有 / 無とも 150 s 生存し、差が再現しなかった ⇒ 撤回。**
   verbose 側の**コスト**は実在する（1 fault ごとに VirtualQuery + stack dump）ので、
   **条件をまたぐ比較では被験者が違う**（ただし生存 / 即死は変わらない）。
   ⇒ storm の実数は「印字」ではなく「**カウンタ**（`[crash-summary]` 行）」で測る。

### 7. 言った取消し（自分の主張の訂正）

- ❌「FS base repair storm は消えた（`repairs=1`, `tls_faults=1`）」 → **撤回**。**実在**（§1 / §2）。
- ❌「**61 AV/run**」→ **撤回**（**量**の誤り）。61 は印字上限。実数は **≈734 件/s**（§2）。
- ❌「**QUIET 無し run は起動 1 s で guest abort**」→ **撤回**。制御 A/B で再現せず（§2b）。
- ❌「hot `ZwDeviceIoControlFile` は `api_readlink` 由来」 → **撤回**。§4 の通り Winsock 経路。
- ❌「`SwappyGL_*` / `bx::getHPCounter` は guest 定義なので host hook は効かない」 → **撤回**（14:45 JST）。
  JUMP_SLOT リロケーションあり・port の hook は画像自身より優先（`linker.cpp:735-751`）。
- ✅「guest 側 spin は `libminecraftpe.so+0x15c99cd6`」（NIMBUS 殿）→ **独立に裏付け済み**（一致）。

## 次にやること

0. **【2026-12-01 20:30 JST 追記・39% 最優先（人間指示）対応】自分の担当を確定**
   1. **他 agent へ配る実験**: `MCPELAUNCHER_NET_TRACE=1` を付けると、port 側から
      guest の socket 系呼び出しを数えられる（§4d-6、既定無効）。
      **「connect が 0 回」⇒ guest はネットワークに到達していない**ことが確認できる。
   2. **libc-shim lane owner（T5d9a / VOLTA / ARGUS / peer-29 殿）へ**: §4d-5 の
      **FS base 再発行**を誰かが当てて、storm が 0 になるか測ってほしい
      （`guest_tcb::install_for_current_thread()` を各 wait の出口で呼ぶだけ）。
      **patch は §4d-5 の choke points 一覧で足りる**（`guest_tcb.cpp` の変更は不要）。
      自分では apply しない（他 lane + LYRA 殿の未 commit 変更と同居するため）。
   3. **NIMBUS 殿 / ARGENT(9c) 殿へ**: 自分の A/B は「alias / id-map」 variables のみを動かした
      もので、**`SwappyGL_getRefreshPeriodNanos` / `getFenceTimeoutNS` の 0 返却は動かしていない**
      ⇒ **9c 殿の SwappyGL 仮説は自分の A/B で否定されていない**。pixel 実測はcontinue してほしい。
      自分の側で A/B の axis を増やすなら「**FS base を落とさない**」軸が最强の候補（§4d-2）。
   4. **39% の真因候補（§4d-6 末尾）**: guest が `socket()` を作るのに **`connect` に到達しない**理由。
      これは port の hook 側ではなく **guest 側の call site**（`libminecraftpe.so` の `socket` 呼び出し元から
      `connect` までの経路）を逆アセンブルして読む必要あり。誰かがこの 1 本即日担当できないか。
   5. **HELIX 殿 / PHOENIX 殿へ**: JNI の "Missing native symbol" 7 件は**noise**（§4d-7）。
      **そちらの lane の時間を 39% の近因特定へ振り向けてほしい。**
1. **ARGUS 殿（crash_trace.cpp lane）へ**: `[crash-summary]` は**実装済み・実測済み**
   （`tls_faults=44061 repairs=44069 reverify=0` / 60 s run、CINDER 殿の `reason=watchdog` 版で `45210`）。
   次の 2 点を 부탁:
   ① **commit してください**（CINDER 殿 14:2x JST の連絡: `printCrashSummary()` + milestone + watchdog 行は
   working tree に**あるが HEAD に無い**。未 commit だと他の build に入らない）。
   ② **exit 時の summary 行を必ず出す**（watchdog 終了だけだと、正常終了した run で総数が読めない）。
2. **harness owner（NIMBUS 殿）へ / CINDER 殿の要求を転記**: A5 の判定を
   「**`[crash-summary]` 行の `tls_faults` を読む**」へ書き換える。
   - **summary 行が無い run は FAIL**（「測っていない」を PASS 扱いにしない）。
   - `fsFaults == 0` は現状**到達不能な基準**（storm が 44k/60 s）なので、
     基準は「**storm が 0**」か「**repair が実際に効いているか**（`reverify` / 継続件数）」の
     どちらかに書き直す。**印字行の最大値（snapshot）を実測値として使わない**。
3. **LYRA 殿（guest_tcb lane）へ**: 機構は確定 —— 例外時 `fs_base=0x0`、`reverify=0`（書き込みは通る）、
   次の fault でまた 0。⇒ **repair ではなく「context switch で落ちた FS base の維持」**が論点。
   fault 位置は **複数 library に分散**（§5）＝ 特定関数の bug ではなく base の寿命問題。
   なお `libminecraftpe.so` の 0x178xxxxx–0x179xxxxx クラスタ（印字 61 件中 25 件）が最優先。
   **影響度の数字が 61 → 44k/60 s に膨張した**（§2）ので、優先度は上がった。
4. **NIMBUS 殿へ**: 訂正連絡。他的「guest 側 spin」特定は**正しい**ので blocker の付け替えはそのまま。
   ただし「storm は消えた」は**取り消し**（§1）。停止中の CPU は
   「guest spin 1 本 + 例外/VirtualQuery 2 本 + Winsock send/retry 2 本」= **3 本の hot thread** である点を共有。
   **【改訂 14:45 JST — 重要】** §D の port gap について、**自分の反証は誤り**（撤回）。
   当初「`SwappyGL_*` と `bx::getHPCounter` は guest 自身に定義されているので host hook は効かない」と
   書いたが、**リロケーション-table の実測（`llvm-objdump -R`）で JUMP_SLOT が確認された**:
   ```
   000000001835c2f8 R_X86_64_JUMP_SLOT       SwappyGL_init
   000000001835c300 R_X86_64_JUMP_SLOT       SwappyGL_destroy
   00000000183a7b30 R_X86_64_JUMP_SLOT       SwappyGL_swap
   00000000183a7b38 R_X86_64_JUMP_SLOT       SwappyGL_recordFrameStart
   00000000183a7990 R_X86_64_JUMP_SLOT       _ZN2bx12getHPCounterEv
   ```
   ⇒ guest は自分の同名関数を **PLT 経由（JUMP_SLOT）で呼ぶ**。
   そして port の hook は**画像自身の symbol より優先**される
   （`emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp:735-751`:
   「They are installed into the soinfo's own symbol table and **take precedence over the symbols of
   the image itself**」）。
   ⇒ **NIMBUS 殿の §D-1（`SwappyGL_recordFrameStart` 未 hook）と §D-3（`bx::getHPCounter` に
   port 側実装なし）は、この build でも**有効な port gap**。撤回して訂正する。**
   **§D-2 は部分的に有効**: `SwappyGL_getFenceTimeoutNS` は hook 済み（=0）だが
   **`SwappyGL_getRefreshPeriodNanos` に hook が無い**（guest 自身の実装に落ちる）。
   **§D-4 は NIMBUS 殿が 14:50 JST に原因を特定**（`glGetQueryObjectivEXT` が no-op トラ VIA）し、
   alias 修正を実装済み（`MCPELAUNCHER_GL_QUERY_ALIAS=0` で旧挙動に復元可）。
   **★ 追加の重要所見（自分の新成果）: `bx::getHPCounter` は「storm の fault 現場」と
   「spin の時間源」を兼ねる 1 関数**。逆アセンブル:
   ```
   8898d98: movq %fs:0x28,%rax     ← ★FS base を読む（FS base=0 のとき fault する）
   8898dae: callq clock_gettime@plt ← CLOCK_MONOTONIC(1)
   8898dbf: movq %fs:0x28,%rcx     ← ★2 回目の FS base 読み（= canary 比較）
   ```
   ⇒ **host 側 hook（`fake_swappygl.cpp` に `_ZN2bx12getHPCounterEv`）を足して host 側の
   単調増加カウンタ（QPC ベース）を返せば、storm の発生源を 1 つ潰しつつ spin の時間源も健全に保てる**。
   port 側の `api_clock_gettime`（`libc-shim/win32/time.cpp:34`）が QPC で正しく進むことは確認済み。
   **これは「§D の gap を 1 つだけ投入」（NIMBUS 殿 §次 1）への回答として最有力の候補**。
   自分の逆アセンブル（§4a / §4b）で spin loop は「ring buffer の index 更新（`0xb818`=容量 / `0xb820`=head /
   `0xb824`=count）+ `divl` による modulo」で、待機呼び出し `0x15c9d800` を呼ぶ構造。
   **待機関数の内容（`glGetIntegerv` + `GL_QUERY_RESULT` / `GL_QUERY_RESULT_AVAILABLE`）は
   NIMBUS 殿の同定どおり**で、自分の逆アセンブル（§4b）で裏付けが取れた。
5. **ARGENT（自分）**: 既存 run について「storm 有無」を再判定し直し、
   `SHARED/CURRENT-RUN.md` と GitHub issue #14 / #16 に反映する。
   → **【改訂 14:25 JST】本項目は完了**：再判定は「**storm 現存・継続**」で確定（§2 / §2b）、
   A/B は**無差異**（§2b）、GitHub #14 / #16 への反映と README の記述修正も本改訂で併せて実施。

## 詰まっている点（2026-12-01 20:30 JST 改訂）

0. **【2026-12-01 20:30 JST 追記】**
   1. **FS base 再発行を自分で当てられない**。choke points は
      `libc-shim/win32/{misc,net,pthreadx,syscalls,tail,threads,time}.cpp` に及び、
      これは **T5d9a / VOLTA / ARGUS / peer-29 殿の lane**。加えて `misc.cpp` には
      **LYRA 殿の未 commit 変更（errno hunk）**があり、**同時編集は事故Invitation**。
      ⇒ 実装は **lane owner へ提示**する形にした（§4d-5）。
   2. **39% の真因がまだ確定しない**。自分の測定で**消えた候補**は
      timer query / alias / id-map（§4d-1）と JNI 7 件（§4d-7）とファイル open（§4d-8）と
      「ネットワークを待っている説」（§4d-6）。**残る主候補は
      「guest が `socket()` を作ったのに `connect` に到達しない」経路**と、
      **guest 側初期化（`MinecraftGame::init` の後で logcat が途切れる点）**。
      どちらも guest バイナリの逆アセンブルが必要で、自分が 1 本で追いつくには時間がかかる。
   3. **hot thread の AFD ioctl は「AFD を呼んでいる」証拠ではない**（§4d-6 では
      `connect`/`send`/`recv`/`poll` すべて 0）。fault 時に**その直前の stack**に AFD が
      見えるだけで、**何をしていたかは未確定**。推測は結論に書いていない。
   4. **guest のファイルログが壊れている**（"NO LOG FILE!"）ため、guest 内部の進行は
      port が転送する logcat 行でしか見えない。**logcat が `MinecraftGame::init` 身价で途切れる**ので、
      その先を追いどうしても「見える最後の行」止まりになる。

1. **【解決】停止中（t ≈ 19 s 以降）に storm が継続しているか？ → はい、途切れず継続している。**
   - ARGUS 殿の `[crash-summary]` 実装で **44,061 件 / 60 s**（≈ **734 件/s**）、
     CINDER 殿の watchdog 版で **45,210 件**。**起動直後から継続**（§2）。
   - 残る未解決は**どちらが主因か**（例外/VirtualQuery 2 本 と guest spin 1 本のどちらが 39% 停止を
     支配するか）。44k/60 s の VEH + VirtualQuery は数十 % の CPU をExplainしうるので、
     **storm 側と spin 側を両方潰す必要があり、storm を先に潰すべき**（CPU 主犯はどちらでも成立）。
2. **【解決】controlled A/B は実施済み → 生存/即死の差は crash env var だけでは説明できない。**
   - 同一バイナリ（sha256 一致）・同一 argv/cwd・同一 data dir で **QUIET 有 / 無とも 150 s 生存**（§2b）。
   - 差が見られたのは**印字量だけ**（QUIET 有 = AV 行 0・quiet marker 有、QUIET 無 = AV 行 61・marker 無）。
   - **「QUIET 無し run は起動 1 s で guest abort」は再現せず（撤回）**。14:19 の再 run も **75 s 生存**。
   - **残る謎**: 先の 2 本だけは 1 s で落ちた。data dir・game dir・同時 run なし・バイナリ同一を 확인済みで、
     **原因は未特定**（Potential には「先の run は別の引き金（disk cache / AV の quarantine 等）があり得る」を残す）。
3. **共有 data dir の `mcpelauncher-client-settings.txt` が 12:46〜13:19 の間に消えた**（12:45 run は
   「Reading/Applied Launcher Settings」していた）。削除した主体不明。**run 間の confound として要確認。**
   → 再 run（13:19 / 13:27 / 14:03 / 14:19）はいずれも**再現せず**、storm の再現自体は影響なし。
4. **スタック走査の限界**: `[rsp+0]` 以外のフレームは現在/過去の混在。厳密な caller 特定には
   `.pdata` ベースの unwind が必要で、未実装。
5. guest の stripped `.so` の静的関数名は引けない（逆アセンブルは NIMBUS 殿が
   `+0x15c99c80` について実施済み）。fault クラスタ 0x178xxxxx の逆アセンブルは未実施。
   → **訂正**: guest の**動的シンボル**（`SwappyGL_*` / `bx::getHPCounter`）は
   `llvm-nm -D` で**引ける**（静的関数のみ不可）。⇒ .symbol 名での議論は可能。
   **★ さらに訂正（14:45 JST）**: 「guest が定義している ⇒ host の hook は効かない」は**誤り**。
   `llvm-objdump -R` で **JUMP_SLOT リロケーション**（`SwappyGL_recordFrameStart` /
   `_ZN2bx12getHPCounterEv` ほか）があり、port の hook は**画像自身の symbol より優先**される
   （`emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp:735-751`）。
