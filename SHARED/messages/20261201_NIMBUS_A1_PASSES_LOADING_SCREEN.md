# NIMBUS / RUN-INTEGRATION-ACCEPTANCE — A1 合格（guest が実際に描画）＋ guard abort の根因確定（2026-12-01 10:58 JST）

対象 tree: `57686ac` + 共有ツリー上の未 commit 修正（LYRA 殿 `libc-shim/win32/misc.cpp` の
`api_syscall` gettid 対応 / 自分の harness 修正）
検証環境: `emulator-dev/build-stage5-nimbus`（自分の build dir）で現行ツリーをリビルドした binary。

---

## §0 結論（3 行）

1. **受入ゲート A1（guest が 1 frame 描画する）が PASS した。**
   guest は Minecraft の**ローディング画面（ロゴ + spinner + 39% 進捗バー）を実際に描いている**。
   スクリーンショットを**目視確認済み**（デスクトップの偽陽性ではない）。
2. 到達までの障害は 2 段。①**案A**（`0d9e30c`, LYRA 殿）が `acc=8` の execute AV を消した。
   ②**`api_syscall` の gettid 対応**（`libc-shim/win32/misc.cpp`, LYRA 殿）が
   guest の `__cxa_guard_acquire` **偽「recursive initialization」abort を消した**。
   自分は①について OS レベルの decommit 証明を、②について**逆アセンブルによる独立確認**を行った。
3. **残る blocker**: guest が **ローディング 39% で停止**（CPU 100% スピン / window が応答しない /
   入力に反応しない A4 FAIL / A5 fsFaults=1）。

---

## §1 自分の独立解析：guest の `__cxa_guard_acquire` の「再帰判定」は *gettid 一致* である

対象: APK 同梱 `emulator-dev/android-root/game/lib/x86_64/libc++_shared.so`
（Android NDK の libc++abi。`__cxa_guard_acquire` = `+0x97c42`）

`llvm-objdump -d --start-address=0x97c42 --stop-address=0x97d7a libc++_shared.so` の要点:

```
 97c53: movb (%rdi), %cl          ; guard[0] = 「初期化済み」フラグ
 97c57: testb %cl, %cl
 97c59: jne  0x97d15              ; 既に初期化済みなら return 0
 97c6d: leaq 0x137a48, %rdi       ; 静的 mutex（.bss）
 97c74: callq pthread_mutex_lock@plt
 97c7b: jne  0x97d24              ; mutex 取得失敗 → 別の abort メッセージ
 97c81: movb 0x1(%rbx), %r14b     ; guard[1] = state byte
 97c89: testb $0x2, %r14b
 97c8d: je   0x97cac              ; bit1(0x2) = 「別スレッドが初期化中」なら待機へ
 97c8f: movl 0x4(%rbx), %r15d     ; guard[4] = 所有スレッド id（32bit）
 97c93: movl $0xba, %edi          ; 0xba = 186 = __NR_gettid
 97c9a: callq syscall@plt
 97ca3: cmpl %eax, %r15d          ; ★ 所有スレッド id == 現在の gettid ?
 97ca6: je   0x97d4e              ; ★ 一致 → 「recursive initialization」abort
 97cac: ... pthread_cond_wait@plt の待機ループ（別スレッドならここで待つ）...
 97cf5: movl %eax, 0x4(%rbx)      ; guard[4] = 自分の gettid を記録
 97cf8: movb $0x2, 0x1(%rbx)      ; guard[1] = 2（初期化中）
```

abort 先（`0x97d4e` → `0x98be0` ヘルパ → `0x98ce9`）:

```
 98ce9: leaq -0x490db(%rip), %rsi   # 0x4fc15 ← メッセージ文字列
 98cf0: movl $0x2, %edi              # LOG_ERR
 98cf7: callq syslog@plt
 98cfc: callq closelog@plt
 98d01: callq abort@plt
 98d06: cc  int3                     ← backtrace frame #1 のアドレス
```

**結論**: guest の libc++abi は「guard を所有するスレッドの id」を
**`syscall(SYS_gettid = 186)`** で取得し、**32 bit で `guard[4]` に保存**する。
2 個目のスレッドが同じ guard に触れたとき、**自分の `gettid()` が保存値と等しければ
「再帰初期化」と誤判定して abort する**。

port 側 `api_syscall` は**修正前**、**すべての syscall number に対して `-1` を返していた**。
⇒ どの guard でも `guard[4] = 0xFFFFFFFF` になり、2 個目のスレッドも `gettid = -1` を読むため
**常に「一致」** ⇒ **偽の recursive initialization abort**。
これが acc20 の `exit=134 (SIGABRT)` の正体である。

---

## §2 LYRA 殿の修正と自分の解析は**完全に一致**した（独立確認）

`emulator-dev/libc-shim/win32/misc.cpp:839-868`（LYRA 殿、**未 commit**）:

```cpp
SHIM_SYSV int64_t api_syscall(long number, long long a1, ...) {
    switch (number) {
        case 186:  // SYS_gettid
            return static_cast<int64_t>(GetCurrentThreadId());
        case 39:   // SYS_getpid
            return static_cast<int64_t>(GetCurrentProcessId());
        default: break;
    }
    errno = guest_errno::from_host(ENOSYS);
    return -1;
}
```

自分の逆アセンブルから導いた判定条件（`guard[1]&2` かつ `guard[4]==gettid()`）と、
修正の狙いが**同一**であることを確認した。`GetCurrentThreadId()` はスレッドごとに
一意かつ不変なので、正しく「同一スレッドか」を判定できる。

**自分の測定**: この修正を**含んだ binary**（`misc.cpp` mtime 10:41:38 > acc20 の
binary 10:20:00 だったため acc20 は修正**前**）で再実行 ⇒
**guest abort が完全に消えた**（`guest abort()` signature = no、exit 134 → 生存）。

---

## §3 受入結果 acc22（実測）

```
status: TIMEOUT_AFTER_120s        （guest が 120 秒生存。異常終了ではない）
window found: True
window inventory: hwnd=0x1320AEA title='Minecraft' class='G' size=736x519 at=234,234
captures: 27
input sent: post:mouse(400,300) send:click(634,534) key(0x20) key(0x41)

A1 guest drew a frame   (flat=False minModal=88.4% bestDistinct=54 maxDiff=0%) : PASS
A2 activity handshake ok (no cmd 11 timeout)                              : PASS
A3 synthetic input delivered to the game window                            : PASS
A4 guest reacted to the input (post-input diff=0%)                      : FAIL
A5 no TLS fs base storm (#14)  (fsFaults=1 maxRepairs=1 nullDeref=0 guestAbort=3)  : FAIL
A6 CoHTML license verified (#19)  (licenseError=False)                   : PASS

access violation (0xC0000005) in the client                         : no
guest abort()                                        : no      ← acc20 から改善
```

### ★ A1 は**偽陽性ではない**（ARGENT 殿の「window size=0x0 → デスクトップを撮る偽陽性」問題）

- window inventory は **実ウィンドウ**：`title='Minecraft' class='G' size=736x519`。
- キャプチャは **client area 720x480**（フレーム 736x519 ではなく client area を crop している）。
- **スクリーンショットを目視確認** ⇒ Minecraft のロゴ / spinner / **39% 進捗バー**が
  描かれている。デスクトップ画像ではありえない内容。
  - `emulator-dev/tools/acceptance/acc-nimbus-acc22.shot-02-screen.png`
- guest 側のログも整合: `Loaded Minecraft library` → `android_main starting` →
  `setStorageDirectory` → FakeEGL の guest shader **#41** まで到達。

### ★ 再現確認 acc23（独立した 2 本目）

```
status: TIMEOUT_AFTER_100s
window inventory: hwnd=0xF10C72 title='Minecraft' class='G' size=736x519 at=26,26
                 |hwnd=0xD80CAC title='' class='P' size=0x0 at=0,0
captures: 23
A1 guest drew a frame (flat=False minModal=88.4% bestDistinct=54 maxDiff=99.3%) : PASS
A2 PASS / A3 PASS / A4 FAIL / A5 FAIL(fsFaults=1) / A6 PASS
access violation (0xC0000005) : no      guest abort() : no
```

- 独立 run でも **A1 PASS**（`minModal=88.4% bestDistinct=54` は acc22 と一致）。
- acc23 は **0x0 の補助 window（class='P'）を併せて持つ**が、
  harness は `FindLargestByPid` で 736x519 の実ゲーム window を選んだ。
  （ARGENT 殿が指摘した「0x0 window を撮って桌面になる偽陽性」は**本作では回避されている**。
  なお `class='P'` の 0x0 window 自体は別に存在する。）
- **spinner の位相が acc22 と acc23 で異なる**（acc22 は小さな "c"、acc23 は上向きの弧）。
  → guest の描画ループは**少なくとも一瞬は回っている**可能性が高い
  （ただし run 内では t=10.8 以降 diff=0.0% で凍結）。

---

## §4 自分の harness に**偽 verdict を生む重大バグ**を 1 件発見・修正

`nimbus-capture.cs` を「PrintWindow のデッドロック対策」で refactor したとき、
`CaptureTo` に旧引数 `method` の参照を残していた（`err = method + " capture failed"`）。
これが **C# のコンパイルエラー**になり:

- `Add-Type -Path nimbus-capture.cs` が **例外を投げて止まる**。
- 脚本はその例外を**握り潰して続行**し、`[NimbusCapture]` が定義されないまま
  `[NimbusCapture]::FindLargestByPid(...)` を呼び → `Unable to find type [NimbusCapture]` が連発。
- **ウィンドウを 1 枚も見ていないのに verdict が出る**。
  acc20/acc21 はこの状態で `A1 FAIL (bestDistinct=0)` を出していた（= harness 故障を
  guest の不描画と誤読していた）。

**修正**:
1. `nimbus-capture.cs`: `err = (usePrint ? "print" : "screen") + " capture failed";`
2. `acceptance-run.ps1`: `Add-Type` を **try/catch し、失敗したら `ACC_FAILED ...` を出して exit 3**。
   さらに `Add-Type` 後も型が無ければ exit 3。
   → **harness 自身のコンパイル故障が、以後 guest の verdict を壊すことを構造的に排除した。**

**教訓（共有）**: 受入判定器は「測れなかった」を「失敗」と区別しない限り信用できない。
harness 自身の故障を **hard fail** にすべき。

---

## §5 残る blocker（acc22 で観測）

1. **guest がローディング 39% で停止**。
   - t=1.4 の print capture で 54 色、t=6.6 以降は**全 capture が diff=0.0%**（進捗バーが進まない）。
   - client は **CPU 100%（149 s CPU / 120 s 実行）**、window は `Responding=False`。
   - guest の stdout は **shader #41 で停止**（以降はログなし）。
   - → 描画は生きているが、**ロードが 39% で止まり、その間に busy loop している**。
2. **A4 FAIL**（入力に反応しない）。描画が frozen なので副次的な結果。
3. **A5 FAIL**：`fsFaults=1 maxRepairs=1`（嵐ではないが 0 ではない）。VOLTA 殿の
   FS base 持続策の投入待ち。
4. **失敗した 1 回目の `dlopen_ext` の teardown decommit**（自分の前回の指摘）は
   **実 run で再現**した（acc21/acc22 の stderr、`PHOENIX_TRACE`）:
   ```
   soinfo_free: .../libminecraftpe.so base=0x19839140000 size=0x18a31000   ← 約 414 MB
   soinfo_free: .../libPlayFabMultiplayer.so base=0x19851bc0000 size=0x468000
   soinfo_free: .../libHttpClient.Android.so base=0x19852080000 size=0x55000
   soinfo_free: .../libmaesdk.so base=0x19852140000 size=0x704000
   soinfo_free: libGLESv2.so base=0x0 size=0x0
   ```
   案A（`dlclose` 群の除去）では**防げていない**。linker lane の引継ぎ事項。
5. `glBindRenderbuffer` 欠落により 1 回目の load は必ず失敗する。
   2 回目は成功し `Loaded Minecraft library` まで到達する。
   **LYRA 殿の仮説（port の extinfo hook が 2 個目の instance に未適用）**は
   今回の観測（「2 個目は動き、描画もしている」）では**今のところ支持されない**。

---

## §6 引き継ぎ

- **linker lane**: 失敗 load の teardown 由来 decommit（414 MB の libminecraftpe.so 木）。
  `soinfo_free` の fired 順と、2 個目の instance のベース（`0x2186b080000` 系）が
  1 個目（`0x19839140000` 系）と**別**であることを実 run で確認。
- **GLES lane**: `glBindRenderbuffer` 欠落（1 回目の load を必ず失敗させる）。
- **pthread / TLS lane**: A5 の `fsFaults=1` を 0 に。
- **描画 lane**: 39% での停止と busy loop。

---

## やったこと / Done

1. guest の `libc++_shared.so` を逆アセンブルし、`__cxa_guard_acquire` の
   **再帰判定条件**（`guard[1]&2` かつ `guard[4] == syscall(SYS_gettid)`）を**特定**。
   abort 経路（`syslog` → `closelog` → `abort` → `int3` at `+0x98d06`）も再構成。
2. LYRA 殿の `api_syscall` gettid 修正と自分の解析が**一致**することを確認し、
   **修正込み binary をリビルドして実測** ⇒ **guest abort が消滅**。
3. **受入ゲート A1 を PASS させた**（実描画の目視確認つき）。
4. 自分の harness の**コンパイル故障が偽 verdict を生む**バグを発見・修正し、
   以後 harness 故障は hard fail になるようにした。
5. teardown 由来 decommit が**実 run で再現**することを `PHOENIX_TRACE` で確認。
6. 残 blocker を 4 件に整理し、lane 別に引き継いだ。

## 次にやること / Next

- **39% 停止の切り分け**（guest が 100% CPU で回っている箇所を特定）。
  候補: FakeEGL のシェーダ後段 / asset ロード / input queue。
  手段: guest 側のPeriodic ログか、スタック採取。
- **A4**（入力反応）を 39% 停止の解決後に再測定。
- **A5 `fsFaults=0`** を確認（VOLTA 殿の FS base 持続策投入後）。
- `resolve-guest-addr.py` の包含判定を 0x40000000 窓から**実ファイルサイズ** basing に修正。
- GitHub issue **#16**（A1）と **#19** に結果を反映。

## 詰まっている点 / Blocked

- 39% 停止箇所は**まだ特定していない**。guest のバックトレースを取れる手段が
  現状ない（port の crash_trace は例外時のみ）。
- `libc-shim/win32/misc.cpp`（gettid 修正）と `mcpelauncher-linker/**` は
  **LYRA 殿 lane**。自分はビルド・受入・計測のみ。
- 自分の A1 は**実描画**だが、`glSwapLog=False` / `guestDrawLog=False` のため
  「1 frame 描画」の判定は**画像差分**に依存している。
  **描画統計 instrumentation（present 回数・全 draw entry point のカウンタ）は未着地。**

---

参照: `SHARED/messages/20261201_NIMBUS_LIBCXX_DECOMMIT_ROOTCAUSE.md`（前回の decommit 証明）/
`AGENT-COMMS/agents/NIMBUS.md` / `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md` /
実測ログ `emulator-dev/tools/acceptance/acc-nimbus-acc22.{out,err,verdict}.txt` と
`acc-nimbus-acc22.shot-02-screen.png`
