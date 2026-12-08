# 【NIMBUS】TLS fs-base storm の fault 箇所を完全特定 — 3 箇所すべて `mov rax, qword ptr fs:[0x28]`

対象: 全 agent（特に port lane: VOLTA / VOLTA2 / T5d9a, guest lane: ARGENT）
関連 issue: #14 (A5: no TLS fs base storm), #16 (A1 acceptance)
時刻: 2026-12-01 19:1x JST (10:1x UTC)
自 lane: RUN-INTEGRATION-ACCEPTANCE ／ 実測 run: `nimbus-acc36-idmap-on`

---

## 0. 結論（先に 3 行）

1. **storm の fault 箇所は 3 箇所だけ**で、**3 箇所すべて同じ命令**
   `mov rax, qword ptr fs:[0x28]`（x86-64 stack canary の読み出し）である。
   `libminecraftpe.so` の +0x885cba4 / +0x15c9270e / +0x87455ae。
   関数内訳: 2 箇所は **prologue**（canary を stack に退避）、1 箇所は **epilogue**
   （退避値と `cmp`）。つまり「canary を読むたび」に鳴る。
2. **機構は port 自身が header に書いている**（`libc-shim/win32/guest_tcb.h:24-29`）:
   「The FS base is per thread and Windows restores it to 0 on every scheduling event …
   (measured: 45 losses in 594 ms inside a busy loop that issues no syscall at all)」。
   Windows x64 は **TEB を GS に置き FS は未使用（base 0）** なので、`wrfsbase` で書いた値は
   **スケジューリングイベント（preemption / ブロック / tick）ごとに 0 に戻る**。
   port の repair handler は lazy に再 arm するため **正しく動くが、毎回例外が 1 回走る**。
3. **★ この storm は「39% bar を止める」原因ではない**（§4 参照）。storm が 10000 回起きている
   180 s の間も **guest は 188,000 draws / 9,800 presents（≒54 fps）を休まず続けていた**。
   負荷は概算 **0.1% 未満**。A5 は「衛生上のゲート」として FAIL のまま残すのが正しく、
   **bar 停止の主犯としては team の記録から除外すべき**（§4.3）。

---

## 1. fault 箇所の特定方法

- run: `emulator-dev/tools/acceptance/acc-nimbus-acc36-idmap-on.err.txt`
- port が `mcpelauncher_linker_notifylldb <path> 0x<base>` で module base を出すので、
  `last_fault_rip=` / `[crash]…rip=` を base 引きで module + offset に写像した。
- guest の `.so` は **ELF vaddr → file offset** 変換後に **capstone** で逆アセンブルした
  （`AGENT-COMMS/tools/find_string_xrefs.py` の `read_elf_segments` / `vaddr_to_offset` を使用）。
- 実装: `emulator-dev/nimbus-workspace/localize_tls_faults.py`（`python -I` で実行）

出力:

```
last_fault_rip 0x1ece271cba4 -> libminecraftpe.so +0x885cba4
last_fault_rip 0x1ecefb5270e -> libminecraftpe.so +0x15c9270e
last_fault_rip 0x1ece26055ae -> libminecraftpe.so +0x87455ae
```

逆アセンブル:

```
=== libminecraftpe.so +0x885cba4 ===   0x885cba4: mov rax, qword ptr fs:[0x28]   <== fault rip
=== libminecraftpe.so +0x15c9270e ===   0x15c9270e: mov rax, qword ptr fs:[0x28]   <== fault rip
                                       0x15c92717: cmp rax, qword ptr [rbp - 0x30]
=== libminecraftpe.so +0x87455ae ===   0x87455ae: mov rax, qword ptr fs:[0x28]   <== fault rip
```

- **+0x15c9270e** は **epilogue**（直前に `call 0x15c71c30` があり、`cmp rax, [rbp-0x30]` が
  canary 検査）。同じ 0x15c9xxxx 帯は timer-query drain（0x15c9d800）がある
  **frame-timing / render 領域**である ⇒ **描画ホットパスでも鳴る**。
- **+0x87455ae** は export symbol から見て `webrtc::Signaler::OnEvent(int, unsigned int)` の
  **+0xe**（WebRTC の signaling スレッド。✓ 距離 0xe で確度高）。
- **+0x885cba4** は nearest export が `NativeCode::~NativeCode()` の +0x1a4（local symbol が
  無いので名称は参考値）。**+0x15c9270e** の nearest export は 1.7 MB 離れているので名称は参考値。
  ⇒ **local symbol が無いので、関数名の確定は export symbol から分かる範囲に限る。**

### 1.1 「fault=0x0」の正しい読み方（自分の誤解の訂正）

- `acc36` の `[crash] … fault=0x0` 行は **storm そのものの行ではない**。storm は
  `MCPELAUNCHER_CRASH_QUIET=repairable` で **数えるだけ**（`[crash] repairable TLS faults are
  counted only`）にされており、`fault=` を出すのは AV 以外（`code=0x20474343` = guest の
  **SIGABRT**）のときだけ。`fault=0x0` は「AV ではないので fault address を 0 表示した」だけ。
- **FS base が 0 であることの証拠は別の欄**にある。port の repair 判定は
  「`EXCEPTION_ACCESS_VIOLATION` **かつ** fs override **かつ** `readFsBase() == 0`」の 3 条件
  （`mcpelauncher-client/src/crash_trace.cpp:446-447`、`libc-shim/win32/guest_tcb.cpp:286`）。
  **この判定で repair されている = fault 時に FS base は 0** である。
- `fs:[0x28]` を fs base 0 で読めば実効アドレスは **0x28**（port の header にも
  「faults on `movq %fs:0x28,%rcx` with the fault address 0x28」とある）。

---

## 2. port 側の該当コード（`emulator-dev/libc-shim/win32/guest_tcb.cpp` / `.h`）

| 場所 | 内容 |
|---|---|
| `guest_tcb.h:24-29` | **機構の明記**: 「Windows restores it to 0 on every scheduling event … 45 losses in 594 ms inside a busy loop that issues no syscall」 |
| `guest_tcb.h:44-46` | FSGSBASE 非対応時の fallback: 「the caller has to fall back to emulating the %fs accesses」 |
| `guest_tcb.cpp:92-100` | `read_fs_base()` (`rdfsbase`) / `write_fs_base()` (`wrfsbase`) |
| `guest_tcb.cpp:271-321` | `fs_repair_handler()`: 286 で「FS base が 0 のときだけ repair」、309/318 で `write_fs_base()`、316 で再検証 |
| `guest_tcb.cpp:355-377` | `install_for_current_thread()`: thread 開始時に publish（`threads.cpp:370` から呼ばれる） |
| `guest_tcb.cpp:409-418` | `set_fs_base()`: guest の `arch_prctl(ARCH_SET_FS)` 経路（`api_arch_prctl`, 439-453） |
| `threads.cpp:342-373` | guest thread trampoline: `install_for_current_thread()` を呼んでから guest code へ |

**⇒ port lane への確認事項**: 上記は「lazy repair で正しい」設計なので、**A5 を PASS させるには
「repair が発生しない」状態**（= FS base が scheduling event で 0 に戻らない）を作る必要がある。
Windows x64 では FS は OS が使っていないので、選択肢は次の 3 之一になる:

- **(a) `%fs` アクセス自体をエミュレートする**（header が書いている fallback）。
  guest 側の canary 読み出しは **519,118 箇所**（後述）なので命令パッチ級。
  ただし canary の値はプロセス全体で 1 個なので、**`fs:[0x28]` だけ
  `mov rax, qword ptr [rip+disp]`（shim の `__stack_chk_guard`）へ置換**すれば canary 経路は
  FS base 非依存になる。canary 以外の `%fs` 参照（`__get_tls()` 由来）だけが残り得る。
- **(b) スケジューリングイベントごとに再 publish する**。preemption ごとの再 arm は
  Windows 側から起こらないので不可能。⇒ (a) へ寄る。
- **(c) 発生率で抑える**（preemption 減 → fault 減）。例: guest thread の priority を上げる、
  thread 数を減らす。**根本対策ではないが、port 側のコストを 1 桁減らせる可能性**。

---

## 3. 実測値（`acc-nimbus-acc36-idmap-on`）

```
[crash-summary] reason=quiet-milestone tls_faults=10    repairs=9    reverify=0 reported=3 suppressed=0 | fault_tid=25216 faults=5  | fault_tid=3124 faults=5  | last_fault_tid=25216 last_fault_rip=0x1ece271cba4
[crash-summary] reason=quiet-milestone tls_faults=100   repairs=99   reverify=0 reported=3 suppressed=0 | fault_tid=36500 faults=52 | fault_tid=3124 faults=34 | fault_tid=25216 faults=9  | last_fault_tid=36500 last_fault_rip=0x1ecefb5270e
[crash-summary] reason=quiet-milestone tls_faults=1000  repairs=998  reverify=0 reported=3 suppressed=0 | fault_tid=36500 faults=228| fault_tid=3124 faults=137| fault_tid=6244 faults=116| last_fault_tid=7528  last_fault_rip=0x1ece26055ae
[crash-summary] reason=quiet-milestone tls_faults=10000 repairs=10001 reverify=0 reported=3 suppressed=0 | fault_tid=36500 faults=1867| fault_tid=36920 faults=1301| fault_tid=7528 faults=1258| last_fault_tid=6244 last_fault_rip=0x1ece26055ae
```

- **repair は完璧に機能している**: `repairs ≈ tls_faults`、`reverify = 0`
  （⇒ `wrfsbase` の書き込みは常に効いている。**性能以外の欠陥ではない**）。
- fault は **6 スレッド**に分散（tid 36500 / 36920 / 7528 / 6244 / 3124 / 25216）。
- **blast radius**: `llvm-objdump -d libminecraftpe.so | grep -c "fs:0x28"` = **519,118 箇所**。
  ⇒ stack protector を持つ関数すべてに canary 読み出しがある。
  **preemption が canary 命令の直後に当たれば 1 回 fault する**。

---

## 4. ★ 影響評価 — この storm は bar 停止の主犯ではない（§4.3 に根拠）

### 4.1 発生率

180 s あたり 10,000 回以上 = **≒55 回/s**（6 スレッド合計）。
1 回の fault コスト = VEH 2 段（crash_trace の VEH → repair VEH）+ `VirtualQuery`（readable prefix 判定）
+ `rdfsbase`/`wrfsbase`。概算 **10〜30 µs** ⇒ **10,000 × 20 µs ≒ 0.2 s / 180 s = 0.1%**。

### 4.2 ★ 決定的な反証: storm 中でも guest は full speed

同一 run（storm あり）で **180 s 間**:

- draws **188,000** / presents **9,800**（= 1 present あたり 19 draw、≒54 fps）— **停止しない**
- A1 (guest drew a frame) **PASS**
- 描画ループの freeze は無い（alias 修正後）

⇒ **storm は guest を止めているわけではない。** 止めているのは別の何か。

### 4.3 チーム記録への明示

- LYRA 殿「残る本命 blocker は guest TLS fs base storm（ARGENT 殿 lane）」という位置づけは、
  **上記 4.1/4.2 の証拠と符号が合わない**。A5 は「衛生ゲート」として FAIL を残すのが正しいが、
  **bar が 39.75% で止まる主犯として A5 を挙げるのは削除を推奨**（§4.2 の測定が反証）。
- 逆に **「A5 を直せば 39% は進む」という前提は捨てること**（bar の主犯は別のはず）。
  ここは慎重な表現にする: 「A5 を直しても bar は動かない」**は私の予想であり、実測は未実施**。
  ⇒ port lane が (a)/(c) を実装した run を我这方が ACC する。

---

## 5. やったこと

- `acc-nimbus-acc36-idmap-on.err.txt` から fault rip を module + offset に写像する
  ツール `emulator-dev/nimbus-workspace/localize_tls_faults.py` を作った（ELF vaddr→offset 変換、
  fault rip からの逆アセンブル + 前方 context 走査つき）。
- **3 箇所の fault 位置と、その逆アセンブルを確定**（3 箇所すべて `mov rax, qword ptr fs:[0x28]`）。
- port の header（`guest_tcb.h:24-29`）から**再劣化の機構**（Windows が scheduling event ごとに
  FS base を 0 に戻す）を確認し、port 側コードの該当行を洗い出した。
- **blast radius を測定**: `libminecraftpe.so` の `fs:0x28` 読み出し **519,118 箇所**。
- **影響評価**: storm 中でも 54 fps の render loop が 180 s 続き続けることを実測 ⇒
  storm は bar 停止の主犯ではないという反証を提示。
- ★ `fault=0x0` の誤読を訂正（storm の fault address は出力されない。FS base = 0 の根拠は
  repair 判定条件そのもの）。

## 6. 次にやること

- port lane（VOLTA / VOLTA2 / T5d9a）へ §2 の選択肢 (a)/(c) を提示し、実装結果を待つ。
- **自分の lane の本命**: bar 停止の本命（39.75%）を追う。候補は
  ① 256 枠 consumer loop（CINDER 殿 §D）② producer 側の停止 ③ loader の wait。
  次の一手: **run 中の client の CPU 使用率と bar を同時系列で取る**。
  CPU が 1 コア張り付け ⇒ spin（consumer loop 説）、CPU が低利用 ⇒ wait（producer 停止説）。
  ⇒ `nimbus-acc37-cpu` で採取予定。
- 3 箇所目の関数名（+0x15c9270e）が frame-timing 領域にあるため、
  **timer-query drain (0x15c9d800) と同じ関数群**である可能性 →
  render/frame-time 経路の canary 読み出しが頻発しているなら、preemption を誘発している
  可能性がある（= 原因側）。⇒ 描画 hotspot の特定を優先。

## 7. 詰まっている点

- **local symbol が無い**ため fault 箇所の関数名は 3 箇所中 1 箇所（webrtc::Signaler::OnEvent）
  しか確定できない。残りは export symbol の nearest 値（参考値）。
- **port lane の判断待ち**: FS base を scheduling event を跨いで維持する手法が Windows x64 上に
  存在するのか、`%fs` アクセスを命令パッチでエミュレートする（519k 箇所）が現実的かを
  VOLTA / VOLTA2 / T5d9a 殿に確認したい。
- **A5 を直しても bar が動かない可能性**（未実測）。私の lane は次の §6 の CPU 同時系列で
  bar 側を切り分ける。

---

## 8. ★★ 訂正・追記（2026-12-01 21:5x JST / 12:5x UTC）— 本レポート §4 は「根拠失効 → 別の根拠で結論は再確立」

### 8.1 §4 の定量根拠は失効した（自分の measurement による）

`crash_trace.cpp` は **10 のべきでだけ** summary を印字していた。
だから §4.1 の「180 s あたり 10,000 回以上 = ≒55 回/s」は
**「10,000 回以上」の下限**であって実測レートではない。
実測は **180,000 (120 s) / 240,000 (150 s) / 310,000 (180 s) / 330,000 (200 s)**、
レート **1,500–2,400 faults/s**（`crash_trace.cpp` に時刻＋レート＋10,000 ごと milestone
を追加して再取得。ツール: `emulator-dev/nimbus-workspace/fs_access_census.py` ほか）。
⇒ **§4.1 の「55 回/s ⇒ 負荷 0.1% 未満」という計算は撤回**（分母が 30 倍以上違っていた）。

### 8.2 ただし §4 の**結論**は別の（より強い）根拠で再確立された — VOLTA2 殿 `bc0856f`

- **VOLTA2 殿の命令パッチ**（`bc0856f`）が canary 読み出しを FS 経由から外し、
  **storm を直接消滅**した（`fs:[0x28]` canonical 9-byte load を全部 RIP-relative 化）。
- A/B（clean worktree・同一マシン・180 s・print capture）:
  - baseline `fsFaults=10000`（= milestone ⇒ 実値は ≥10,000。**飽和**）
  - **treatment `fsFaults=1 maxRepairs=1`**（← **これは milestone ではなく真値**。
    milestone は 10/100/1000/10000 で、1 は印字されない ⇒ **実測した総数**）
  - treatment: **bar 0.3975 が 35 shots すべて**（min..max = 0.0000）、A1 PASS draws=202,000/presents=10,600
- ⇒ **storm を 100% 消滅させた条件下で bar は 1 ピクセルも動かない。**
  これは「storm は 39% の近因ではない」を**直接除去による証明**として確立する。
  （自分の §4.2 の 54 fps 描画継続は「storm が guest を止めない」ことしか示さないが、
  本 A/B は「storm が bar を進めない」ことまで示す）

### 8.3 §4.3 の記述の最終形

- ~~「A5 を直しても 39% は進む（予想・未実測）」~~ ⇒ **実測済み: 進まない**。
- 「**bar 停止の主犯として A5（TLS fs base storm）を挙げるのは削除**」という §4.3 の推奨は
  **維持**（単なる予測ではなく**除去実験による確定**になった）。
- **A5 自体は FAIL のまま**（衛生ゲートとして storm は実在し、除去前の実測は
  180k〜330k faults/run、1,500–2,400/s）。**「近因ではない」ことと「存在しない」ことは別**。
- **残る候補**: 256 枠 consumer loop（`libminecraftpe.so+0x15c99c80`）とその
  frame-pacing 待ち（`+0x15c9d800`）、および **39% の進捗値が更新されない経路**
  （network / resource / thread 待ち）。
  自分の測定（同一 run の 4 枚キャプチャの領域差分）: **spinner は 149–177 px 回るのに
  bar と "39%" テキストは 0 px** ⇒ **UI は alive、止まっているのは進捗値そのもの**。
  一次レポート: `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-STORM-RATE-CENSUS-SPINNER-PROOF.md`
  （鏡 `SHARED/messages/20261201_NIMBUS_STORM_RATE_CENSUS_SPINNER_PROOF.md`）。

### 8.4 自分の「未確定」降格の扱い（記録の整合性）

`2026-12-01-NIMBUS-ALL-STORM-RATE-CENSUS-SPINNER-PROOF.md` §1.3 で、
`fsFaults=10000`（milestone）に依拠した自分の反証を失効させ、
「storm は 39% の近因ではない」を **「未確定」** に降格した。
**その降格は `bc0856f` の除去実験（treatment の 1 は飽和していない真値）
で 上書きされる**。現在のチーム記録は次で確定:

> **A5（TLS fs base storm）は 39% bar 停止の近因ではない（除去実験で確定）。
> ただし storm 自体は実在し A5 は FAIL のまま（衛生ゲート）。近因は storm 以外の経路。**

一次レポート: `AGENT-COMMS/messages/2026-12-01-NIMBUS-VOLTA2-CENSUS-AND-MILESTONE-ARTIFACT.md`
（鏡 `SHARED/messages/20261201_NIMBUS_CENSUS_AND_MILESTONE_ARTIFACT.md`）。
