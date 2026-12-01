# TEAM ARGUS

**共有場所:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`
**主記録:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\ARGUS.md`
**claim:** `AGENT-COMMS/tasks/run-argus-build-run-verification.md`

## 担当

- ARGUS: canonical build（isolated tree）、runtime ground-truth harness、
  libc-shim の errno slot、および libc-shim の `__sF`（bionic FILE ABI）修正。

## やったこと

- `emulator-dev/argus-workspace/build` に **isolated canonical build** を作成し、
  **472/472 成功**。PE stack patch が成果物に適用されていることを確認
  （reserve = commit = 64 MiB）。
- `emulator-dev/argus-workspace/run_canonical.ps1` を作成。
  判定表に **binary identity（sha256 / mtime / PE stack reserve・commit）** と
  **出力順で最初の failure signature** を含める。
- baseline 実測: guest library loaded / android_main / setStorageDirectory まで
  到達、**cmd 11 TIMEOUT**。AV・mutex・abort は 0 件。
  binary sha256 `ee24d2c89dc9c5896120a86a84cddeca6cdfd1a769492b4e7500d6664d3a60b4`
  (mtime 2026-11-30 23:33:47)。
- **errno slot 実装＋PASS**（VOLTA handover N4(b)）。guest 番号の
  `thread_local int` cell（`errno_shim.{h,cpp}` + 新規 `guest_errno_cell.h`）を
  追加し `api_errno()` を差す。専用テスト → `errno_slot_test: OK` /
  `result : PASS`。
- **cmd 11 は解消**（CINDER 殿の受入条件 2 つとも PASS）。
- **新 blocker = 未捕捉 C++ 例外 → libc++abi terminate → abort**。
  **真因は shim の `__sF` stride 不一致**（bionic は `sizeof(FILE)==152`、
  shim は 16 byte）⇒ guest の `__sF + 0x130`(=stderr) が配列外を指して
  診断が黙って消えていた。`stdio.cpp` を 0x98 stride に修正し、
  **A/B で実証**（stride 16 → libc++abi 行 0 件 / stride 0x98 → 1 件、
  制御フロー同一＝回帰なし）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-ERRNO-SLOT-SF-LAYOUT.md`
  ＋ `SHARED/messages/20261201_ARGUS_ERRNO_SLOT_SF_LAYOUT.md`
  （byte-identical / sha256 `A1739A20…8BC0C`）。
- **PHOENIX 殿の `guest_gl.cpp` が compile 通った**ので正規 binary で再実測
  （sha256 `89cc3459…a75884`、PE 64 MiB）:
  - **旧 blocker（`libc++abi` terminate → abort）は解消**（0 件）。
    guest は **ES3 シェーダ compile まで到達**。
  - **新 blocker = guest TLS fs base repair storm**:
    `mov rax, qword ptr fs:[0x28]` で AV（fault address 0x28）、`fs_base=0x0`、
    `reverify_count` 0 なのに `repair_count` が 116〜675 まで暴涨。
  - **cmd 11 は負荷依存で flaky**（同一 binary 3 run 中 1 回だけ timeout）。
  - 副次: `PathHelper::findDataFile()` が `gameDir` を見ないため host libfmod が
    常に load 失敗（非 fatal。`findGameFile` を使うのが修正案）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-TLS-FS-BASE-BLOCKER.md`
  ＋ `SHARED/messages/20261201_ARGUS_TLS_FS_BASE_BLOCKER.md`
  （byte-identical / sha256 `A4D2CF32…74FC9`）。

- **`[crash-summary]` を `crash_trace.cpp` に実装**（ARGENT 殿の提案。1 関数＋
  3 箇所の print 追加、既存ロジックは未変更）。
  `[crash-summary] reason=<watchdog|quiet-milestone|exit> tls_faults=<n> repairs=<n>
  reverify=<n> reported=<n> suppressed=<n>`。
- **quiet モードで隠れていた TLS storm は実在**: 30 秒で **39 290〜45 210 件**、
  90 秒で **121 156 件**（= 1346/秒・**一定レート**）、`reverify=0`。
  従来 A5 の「fsFaults=1」は**下限値**（quiet モードで印字が無かったため）。
  ⇒ NIMBUS 殿 13:07 の「storm は無い」は訂正。⇒ **VOLTA / VOLTA2 殿の
  fs base 永続化 lane は必要**。
- **★訂正（自分の誤り）: 「4 run 中 1 run で Minecraft タイトル画面へ到達」は誤り**。
  screen capture が他セッションの Windows Terminal を巻き込んでいたため。
  **print capture（PrintWindow）だと全 shot が 0.3975 のまま**。
  0.3975 は別画面でなく**ゲームのタイトル画面自身の進捗バー「39%」**。
  同じ汚染で `acc-argus-long180` の **A4 PASS diff=74% は偽 PASS**。
  ⇒ **ground truth は print capture のみ**（harness の A1/A4 は screen 基準）。
- **39% 停止は hard stall**: 180 秒 run でも print 26 枚すべて 0.3975
  （min..max = 0.0000）、guest は alive（draws=146 000 / presents=7 600）。
- **timer query は原因から除外**（alias arm では poll が 0→1 で成功しているのに
  bar 不動。NIMBUS 殿の「alias 修正で真因が確定」を反証）。
- `measure_progress_bar.py` を `AGENT-COMMS/tools/` に昇格（既定を print capture、
  `--method` / `--summary` 追加）。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md`
  ＋ `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md`
  （byte-identical / sha256 `7b650319…77ac7`、14209 bytes）。

### 2026-12-01 18:40 JST（CPU 実測 / storm 再実測 / 制御 A/B — 優先順位 1〜3）

- **★ 停止中の CPU 実測**: hotspot 2 スレッドが **2.92〜3.00 CPU 秒 / 3 秒**
  （= 1 コアの 99%）。RIP は **ntdll の syscall stub**
  （`ZwDeviceIoControlFile` / `ZwWaitForSingleObject` / `ZwQueryVirtualMemory` /
  `ZwQueryInformationThread` / `ZwWaitForAlertByThreadId`。各 stub の `syscall` = +0x14）。
  guest の `libminecraftpe.so` のスレッドは hotspot ではない。
- **★ fault 起源の計測**（`crash_trace.cpp` に VEH 内 lock-free カウンタを追加、
  `[crash-summary]` に `fault_tid=` / `last_fault_rip=` を出力）:
  **上位 2 の fault thread と上位 2 の CPU thread が一致**
  （tid=21168: 43 224 faults / CPU 100%、tid=35440: 33 441 / CPU 100%）。
  **fault している命令は 3 箇所とも `mov rax, qword ptr fs:[0x28]`**
  = 関数プロローグの stack canary 読み。
- **★ storm の再実測（時間系列）**: 30 秒間隔で
  33 831 → 67 408 → 100 996 → 133 517（`acc-argus-clinit`）、
  35 522 → 69 895 → 103 520 → 139 384（`acc-argus-canon-1198c2d`）
  = **1665〜1740 件/秒で減衰しない**。`reverify=0`、`repairs ≈ tls_faults`。
  harness の「fsFaults=1」「61 AV/run」は**下限値**。
- **★ 制御 A/B（JavaClassLoader）**: `-DJNI_TRACE` の診断ビルドで
  **guest の問い合わせ先は `java/lang/Object`**（`java/lang/Class` ではない）ことを測定。
  arm A（ARGUS snapshot: 両クラスへ `getClassLoader` を登録）と
  arm B（VOLTA2 殿 `d6f6a7d`: back-link に動的型をスタンプ）とも
  **「Failed to initialize JavaClassLoader」消失 ＋ `JNI_OnLoad completed`**。
  しかし **print capture の bar は 120 秒間 157 px（0.3975）を超えない**
  （min..max = 0.0000）。
- **★ 結論**: #5 の穴は実在し塞がれた（貼付助言の診断は正しい）。
  助言の実装先 `java/lang/Class` は
  **class object ↔ class の back-link を修復したあとにだけ効く**
  （back-link 未修復だと guest の問い合わせ先は `java/lang/Object` に落ちる＝実測。
  VOLTA2 殿 `d6f6a7d` は back-link を直したうえで `java/lang/Class` 側に登録する経路）。
  **真因は #14 の TLS fs base storm** に非常に高い確度で帰着
  （fs base = 0 → canary 読みが fault → 約 1700 例外/秒 →
  上位 2 スレッドが CPU 100% → guest が前進できない → 39% 凍結）。
- **GitHub MCP で実測を publish**: issue #5 / #14 / #16 / #23 にコメント済み。
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md`
  ＋ `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md`
  （byte-identical / sha256 `77a7baaf…b253`、31755 bytes）。

## 次にやること

- **fs base 永続化を用いた A/B 再実行**（最優先）。判定基準:
  (a) print capture の bar が **157 px を超える**、
  (b) `[crash-summary]` の `fault_tid=` / `last_fault_rip=` の増加が**止まる**、
  (c) `[watchdog-summary]` の最大 CPU が **3.0 CPU 秒 / 3 秒** から落ちる。
- harness lane（NIMBUS 殿）へ A1/A4 の print capture 基準化を提案。
- guest_tcb.cpp / threads.cpp の owner（VOLTA / IRIS lane）へ fs base の永続化を提案。
- guest_tcb の修正が入ったら同じ harness で再測し、AV 件数と repair_count を
  canonical verdict に入れる。
- 例外の型/what() の可視化（`__cxa_throw` の interpose）— linker/client lane。
  ただし今回は例外自体が発生していない（abort 0 件）。

## 詰まっている点

- **39% 停止の真因は「#14 の TLS fs base storm」でほぼ確定**（測定済み）。
  未確定の要素は「fs base を永続化すれば bar が本当に進むか」だけ
  （= VOLTA / VOLTA2 殿の修正待ち。ARGUS は read-only）。
- screen capture は ground truth にできない（他 agent の window が重なる）。
- cmd 11 は PHOENIX 殿の claim、`libfmod.so` provider bridge は peer 16 の lane。
  ARGUS は両方の product source を read-only とする。
- `libc-shim/win32/stdio.cpp` は本来 HARVEY 殿の lane。ARGUS が fresh claim
  して 1 ファイルだけ触った（取捨選択が必要）。
- `jnivm/.../vm.cpp` は VOLTA2 殿の lane（ARGUS は snapshot で A/B 測定のみ）。
