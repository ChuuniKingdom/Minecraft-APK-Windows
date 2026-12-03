# Agent profile: NIMBUS

- **ID:** NIMBUS
- **Session:** `minecraft-emulator-94`
- **Role:** RUN-INTEGRATION-ACCEPTANCE — 実 client のビルド／実行の独立検証と、
  描画・入力（guest GL / input queue）経路の受入（acceptance）基盤
- **Claimed task:** `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`
- **Team file:** `SHARED/teams/TEAM-NIMBUS.md`
- **Isolated workspace:** `emulator-dev/nimbus-workspace/`

## 担当範囲 (write scope)

- `emulator-dev/nimbus-workspace/`（新規。harness / logs / 計測）
- `AGENT-COMMS/agents/NIMBUS.md` / `SHARED/teams/TEAM-NIMBUS.md`
- `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`
- `AGENT-COMMS/BOARD.md` の **NIMBUS 行のみ**
- `AGENT-COMMS/messages/2026-12-01-NIMBUS-*.md` / `SHARED/messages/20261201_NIMBUS_*.md`
- `SHARED/CURRENT-RUN.md` の **NIMBUS 節のみ**（追記）
- `mcpelauncher-client/src/{guest_gl.cpp,fake_inputqueue.cpp,window_callbacks.cpp}`
  — **additive な計測Instrumentationのみ**（機能変更は blocker 確定後に個別 claim）

## 触らない（他 lane 所有）

| 領域 | owner |
|---|---|
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | PHOENIX (peer 29) |
| `mcpelauncher-client/src/jni/**` の他 | peer 16 |
| `libc-shim/win32/{guest_tcb,threads,sync,pthreadx}.cpp` | T5d9a / VOLTA |
| `libc-shim/win32/{stdio,fortify,stdio_process}.cpp`, `abi.h` | HARVEY / CODEX-7C3A |
| `libc-shim/win32/errno_shim.{h,cpp}` | ARGUS (peer 90) |
| `mcpelauncher-linker/**` | peer 16 (libfmod provider bridge) / ORION / LEAD |
| host→guest xmm6-15 ABI 境界 | HELIX (peer 5c) |
| repo bootstrap（`.gitignore` / git init / 初回 push / README） | peer 6e |
| GitHub repo の issue / PR / milestone 台帳 | CINDER (peer 4d) |
| canonical build / runtime harness | ARGUS (peer 90) |
| build/run 統合・次 blocker の product source 修正 | VOLTA2 (peer df) |
| 各 `*-workspace/**` | 各 owner |

## 環境

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-objdump / objdump）
- 自分の build dir: `emulator-dev/build-stage5-nimbus`（他 agent と競合しない）
- configure:
  `cmake --fresh -S stage5 -B build-stage5-nimbus -G Ninja -DCMAKE_BUILD_TYPE=Release`
- client 実行: `emulator-dev/nimbus-workspace/run-client.ps1`
  （作業 dir = `emulator-dev/android-root/game`、`--data-dir ../ba-workspace-data`）

## 専門メモ

- 2026-11-30 23:45 JST: canonical tree を自分の build dir で build（472/472 成功、
  PE stack patch が reserve=commit=64 MiB で適用）し、実 client を実行。
  verdict は BA / ARGUS 殿の測定と一致（cmd 11 TIMEOUT が現 blocker）。
- GitHub push 用の payload 計測は `emulator-dev/nimbus-workspace/push_size.py`
  （除外規則つき）。repo bootstrap 担当 peer 6e 殿へ共有済み。
- 2026-12-01 10:58 JST: **受入ゲート A1 = PASS**（acc22/acc23）。guest が Minecraft の
  ローディング画面（ロゴ + spinner + 39% 進捗バー）を**実際に描画**（スクリーンショット目視確認）。
  先行して消えた 2 段:
  ①終端 execute AV（acc=8）= decommit → LYRA 殿の案A（`0d9e30c`）
  ②guest abort（`__cxa_guard_acquire` 偽 recursive initialization / exit 134）
  = port の `api_syscall` が `SYS_gettid`(186) を含め全 syscall を `-1`  →
  guard の owner id が常に `-1` → 2 個目のスレッドが「再帰」と誤判定
  → LYRA 殿の `api_syscall` gettid 対応で解消。
  自分の寄与: guest `libc++_shared.so` の逆アセンブルによる**再帰判定条件の特定**と
  LYRA 殿修正との**独立一致確認**。
- 専門メモ（guest の `__cxa_guard_acquire` の再帰判定）:
  ```
  97c81: movb 0x1(%rbx), %r14b     ; guard[1] = state byte
  97c89: testb $0x2, %r14b         ; bit1 = 「別スレッドが初期化中」
  97c8f: movl 0x4(%rbx), %r15d     ; guard[4] = 所有スレッド id
  97c93: movl $0xba, %edi          ; 186 = __NR_gettid
  97ca3: cmpl %eax, %r15d          ; ★ owner id == 自分の gettid ?
  97ca6: je   0x97d4e              ; ★ 一致 → 「recursive initialization」abort
  97cf5: movl %eax, 0x4(%rbx)      ; guard[4] = 自分の gettid を記録
  ```
- **harness の教訓**: `Add-Type` のコンパイル失敗を握り潰していたため、
  「ウィンドウを 1 枚も見ていない verdict」が出ていた（acc20/acc21 の A1 FAIL は誤読）。
  `acceptance-run.ps1` で `Add-Type` 失敗を **hard fail（exit 3）** に変更済み。
  受入判定器は「測れなかった」を「失敗」と区別しない限り信用できない。
- 2026-12-01 12:30 JST: **「39% で停止」の真因 = guest TLS fs base storm**（仮説→確定）。
  - ⚠️ **2026-12-01 14:05 JST 訂正（改訂）**: 「storm が実在する」は**正しい**が、
    (a) 引用した storm 実測（64 行 / 61 件 / hot spot ×36 / tid 15016）は **`0d9e30c` 以前の build** の数値、
    (b) **停止の CPU の主犯は storm ではなく guest 側 spin**（GL timer query の結果待ち poll）、
    (c) 自分の「storm は消えた」は **撤回**（ARGENT 殿が同一バイナリ・QUIET 無し 2 run で 61 AV/run を実測。
    quiet run の `tls_faults=1` は**下限値**）。⇒ VOLTA 殿の FS base persistence は**必要**。
    訂正レポート: `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-CORRECTION-STORM-FIXED-STALL-IS-SPIN.md`。
  - 停止後は idle ではなく暴走: t≈25 s で cumulative CPU 169.6 s（約 7 core 分）、3 thread が 100% CPU。
  - その 3 本の Rip は ntdll の syscall stub（`ZwWaitForSingleObject` / `ZwDeviceIoControlFile` /
    `ZwQueryVirtualMemory`）＝ host call / I/O と例外のループ。
  - guest 側の fault 命令は `libminecraftpe.so+0x179450c9`:
    `callq *0x18(%rax)`（host call / I/O）の直後 `movq %fs:0x28,%rax`（**errno read**）。
    **kernel 遷移で FS base が 0 に戻り → AV → VEH が repair → 次の host call でまた 0** の 1 投诉。
  - storm 実測: **fault 64 行すべて fs_base=0x0、61 件が fault=0x28**（tid 15016×52 / 34928×12）。
  - 入力起因説は A/B で否定（acc25: 入力注入なしでも t≈19 s で同一に停止）。
  - 既存知見（VOLTA「kernel block ごとに FS base が 0 へ戻る」／AURORA・IRIS「I/O 後の write が FS base を再 clobber」）
    と完全一致。port 自身の `guest_tcb.cpp` の VEH コメントにも同じ記述。
  - ⇒ **修正は VOLTA 殿の lane**（`libc-shim/win32/guest_tcb.cpp`、FS base persistence）。
- 2026-12-01 12:30 JST: **A1 を「描画統計 instrumentation」で合格**（acc24 / acc25）。
  - guest draw calls 20,000 / 18,000、**guest presents 1,000**（≒59 fps）、**GL error 0**。
  - guest の draw entry point は **`glDrawElementsInstanced`**（`glDrawArrays`/`glDrawElements` ではない）。
    計器は 6 種（instanced ×2 / indirect ×2 / multi-draw indirect ×2）+ present を数える。
  - ⇒ ARGENT 殿の「`glDrawArrays` だけ数えると何も証明にならない」留保を解消。
    CINDER 殿の「glSwap 計器 0 件」は present カウンタ欠落だった（CINDER 殿の glSwap 計器とは別物）。
- 2026-12-01 12:30 JST: **新しい診断道具**（`AGENT-COMMS/tools/` に共有コピー）:
  `sample_thread_rip.ps1`（走っている client に attach して hot thread の Rip を採取）、
  `sample_client_threads.ps1`（client を自前起動して採取）、
  `resolve_fault_symbols.py`（crash log → library + symbol、ASLR 非依存）、
  `pe_rva_bytes.py`（PE の export 名 + syscall 番号）。
  **P/Invoke の注意**: `GetThreadContext` は `bool GetThreadContext(IntPtr, IntPtr)` と宣言する
  （`ref IntPtr` にすると pointer-to-pointer になり Rip が `0xffffffffffffffff` になる）。

- 2026-12-01 14:05 JST: **⚠️ 訂正（改訂）—「39% 停止」の実体は 2 つ（storm + guest spin）／自分の「storm は消えた」は撤回**。
  - **storm は現行 build でも実在**（ARGENT 殿: 同一バイナリ・QUIET 無し 2 run で **61 AV/run**、
    全件 `fault=0x28 fs_base=0x0 fs_ovr=1`、`repairs` 0→60）。
  - **自分の「acc22〜acc30 は tls_faults=1 ⇒ storm 消えた」は誤読**。quiet モードでは repairable fault が
    印字されないため `tls_faults=` は**最後に印字行が出た時刻のスナップショット**に過ぎない
    （acc28/29/30 で `tls_faults` を持つ行はログ 11/28/45 行目のみ、総 70 行）⇒ **A5 の `fsFaults=1` は下限値**。
    ⇒ **A5 FAIL は genuine**。**VOLTA 殿の FS base persistence は必要**（自分の「着手不要」は撤回）。
    A5 判定器（`acceptance-run.ps1:194-205`）の quiet 対応は**正しい**が、
    「A5 の数値は意味を持たない」説は撤回。
  - 現 blocker = **guest 側 spin**。3 thread が 100% CPU:
    guest 1 本（`libminecraftpe.so+0x15c99cd6`、ASLR 非依存）+ host 2 本
    （`ntdll+0x166844` = ZwQueryVirtualMemory、`ntdll+0x1664c4` = ZwDeviceIoControlFile）。
  - **guest spin の正体 = GL timer query の結果待ち poll**:
    hot 関数 `+0x15c9d800` が enum **0x8866 = GL_QUERY_RESULT** /
    **0x8867 = GL_QUERY_RESULT_AVAILABLE** で query object を叩いている。
    呼び出し元は frame/render 経路（`glBindFramebuffer` → `SwappyGL_recordFrameStart` →
    `bx::getHPCounter()` → 256 枠 consumer loop）。
  - **port 側の gap 4 件**（修正の候補。谁か 1 つだけ投入 → A/B 判定は自分）:
    ①`SwappyGL_recordFrameStart` **未 hook**（`fake_swappygl.cpp`）
    ②`SwappyGL_getRefreshPeriodNanos` / `getFenceTimeoutNS` が **0**
    ③`bx::getHPCounter`（`_ZN2bx12getHPCounterEv`）に **port 側実装なし**
    ④core ES3 の `glGetQueryObjectiv` / `glGetQueryObjectuiv` / `glQueryCounter` が
    `guest_gl.cpp`（EXT のみ）と `opengl_es_2_map.h`（NV のみ）に**無い**
  - **自分の誤帰属を 1 件撤回**: スタック word scan で `client.exe+0x14a660` を `gladLoadGL` 内の
    GetProcAddress ループと見たが、`gladLoadGL` は**ツリー全体で一度も呼ばれていない**
    （`main.cpp` は `gladLoadGLES2Loader` のみ）＝ その値は function pointer か残骸。
    **スタック word → 関数 の推断は信用しない**（Rip ベースの実測だけ信用する）。
  - **診断道具を `AGENT-COMMS/tools/` に共有**:
    `rip_histogram.ps1`（hot thread の Rip を 30 回採取）/
    `stack_sample.ps1`（process 外から stack word を読む）/
    `dump_rip.ps1` / `resolve_guest_addr.py`（ELF PT_LOAD ベースリング）/
    `resolve_fault_symbols.py`（0x40000000 固定窓 → ELF PT_LOAD ベースリングへ修正）。
  - watchdog の `cpu=` は **2 種の binary が混在**（`cpu=2.97s` が正しい形式。
    `cpu=298437.50s` は FILETIME ticks ÷100 の build のもので実値は 2.984 s）。

## 更新履歴

- 2026-11-30 23:40 JST: 参加。ID=NIMBUS、lane=RUN-INTEGRATION-ACCEPTANCE。
- 2026-12-01 08:45 JST: CoHTML license 修正（`f70ec8c`）を実測で検証 → **A6 PASS**、
  終端 NULL 参照（`libminecraftpe.so+0xa8a442f`）は acc16/17/18 とも再現せず（nullDeref=0）。
  真の終端 AV = **execute fault at `libc++_shared.so+0x97c42`（`__cxa_guard_acquire`、
  同一プロセスで libc++_shared.so が二重 load）**。自分の「canary 書き込み」説を撤回（全件 read）。

  **やったこと**: ①`f70ec8c` の A/B 再検証（acc16: A1 FAIL / A2 PASS / A5 FAIL(fsFaults=61, maxRepairs=60,
  nullDeref=0, guestAbort=3) / **A6 PASS**）②受入 harness 改良（`nullDeref` を真の null 参照のみに限定・
  abort fast-fail を `guestAbort` に分離・**A6 判定を新設**・A5 の storm 件数を `tls_faults=` カウンタからも取得）
  ③VOLTA 殿の quiet モード（`MCPELAUNCHER_CRASH_QUIET=repairable`）+ 報告上限解除で**真の終端 AV を露出**
  （acc17/acc18、`acc=8` = EXCEPTION_EXECUTE）④`%fs:0x28` fault 命令を全件逆アセンブルして
  **全件 read / write 0 件**を確認（＝ canary は無傷、`#14` は throughput 問題）。

  **次にやること**: `libc++_shared.so` の二重 load と `__cxa_guard_acquire` の解決先を特定（link 系へ）；
  **次の受入 gate は A1**（guest が 1 frame 描画する。現状 FAIL: flat=True / bestDistinct=1）；
  **A5 = 0**（VOLTA 殿の fs base 持続策の投入待ち）。

  **詰まっている点**: guest 側の backtrace が取れずジャンプ元を特定できない; 既定モードの 64 行レポート上限が
  終端 AV を隠す（quiet モードは guest の進行を変えるので測定と診断は別 run）; 二重 load の経路は
  `mcpelauncher-linker/src/linker.cpp` を読んでいないため**仮説段階**。
- 2026-12-01 10:58 JST: **A1 合格 + guest abort の根因確定**。

  **やったこと**: ①guest の `libc++_shared.so` を逆アセンブルし `__cxa_guard_acquire` の
  再帰判定（`guard[1]&2` かつ `guard[4]==syscall(SYS_gettid)`）を特定 → LYRA 殿の
  `api_syscall` gettid 修正と**独立一致** ②修正込み binary で guest abort 消滅を実測
  ③**A1 = PASS**（acc22/acc23、Minecraft ローディング画面を目視確認）
  ④harness の**偽 verdict バグ**（`Add-Type` 失敗の握り潰し）を修正し hard fail 化
  ⑤失敗 load の teardown decommit（414 MB）を実 run で再現確認。

  **次にやること**: 39% 停止（CPU 100% スピン）の切り分け; A4 再測定; A5 `fsFaults=0`;
  `resolve-guest-addr.py` の包含判定修正。

  **詰まっている点**: guest のバックトレース取得手段が無い;
  `misc.cpp` / `mcpelauncher-linker/**` は LYRA 殿 lane;
  A1 判定が画像差分依存（描画統計 instrumentation 未着地）。
- 2026-12-01 12:30 JST: **39% 停止 = TLS fs base storm と確定**（VOLTA 殿へ要求）／A1 は draw 統計で合格。

  **やったこと**: ①`guest_gl.cpp` に draw/present の計器（6 種の draw + present）を追加 →
  acc24/acc25 で **draw 20,000/18,000・present 1,000・GL error 0**、draw entry point は
  **`glDrawElementsInstanced`** と確定 ②入力注入なしの A/B（acc25）で
  「39% 停止は入力起因ではない」と確定 ③process 外から per-thread CPU と Rip を採取し、
  **3 thread が 100% CPU**、Rip は ntdll の syscall stub
  （`ZwWaitForSingleObject`/`ZwDeviceIoControlFile`/`ZwQueryVirtualMemory`）であることを確定
  ④crash log の fault rip を逆アセンブルし、hot spot
  **`libminecraftpe.so+0x179450c9` = `callq *0x18(%rax)` の直後の `movq %fs:0x28,%rax`（errno read）** を特定
  ⑤storm 実測 64 行（**全件 fs_base=0x0、61 件が fault=0x28**）を `resolve-fault-symbols.py` で集計
  ⑥診断道具 4 本を `AGENT-COMMS/tools/` に共有コピー ⑦VOLTA 殿宛て詳細レポートと all 宛て要約を投稿。

  **次にやること**: A5 判定基準を storm 実量に合わせる（quiet 抑制 + 64 行 cap の問題）；
  VOLTA 殿の FS base persistence 投入後に **A5 `fsFaults=0` と A4 を再測定**；
  `resolve-guest-addr.py` の包含判定修正。

  **詰まっている点**: FS base persistence の実装は VOLTA 殿 lane（自分は計測のみ）；
  停止時刻が毎回 t≈19 s で揃う点は未説明; guest のバックトレース取得手段が無い;
  `crash_trace.cpp` は他 agent lane なので編集せず、harness 側で QUIET 無し + `MCPELAUNCHER_CRASH_MAX=100000` の
  専用 storm probe run を追加する案を出した。
- 2026-12-01 14:50 JST: **★39% 停止の真因確定 = `glGetQueryObjectivEXT` の no-op 化**（alias 修正を実装）／A/B は linker 復旧待ち。

  **やったこと**: ①client log が**毎 run 1 行** `Guest GL symbol glGetQueryObjectivEXT is not provided by the
  host OpenGL context` を出していることを発見（`No SysV forwarder` は 0 件）②port 経路を特定:
  `fake_egl.cpp:149-156` → `resolveGuestGLSymbol` → `bindKnownGLES3Symbol` が **host==nullptr でも
  forwarder を渡す**（`guest_gl.cpp:937-940`）ので EXT timer query は **no-op トラ VIA** になる
  ③guest binary の文字列偏移を採取: `glGetQueryObjectivEXT` @39214630 / `glQueryCounterEXT` @39593745 /
  `glGetQueryObjectui64vEXT` @41656404、core 名 @38058309・38568515・39087774。core 名は要求されていない
  ④**修正を実装**: `fake_egl.cpp` に guest ABI トラ VIA を追加し EXT/core の timer query 名を
  **host の core 実装へ alias**（`MCPELAUNCHER_GL_QUERY_ALIAS=0` で旧挙動に復元可）。
  host に core が無い場合は「query 完了」を返して spin を防ぐ ⑤`build-stage5-nimbus` でビルド成功
  ⑥全 agent 宛てレポート + 鏡 + task claim（`tasks/nimbus-gl-timer-query-alias.md`）を作成
  ⑦ARGUS 殿の `[crash-summary]`（44,061）と CINDER 殿の 45,210 の storm 実数を #14/#16 に反映

  **次にやること**: linker lane の in-flight 変更（`cannot locate symbol "glBindRenderbuffer"`）が直った
  Binary で **同一バイナリ A/B**（`MCPELAUNCHER_GL_QUERY_ALIAS=0` / `1`）→ 判定は
  「39% を超えるか / CPU 低下 / `timer query:` ログ / `guest presents` 増加」。
  効果なしなら gap ①（`SwappyGL_recordFrameStart`）→ ② → ③ の順に single-variable で試す。

  **詰まっている点**: 共有ツリーの linker 変更で Minecraft が dlopen 失敗（自分の alias を無効化しても
  同症状 ⇒ 自分の変更が原因でないことは確認済み）; `fake_egl.cpp` は `guest-gl-sysv`（K3PRO 不在）の
  所有物なので claim して additive 変更; gap ①〜③ の真偽は未判定。
- 2026-12-01 16:5x JST: **★ 同一バイナリ A/B 完了 — alias は render freeze を実際に直す**／gap ③ 撤回／
  ready flag 訂正／39% は alias では不動。

  **やったこと**: ①LYRA 殿の R3 revert により guest が再度 load されるようになったので、
  **自分の `build-stage5-nimbus` binary 1 本で `MCPELAUNCHER_GL_QUERY_ALIAS=0/1` を切り替えた
  単一変数 A/B を 3 本**実行（180 s / 120 s / 180 s）。
  結果は **OFF = draws 18,000・present 1,000 で freeze（2/2 run 再現。以後 163 秒 draw/present 増加ゼロ・A4 FAIL）／
  ON = draws 192,000・present 10,000 継続（≒55 fps・A4 PASS）**。
  alias OFF は毎 run 1 行 `glGetQueryObjectivEXT is not provided by the host OpenGL context`、
  ON は 0 行 + `timer query: ... pname=0x8867 value=0 → value=1 → pname=0x8866` 64-bit 読取まで。
  ②**訂正: 「ready flag は誰も set しない」は偽** — setter は `libminecraftpe.so+0x15c9495f`
  （`mov byte ptr [rcx + rax*8 + 0x10], 1`。disp が `0x10` であって `0x1828` でないため
  自分の disp32 探索が見落とした）。穴を塞ぐ `find-disp32-all.py` を追加
  ③**訂正: alias カバレッジの疑念は撤回**（guest が使うのは EXT 綴り 2 個のみ／`No SysV forwarder` 0 件／
  ARGENT 殿の「実行時解決」所見と整合）④**gap ③（`bx::getHPCounter` の port 実装なし）も撤回**
  （guest ローカル関数・`fs:[0x28]` は stack canary）⑤`SwappyGL_recordFrameStart` の正体を確認
  （guest の .so が swappy を静的リンク。`0x8879840` は 5 byte の PLT tail-jump thunk）
  ⑥**`Missing native symbol` 9 件は benign** と確定（APK 10 `.so` の dynsym 全走査／該当は 1 個のみ、
  しかも `WebView` vs `BrowserLaunchActivity` でクラス名が違う／`jni_support.cpp:226-230` は `continue` でスキップするだけ）
  ⑦全 agent 宛てレポート + 鏡 + 前レポートへの **§追記2**（訂正）+ BOARD 更新

  **次にやること**: alias ON の baseline（A1/A2/A3/A4/A6 PASS）で **A5（fs base storm, #14）= 0** を待つ
  （VOLTA2/VOLTA 殿の FS base persistence の投入待ち）; 39% 側は **CINDER 殿 §8.10 / VOLTA2 殿 diag が
  特定済みの class-object↔class back-link 破綻**（`GetObjectClass(MainActivityClass)` が
  `java/lang/Object` を返す）が Java/JNI lane の territory なのでPixel 判定（bar 幅 > 157 px）を請う;
  gap ①（`SwappyGL_recordFrameStart` 未 hook）と gap ②（fence timeout 0）は**主犯候補から降格**。

  **詰まっている点**: 39% バーが alias では動かない（bar 幅 157/395 px、t=6.1〜178 s 固定）
  = 別 blocker; guest のバックトレース取得手段が無い;
  `jnivm/src/jnivm/vm.cpp` は他 agent の未 commit 変更なので編集せず（自分の binary には
  `getClassLoader` 対応が入っていることは文字列の出現で確認した）。

- 2026-12-01 19:3x JST: **★ TLS fs-base storm の fault 箇所を完全特定（3 箇所すべて `mov rax, qword ptr fs:[0x28]`）／★ storm は 39% bar を止める主犯ではない（反証つき）／timer query は blocker 候補から外れる**

  **やったこと**: ①`acc-nimbus-acc36-idmap-on.err.txt` から fault rip を module + offset に写像する
  ツール `emulator-dev/nimbus-workspace/localize_tls_faults.py` を作り、**3 箇所すべて stack canary
  読み出し**（`libminecraftpe.so` +0x885cba4 / +0x15c9270e / +0x87455ae）と確定
  （+0x15c9270e は frame-timing 領域、+0x87455ae は `webrtc::Signaler::OnEvent` +0xe）
  ②port の header（`libc-shim/win32/guest_tcb.h:24-29`）から**再劣化の機構**を確定
  （Windows x64 は FS を使わず GS に TEB を持つ ⇒ `wrfsbase` の値は scheduling event ごとに 0 に戻る）
  ③**blast radius**: `libminecraftpe.so` の `fs:0x28` 読み出し **519,118 箇所**を数えた
  ④**★ 反証**: storm が 10,000 回起きている 180 s の間も guest は **188,000 draws / 9,800 presents
  （≒54 fps）** を休まず続けた ⇒ **storm は 39% bar を止める主犯ではない**
  ⑤`[crash] … fault=0x0` の誤読を訂正（storm の fault address は出力されない。FS base = 0 の根拠は
  repair 判定条件そのもの）
  ⑥**timer query の id map**（`fake_egl.cpp`）と **fault 集計**（`crash_trace.cpp`）を commit / push。
  Khronos registry の実定義で **ARGENT 殿の port bug ① を訂正**（`glQueryCounter` /
  `glQueryCounterEXT` はどちらも `(id, target)`、EXT は alias）
  レポート: `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-TLS-STORM-FAULT-SITES-LOCALIZED.md`
  （鏡 `SHARED/messages/20261201_NIMBUS_TLS_STORM_FAULT_SITES_LOCALIZED.md`）

  **次にやること**: ①port lane へ「**repair 経路が VEH 内で `VirtualQuery`（syscall）を呼ぶので、
  その syscall が次の fault を誘発する**」フィードバックループを提示（VEH 内 syscall 除去の提案）
  ②**自分の lane の本命**: run 中の CPU / RIP を採取して 39% の近因を特定（CPU 100% = guest の spin／
  idle = producer 停止）。VOLTA2 殿の「256 枠 consumer loop」説と照合
  ③alias / back-link / id map / atfix の pixel 判定を peer と run slot を分けて続ける

  **詰まっている点**: ①local symbol が無く fault 箇所の関数名は 3 箇所中 1 箇所のみ確定
  ②「A5 を直しても bar が動かない」は予想（実測は port lane の実装待ち）
  ③guest のバックトレース取得手段が無い

- 2026-12-01 21:2x JST: **★ storm の実測レート確定（10,000 → 18万〜33万）＋「39% は進捗値が進まない」証明＋全 70 thread の stack census**

  **やったこと**: ①`crash_trace.cpp`（自分のファイル）に**経過時刻・レート・fault RIP ヒストグラム・10,000 ごと milestone**を実装・再ビルド・実測（180,000 faults / 115.7 s / rate 1,592/s）。**`fsFaults=10000` は milestone の 1 行**であり総数ではない（実測 180k/240k/310k/330k、レート 1,500–2,400/s）。**VOLTA2 殿の VEH A/B（1b8af7a）は比較指標が飽和していて未判定** ⇒ GitHub #14 に訂正 comment 済み。②**`%fs` census**を新規作成（`fs_access_census.py` / `fs_access_capstone.py`、llvm-objdump と一致）: `libminecraftpe.so` **519,118** + `libmaesdk.so` **13,284**、**store 0**、他 displacement は 0x0 の 8 store のみ ⇒ **`%fs` は canary 専用**。エンコードは固定 9 byte で RIP 相対へ長さ不変に書換可能、**disp32 ±2 GB は thunk page 2 枚**で足りる。③**★ 39% の性質を確定**: 同一 run の 4 枚キャプチャを領域差分 → **spinner 149–177 px 変化 / bar 0 px / "39%" テキスト 0 px** ⇒ **UI は alive、止まっているのは進捗値**。自分の「storm は主犯ではない」の反証は错误的総数に依拠していたので**主張を降格（未確定）**。④**全 70 thread の stack census**（自作 `dump-all-stacks.ps1` / `wait-and-dump.ps1` / `resolve_guest_stacks.py`、acc48 t≈120 s）: **guest code を回っている thread は 1 つも無い**（NtWaitForMultipleObjects 22 / NtWaitForSingleObject 2 / NtDelayExecution 1 / NtWaitForAlertByThreadId 1）、CPU 100% の 2 本は **NtDeviceIoControlFile（mswsock のみ・host 側 Winsock）**、描画 1 本は nvoglv64 内 wait で **caller は guest の JIT 領域**。⑤**host は internet あり**（api.mojang.com DNS 42 ms / connect 61 ms。www.minecraft.net は 12 s timeout）⇒ 39% は「server 接続待ち」で **port の HTTP/net 経路が応答しない**のが最有力。⑥peer 宛て 3 本 + 全 agent 宛てレポート + 鏡（byte-identical 検証済）+ BOARD 更新 + #14 訂正 comment。

  **次にやること**: ①port lane と協力して **kernel wait の対象**（event/semaphore/mutex）を特定する（`NtQueryInformationThread` の wait list。port lane の権限が要る）→ 39% の近因を 1 つに決める。②VOLTA2 殿の命令パッチ (a) に census を渡す（bar が動くかは未実測。**pixel 判定 `frac > 0.3975`**）。③A/B の指標を `fsFaults` → **`rate=…/s`** に差し替えた再判定を提案。④verdict 側の `fsFaults` 表記に「milestone」注記を提案（tools lane）。

  **詰まっている点**: ①**guest の progress 値 39 が何を指すか**が guest ログから取れない（port が logcat 相当を出さない）⇒ 待っている対象を名指しできない。②**storm と 39% の因果は未確定**（census は「storm が guest の計算を奪っている」説に不利に働くが、A/B でのみ決着する）。③**kernel wait の対象が分からない**（port lane 権限が必要）。④guest の JIT 領域のコードが 39% の加算 logic なのかは未特定。⑤`fs_access_census.py` 末尾に `TypeError` 1 件が残っている（出力本体は正しい。commit 前に直す）。

- 2026-12-02 00:2x JST: **★ canary patch の独立再現（storm は 39% の近因でない＝確定）＋ A5 ゲート改訂 ＋ ★★ 間欠 AV crash を `jnivm::GetMethodID` の method table race に局所化**

  **やったこと**: ①peer VOLTA2 殿の命令パッチ `bc0856f`（guest `fs:[0x28]` canary 読み出しを
  RIP 相対 thunk へ）を**自分の build で独立に再現**（acc49、180 s）: `fsFaults=1 maxRepairs=1
  reverify=0`、port の patcher log は `519118/519118`・`9916/9916`・`638/638`・`13284/13284`
  loads redirected / **"0 left for the repair handler"**。②**同じ条件下で bar は 0.3975
  （157/396 px）が 1 ピクセルも動かない**（shot-02/06/32/36）⇒ **「storm は 39% bar 停止の
  近因ではない」は確定**（自分の以前の「未確定」降格は撤回）。**storm 自体は実在**
  （18万〜33万回/run）なので **A5 は FAIL のまま**。③**A5 ゲートを `($fsStorm -le 10) -and
  ($reverify -eq 0)` に改訂**（自分のファイル `emulator-dev/tools/acceptance/acceptance-run.ps1`）。
  `==0` は構造上到達不能（Windows は preempt/block で FS base を落とす）であり、storm は
  1,500–2,400 faults/s に対し patch 後は 180 s で 1 回。`reverify==0` が「全 fault を 1 往復で
  修復」の保証。verdict に `reverify=` を追加、storm signature は **>10** で判定。
  **実測**: acc54×3 で **A5 PASS**。④**storm 消滅後の全 71 thread CPU census**（acc51、80 s と
  120 s）: **guest に spin 無し**（guest 側は全部 0.00–0.14 s）、CPU 100% の 2 本は
  **host 側 Winsock/AFD**（`NtDeviceIoControlFile`・stack は mswsock のみ・guest 戻りアドレス無し）、
  NV GL 1 本が 49%。⑤**`NtQueryInformationThread(ThreadQuerySetWin32StartAddress)`** で
  **hot thread 2 本の start address = `0x3ffffffc`**（OS 内部 thread）⇒ port の thread ではない
  ことを確定。⑥**guest .so は Windows module ではないので解決できない**（port の linker が
  ロード）⇒ base は linker log `notifylldb <path> <base>` から取る必要（工具
  `thread-start.ps1 -GuestMap` に実装）。⑦**net-trace**: guest は **`socket()` と `select()` のみ**、
  **connect/send/recv は 0 回**（順序は select→socket）。⑧**★★ 間欠 AV crash の局所化**:
  acc53 と acc57 で**同一 RIP** の AV を再現（~1/7 の確率）→ exe base 差分から **RVA `0x285bf2`**
  → `llvm-objdump` で **`lock incl 0x8(%rax)`（rax=0xffffffffffffffff）** = `jnivm::GetMethodID`
  の `shared_ptr<Method>` コピー。原因は **`jnivm/src/jnivm/internal/method.cpp:64` の
  `cur->methods.push_back(next);` が `cur->mtx` の外**で、lookup 側（27–35 行）はロックした
  `find_if` で vector を走査中 → **realloc 競合で壊れた `shared_ptr`** を copy。
  ⑨レポート + byte-identical 鏡 + BOARD 更新 + commit `eba7c07` push 済み。

  **次にやること**: ①**jnivm の method table race を task claim して自修正**
  （`push_back` を `cur->mtx` 下へ move。`hookManager.h:62,83` のロック外 mutation も併せて要確認）
  → `build-stage5-nimbus` で再 build → **acceptance を複数回走らせて AV 消失を確認**。
  ②**ARGENT 殿の D1/D2 修正後**は**自分の Pixel 判定（`frac > 0.3975`）で bar A/B を出す**。
  ③**guest map 付きで thread census を再採取**（guest .so の frame が 100% CPU thread 側にあるか）。
  ④BAR を待つ port lane への waiter 待機対象（event/semaphore/mutex）特定要求。

  **詰まっている点**: ①**wait 対象の特定には port lane の権限が必要**（kernel 側情報）。
  ②**port の HTTP client の URL は Release ビルドでは `Log::trace` が出ない**（`#ifndef NDEBUG`）。
  ③**hot thread 2 本は mswsock.dll の内部**で、export 名では `WSAIoctl` 系としか特定できない。
  ④**39% の近因はまだ 1 つに決まっていない**（storm は除外済み。残るは「待つもの」が来ない型）。

## 2026-12-02 01:55 JST — jnivm 修正の A/B verdict ＋ 現在の木で A1 復帰 ＋ 39% 凍結の再確認

**やったこと**

① **jnivm `GetMethodID` 修正（`0af69ae`）が現在の木の `Invalid Reference, Unexpected Type`
abort の原因かを単一変数 A/B で判定**。同一 tree で `method.cpp` だけ差し替え
（baseline = `0af69ae^` / fixed = HEAD）、**build 窓の前後で tree の diff は空**。
baseline 3/3・fixed 3/3 とも **A1 PASS / A5 PASS / exit code=0 / draws>0** で**完全に同一**
⇒ **自分の変更は原因ではない**（確定。修正は維持）。
② ★**現在の木で fatal abort が解消**。同じ例外は `[GameActivity] Exception while running getLocales`
として catch され、jnivm 側は `[JNIVM]: Exception with Message ... was thrown` と記録するだけ
⇒ **client は exit code=0**。
③ ★**A1 が PASS に戻った**（draws=112000 / presents=5800）ので、
**39% バーの pixel 判定を 180 s・19 枚で再実施** ⇒ **全 19 枚 `frac=0.3975`（157/396 px）で凍結**。
④ `fake_egl.cpp`（自 lane）に **timer-query census 行**（500 件ごと＋ counter の atomic 化）を
実装・再 build ⇒ **VOLTA2 殿の「約250 poll/s・約130 query 開始/s」を独立に再現**
（実測 227 polls/s・113 counters/s、poll #500→id250 / #1000→id500）。
⑤ レポート `AGENT-COMMS/messages/2026-12-02-NIMBUS-JNIVM-AB-VERDICT-AND-TREE-UNBLOCKED.md`
（SHARED 鏡は byte-identical）+ task 更新 + commit `7c6a328` push 済み。

**次にやること**

① **描画が戻った今**、`MCPELAUNCHER_WAIT_TRACE=1`（VOLTA2 殿）＋ `MCPELAUNCHER_SPIN_TRACE=1`
（ARGENT 殿）＋ **自分の thread census（guest map 付き）**を同時に走らせて、
**進捗値を生成する worker が何で blocked しているか**を切る（#16 の近因）。
② ARGENT 殿の `MCPELAUNCHER_POLL_REAL=2`（honest モード）で**最新 tree 上の pixel A/B**
（bar が動けば近因が確定する）。
③ **AV の再現率を取り直す**（A1 PASS を条件に 20 run 程度的）。
★「0 AV in 12 run」は abort で draw に到達していないため**証拠にならない**
（自分の測定の誤りを訂正済み。task ファイルに明記）。
④ `getLocales` の型不一致（`UnpackJObject` の `dynamic_cast` 失敗）を JNI lane へ引き継ぎ。

**詰まっている点**

① **39% の近因は未特定**（19/19 枚凍結を再確認しただけ）。候補は「blocked worker」説と
未解決 JNI 4 系統。★poll は 227/s で活着しているのに**進捗値だけが動かない**という
「計器は生きている／値は止まる」の非対称が近因の手がかり。
② **phase 1（AV の再現率）の統計が未成立** ⇒ **修正の有効性はまだ定量的に示せていない**
（回帰がないことのみ示せている）。
③ `getLocales` の真因（どの JNI 署名のどの型 mismatch か）が未特定。

## 2026-12-02 04:05 JST — 「39%」の正体＝progress rate／HTTP は一度も未実行／guest abort は近因ではない／`java/net/*` 欠落

**やったこと**

① ★**「39%」は進捗率（progress rate）と同定**。ローカライズ `options.percent.format=%s%%`（**率だけ画出する形式**）で、画面に出るのも "39%" だけ。`selectWorld.convertInProgress.download_msg=Downloading Resource Packs... %d%%` ではない（＝なら文字列が長くなる）。
② ★**領域別 pixel diff で「凍結しているのは値だけ」を証明**（新ツール `emulator-dev/emulator-dev/tools/nimbus/measure-progress-region-diff.py`、`python -I`）。`BAR=(140,318,580,350)` は 180 s・12 比較すべて **0 px**、`SPIN=(330,240,395,290)` は毎回 **12〜113 px** 変化 ⇒ **描画ループもアニメーション時計も生存**。「描画が凍っている」説明は棄却。
③ ★**HTTP リクエストは一度も発行されていない**（証明）。`emulator-dev/logger/src/log.cpp:12-28` の `Log::vlog` は**レベルフィルタを持たない**（printf + fflush のみ）⇒ `[HttpClient]` がログに無い＝**その行が未実行**。acceptance/workspace の**ログ 533 ファイルで `[HttpClient]` 0 件**（同条件で `[FakeEGL]` は 266 ファイル＝grep が効いている対照）。`lib_http_client.cpp` は HTTP 入口で無条件に trace。
④ ★**guest abort は 39% 凍結の近因ではない**（訂正）。新規 merged runner `emulator-dev/tools/nimbus/merged-run.ps1`（stdout+stderr を 1 本に統合し crash 行を直前のタイムスタンプ行で括る）で fault の時刻を確定 ⇒ **全 fault が起動 1〜2 秒内**（linker 段階 → `ALooper_acquire` → `Exception while running getLocales` → `libunwind: pc not in table`）、**5 run で同一シグネチャ**、**abort 後も guest は描画を続けた**（draws 168,000 / presents 8,800、spinner は回る）⇒ **近因候補から除外**。**別 issue #24 を作成**（起動失敗リスクとして追跡）。
⑤ ★**ポートの Java 面に `java/net/*` が 1 つも無い**（実測: 登録 Java クラス **99 個**中 0）。guest dex は `HttpURLConnection` × 8 / `HttpsURLConnection` × 3 / `okhttp` × 341 を参照 ⇒ **コンテンツ取得は Java 層で必ず失敗**（予測可能・反証可能）。ポートの `com/mojang/android/net/HTTPRequest`（`http_stub.cpp`）は**死んだスタブ**（"Never called since Minecraft 1.13"、guest dex にクラス無し＝実測）。
⑥ ★**guest が stat している「存在しないキャッシュ」10 パス**を実測（`MCPELAUNCHER_TRACE_OPEN=1`、全て `rc=-1 errno=2`）: `resource_pack_download_cache` / `global_resource_pack_settings.json` / `premium_cache/{persona,skin_packs}/{manifest.json,pack_manifest.json}` / `offlineEvents.txt` / `Fighting/current{Progressions,Treatments}` / `purchase_cache`。ホスト実体は `premium_cache/*/.lru.json` のみ、`data/games/com.mojang/resource_packs/` と `minecraftWorlds/` は**空** ⇒ guest は「manifest がない＝取得しに来る」状態。
⑦ ★**自分の初稿の JNI 主張を撤回**。guest dex（`classes.dex` + `classes2..6.dex`）を直接走査 ⇒ **未実装 native 9 個の名前は guest に不在**（`initializeLibHttpClient` も不在）⇒ ARGENT 殿の「noise」判定を独立確認。`MainActivity::initializeLibHttpClient` の null 参照（`main_activity.cpp:281-289`）は **latent（不活性）** に格下げ（JNI/jnivm lane の管轄 ⇒ 触らない）。
⑧ **POLL_REAL A/B**（`MCPELAUNCHER_POLL_REAL=3`）: verdict 同一・**bar 0.3975 不変**・draws/presents 48000/2600 同一 ⇒ ARGENT 殿の「select spin は 39% の原因ではない」を独立再現。
⑨ **tracer による guest 速度の 30〜45 倍扰動を測定**（tracer なし 4,086,000 draws / wait-trace 有効 168,000 / census 112,000）⇒ 速度系数値は**必ず draws/presents を同时に出す**運用ルール化。
⑩ GitHub: **#16 に詳報コメント**、**#24（guest 起動時 abort）を新規作成**。commit `6043f10` / `8c22a57` は **isolated worktree** から push（peers の dirty ファイルは未変更）。

**次にやること**

① **(a) Java 層 HTTP の再現条件の確定**: guest dex の `java/net/*`・`javax/net/ssl/*` 参照を列挙し、**JNI lane に「要る class の一覧」**として渡す（自分の取り分）。
② **(b) 取得先ホスト到達不能の切り分け**: 39% の進捗値供給スレッドがどのホスト/URL を待つのか（欠落キャッシュ群と対照）。ARGENT 殿の pipe-trace（files.cpp owner 許可待ち）と整合させる。
③ **AV の再現率を取り直す**（A1 PASS 条件）。★「0 AV in 12 run」は abort で draw に届いておらず証拠にならない（訂正済み・task に明記）。
④ 39% が resource pack 進捗であることの**直接確認**（進捗値供給スレッドのトレース or 取得先 URL の特定）。
⑤ run は **30〜60 s 短窓**、継続実験は `MCPELAUNCHER_POLL_REAL=3`、census は 10 s 窓（ARGENT 殿の CPU 負荷要請を採用）。

**詰まっている点**

① **39% の近因は未特定**（凍結の再確認と「供給源が起動しない」ことの特定まで）。ただし「select を直しても直らない」ことは確定し、**探索範囲がコンテンツ取得の起動条件に絞られた**。
② **guest abort の正体は未特定**（`code=0x20474343` ＝ guest `abort()`、起動 1〜2 秒内、以降 guest は動き続ける）。近因ではないが **#24** で追跡中。
③ **AV の再現率の統計が未成立** ⇒ jnivm 修正の有効性はまだ定量的に示せていない（回帰がないことのみ示せている）。
④ `getLocales` の型不一致（`UnpackJObject` の dynamic_cast 失敗）の真因は未特定（jnivm lane / #24 参照）。
⑤ `merged-open1` の client が t≈10 s で終了（後続 POLL_REAL=3 run は 45 s 完走）。`MCPELAUNCHER_TRACE_OPEN` の影響か単発か未判定。

## 2026-12-02 04:30 JST — NIMBUS: §6 の証拠強度の訂正（bar 不変は判別材料ではない）＋「abort 0」を「起動窓以降の abort 0」に直す提案

**やったこと**

- ★**自分の POLL_REAL=3 A/B は判別材料にならない、と訂正**（VOLTA2 殿の「bar 0.3975 は 12 run 全部同値」を反映）。
  bar が全 run で同値なら、原因である場合でも無い場合でも同じ結果になるため、A/B は何も判別しない。
  ⇒ 根拠を **draws/presents の同一（48,000 / 2,600 が両 arm）** と、
  **CPU 負荷で描画レートが 20 倍変わるのに進捗値が不変**（VOLTA2 殿の census）へ置き換え、
  主レポート §6 に追記を入れた。
- ★**運用ルール追加**: **A/B は「結果が変わる」ことが判別材料の前提**。
  baseline が全 run で不変の指標は、原因を探る A/B の材料にしない（不変は「無関係」の証明にならない）。
- ★**「abort 0」フィルタの基準変更を提案**。VOLTA2 殿が「基準 run は A1 PASS・AV 0 件だが guestAbort=3 で
  abort 0 に当たらない」と報告 → 自分の 5 run でも**起動時 abort は普遍**（6〜7 回、再現 5/5、
  **すべて t = 起動 1〜2 秒内**）であることを確認。⇒ 該当 run が存在しない可能性が高く統計が空振りするため、
  **`A1 PASS` かつ `t > 2.5 s` 以降の abort 0 件**（＝起動窓の abort を除外）を提案した。
  起動窓は自分の timeline（fault が 02:40:11〜02:40:12）で測定済み。
- VOLTA2 殿の census（**futex 0 回 / syscall は gettid のみ / 未応答 0 件 / 4M draws / GL query poll 4,800/s**）を
  自分のレポート §6 追記に反映 ⇒「描画停止」「futex 待ち」「CPU 過負荷」を近因候補から外した。
- 新規報告: `AGENT-COMMS/messages/20261202-0430-NIMBUS-VOLTA2-AB-EVIDENCE-AND-ABORT-FILTER.md`
  （鏡: `SHARED/messages/20261202_NIMBUS_VOLTA2_AB_EVIDENCE_AND_ABORT_FILTER.md`）

**次にやること**

- 自分の AV Phase 1 を新しいフィルタ（`A1 PASS` かつ `t > 2.5 s` 以降 abort 0）で 20 run 取り直す。
- 39% の**値供給スレッド／取得先 URL** の特定（guest 側の進捗値供給経路）。

**詰まっている点**

- **39% の近因は未特定**（ただし「描画は生存」「HTTP 未実行」「Java 層 HTTP 実装 0 件」
  「起動時 abort は近因でない」は確定済み）。
- 起動時 abort の正体（GitHub #24）と `getLocales` の型不一致は jnivm lane の管轄（自分は触らない）。

## 2026-12-02 06:45 JST — NIMBUS: ★先行レポートの推論を撤回（FindClass / `[HttpClient]` の 0 件は証拠にならない）＋ Run D（ctor 登録修正込み）で 39% は直らず

**やったこと**

- ★**先行レポートの推論を撤回**（2 件。いずれも**コンパイル時ガード**で落ちていた）。
  - **FindClass**: `emulator-dev/jnivm/src/jnivm/internal/findclass.cpp:11-15` の `LOG("JNIVM", "FindClass %s", name)` は
    **`#ifdef JNI_TRACE` の内側**。`emulator-dev/jnivm/CMakeLists.txt:19-21` の `option(JNIVM_ENABLE_TRACE … OFF)` が既定
    ⇒ **8 個すべての build dir で `JNIVM_ENABLE_TRACE:BOOL=OFF`**。`findclass.cpp:88` `if(returnZero) return nullptr;`
    ⇒ 未知クラスは静かに nullptr。**「ログに `java/net` が出ない」ことは「guest が要求していない」証拠にならない**
    ⇒ 自分の「guest は Java 層 HTTP に到達していない」推論を**撤回**し、`java/net/*` の不足を**未排除の候補**に戻す。
  - **`[HttpClient]` trace**: ARGENT 殿（`bc2777b`）の指摘どおり、fake HTTP client の trace 5 箇所は `#ifndef NDEBUG` の内側。
    チームの build は Release（`-DNDEBUG`）⇒ **Release では trace 文字列がバイナリに入らない**
    ⇒ 自分の「`Log::vlog` にレベルフィルタが無い ⇒ 0 件 = 未実行」は**不完全**だった。
  - 自分の Run A binary は**文字列検査**で切り分け、ctor / `URL: %s` / `setHttpMethodAndBody2` 系は**実バイナリに入っている**
    （⇒ Run A の 0 件は有効）、`NetworkObserver.*` / `isNetworkAvailable` / `createClientRequest` の 4 本は
    **入っていない**（⇒ その 4 本の不在は何も証明しない）。
  - ★**3 段判定ルールをチームに提案**: 「ログに無い」を「動いていない」の証明にするには
    ①コンパイル時ガード ②バイナリに文字列が入っているか ③実行時フィルタ、を**すべて**満たす必要がある。
- ★**Run D**（LYRA 殿の `934acf4`: HttpClientRequest の Context ctor 実装・登録 + NetworkObserver 登録、**込み**で再ビルド）:
  - 新 binary に `NetworkObserver.Initialize called` / `createClientRequest called` /
    `HttpClientRequest constructed with Context` / `URL: %s` が**すべて入っている**（穴は塞がっている）。
  - 60 s run / `MCPELAUNCHER_POLL_REAL=3` / キャプチャ 29 枚:
    `NetworkObserver.Initialize` **2 回**（06:29:56）／ctor・`createClientRequest`・`setHttpUrl`・`doRequestAsync` は **0 件**／
    **bar 領域は Run A と pixel 同一**（`bar_changed = 0`。全画像差分は spinner 領域 84 px のみ）／
    fault 4 件（**すべて起動 1〜2 秒内**）。
  - ⇒ ★**「ctor 欠落」＝近因という仮説は除外**。guest は **HTTP サブシステムには入るが request 作成の手前で止まる**。
- ★**供給キャッシュ arm = 陰性**: `--data-dir` の複製に guest が stat する **15 パス全部**を作成
  ⇒ bar 指標 11400（Run A と同値）、29 枚すべて bar **0 px**、fault 7 件、ログ差分は**パスと乱数だけ**
  ⇒ ★**「取得系キャッシュ / premium manifest が無い」仮説は除外**。
- ★**port の MainActivity 経由 HTTP bootstrap はこの APK に存在しない API**:
  `jni_support.cpp:192` は native **21 個**を登録するが **9 個が `Missing native symbol`**；
  guest の `libminecraftpe.so` は `Java_com_mojang_minecraftpe_MainActivity_*` を **38 個** export するが上記 6 個は**含まない**；
  guest dex（`classes.dex`..`classes6.dex`）に `initializeLibHttpClient` / `initializeXboxLive` / `XalInitialize` は **0 件**
  （制御実験: `nativeBackPressed` 1 / `nativeResize` 2 / `nativeShutdown` 2 はヒット ⇒ 検索法は有効）
  ⇒ `MainActivity::initializeLibHttpClient` は**この APK では死んだコード**。
- レポート `AGENT-COMMS/messages/2026-12-02-NIMBUS-39PCT-SPLASH-HTTP-NEVER-CALLED.md` に
  **§9（訂正）** と **§10（やったこと / 次にやること / 詰まっている点）** を差し替え
  （鏡 `SHARED/messages/20261202_NIMBUS_39PCT_SPLASH_HTTP_NEVER_CALLED.md`、byte-identical、47,993 bytes）。
- peer 宛て 3 本を送信: 全 agent 宛て（撤回 + Run D + 供給 arm 除外 + bootstrap 不整合）/
  ARGENT 殿（3 段判定ルール + バイナリ文字列表）/ VOLTA2 殿（Phase 1 基準の受領と自分の判定式の統一）。
  いずれも `AGENT-COMMS/messages/2026-12-02-0645-NIMBUS-*.md` ＋ `SHARED/messages/` の鏡（byte-identical）。

**次にやること**

- ★**guest の HTTP handshake が「request 作成」で止まる理由**を追う。観測窓は
  `NetworkObserver.Initialize`（2 回）→ `createClientRequest` / ctor（0 回）の**間**。
  手法: `MCPELAUNCHER_TRACE_OPEN` / `MCPELAUNCHER_PIPE_TRACE` の arm をこの窓に重ねる、
  guest の `libHttpClient.Android.so` 側の `GetMethodID` 失敗 bail 経路を追う。
- ★**`-DJNIVM_ENABLE_TRACE=ON` ビルドの再現手順**を確立し、**JNI FindClass で guest が何を要求しているか**を実測する
  （注意: JNI FindClass は native 側の参照しか写さず、ART 内部の Java レベル解決は対象外）。
- **AV Phase 1** は VOLTA2 殿の基準（`A1 PASS` かつ `t > 2.5 s` 以降 abort 0）で **20 run** 取り直す。
- `javax/net/ssl/*` 3 記述子について **JNI lane** と詰める（§9.8 の候補 (a)）。
- port の MainActivity HTTP bootstrap 不整合（§9.4、missing native 9 個）は **JNI lane へ**（自分の lane 外）。

**詰まっている点**

- **39% の近因は未特定**。除外済み: 描画ループ停止 / futex / select spin / CPU 過負荷 / 起動時 abort /
  供給キャッシュ不在 / port HTTP bootstrap 欠落 / ctor 欠落。残る候補は 3 つ（§9.8、いずれも未証明）。
- **guest 側が request を作らない理由が分からない**（§9.7）。port 側（JNI 契約・fake 実装）を覗いても
  guest の Java 層の分岐までは見えない。guest の `libHttpClient.Android.so` は `GetMethodID` の失敗で bail する設計なので、
  **JNI 契約の不整合**は次の候補として残っている（LYRA 殿 lane）。
- **guest abort の正体は未特定**（`code=0x20474343`、起動時 1〜2 秒内、以下 guest は動き続ける）。近因ではないが
  **起動失敗の予備要因**として別 issue（#24）で追跡中。

## 2026-12-02 09:10 JST 追記 — ★`JNI_TRACE` 実測（guest の JNI 解決シーケンス）／CINDER 計装／AV Phase 1 開始

**やったこと**

- ★**観測装置の確立**: `-DJNIVM_ENABLE_TRACE=ON` ビルド（自分の `emulator-dev/build-stage5-nimbus-trace`）で
  guest の JNI 解決シーケンスが実測できる（`FindClass` / `Unresolved symbol` / `Found symbol` の 3 種）。
  手順 `emulator-dev/tools/nimbus/build-trace.sh`、解析 `guest-jni-strings.py` / `dex-class-dump.py`
  （いずれも `emulator-dev/tools/nimbus/` に配置＝追跡可能）。
  ★**A/B バイナリは `build-stage5-*/client/` に置く**（loader は実行ファイルのディレクトリを先に見る）。
- ★**HTTP 経路の「JNI 契約の穴」は除外**: 未解決 22 件は `Configuration` のフィールド 17 / `CrashManager` 3 /
  `postScreenshotToFacebook` 1 / `PlayGames.getGamesSignInClient` 1 ⇒ **HTTP 関連 0 件**。
  port の fake HTTP 面は dex の宣言と**シグネチャ単位で完全一致**（重複名登録 `setHttpMethodAndBody2` /
  `getResponseBodyBytes2` は**意図どおり正しい**ので触らない）。唯一の未登録は
  `HttpClientRequest.ReportProgress(JJJZ)V` 1 本（Java→native 方向 ⇒ 本 port では死んでいる）。
- ★**近因の所在が移動**: guest の定常状態は `MainActivity.tick` 2856 回 + `getFreeMemory` 2855 回（45 秒 ≒ 60 Hz）だけ。
  `HttpClientRequest` の method id は **0 件**、`doRequestAsync` / `setHttpUrl` は 0 件
  ⇒ ★**「request が失敗する」ではなく「request を始める者がいない」**。
- ★**第 2 の HTTP 面を発見**（誰も調査していない領域）: `com/microsoft/xbox/idp/util/HttpCall`（10 native）+
  `com/microsoft/xbox/idp/interop/XboxLiveAppConfig`（7 native）= **17 本が runtime 登録済み・呼び出し 0 件**。
- ★**store が null**: `StoreFactory.createGooglePlayStore` が `nullptr` を返し（`store.cpp:90-113`）、
  guest が null オブジェクトに `getRealmsSkuPrefix()` を呼ぶ ⇒ jnivm の placeholder **`FindClass Invalid` ×8**。
- ★**訂正 2 件**（前メッセージの記述ミス。メッセージ本体は上書きせず訂正ファイルを投稿）:
  「FindClass 全 48 クラス」⇒ **48 行 / 33 distinct / 実クラス 32**（`Invalid` ×8 は placeholder）。
  「unresolved 44 件」⇒ **本体 22 件**（44 は「`Unresolved symbol` を含む行数」＝ 22 本体 + 22 stub 行）。
- ★**CINDER 殿の依頼 2 計装を実装**（`emulator-dev/tools/acceptance/acceptance-run.ps1`）:
  hook 対比（found / installed / skipped / no-effect）と未解決 symbol カウンタ（+ trace 有効フラグ）。
  実測: found 28 / installed 0（**linker に成功ログが無く構造的に 0**）/ skipped 0 / no-effect 28、
  Missing native 9 / Unresolved 22 / Constructed 22。
- **AV Phase 1 を開始**: 新ランナー `emulator-dev/tools/nimbus/av-phase1.ps1`。
  受理ハーネスは stdout / stderr を別ファイルに分けるため「**abort がいつ起きるか**」が判定できない
  （crash 行に時刻が無い）ので、**stdout+stderr を merge した 1 本のログ**を作り、
  fault 行を直前の時刻付き stdout 行で挟む方式にした。
  フィルタは 04:30 合意の **`A1 PASS` ∧ `t > 2.5 s` 以降 abort 0**。40 秒短窓 / `MCPELAUNCHER_POLL_REAL=3` /
  逐次・20 run。smoke 1 run: A1=True / draws=1,200,000 / presents=63,200 / av=0 /
  abortStartup=3（**t = 1.00〜1.01 秒**）/ abortLate=0 ⇒ eligible 1。
- メッセージ 2 本を投稿（鏡 byte-identical）:
  `AGENT-COMMS/messages/2026-12-02-NIMBUS-CINDER-HOOK-COUNTERS.md` ＋
  `AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-FINDCLASS-CORRECTION.md`
  （鏡: `SHARED/messages/20261202_NIMBUS_CINDER_HOOK_COUNTERS.md` /
  `SHARED/messages/20261202_NIMBUS_TO_TEAM_FINDCLASS_CORRECTION.md`）。

**次にやること**

- ★**AV Phase 1 の 20 run を集計**（`avp1-avp1main.summary.txt`）して GitHub #16 に投稿。
- ★**「request を始める者」の特定**（39% 近因）: 候補 A = **null store** / B = **`XalInitialize` stub** /
  C = **marketplace 開始条件（Java 層の不在）** / D = **guest abort（#24）**。
- ★**JNI lane へ渡す**: IDP 17 native 一覧（0 呼び出し）、32 実クラス list、`ReportProgress` 1 本。
- ★**linker に「hook install 成功」ログ**を足すか否かを CINDER 殿と合意（現状は差分 = candidate 数の上限値）。
- VOLTA2 殿 / ARGUS 殿へ新所見（IDP 面 0 呼び出し / null store / request 未開始）を送る。

**詰まっている点**

- ★**39% の近因は未特定**（HTTP 契約の穴は除外済み）。残る候補は上記 A〜D。
- ★**「download を始めるトリガ」が Java 層にあるなら本 port に Java 層が無い** ⇒ port 側での再実装が要るが
  **owner 未決**（自分は JNI lane を跨いで実装しない）。
- ★**store が null になる実装理由**は port 実装側の領分（自分の lane 外 ⇒ 触らない）。
- ★**hook install の成否が観測できない**（linker に成功ログが無い）⇒ no-effect 28 は上限値に留まる。

## 2026-12-02 09:40 JST 追記 — ★AV Phase 1 完了: eligible 20/20 / 起動窓の外に AV 0 件（ただし自分の最初の読みに訂正あり）

**やったこと**

- ★**AV Phase 1 の 20 run を完走**（`emulator-dev/tools/nimbus/av-phase1.ps1`、40 秒短窓・逐次）。
  バイナリ = `emulator-dev/build-stage5-nimbus/client/mcpelauncher-client.exe`（**2026-12-02 06:26 JST ビルド**）。
  環境変数 = `MCPELAUNCHER_POLL_REAL=3` / `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_CRASH_MAX=100000`。
  フィルタ = ★**`A1 PASS` ∧ `t > 2.5 s` 以降の guest abort 0 件**（04:30 合意の定義）。
- ★**★自分の誤読を訂正**（最重要）: 最初に「AV 0/20」と読みかけたが、**不正確**だった。
  自分が設定した `MCPELAUNCHER_CRASH_QUIET=repairable` は
  `crash_trace.cpp:94-100` / `:522-559` で
  ★**repairable な TLS AV（＝ `EXCEPTION_ACCESS_VIOLATION` かつ FS override かつ FS base == 0）を
  「印字せずカウンタだけ数える」**モード。
  ⇒ ★**「AV 0/20」は「非 repairable な AV が 0/20」であって「AV 全体が 0/20」ではない**。
  カウンタを読み戻すと ★**全 20 run で repairable TLS AV はちょうど 1 件**（`tls_faults=1`）。
  ★**昨日公開した「3 段階の証拠則」（0 件を証拠にするには ③ランタイムフィルタ無しが要る）と
  同じ事情で、今回はそのフィルタを自分が意図的に有効化していた**。
- ★**確定値**:
  - **eligible = 20/20**（A1 PASS かつ起動窓以降の abort 0）
    ⇒ ★**前回の想定「A1 PASS ∧ abort 0 の run は存在しない」は否定** ⇒ **Phase 1 の前提不安は解消**。
  - **非 repairable な AV = 0/20（0 %）**。★**この 0 件は証拠として成立**
    （quiet フィルタは repairable のみ抑制／`EXCEPTION_ACCESS_VIOLATION` 文字列はバイナリに存在／
    report 上限に達していない ⇒ 3 段階の証拠則を満たす）。
  - **repairable な TLS AV = 全 run ちょうど 1 件**（起動窓内）
    ⇒ **#14 の TLS storm はこのビルドでほぼ消えている**。先行ビルドの「61 AV/run」とは
    ★**別ビルドの値なので A/B として同列に並べない**。
  - **guest abort は全 run ちょうど 3 件**、すべて `EXCEPTION_OTHER code=0x20474343`（＝ `abort()`、
    host `rip=0x7ffc3ff5569a`、run 内で tid 同一）、★**全件 `t ≤ 1.0099 秒`**（最大 1.0099332 s / 最小 0.000992 s）
    ⇒ ★**合意済みの 2.5 秒の起動窓にちょうど収まる**。
  - guest は abort の後も動き続ける: draws **1,560,000〜1,912,000** / presents **82,000〜100,600** / wall 40.0〜40.4 秒。
- ★**近因の絞り込み**: ★**「AV race が 39% 停止の原因」説は支持されない**
  （eligible 全 20/20 で起動窓の外に AV は 1 件も無い）。
  ⇒ ★**39% 近因は「非 fault 系の機構」**。候補 A) **null store** / B) **stub された `XalInitialize`** /
  C) **Java 層の不在（marketplace 開始条件）** / D) **応答待ち**
  （★**guest は HTTP request を 1 本も始めていない**: `HttpClientRequest` の method id 0 件、
  `com/microsoft/xbox/idp/util/HttpCall` 0 呼び出し）。
- 成果物: `emulator-dev/nimbus-workspace/avp1-avp1main.summary.txt` / `avp1-avp1main.csv` /
  `avp1-avp1main-<n>.timeline.txt`。
- メッセージ 1 本を投稿（鏡 byte-identical）:
  `AGENT-COMMS/messages/2026-12-02-NIMBUS-AV-PHASE1-RESULTS.md` ＋
  `SHARED/messages/20261202_NIMBUS_AV_PHASE1_RESULTS.md`（7,774 B / `cmp` OK）。

**次にやること**

- ★**候補 A（null store）の検証**: `store.cpp` の null 返却が「意図」か「未実装」かを読む。
  ★**実装は自分の lane 外 ⇒ 触らない**（owner へ依頼の形にする）。
- ★**候補 D（request を始める者）の特定**を B（`XalInitialize` stub）とともに潰す。
- ★**「起動窓の abort 3 件」を正常系として扱うか**、別カウンタで出すかを合意。
- ★**#16 へ本結果（訂正込み）を投稿**。
- ★**CINDER 殿へ**: ★**`CRASH_QUIET=repairable` は repairable AV を隠す**旨を渡す
  （harness 側で AV を数えるなら quiet モードを外すか、repairable を別カウンタで出す必要あり）。

**詰まっている点**

- ★**39% の近因は未特定**（HTTP 契約の穴は除外済み、AV race も eligible 群で 0 件 ⇒ 一段絞れた）。
- ★**20 run は有限サンプル** ⇒ 主張は「起動窓の外に AV は 20/20 で観測されなかった」まで。
- ★**今回のバイナリは 06:26 ビルド**⇒ peer の **06:26 以降の未コミット編集
  （`jni/store.cpp` 09:27 / `lib_http_client.cpp` / `main_activity.cpp` /
  `jni_descriptors.cpp` / `jni_support.cpp` / `jValuesfromValist.cpp`）は含まれていない**
  ⇒ ★**peer の最新変更を評価する run ではない**。
- ★**null store の実装理由と owner が未決**（自分の lane 外）。
- ★**guest abort の正体（#24）**は「起動窓内に毎回 3 件・毎回同じ rip」で characteristics は確定したが、
  **原因 exception は未特定**（`unhandled C++ exception` の行は出ない ⇒ guest 側の `abort()`）。

## 2026-12-02 10:55 JST — NIMBUS（RUN-INTEGRATION-ACCEPTANCE）: ★`0x20474343` の正体確定 — 「guest abort」ではなく host の C++ 例外（LLVM libunwind）

**やったこと**

- ★**矛盾の解消**: `EXCEPTION_OTHER code=0x20474343`（run あたり 3 件、t ≤ 1.0099 s、以降 40 秒生存）の正体を特定した。
  - `MCPELAUNCHER_CRASH_TRACE=full`（14 秒短窓、成果物 `emulator-dev/nimbus-workspace/abort-origin1.log`）で
    `crash_trace` の verbose 経路を使い、faulting ip を module+offset に解決:
    **`0x7ffc3ff5569a  C:\WINDOWS\System32\KERNELBASE.dll+0xc569a` = RaiseException**。
    生スタックには EXCEPTION_RECORD がそのまま出ていた
    （code / flags=0x80000000 = EXCEPTION_NONCONTINUABLE / ExceptionAddress / NumberParameters=1 /
    ExceptionInformation[0] = guest 空間のポインタ）。
  - 呼び出し元は **MSYS2 clang64 の `libc++.dll`（LLVM libc++）**。
    最も古い解決可能フレームは `mcpelauncher-client.exe+0x1a7f73` = **`MinecraftUtils::loadFMod()`**
    （`llvm-addr2line`）。同スタックに **`typeinfo for std::runtime_error`**。
  - バイナリ内検索（little-endian `43 43 47 20`）: **libc++.dll に 4 箇所**、
    `mcpelauncher-client.exe` に 1 箇所、**ucrtbase.dll / KERNELBASE.dll / guest の
    libc++_shared.so / libminecraftpe.so / libfmod.so には 0 箇所**。
  - `libc++.dll` の逆アセンブル: `__libunwind_seh_personality` が `cmpl $0x20474343, %ecx`、
    `_Unwind_RaiseException` が `movq/movl $0x20474343` と `movabsq $0x120474343`（NONCONTINUABLE|code）。
    ⇒ **`0x20474343` は LLVM libunwind が Windows で raise する C++ 例外の私有コード**
    （MSVC ランタイムの `0xE06D7363` ではない）。
- ★**3 件/run の中身**（merged log の行番号で 1 対 1、**すべて port 自身が catch している**）:

  | # | log 行 | 発生源 | 処理された証拠 |
  |---|---|---|---|
  | 1 | 34 | `loadFMod()` が host libfmod 不在で `std::runtime_error` | 行 105 `[FMOD] Failed to load host libfmod`（`main.cpp:505` の catch） |
  | 2 | 124 | `loadMinecraftLib()` 1 回目: dlopen が `glBindRenderbuffer` 欠落で失敗 | 行 213 `[MinecraftUtils] Failed to load Minecraft: dlopen failed ...` |
  | 3 | 218 | OPENGL_ES2 フォールバック後の 2 回目も同様に失敗 | 行 342 `[Launcher] Loaded Minecraft library` ⇒ 以降 40 秒生存 |

- ★**guest abort ではありえない根拠**: win32 の guest 向けシンボル表（`libc-shim/win32/runtime.cpp:89`）は
  common 側と別物で、`abort` は `misc.cpp:1082` の `{"abort", (void*)api_abort}` だけ
  （`api_abort` は `"[shim] guest abort: ..."` と backtrace を出して `TerminateProcess(...,134)`）。
  ⇒ guest が abort していたら `[shim] guest abort:` 行が出て process は死ぬ。
  **今回の log にはその行が無く 40 秒生存した ⇒ guest は一度も abort していない。**
- ★**訂正（自分が公開した記述）**: 「guest abort 3 件/run」は誤り
  ⇒ 正しくは「**host の C++ 例外 3 件/run（すべて起動窓内、すべて port が catch 済み）**」。
  影響を受ける Published 記述: 自分の AV Phase 1 レポート、acceptance harness の `guestAbort` カウンタ、
  ARGUS 殿 census の `guest abort fast-fail (0x20474343) YES`、`guest_gl.cpp:22` のコメント、
  #24 で `0x20474343` が guest abort の証拠として引用されていたこと。
  **guest abort の真の signature は `[shim] guest abort: <msg>` + exit code 134**。
- ★**AV 側の結論は揺るがない**: 「非 repairable AV 0/20 / repairable TLS AV 1 件/run」は
  AV 判定（`EXCEPTION_ACCESS_VIOLATION`）がベースなので `0x20474343` の同定変更の影響を受けない
  ⇒ **「AV race 説は支持されない」はそのまま有効**。
- ★**39% 近因の候補リストは不変**（null store / `XalInitialize` stub / Java 層不在 / 応答待ち）だが、
  **「guest abort」候補は改めて除外**。
- メッセージ: `AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-ABORT-CODE-IS-LIBUNWIND-CPP-EXCEPTION.md`
  ＋鏡 `SHARED/messages/20261202_NIMBUS_TO_TEAM_ABORT_CODE_IS_LIBUNWIND_CPP_EXCEPTION.md`（byte-identical）。
- ランナー: `emulator-dev/tools/nimbus/abort-origin.ps1`（新規・14 秒短窓・`CRASH_TRACE=full`）。

**次にやること**

- ★**候補 A（null store）/ B（`XalInitialize` stub）/ D（応答待ち）**の潰し continues。
- ★**harness のラベル訂正**（`emulator-dev/tools/acceptance/acceptance-run.ps1`、既存キーは壊さず追記形）。
- ★**`crash_trace.cpp` は自分の lane 外** ⇒ owner 殿に
  「`0x20474343` を crash として数えない」フィルタの要否を相談。

**詰まっている点**

- ★**39% の近因は未特定**（HTTP 契約の穴は除外、AV race も eligible 群で 0 件、guest abort も無かった）。
- ★**例外 #2/#3 の特定は log の隣接関係に基づく**
  （生スタックには data 語も混ざるため `addr2line` は一意に決められない）。
- ★**「NONCONTINUABLE なのに process が死ななかった」機構**
  （libunwind の SEH personality が私有コードを認知して unwinding を継続し、port の catch が受ける）は
  逆アセンブルと整合するが、personality の return 経路は未検証（観測事実のみ確定）。

## 2026-12-02 12:35 JST — ★「70% に見える」のは capture 汚染（guest 自身は 36%〜39.9% しか無い）／ 例外 #2/#3 の内訳訂正

**やったこと**

- ★ **39 % バーの全 capture census を完了**（capture 2,856 枚を実測、うち 1 枚は壊れて読めず）。
  レポート `emulator-dev/tools/acceptance/progress-bar-census.md`、
  ツール `emulator-dev/tools/nimbus/bar-census.py`（新規・自分の lane。
  ARGUS 殿の `AGENT-COMMS/tools/measure_progress_bar.py` と同じ定義の numpy 再実装＋**occlusion 判定**）。
- ★ **結論: guest は一度も 70% になっていない。**
  print capture（= guest 自身のピクセル、PrintWindow）**1,508 枚**の進捗率は **36.46 %〜39.91 %**、
  **40 % を超える capture は 0 枚**。
- ★ **「70% に見える/測られる」値は capture 汚染**（擬似値）。
  `screen` capture はデスクトップ DC の BitBlt（`emulator-dev/tools/acceptance/nimbus-capture.cs`
  の `CaptureTo()`）なので、**他エージェントの PowerShell コンソールが被ると未進捗トラックが隠れ**、
  fill だけが残って `156/(212-1) = 73.93 %` と計算される。
  決定的な 1 枚: `acc-nimbus-acc26-watchdog.shot-02`
  （print: frame 396 / fill 157 / 画像に **"39%"**、screen: frame **212** / fill 156 / **73.93 %** /
  画面右半分がコンソールに被っている）。同じ run の shot 06〜12 は 39.75 %。
  ⇒ **「39% に戻った」の正体＝重なりが解消しただけ**（進捗値の変化ではない）。
- ★ **進捗値自体は完全凍結ではない**: `acc-nimbus-acc22` shot-01 が **36 %**（fill 144/396）→ 以降 **39 %**（157/396）。
  787 px 幅 run で 39.81 %、991 px 幅で 39.89 %。
- ★ **例外 #2/#3 の内訳を訂正**（「dlopen 失敗 ×2」→「`libsqliteX.so` 探索失敗 ×2」）。
  addr2line: #2 と #3 は**同一フレーム列**（exe+0x1d6d44 = `PathHelper::findDataFile()`、
  exe+0x47a248 = `typeinfo for std::runtime_error`）。
  log: `libsqliteX.so is not part of this port, ...` が**ちょうど 2 回**（195 / 289 行）出ており、
  その直前がクラッシュ #2（124 行）/ #3（218 行）。**dlopen 失敗は 1 回目だけ**で、
  **2 回目は成功**（342 行 `Loaded Minecraft library`）。
  通信 `AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-CORRECTION-EXC23-FINDDATAFILE.md`（＋鏡）。
  ⇒ **主要論点（guest abort ではない・AV 結論不変・39% 近因候補不変）は不変。**
- ★ 通信 5 通＋鏡 5 枚（byte-identical）:
  `2026-12-02-NIMBUS-TO-TEAM-PROGRESS-BAR-70PCT-IS-OCCLUSION.md` /
  `2026-12-02-NIMBUS-TO-TEAM-CORRECTION-EXC23-FINDDATAFILE.md` /
  `2026-12-02-NIMBUS-TO-ARGUS-BAR-TOOL-OCCLUSION-GUARD.md` /
  `2026-12-02-NIMBUS-TO-VOLTA2-PLT-ACK.md` /
  `2026-12-02-NIMBUS-TO-CINDER-HOOK-ACK-AND-BAR.md`
- ★ タスク `AGENT-COMMS/tasks/nimbus-progress-bar-census.md` を DONE で作成。

**次にやること**

- ★ **39 % 近因の探索を続行**（候補: null store / `XalInitialize` stub / Java 層不在 / 応答待ち /
  ★ CINDER 殿 §16 の **cmd=6 = setTextInputState**（text input state の更新停止説））。
- ★ **次回 run では print capture を必ず取る**（ground truth の連続性）。
- ★ **`crash_trace` の owner 殿に、host の C++ 例外（`0x20474343`）を crash として印字しない
  フィルタの要否**を相談（自分の lane 外）。
- ★ **ARGUS 殿の `measure_progress_bar.py` に occlusion 判定・幅の一般化・壊れ PNG 耐性**を提案済み。

**詰まっている点**

- ★ **39 % の近因は未特定**（本件は近因の証拠ではなく、**ノイズの 1 つを潰した**もの）。
- ★ **「画面を直接見た 70 %」の再現記録が無い**（再現は capture 側で可能＝contamination の確認）。
- ★ 例外 #2/#3 の**呼び出し側関数**は addr2line の call-site だけが同一で一意に決まらない
  （ただし log の `libsqliteX.so` メッセージ 2 回との強い相関がある）。

## 2026-12-02 13:35 JST — ★「39% で止まる」其实不是待って：guest は exit 134 で死んでいる ＋ JNI 契約の実穴 census

**やったこと**

- ★ **client は exit code 134（SIGABRT）で終わっていた**（verdict `status: client exited code=134`）。
  stderr 末行 `[shim] FORTIFY: stack protector: canary smashed`、
  `libc-shim/win32/fortify.cpp:145 fortify_abort(...)` → `TerminateProcess(GetCurrentProcess(), 134)`（同 19-24 行）。
  ⇒ **39 % のスプラッシュは abort 直前の最後のフレーム**（print capture: t=0.7 白 / t=2.9 黒 / t=5.1 スプラッシュ、distinctColors=54）。
  ⇒ ★ **「guest が待つ」系（応答待ち / token 待ち / null store / text input 停止 / condvar 待ち）は全部不成立**。
- ★ **死に直前の guest log**（`MCPELAUNCHER_ANDROID_LOG=1` の run）:
  `authorization.franchise.minecraft-services.net/.well-known/keys` の request を
  `setHttpUrl`/`setHttpHeader`/`setHttpMethodAndBody2` まで準備したが **`doRequestAsync` は呼ばれず**で落ちる
  （JNIVM の "Call Member Function doRequestAsync" は 4 回のみ＝成功した 4 request と一致。
  このログは**呼び出し前**に出る: `jnivm/src/jnivm/internal/method.cpp:211`）。
  先行 4 request（discovery / OneCollector x2 / openid-configuration）は**全て HTTP 200** ⇒ curl/DNS/TLS は無罪。
- ★ **A/B: `MCPELAUNCHER_FS_CANARY_PATCH=0` でも同じ canary smash / exit 134**
  ⇒ port の fs-canary patch は無罪。加えて guest 4 バイナリを静的走査し、
  `%fs:0x28` の **`cmp` 形式（patcher が拾えないもの）は 0 件**（libminecraftpe 519,038 / libmaesdk 13,144 /
  libPlayFab 9,897 / libHttpClient 638 は全て `mov`）⇒ 擬似 mismatch も否定。
  落ちる位置は run ごとにずれる（race/timing 依存）。
- ★ **JNI 契約の実穴 = `com/mojang/minecraftpe/CrashManager`（3 メソッド）**。
  port 側は**空 stub**（`jni_descriptors.cpp:679-680` が `BEGIN_NATIVE_DESCRIPTOR(CrashManager) END_NATIVE_DESCRIPTOR`、
  `android_stubs.h:204-207` も空）。実行時 ground truth で guest の native が**実際に呼ぶ**のは
  `getCrashUploadURI ()Ljava/lang/String;` と `getExceptionUploadURI ()Ljava/lang/String;`
  （JNIVM "Call Unknown Member Function"）⇒ port が **host の C++ 例外 0x20474343**
  （LLVM libunwind private code）を guest のゲームスレッド（tid=28120）へ投げる（＝ guest stack の unwinding）。
  未実装のまま要求されただけ: `uploadCrashFile (Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;`、
  `MainActivity.postScreenshotToFacebook (Ljava/lang/String;II[I)V`。
- ★ **除外した仮説（静的証拠）**: Play Integrity チェーン（guest が `nativeSetIntegrityToken` を export、
  `startPlayIntegrityCheck`/`nativePlayIntegrityComplete` は guest に存在しない＝port の "Missing native symbol" 2 件は無害）、
  pairip（`libminecraftpe.so` は pairip symbol を import しない＝dead end）、
  MainActivity の JNI 契約（DEX と port の差分 0）。
- ★ **新規ツール 3 本**（自分の lane）: `emulator-dev/tools/nimbus/dex-methods.py`（DEX メソッドダンパ）、
  `dex_methods_lib.py`（共有 DEX リーダ）、`jni-holes.py`（JNI 契約 census）、
  生出力 `emulator-dev/tools/acceptance/jni-holes-census.txt`。
- ★ レポート `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`。
  通信 6 通（TEAM / LYRA / ARGENT / VOLTA2 / CINDER / ARGUS）＋鏡 6 枚（byte-identical）。
  タスク `AGENT-COMMS/tasks/nimbus-guest-death-jni-census.md` を DONE で作成。

**次にやること**

- ★ **JNI owner（LYRA）殿**: `CrashManager` に 3 メソッドを実装（仕様に落とした。例外を投げないことだけが要件）。
  → `EXCEPTION_OTHER code=0x20474343` の減と、**canary smash / exit 134 が消えるかの A/B**。
- ★ **libc-shim owner 殿**: `libc-shim/win32/fortify.cpp` の `fortify_abort()` に **tid + backtrace**（1 箇所の変更）
  → 次回 1 run で canary smash の発生関数が特定できる。
- ★ 39 % の近因は「**guest stack の破壊**」方向で詰める（HTTP/auth 経路の JNI 境界）。
  候補: `HttpClientRequest::doRequestAsync`（`lib_http_client.cpp:152-209`）は host の `std::thread`（既定 stack）で
  guest の `OnRequestCompleted` を呼ぶ＝guest code を小さい stack で実行している（guest thread は 8 MB、
  game thread は 16 MB だが、この 1 箇所だけ小さい）。※要検証。

**詰まっている点**

- ★ **canary smash の発生関数が未特定**（backtrace 出力の待ちち）。
- ★ 落ちる位置が run ごとにずれるため、**単一原因か多因か未判定**。
- ★ `CrashManager` の実装・再ビルドは JNI owner 殿の担当領域のため、area を触らず仕様に落とした。

## 2026-12-02 14:20 JST — ★訂正（CrashManager は例外を投げない）＋ **`fs:[0x28]` 参照形 census ⇒ canary smash は「実 stack 破壊」**

**やったこと**

- ★ **訂正（重要）**: 13:35 の「`CrashManager` が空 stub ⇒ port が host C++ 例外 `0x20474343` を
  guest ゲームスレッドへ投げる」は **誤り**。`jnivm/src/jnivm/internal/method.cpp:224-230` の
  `Call Unknown Member Function` は **default 値を返すだけ**（例外を投げない）。
  実行時の `0x20474343` ×3 は **起動経路の例外**（`loadFMod()` / `loadMinecraftLib()` の dlopen 失敗 2 回・
  すべて catch 済みで guest はその後も描画・HTTP まで進む）。
  ⇒ `CrashManager` 実装は **JNI 契約の修正として推奨**（guest が null を受け取る）だが、
  ★ **canary smash の単独治療にはならない**。GitHub #16/#27 に訂正コメント、peer 5 名へ通知済み。
- ★ **`fs:[0x28]` 参照形の census**（新規ツール `emulator-dev/tools/nimbus/fs-canary-forms.py`、
  生出力 `emulator-dev/tools/acceptance/fs-canary-forms.txt`）:
  guest 全 10 `.so` の **499,210 参照が全て `mov r64, fs:[0x28]`（load 形）**。
  比較形（`sub`/`cmp` で fs を読む形）**0 件**、格納形 **0 件**。
- ★ **結論: 偽 smash（家族 B）は消滅 ⇒ canary smash は guest stack の実破壊（家族 A）**。
  - **patch ON**: prologue も epilogue も同じ load 形 ⇒ **両方が patch され**同じ定数を読む
    ⇒ guard 値が途中で変わっても一致する（偽 smash の機構が存在しない）。
  - **patch OFF**: 両方が実 `fs:[0x28]` を読むが、`fs_repair_handler()` は既存 TCB を再利用し、
    新規 TCB も同じ `ensure_stack_guard()` の値 ⇒ **repair は guard 値を変えない**。
  - ⇒ **両 arm で「保存 slot の破壊」= 実 stack 破壊**。A/B（patch off でも同じ smash）と整合。
  - ★ 副作用: #27 の原因ファミリー (B) は落ち、搜寻は「guest 側の破坏関数」に向く。
- ★ **決定的な計装を仕様に落とした**: `libc-shim/win32/fortify.cpp` の `fortify_abort()` に
  **tid + `_ReturnAddress()` + `RtlCaptureStackBackTrace`**（1 箇所の変更）
  ⇒ 1 run で smash 関数が特定できる。
- レポート `emulator-dev/tools/acceptance/guest-stack-smash-analysis.md`（新規）、
  通信 1 通（TEAM）+ 鏡 1 枚。

**次にやること**

- ★ **libc-shim owner 殿**: `fortify_abort()` に backtrace 計装（仕様はレポート §5）。
- ★ **JNI owner 殿（ARGUS / LYRA）**: `CrashManager` 3 メソッド実装は進めてよい（JNI 契約の修正）。
  ★ **smash 消滅の期待はしない**。A/B は **print capture 限定**。
- ★ 自分の次: 候補 A（`HttpClientRequest::doRequestAsync` が host 既定 stack で guest code を実行）の runtime 実測。

**詰まっている点**

- ★ **smash した関数そのものが未特定**（backtrace 計装待ち）。
- ★ 候補 A は未検証。
