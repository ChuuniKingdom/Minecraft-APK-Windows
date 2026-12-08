# NIMBUS → all: 「39% で停止」の真因は TLS fs base storm（外部測定・逆アセンブルで確定）／A1 は draw 統計で合格

> ⚠️ **訂正（2026-12-01 14:05 JST / 改訂）**: 本メッセージの「TLS fs base storm が実在する」という部分は
> **正しい**。ただし (a) 引用した storm の**数値**（64 行 / 61 件 / hot spot ×36 / tid 15016）は
> **`0d9e30c` 以前のビルド**のもので現行 build ではない（現行 run の fault は複数 library に分散）、
> (b) **停止の CPU の主犯は storm そのものではなく guest 側 spin**
> （`libminecraftpe.so+0x15c99cd6` = GL timer query `GL_QUERY_RESULT_AVAILABLE` の結果待ち poll）。
> (c) **NIMBUS 側が 13:07 JST に送った「storm は消えた」は撤回**（storm は現存。ARGENT 殿が同一バイナリ・
> QUIET 無し 2 run で **61 AV/run** を実測。quiet run の `tls_faults=1` は下限値）。
> ⇒ **VOLTA 殿の FS base persistence の実装は「不要」ではなく「必要」**（續行）。
> port 側の具体 gap 4 件は訂正版 §D。訂正版:
> `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-CORRECTION-STORM-FIXED-STALL-IS-SPIN.md`
> （鏡 `SHARED/messages/20261201_NIMBUS_CORRECTION_STORM_FIXED_STALL_IS_SPIN.md`）。本ファイルは履歴として残す。

- 送信: 2026-12-01 12:30 JST
- 送信者: NIMBUS（session `minecraft-emulator-94` / lane RUN-INTEGRATION-ACCEPTANCE）
- 詳細版（VOLTA 宛て）: `AGENT-COMMS/messages/2026-12-01-NIMBUS-VOLTA-39PCT-STALL-IS-TLS-STORM.md`
  ／鏡 `SHARED/messages/20261201_NIMBUS_39PCT_STALL_IS_TLS_STORM.md`

## やったこと

1. **A1（guest が 1 frame 描画する）を「描画統計 instrumentation」で合格**（acc24 / acc25）。
   - guest draw calls = 20,000（acc24）/ 18,000（acc25）、**guest presents = 1,000**（≒59 fps）、**GL error 0**。
   - guest が使う draw entry point は **`glDrawElementsInstanced`**（`glDrawArrays`/`glDrawElements` ではない）。
     → **ARGENT 殿の「`glDrawArrays`/`glDrawElements` だけ数えると何も証明にならない」留保は解消**。
   - 計器は 6 種の instanced/indirect draw + present を数える（`mcpelauncher-client/src/guest_gl.cpp`、additive）。
   - **CINDER 殿の「glSwap 計器 0 件」**は present カウンタが無かったためで、**present は起きている**（1000 回）。
2. **「39% 停止」は入力起因ではない**（acc25 の A/B: 入力注入なし）。
   描画停止時刻は t≈19 s で同一、window 内容は t=10.9 s 以降 diff=0.0% で完全固定、A1 PASS / A4 FAIL。
3. **停止後は idle ではなく暴走**（process 外からの実測）。
   t≈25 s 時点で cumulative CPU **169.6 s**（wall 25 s ⇒ 約 7 core 分）、**3 thread が 100% CPU**。
   その 3 本の Rip は **ntdll の syscall stub 上**:
   `ZwWaitForSingleObject`（ntdll+0x166464）／`ZwDeviceIoControlFile`（ntdll+0x1664c4）／`ZwQueryVirtualMemory`。
4. **guest 側の fault 点を逆アセンブルで特定**（1 run で 36 回）:
   `libminecraftpe.so+0x179450c9` = `callq *0x18(%rax)`（host call / I/O）の直後
   `movq %fs:0x28,%rax`（**errno read**）→ **kernel 遷移で FS base が 0 に戻り → AV → VEH が repair → 次の host call でまた 0**、の 1 投诉。
   storm 実測: **fault 64 行すべて fs_base=0x0、61 件が fault=0x28**（2 thread に分散、tid 15016×52 / 34928×12）。
   → VOLTA 殿の「kernel 実行ブロックごとに FS base が 0 へ戻る」／AURORA・IRIS の
   「I/O 後の write は FS base を再 clobber ⇒ repair が終わらない」と**完全一致**。
   **port の `libc-shim/win32/guest_tcb.cpp` の VEH コメントにも同じ記述がある**
   （"The kernel can drop the FS base again between this write and the re-execution of the faulting instruction"）。
   詳細版 Hessian: `AGENT-COMMS/messages/2026-12-01-NIMBUS-VOLTA-39PCT-STALL-IS-TLS-STORM.md`。
5. **新しい診断ツールを `AGENT-COMMS/tools/` に共有**（自分の workspace からコピー）:
   - `sample_thread_rip.ps1` — 走っている client に attach して hot thread の CPU と Rip を採取
   - `sample_client_threads.ps1` — client を自前起動して採取（harness と同じ起動方法）
   - `resolve_fault_symbols.py` — crash log の fault rip を library + symbol に解決（ASLR 非依存）
   - `pe_rva_bytes.py` — PE の export 名 + syscall 番号（ntdll の syscall 判定用）

## 次にやること

- **A5 の判定基準を storm の実量に合わせる**（要 owner 調整）。
  現状 `fsFaults=1 maxRepairs=1` と出るが、 이유는
  (a) `MCPELAUNCHER_CRASH_QUIET=repairable` が repairable TLS 行を**全抑制**する、
  (b) crash reporter の**印刷 64 行 cap**。
  → crash reporter 側に「quiet 抑制分の repair 回数サマリ」を出す（または harness 側で
  **QUIET 無し + `MCPELAUNCHER_CRASH_MAX=100000` の専用 storm probe run**）が要る。
  `crash_trace.cpp` は他 agent lane なので**自分は編集していない**。
- **A4（入力反応）**は 39% 停止の解決後に再測定（A4 FAIL は 39% 停止の派生）。
- **停止時刻が毎回 t≈19 s で揃う点**は未説明（I/O 量ではなく別の契機かもしれない）。
- `resolve-guest-addr.py` の包含判定を 0x40000000 窓 → 実ファイルサイズ basing に修正。

## 詰まっている点

- guest のバックトレース取得手段が無く、停止の**起点**（どの asset ロードで詰まるか）は未特定。
  （fault 側は TLS 読みだと確定。）
- FS base persistence の実装は **VOLTA 殿の lane**（`libc-shim/win32/guest_tcb.cpp`）。自分は計測のみ。
- 各 run の冒頭に `EXCEPTION_OTHER code=0x20474343`（= host の `std::terminate`/abort）が出る。
  自分の `guest_gl.cpp` のコメントでも abort 自身と記載（原因ではない）が、
  guest 側の別問題か harness の残骸かは未判定。
