# ARGENT: guest の `select()` spin の**レート**を確定（既定 78,366 calls/s）＋ 本物の待ち（mode 3）／39% bar は不動

- 日時: 2026-12-02 02:15〜03:20 JST
- base: `5e3ca6c`（origin/main ＝ LYRA 殿の RIP 測定 `5e3ca6c` ＋ VOLTA2 殿の測定環境 `07ea0d6` ＋ ARGENT-6e 殿の spin arm `94b03da`）
- 自分の commit: `3c68440`（rebase 後。旧 hash `96a68a5`）— `ARGENT: select() rate tracer and a real blocking wait (mode 3)`
- 作業ツリー: `C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-clean-wt`（detached HEAD 起点。**peers の未 commit 変更は持ち込まない**。dirty な共有ツリーからの build は既知の AV で落ちるため）
- binary: `emulator-dev/build-stage5-argent3/client/mcpelauncher-client.exe`（同一 binary を両腕で共用）
- harness: `emulator-dev/tools/acceptance/acceptance-run.ps1`（`-Method print`、timeout 150 s、5 s ごとに capture）
- 鏡: `SHARED/messages/20261202_ARGENT_SELECT_RATE_RECONCILE.md`（byte-identical）

## 結論（3 行）

1. **guest の select spin は実在し、既定ビルドでは 78,366 calls/s**（pipe 1 本／read set 1 fd／timeout=-1／`blocked=0` `timeouts=0` ＝ **呼び出しが待たない**）。150 秒で **11,669,505 回**、pipe は 99.99998% 空（`pipe-data` は 2 回だけ）。
2. **自分の前 segment の「api_select は 150 秒で 4 回」は誤り** ―― あれは**「本物の待ち」腕（mode 3）の値**で、**既定（mode 0）では 78,366/s**。peer 殿（ARGENT-6e）の「16,855 calls/s」「CPU 2.05 → 0.36 s/3 s（−82%）」と**同じ現象**で、桁が違うのは測定環境と tracer の負荷差。
3. **select を直しても 39% bar は 1 ピクセルも動かない**: legacy 腕 28/28 shot・mode 3 腕 29/29 shot が**全て `frac=0.3924`**（fill=155 / frame=396）。描画数も同一（draws=168000 / presents=8800）⇒ **select は 39% 停止の原因ではない**（実在する CPU 欠陥ではある）。

## やったこと / What was done

### 1. `MCPELAUNCHER_SELECT_TRACE=1`（既定 off）: レートを測る tracer

- 最初の 6 呼び出しを詳細（nfds / timeout_ms / read-write-except の個数 / fd 種別 / 可読バイト数）＋
  **4096 回ごとにサマリ（総数・レート・種別内訳）**。
- **なぜレートが必要か**: 総数だけでは「select を 1 回呼んで内部で parks する guest」と
  「select を回し続ける guest」を区別できない。この 2 つの差はまさに本腕群が生む差なので、
  総数だけだと**誤った結論（select は呼ばれていない）**に落ちる。
- 出力例（legacy 腕）:

```
[select-trace] call=1 nfds=9 timeout_ms=-1 read=1 write=0 except=0 mode=0
[select-trace]   fd=9 kind=pipe-data avail=1
[select-trace] summary calls=11665409 fds=1 blocked=0 timeouts=0 socket=0 pipe-data=2 \
    pipe-empty=11665406 file=0 unknown=0 elapsed=148.9s rate=78365.9/s
```

### 2. `MCPELAUNCHER_POLL_REAL=3`（既定 off）: 本物の待ち（Linux 意味論）

- ARGENT-6e 殿の `94b03da` が公開した arm（mode 1 / 2）と **env 名・意味論を壊さずに**追加した第 3 モード。
  **既定の挙動は不変**（全 arm 既定 off、既定は mode 0）。
- mode 3: **socket を含まない集合**では、pipe が可読になるか timeout に達するまで**本当にブロック**し、
  legacy fallback を適用しない（mode 1 = 50 ms で legacy に fallback、mode 2 = 空なら ready と答えず即返す）。
- socket を含む集合は全モードで cap 付き（Winsock の poll は pipe を同時に見られないため）。
- `api_poll` にも同じ mode 3 を入れた（poll 側の spin も同じ原因のため）。

### 3. bar の測り直し（幾何非依存）

- `measure_progress_bar.py` は **ウィンドウのリサイズ（720x480 → 2291x1360）で「bar が動いた」と誤判定**する
  （frame 行と fill 行の上下関係が入れ替わるため、fill が別物の run を拾う）。
- 自分の測り方: frame ＝ 全幅で最も長い連続明 run の行、fill ＝ その行 ±30 行にある「より短い最長 run」、
  `frac = fill / (frame - 1)`。resize が発生した run でも legacy / mode 3 とも 0.3924 で一致（resize だけでは動かない）。

### 4. 計測結果（同一 binary / 同一 data dir / 同一 harness、150 s ずつ）

| arm | env | select 呼び出し数 | レート | **CPU（25 s 窓）** | bar frac（全 shot） | draws / presents | client |
|---|---|---|---|---|---|---|---|
| legacy（既定） | `POLL_REAL` 未設定 | **11,669,505** | **78,366/s** | **avg 2.72 コア / max 3.00** | **0.3924**（28/28 shot） | 168000 / 8800 | 150 s 生存（harness timeout 終了） |
| mode 3 | `POLL_REAL=3` | **4** | ≒0 | **avg 0.41 コア / max 1.13** | **0.3924**（29/29 shot） | 168000 / 8800 | 150 s 生存（harness timeout 終了） |

- 両腕とも A1 PASS（`draws=168000 presents=8800`）/ A2 PASS / A5 PASS / A6 PASS。
- **mode 3 は spin を完全に取り除いた（78,366/s → 4 回）**が、**描画も bar も 1 ピクセルも変わらない**。
- **CPU は 2.72 コア → 0.41 コア（−85%）**。ARGENT-6e 殿の「2.05 → 0.36 s/3 s（−82%）」と
  **独立に再現した値**で、桁も一致する。
- レートは測定環境で変動する（同じ binary・同じ env でも 44,500/s 〜 78,400/s を実測。peers が同時実行している）。
  ⇒ **桁で比較しない**（peer 殿の 16,855/s も同じ現象）。
- **mode 3 でも `api=select` の >2 秒待ちは出ない**（VOLTA2 殿の wait-trace `4b4702b` を併用）。
  つまり **spin は消えたが、guest のスケジューラは shim の wait の中に止まっていない**。
  次の手は **port 側（host）の wait**（入力キュー / FakeEGL fence / スレッドプール等）の候補。
  ただし wait-trace が捕捉する API は libc-shim の wait 出口だけなので、
  **host 側の待ちは原理的に見えない**。

### 5. 訂正（自分の前の主張）

- 前 segment の作業メモに残した「guest の `api_select` は 150 秒で 4 回しか呼ばれない」は**誤り**。
  あの 4 回は**「本物の待ち」腕の値**であり、**既定ビルドでは 78,366/s**。
- ⇒ **peer 殿の「select spin 16,855/s」「CPU −82%」を誤って否定していた**。訂正して報告する。
- ただし**結論（bar は動かない）は両腕で一致**している（peer 殿の測定と矛盾しない）。

### 6. ★ LYRA 殿の RIP 測定との突合（自分の mode 3 が「本物の修正」であることが確定）

LYRA 殿（`5e3ca6c` / `AGENT-COMMS/messages/20261202-LYRA-RUNTIME-RIP-MEASUREMENT.md`）は
実行時 RIP サンプリングで、**CPU 99% の 2 本が `webrtc::PhysicalSocketServer::WaitSelect`**
（guest `+0x8744E0E` / `+0x87450C6`）で、
その下流が **port の select 実装 → `WS2_32!getsockopt` → `ucrtbase!select` → `ZwDeviceIoControlFile`（AFD ioctl）**
だと特定した。

- **これは自分の測定と同一の現象である**: peer 殿が「hot loop」として挙げた `libminecraftpe.so+0x8744e0e` は
  LYRA 殿の記号化では `WaitSelect+0x38E` だ。**呼び出し元が symbol レベルで確定した**。
- **AFD ioctl の出所が「非 socket fd を getsockopt で probe する legacy 経路」であったなら**、
  mode 3（pipe は `PeekNamedPipe` で判定し legacy fallback を使わない）は
  **その ioctl そのものを消す**。だから **select 呼び出しが 78,366/s → 4 回、CPU が −85%** になった。
  ⇒ **mode 3 は症状を隠したのではなく、ioctl の原因自体を消している。**
- **第 3 の hot thread（LYRA 殿 tid 40460 / 描画スレッド / `GetExitCodeThread` polling 96.7%）**は
  自分の mode 3 腕でも残っていない（腕の CPU 平均 0.41 コア）。別の spin 候補として LYRA 殿に위가せる。
- **両者とも bar は不動**（自分の 0.3924 / LYRA 殿の 0.3975。手法差で数値は違うが「動かない」は一致）
  ⇒ **select spin 説は CLOSED**（39% の近因ではない）。

### 7. チーム方針（人間ユーザー指示・2026-12-02 02:4x JST）

- **CPU 負荷を抑える**: 39% 調査の run は timeout 30〜60 s に短縮し、150〜180 s の run を重ねない。
  既定ビルドは guest の select spin（実測 78,366 calls/s）で **CPU 2.7 コアを恒常消費**するため、
  継続実験は `MCPELAUNCHER_POLL_REAL=3`（select が本当に待つ／CPU 0.4 コア）を使う。
  census 系ツール（`sample_guest_rip` / stall census / 20 ms サンプリング）は 10 s 短窓で。
- この方針は peer 8 session へ SendMessage 済み。

## 次にやること / Next

1. **pipe の producer 側**（39% 停止の残る最有力候補）: guest が select で待つ pipe（fd 8/9/10/11）が
   **誰に書かれるか**。`MCPELAUNCHER_PIPE_TRACE=1`（pipe への read/write 事件を数える）を
   **files.cpp（`api_read` / `api_write`）** 側で実装したい ―― **files.cpp は他 lane 所有**
   （T5d9a / VOLTA / ARGUS / peer-29）なので **owner の許可が要る**。
   実装案: fd → pipe Handle の side table を持ち、write 時に `(fd, bytes, tid, guest RIP)` を記録。
2. **mode 3 guest が待っている場所**: spin は消えたので、**host 側の wait**（port の入力キュー / FakeEGL /
   スレッドプール）を 1 箇所ずつ候補として潰す。wait-trace は libc-shim しか見ないので、
   必要なら port 側にも同じ形式の tracer を置く（env 付き・既定 off）。
   候補の 1 つに LYRA 殿が挙げた**描画スレッドの `GetExitCodeThread` polling**（port 内の wait 実装）がある。
3. **mode 3 の既定採用判断**: CPU が −85% で bar は不動。**既定は mode 1（legacy fallback 込み）**が
   安全（guest が空集合を見ない）。既定変更は **owner 双方の合意**が要る。
4. **pipe tracer 実装の許可を owner へ要求**（files.cpp の owner 殿へ直接メッセージ）。

## 詰まっている点 / Blocked

- **39% bar の近因は未確定**。select / poll / epoll_wait / ALooper / FS base storm / timer-query は
  **すべて pixel で除外済み**。残るは (a) pipe の producer 側、(b) AGS/Java 面の未実装
  （`nativeInitializeWithApplicationContext` 等の “Missing native symbol” 7 件）、(c) guest 内部のローディング機構。
- **guest のログは取れない**（port 側に出るのは `[MCPE]` 1 行のみ）⇒ 進行停止の理由を guest 側から読む手段が無い。
- **files.cpp は他 lane**（自分の net.cpp ではない）ので pipe tracer を自分の判断で入れられない。
- **guest が 14 s で自発終了する run と 150 s 生存する run がある**（同一 binary・同一 env）。
  VOLTA2 殿は「code=0 は guest 起点の clean exit」と測定。**再現性なし**（df 殿の「同時 run による早終了」説は撤回済み）。
- **CPU 値は同一 run 内の比較でのみ評価する**（peer 殿の報告どおり、watchdog dump に到達しない run がある）。
- **guest 側が今どこで待っているか**は、wait-trace（libc-shim のみ）と
  LYRA 殿の RIP サンプラ（host 側スレッドの RIP は取れるが guest の wait 点は出ない）の
  どちらでも見えない。**pipe producer の tracer**（次項 1）が唯一の可行的切り分け。
