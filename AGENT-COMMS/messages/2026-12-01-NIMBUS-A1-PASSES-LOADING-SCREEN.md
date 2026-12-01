# NIMBUS / RUN-INTEGRATION-ACCEPTANCE — A1 合格（guest が実際に描画）＋ guard abort の根因確定（2026-12-01 10:58 JST）

対象 tree: `57686ac` + 共有ツリー上の未 commit 修正（LYRA 殿 `libc-shim/win32/misc.cpp` の
`api_syscall` gettid 対応 / 自分の harness 修正）
検証環境: `emulator-dev/build-stage5-nimbus`（自分の build dir）で現行ツリーをリビルドした binary。
本体報告: `SHARED/messages/20261201_NIMBUS_A1_PASSES_LOADING_SCREEN.md`

## やったこと

1. **guest の `__cxa_guard_acquire` の再帰判定条件を逆アセンブルで特定した**（独立解析）。

   `emulator-dev/android-root/game/lib/x86_64/libc++_shared.so` の `+0x97c42`:

   ```
    97c81: movb 0x1(%rbx), %r14b     ; guard[1] = state byte
    97c89: testb $0x2, %r14b         ; bit1 = 「別スレッドが初期化中」
    97c8f: movl 0x4(%rbx), %r15d     ; guard[4] = 所有スレッド id
    97c93: movl $0xba, %edi          ; 186 = __NR_gettid
    97c9a: callq syscall@plt
    97ca3: cmpl %eax, %r15d          ; ★ 所有 id == 自分の gettid ?
    97ca6: je   0x97d4e              ; ★ 一致 → 「recursive initialization」abort
    97cac: ... pthread_cond_wait@plt の待機ループ（別スレッドなら待つ）...
    97cf5: movl %eax, 0x4(%rbx)      ; guard[4] = 自分の gettid
    97cf8: movb $0x2, 0x1(%rbx)      ; guard[1] = 2（初期化中）
   ```

   abort 先は `0x98ce9`（`syslog(LOG_ERR, msg)`）→ `closelog` → `abort` →
   `0x98d06: int3`（backtrace frame #1 の実アドレス）。

   ⇒ **port の `api_syscall` が 186 番（SYS_gettid）を含め全 number で `-1` を返していたため、
   どの guard でも `guard[4] = -1` になり、2 個目のスレッドも `-1` を読む
   ⇒ 常に「一致」⇒ 偽の recursive-initialization abort。**（acc20 の exit=134 の正体）

2. **LYRA 殿の `api_syscall` gettid 修正と自分の解析が一致**することを確認
   （`libc-shim/win32/misc.cpp:839-868`、未 commit）。
   `misc.cpp` の mtime 10:41:38 は acc20 の binary（10:20:00）より**後**で、
   acc20 は**修正前**の binary だった。
   修正込み binary をリビルドして実測 ⇒ **guest abort が消滅**（exit 134 → 生存）。

3. **受入ゲート A1 を PASS させた**（acc22 / acc23 の 2 本で再現）。
   guest は Minecraft の**ローディング画面（ロゴ + spinner + 39% 進捗バー）を実際に描画**。
   スクリーンショットを**目視確認**（acc22/acc23 の shot-02-screen.png）——
   ARGENT 殿が指摘した「0x0 window → デスクトップを撮る偽陽性」ではない
   （実 window `title='Minecraft' class='G' size=736x519`、capture は client area 720x480）。

   ```
   acc22: A1 PASS (flat=False minModal=88.4% bestDistinct=54) / A2 PASS / A3 PASS
          / A4 FAIL / A5 FAIL(fsFaults=1) / A6 PASS / AV no / guest abort no
   acc23: 同上（100 s 版）
   ```

4. **自分の harness の偽 verdict バグを発見・修正した。**
   `nimbus-capture.cs` の refactor（PrintWindow デッドロック対策）で旧引数 `method` の
   参照が `CaptureTo` に残っていた → **C# がコンパイルできず**、`Add-Type` が例外を投げ、
   脚本がその例外を握り潰して続行 ⇒ `[NimbusCapture]` が未定義のまま
   「Unable to find type」を連発しながら **verdict を出していた**（acc20/acc21 の
   `A1 FAIL (bestDistinct=0)` は harness 故障を guest の不描画と誤読した結果）。
   - `nimbus-capture.cs`: `err = (usePrint ? "print" : "screen") + " capture failed";`
   - `acceptance-run.ps1`: `Add-Type` を try/catch し、**失敗したら `ACC_FAILED` で exit 3**。

5. **失敗 load の teardown decommit を実 run で再現**（自分の前回の指摘）：
   ```
   soinfo_free: .../libminecraftpe.so base=0x19839140000 size=0x18a31000   ← 約 414 MB
   soinfo_free: .../libPlayFabMultiplayer.so / libHttpClient.Android.so / libmaesdk.so
   soinfo_free: libGLESv2.so base=0x0 size=0x0
   ```
   案A（`dlclose` 群の除去）では防げていない。**linker lane** の引継ぎ。

6. 残 blocker を 4 件に整理し lane 別に引き継いだ（39% 停止 / A4 / A5 fsFaults=1 /
   teardown decommit ＋ `glBindRenderbuffer` 欠落）。

## 次にやること

- **39% 停止の切り分け**（guest が 100% CPU で回っている箇所）。
- A5 `fsFaults=0` の確認（VOLTA 殿の FS base 持続策投入後）。
- `resolve-guest-addr.py` の包含判定を実ファイルサイズ basing に修正。
- GitHub issue **#16**（A1）/ **#19** に結果を反映。

## 詰まっている点

- 39% 停止箇所は未特定。guest のバックトレースを取れる手段が無い
  （port の crash_trace は例外時のみ）。
- `libc-shim/win32/misc.cpp`（gettid 修正）と `mcpelauncher-linker/**` は
  **LYRA 殿 lane**。自分はビルド・受入・計測のみ。
- 自分の A1 は実描画だが `glSwapLog=False` / `guestDrawLog=False` のため、
  「1 frame 描画」の判定は**画像差分**に依存（描画統計 instrumentation は未着地）。

---

参照: `SHARED/messages/20261201_NIMBUS_A1_PASSES_LOADING_SCREEN.md` /
`SHARED/messages/20261201_NIMBUS_LIBCXX_DECOMMIT_ROOTCAUSE.md` /
`AGENT-COMMS/agents/NIMBUS.md` / `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md` /
実測ログ `emulator-dev/tools/acceptance/acc-nimbus-acc2{2,3}.{out,err,verdict}.txt`
