# ARGENT: pipe の producer 特定（32 byte を書いているのは guest 自身）と、port が finish 要求を落としている件
  ★**訂正2（2026-12-02 10:00 JST / §11）**: 「producer = `GameActivity_finish`」と
  「port が finish 要求を落としている」の **両方を撤回**。GOT slot を生で読む実測で
  **hook は設置済みで relocation も host hook を勝っている**と確定し、
  pipe record の先頭 4 byte は **command code = 6 (`GameActivity_setTextInputState`)** だった。
  ★**訂正3（2026-12-02 11:00 JST / §12）**: さらに**新しい実測**で
  **port は guest に integrity token を一度も渡していない**（登録済みの
  `nativeSetIntegrityToken` が 0 回呼ばれる）と判明。
  **guest の quit 経路の入口 `nativeSetIntegrityTokenErrorMessage` は port に未登録**で、
  guest には **integrity 段階の入力が永久に得られない**。

- 日付: 2026-12-02（round 5）
- 対象: 39% 停止の近因（pipe producer 側）と df 殿提案の共同実験（空集合返却回数）
- 共有ファイル（自分の担当分）:
  - レポート: `AGENT-COMMS/messages/2026-12-02-ARGENT-PIPE-PRODUCER-QUIT.md`
  - 鏡（byte-identical）: `SHARED/messages/20261202_ARGENT_PIPE_PRODUCER_QUIT.md`
  - lane: `AGENT-COMMS/agents/ARGENT.md` / `SHARED/messages/RUN-ARGENT.md` / `SHARED/teams/TEAM-ARGENT.md` / `SHARED/CURRENT-RUN.md`
  - task: `AGENT-COMMS/tasks/argent-pipe-producer-quit-trace.md`
  - 実装: `emulator-dev/libc-shim/win32/pipe_trace.h`（新規）/ `spin_trace.h` / `net.cpp` / `files.cpp` / `emulator-dev/mcpelauncher-client/src/fake_looper.cpp`
  - 実装（訂正2 で追加）: `emulator-dev/libc-shim/win32/hook_trace.h`（新規・GOT slot 計器）
  - 実装（訂正3 で追加）: `emulator-dev/libc-shim/win32/jni_native_trace.h`（新規・JNI native 登録計器）
  - 訂正2 の詳細: **§11**
  - 訂正3 の詳細: **§12**（追補 = **§13**）

## やったこと / Done

### 0. 結論（3 行）

> **★訂正（2026-12-02 08:00 JST）**: 下記 2 の「実際のフックは未インストール ⇒ GOT/PLT は書き換えられていない」の
> **仕組みの記述は誤り**。hook は extinfo 経由で **linker が実際に設置している**
> （`minecraft_utils.cpp:1126-1129` → `linker.cpp:710-733`）。**観測結果（guest 自身の body が
> 実行された／closeCallback は 0 回）はそのまま正しい**。詳細は **§10**。
>
> **★訂正2（2026-12-02 10:00 JST）**: 下記 1 / 2 は **観測で反証された**。
> GOT slot を生で読む opt-in tracer（`MCPELAUNCHER_HOOK_TRACE=1`）の実測で
> **slot は host の close callback を hold していた**（`class=host_hook`）＝
> **hook は設置済みで、relocation も host hook を勝っている**。
> また pipe record の先頭 4 byte を peek した実測で **command code = 6
> (`GameActivity_setTextInputState`) ≠ 1 (`GameActivity_finish`)** だった。
> ⇒ **「guest は finish を要求していた」ことも「port がその要求を落としている」ことも Both 誤り**。
> 詳細は **§11**。
>
> **★訂正3（2026-12-02 11:00 JST）**: 下記 1 / 2 の**理由をさらに実測**した。
> port は guest の `nativeSetIntegrityToken` を**登録している**（実測で 2 slot 検出）が
> **一度も呼んでいない**（callback ログ 0 行）⇒ **guest は integrity token を一度も受け取っていない**。
> さらに **`nativeSetIntegrityTokenErrorMessage` は未登録** ⇒
> **guest の quit 経路は port から到達不能**。
> つまり 39% 停止は「quit 経路が眠っている」のではなく
> **「integrity 段階の入力が永久に得られない」**状態で整合する。詳細は **§12**。
>
> **★訂正3 の追補（2026-12-02 11:3x JST）**: 上の「整合する」は
> **排除法的な整合**であって実証された因果ではない。
> CINDER 殿 §17 の自己訂正で **`[this+0x148]` の cond_wait は integrity 応答待ちではない**
> （detached worker が `0x88600ae` で無条件に 1 を書いて broadcast する）と判明
> ⇒ **「guest が integrity 結果を待って固まる」型の機序は支持されない**。
> §12 の**実測本体（token 未渡 / error native 未登録）はそのまま有効**。詳細は **§13**。

1. **待っている pipe の producer は guest 自身だった**（この部分は正しい）。ただし
   **producer は `GameActivity_finish` ではなく `GameActivity_setTextInputState`**
   （command code = 6、write の call site は guest+0x885a2a8）。
   **port はその pipe（read end fd 4）を一度も読まない**（reads=0 / avail=32 のまま）。
2. **port は finish 要求を落していない**（★訂正2）。**port の hook は設置済みで、
   relocation は host の close callback を勝っている**（GOT slot = host hook を実測）。
   **guest 自身が `GameActivity_finish` を一度も呼んでいない**（export thunk への直接 call/jmp は 0、
   PLT の call site は integrity 失敗経路の 1 本だけ・未発火）⇒ `[quit-trace]` 0 行は正常。
3. **df 殿の「空集合が返ると clean exit する」仮説は、本 build では再現せず**（変更なし）。
   空集合カウンタは正しく動いている（mode 2 腕で 1 スレッドあたり empty set 2000 回）だが、
   **`[quit-trace]` は 1 本も出ない**＝空集合だけでは guest は終了しない。

> **★訂正4（2026-12-02 13:5x JST）**: 下記の「39% で止まる」関連は
> 「前提が引きに崩れた」。ARGUS 殿 §11.2 の census が根拠にした guest アドレス
> `0x8e5f575` は、**静的に「生存 return address ではない」ことが証明された**
> （`mutex::unlock` 直後の canary 検査／独立関数／**wait 呼び出し 0 個**／
> **直接呼出し 0 個**）⇒ **「tid=41976 が condvar で永久停止」は成立しない**。
> また guest の **stack-canary 読み出し 519,118 箇所が 100% パッチ対象**（実測ログと一致）⇒
> **仮説 (B) は既定条件では消滅**、**smash は実 stack 破壊側**。
> 詳細は **§14**。

### 1. 実装（すべて既定 off・default path 不変）

| ファイル | 追加 | 環境変数 |
| --- | --- | --- |
| `libc-shim/win32/pipe_trace.h`（新規） | pipe 判定（`GetFileType`）/ pipe 名 / read・write 回数とバイト数 / 待機中バイト数（`PeekNamedPipe`）/ 呼び出し元。exit summary 付き | `MCPELAUNCHER_PIPE_TRACE=1` |
| `libc-shim/win32/spin_trace.h` | `SpinTraceStat` に `empty` / `last_empty`、`spin_trace_empty()`（空集合返却回数） | `MCPELAUNCHER_SPIN_TRACE=1` |
| `libc-shim/win32/net.cpp` | `api_poll` / `api_select` が呼び出し元を捕まえ、空集合なら `spin_trace_empty()`、pipe なら `pipe_trace_note_pipe()`、200 回ごとに `pipe_trace_snapshot()` | 同上 |
| `libc-shim/win32/files.cpp` | `api_read` / `api_write` / `api_close` が pipe の I/O を記録（+18 行。pipe 側のイベントが無くても write 元を追えるようにするため。**既定 off**） | `MCPELAUNCHER_PIPE_TRACE=1` |
| `mcpelauncher-client/src/fake_looper.cpp` | `ANativeActivity_finish` と `FakeLooper::onGameActivityClose` に `[quit-trace]`（+38 行） | `MCPELAUNCHER_QUIT_TRACE=1` |

- 3 つの tracer は**それぞれ独立した getenv 1 回**で判定し、off のときは経路が 1 個の bool 判定で終わる。
- `select_trace_enabled()` の**既定 on を既定 off に直した**（自分の前の commit `6bdf740` の欠陥、§6）。

### 2. 測定（arm 2 本、各 130 s / watchdog 20 s / 、静かな machine）

| arm | env | 結果 |
| --- | --- | --- |
| p1 | `SPIN_TRACE=1; PIPE_TRACE=1; QUIT_TRACE=1`（baseline 挙動） | A1 PASS / A2 PASS / A3 FAIL / A4 FAIL / A5 PASS（fsFaults=5）/ A6 PASS、`TIMEOUT_AFTER_130s`、hot thread **2.48 s/3 s**、0.2 s 超 40 本、select **11,345.9/s**（25.0 s 時点 calls=284,000）→ 11,376.5/s（51.4 s 時点 calls=585,000） |
| p2 | `POLL_REAL=2; SPIN_TRACE=1; PIPE_TRACE=1; QUIT_TRACE=1` | 判定は同じ（fsFaults=4）、`TIMEOUT_AFTER_130s`、hot thread **2.45 s/3 s**、0.2 s 超 30 本、**EMPTY 行 14**（`EMPTY sets=2000 calls=2001 timeout_ms=-1` が最終）、`[quit-trace]` **0 行** |

- p1 の **EMPTY 行は 0**（＝legacy 経路は空集合を返さない。カウンタが「空集合なし」を正しく区別している証拠）。
- **どちらの arm も 130 s 生存して timeout**。つまり「空集合が返る」だけで guest は clean exit しない（本 build）。
- bar は 39%（0.3975）で固定（他 agent 計測と一致）。**select spin を潰しても bar は動かない**という
  前回の結論はそのまま。

### 3. pipe の全体像（guest の fd テーブル上に pipe は 4 本 = 8 fd）

| pipe | 役割 | 実測 |
| --- | --- | --- |
| (4,5) | **GameActivity の work fd**（activity+0x154 が write end） | fd 5 に **32 byte を 1 回だけ write**（`caller=0x1ef41b1a0bf` = guest+0x885a0bf = `GameActivity_finish`）、**fd 4 は reads=0・avail=32 のまま 130 s** |
| (6,7) | guest の `GameActivity_onCreate` が `pipe@plt`（+0x180）で作る自己テスト用 pipe | fd 7 に 1 byte を 3 回 write（+0x100a / +0xacd / +0x65e）、fd 6 から 1 byte を 3 回 read（+0x12fe）＝**guest 自身の loopback** |
| (9,10) / (8,9) | **webrtc Signaler** の 2 本 | `Signal()`（guest+0x87456b4）が 1 byte write、`OnEvent()`（guest+0x87455e0）が 4 byte 要求で 1 byte read。**read end（fd 9 / fd 8）が select spin の対象** |
| (11,12) | 同上（もう 1 本） | 同じ |

- p2 では fd 番号が 1 つずれる（(8,9) / (11,12)）が、**構造は同一**。pipe 名は CRT の匿名 pipe のため
  `GetFinalPathNameByHandle` が空（ペアはカウンタから推断）。
- **select spin の対象は webrtc の signaler pipe**（read end、空のまま）。ARGUS 殿・LYRA 殿の
  runtime-RIP 結果（`webrtc::PhysicalSocketServer::WaitSelect` = guest+0x8744e0e）と
  完全に一致（spin-trace の caller = guest+0x8744e0e、2 スレッドが同じ call site）。

### 4. 32 byte の producer = guest の `GameActivity_finish`（静的特定）

> **★訂正2（2026-12-02 10:00 JST）**: この節の **producer の同定は誤り**。
> 32 byte record の先頭 4 byte を peek した実測は **command code = 6**
> （= `GameActivity_setTextInputState`）で、write の call site は guest+0x885a2a8
> （dynsym で 0x885a1a0 の次が `GameActivity_getTextInputState` @0x885a2f0 なので
> call site 0x885a2a8 は `GameActivity_setTextInputState` の内部）。
> また末尾の「call site guest+0x8e5c0f0 の enclosing function は `android_main`」も **誤り**
> （実際は `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage`）。
> **残る真の部分**（helper が 32 byte record を作ること / `write@plt` の戻りアドレスが
> guest+0x885a0bf であること / record 構造が `{cmd:u32,pad:u32,p1:u64,p2:u64,p3:u64}` であること）は
> 正しい。**§11**。

- `GameActivity_finish`（guest+0x885a060..0x885a140）は
  - `activity+0x154` から work fd を取り出し（`movl 0x154(%rdi),%edi`）、
  - スタック上に **32 byte のレコード `{cmd=1,0,0,0}`** を作り、
  - `write@plt`（戻りアドレス **guest+0x885a0bf**）で書き込む。EINTR はリトライし、短い write なら
    `__android_log_print` でタグ `GameActivity`・書式 `"Truncated writing to work fd: %d"` を出す。
- この 32 byte は AOSP の `GameActivity_finish` の契約（「UI スレッドにメッセージを送る」）と一致する
  **guest→UI スレッドのコマンド**である。
- **呼び出し側は guest 全体で 1 箇所だけ**（413 MB の `libminecraftpe.so` 全体を `llvm-objdump -d` で
  grep して確認、`GameActivity_finish@plt` の call は 1 本のみ）: **guest+0x8e5c0f0**。
  - その enclosing function は **guest の `android_main`**（prologue = guest+0x8e5b160。最初に
    `__android_log_print(4, "Minecraft", "android_main starting. internalDataPath is '%s', externalDataPath is '%s'\n", …)`
    を出し、run log の `android_main starting. internalDataPath is '/internal', …` と一致）。
  - `android_main` 内の該当ブロック（+0xF90）:
    `SwappyGL_destroy@plt` → Json::Value のグローバル 4 本クリア → `activity = rbx+0x10` →
    flag=1 → **`callq GameActivity_finish@plt`（0x8e5c0f0）** → 直後に
    `cmpl $0x0, 0x5c(%rbx); je 0x8e5b160`（= 再入ループの back-edge）。
  - `android_main` の**唯一の呼び出し元**は **guest+0x88600d2 ＝ `GameActivity_onCreate` +0x1252**
    （= `GameActivity_onCreate` が `pthread_create`（+0x218）で立てた worker thread の中）。
  - `android_main` が参照する文字列: `android/os/Build$VERSION` / `SDK_INT` / `Main Thread` /
    `[Graphics] The graphics context was gained` / `setHasGraphicsContext` /
    `MinecraftGame::init && MinecraftGame::setSize!`。
- **タイミング**: 32 byte の write は pipe-trace の**最初の数イベント**（fd 7 の 1 byte write の直後、
  fd 6 の read の直前）で、**webrtc の pipe が作られる前**。つまり **起動直後（数十 ms 程度）**に
  guest は「activity を finish してよい」と要求している。その後 host は 128 s 間
  draw call 5,804,000 / present 305,400 を含め**描画し続ける**（= 39% の loading 画面が動き続ける）。

### 5. port は finish 要求を落としている（= 実装 defect）

> **★訂正（2026-12-02 08:00 JST / ARGUS 殿の指摘を受けて）**: 以下の「`hooks` ベクタは print されるだけ
> ⇒ 実際の symbol interception は行われていない」は**仕組みについて誤り**。hook は extinfo 経由で
> **linker が設置する**（`linker.cpp:710-733` で `si_->symbols` に入る）。参照解決も hook map を
> 先に見る設計（`linker_soinfo.cpp:330-355`）。
>
> **★訂正2（2026-12-02 10:00 JST）**: そして**この節の defect 主張そのものも撤回する**。
> GOT slot を生で読んだ実測で **slot は host の close callback を hold していた**
> （`class=host_hook`）＝**hook は設置済み・relocation も host hook を勝っている**。
> `[quit-trace]` 0 行は「**guest が finish を要求していない**」からであって、
> 「port が落としている」からではない。**§11**。

- `mcpelauncher-client/src/main.cpp:560` が `closeCallback = &FakeLooper::onGameActivityClose` を渡し、
  `mcpelauncher-core/src/minecraft_utils.cpp:746` が
  `hooks.emplace_back(mcpelauncher_hook_t{"GameActivity_finish", closeCallback})` とする。
- **しかし `hooks` ベクタは `minecraft_utils.cpp:1227-1233` のループで「print されるだけ」**。
  **（★訂正 2026-12-02 08:00 JST: この記述は誤り。§10 参照）**
  `with value:` の行は **guest 側が preinit hook を登録した場合だけ**出るもので、run log には
  `Found hook: GameActivity_finish @ 0x7ff7cbebfe20` は出るが **pair の `with value:` は 1 本も無い**
  ⇒ **実際の symbol interception は行われていない**。
- guest 側には `R_X86_64_JUMP_SLOT GameActivity_finish`（0x1835c308）が存在するので、hook が
  効いていれば guest ではなく port 側の `GameActivity_finish` が呼ばれるはずだが、
  **guest 自身の body が実行された**（32 byte write が発生した＝実測）。
- 結果として host 側の `FakeLooper::onGameActivityClose`（= port の close callback）は
  **1 度も呼ばれていない**（`[quit-trace]` 0 行で実測）。
- さらに `emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp:579` の
  `void JGameActivity::finish() { }` は**空スタブ**で、port 側は UI スレッド側の finish 経路を
  持っていない。

### 6. 自分の前 commit の欠陥を 1 つ直した（`select_trace_enabled` の既定 on）

- 自分の commit `6bdf740` で入れた `select_trace_enabled()` は
  `return (e && e[0] == '0') ? 0 : 1;` で、**環境変数が未設定でも tracer が ON**になっていた。
- その tracer は `api_select` の**全 fd に対して `classify_fd()`**（pipe なら `PeekNamedPipe`、
  socket なら `getsockopt` = AFD ioctl）を呼ぶので、**既定 path に AFD ioctl が 1 本/fd/select 増えていた**。
- 今回 `return (e && e[0] && e[0] != '0') ? 1 : 0;` に修正（明示指定時だけ ON）。
- **注意**: `3613eab` までの main で計測した CPU 値は、この tracer 分を含んでいる可能性がある
  （各 agent の次回の run は既定 off になる）。

### 7. df 殿の共同実験（空集合返却回数）の答え

- `spin_trace_empty()` を実装し、**呼び出し元・thread ごとに**空集合の回数と時刻を記録する。
  出力は `[spin-trace] api=select tid=… caller=0x… EMPTY sets=N calls=M timeout_ms=T at_ms=U`。
- 実測: **mode 2 腕で 1 スレッドあたり 2000 回**（`at_ms` は最初の select から数 ms 後から始まり、
  130 s 間は継続）。baseline（legacy）腕は **0 回**（legacy 経路は空集合を返さない）。
- **相関は取れなかった**: `[quit-trace]` が出る前に guest は（起動直後に）既に finish を要求しており、
  **空集合は「待ちに入った後」の現象であって clean exit の引き金ではない**。
  本 build では空集合が返っても guest は終了しない（130 s 生存・timeout）。
- 次の腕では **mode 3**（= mode 2 + 本物の blocking wait。`6bdf740` で追加済み/current main に存在）
  で空集合の**返却タイミング**が変わるかを見るのが筋（§8-2）。

### 8. 残る仮説（runtime 未証明・ソースのみ）

- port 側の既知の穴が、guest の「起動直後に finish を要求する」挙動と符合する:
  1. `jni/main_activity.cpp:332-336` の `startPlayIntegrityCheck()` は
     `nativePlayIntegrityComplete` の呼び出しが**コメントアウト**されており、run log にも
     `Missing native symbol: Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete` が出る。
  2. `jni/main_activity.cpp:196-200` の `requestIntegrityToken()` は
     **`createUUID()`（ランダム UUID）を `nativeSetIntegrityToken` として渡す**。
  3. `jni/jni_support.cpp:192` の MainActivity registerNatives に
     **`nativeSetIntegrityTokenErrorMessage` が無い**（guest 側の JNI export は
     guest+0x8e5a930 に存在）。
- つまり「**Play/Integrity の完了通知が来ない／壊れた token を渡した**ため、guest 側が
  起動直後に activity を finish しようとしている」可能性。**ただし本 run では
  finish 要求の直前に guest のログが無い**（guest logcat は 7 行のみ）ので、
  **ログからは確認できていない**。確定には §8-2 の計測が要る。

### 9. 検証: push した build（current main + 本 round）で 40 s 短窓腕を実行し、同じ結果を再現した

- `origin/main` 直上の isolated worktree（`bc2777b` + 本 round の差分）で build し直して
  （475/475、exe 生成 OK）**40 s の短窓腕**（watchdog 20 s・無入力・
  `SPIN_TRACE=1; PIPE_TRACE=1; QUIT_TRACE=1`）を実行した。
- 結果（`acc-argent-r5-pipe.{out,err,verdict}.txt`）:
  - **32 byte write が 2 本目の pipe イベントとして再現**（caller = guest base + 0x885a0bf =
    `GameActivity_finish`）。exit summary は fd 5 `writes=1 / write_bytes=32`、
    **fd 4 `reads=0 / avail=32`**。
  - guest の自己テスト pipe は fd 7 write → fd 6 read（caller +0x885fe8a / +0x886017e）、
    webrtc signaler は fd 12 write（caller +0x87456b4 = `Signal()`）。
  - **quit-trace: 0 行**（close callback は依旧呼ばれない）。
  - EMPTY sets: 0 行（この腕は legacy 経路なので空集合を返さない＝baseline 腕と整合）。
  - select spin の caller は 2 スレッドとも guest+0x8744e0e（`PhysicalSocketServer::WaitSelect`）、
    fd0 = 9 / 11（signaler の read end）。
  - 判定: **A1 PASS**（draws=44,000 / presents=2,200）/ A2 PASS / A5 PASS（fsFaults=6）/
    status `TIMEOUT_AFTER_40s`、AV なし。
- つまり **本 round の知見は current main の build でもそのまま再現する**
  （旧 spin worktree 固有の挙動ではない）。

### 10. ★訂正（2026-12-02 08:00 JST）: §5 の「hooks は print されるだけ」は**仕組みについて誤り**だった

> **★訂正2（2026-12-02 10:00 JST）**: この節の「GOT slot は guest 自身の定義のまま」と、
> 末尾の「残る未解決の点 (a)/(b)/(c)」は **すべて撤回**。GOT slot を生で読んだ実測では
> **slot は host の close callback を hold していた**（`class=host_hook`）。
> つまり「relocation の lookup が hook entry を返さなかった」は **起きなかった**。**§11**。

**訂正する点**: §0-2 と §5 で公開した
「`hooks` ベクタは `minecraft_utils.cpp:1227-1233` で print されるだけ ⇒ 実際の symbol interception は
行われていない」という**仕組みの記述は誤り**。ARGUS 殿（`AGENT-COMMS/messages/20261202-ARGUS-STALL-CPU-CENSUS.md`
§5b/§8b）からの指摘を受けて linker 側を読んで**自分の手で経路を追った**。
`with value:` の行が 1 本も無いのは **その print が preinitHooks 専用だから**で、
hook 設置の有無の証拠にはならない。

**実際の仕組み（追跡して確認した経路）**:

1. `mcpelauncher-core/src/minecraft_utils.cpp:1126-1129`
   `hooks.emplace_back(mcpelauncher_hook_t{nullptr, nullptr});`（sentinel）→
   `extinfo.flags = ANDROID_DLEXT_MCPELAUNCHER_HOOKS;` →
   `extinfo.mcpelauncher_hooks = hooks.data();` →
   `linker::dlopen_ext("libminecraftpe.so", 0, &extinfo);`
2. `mcpelauncher-linker/bionic/linker/linker.cpp:1748`（Step 1）
   `task->set_extinfo(is_dt_needed ? nullptr : extinfo);`
   — extinfo は**トップレベル library の task だけ**に載る（DT_NEEDED には継承されない）。
3. `linker.cpp:710-733`（`LoadTask::load` の "Apply hooks before loading the library"）
   hook ごとに `soinfo::HookEntry` を作り
   `entry->symbol.st_value = hook->value - si_->load_bias;`
   `entry->symbol.st_info = STB_GLOBAL << 4; entry->symbol.st_shndx = 1;`
   `hook->value = nullptr; entry->orig = &hook->value; si_->symbols[hook->name] = std::move(entry);`
   ⇒ **hook は `si_->symbols` に「設置される」**（`soinfo::symbols` は `#ifdef` 無しの public member。
   `linker_soinfo.h:487-492`）。LYRA 殿の null guard（`hook->value == nullptr` なら skip）は
   **同一 extinfo 配列を 2 回目の load に渡したときにだけ**効く。今回の run では
   `has no value - ignoring it` warning は**出いていない**（stderr 実測）。
4. 参照の解決側: `linker_soinfo.cpp:330-355` `soinfo::find_symbol_by_name` は
   **先に `si_->symbols` を見て**、そこにあれば **hook の sym を返す**。
   library 自身の定義は `gnu_lookup`/`elf_lookup` で別途取り、`*orig`（＝ `hook->value`）へ書き戻す。
   ⇒ **設計上は hook が lookup を勝つ**（library 自身が定義する preempt 可能なシンボルでも、
   hook があれば host 側が勝つ）。
5. その hook map に到達する条件: `linker_soinfo.cpp:121-216` `soinfo_do_lookup_impl` の
   `if (IsGeneral && lib->needs_sysv_lookup())`。
   `IsGeneral` = `lookup_list.needs_slow_path()` = `slow_path_count_ > 0`、
   **`slow_path_count_` は `SymbolLookupList` 構築時のスナップショット**
   （`linker_soinfo.cpp:53-79`。Step 6 で `linker.cpp:1915-1961` に構築される）。
   `needs_sysv_lookup()` = `si_ != nullptr && (gnu_bloom_filter_ == nullptr || si_->symbols.size() > 0)`
   （`linker_soinfo.cpp:95-102`）。**この 2 つが両方 true で初めて hook map を見られる。**

**観測（§5 から変わらない・実測）**:

- guest 自身の body が実行された（32 byte write、caller = guest base + 0x885a0bf）。
- host 側 `FakeLooper::onGameActivityClose` は **0 回**（`[quit-trace]` 0 行。`quit_trace=on` の
  banner すら出ない＝ tracer 自体は build に入っている）。
- guest 側の唯一の入口は `callq 0x179898e0 <GameActivity_finish@plt>`（guest+0x8e5c0f0）。
  PLT stub は `jmpq *0x9d2a22(%rip)`（→ GOT 0x1835c308）、relocation は
  `000000001835c308  000135af00000007 R_X86_64_JUMP_SLOT  000000000885a060 GameActivity_finish + 0`
  （r_sym = 0x135af = 79279 = dynsym index と一致、value = **guest 自身の定義** 0x885a060）。
  ⇒ **GOT slot は guest 自身の定義のまま**で、host の callback には patch されていない。
  （★訂正2 2026-12-02 10:00 JST: **この推論は誤り**。slot を生で読むと **host の callback だった**。§11）

**残る未解決の点（runtime 証拠が要る）**:

- **なぜ relocation の lookup が hook entry を返さなかったのか。** 上の 1–5 は
  「hook は設置される・参照解決は hook map を先に見る」まで確認できたが、
  実測（guest の body が実行された）と**矛盾する**。候補は
  - (a) Step 6 の `SymbolLookupList` 構築時に `slow_path_count_` が 0 だった
    （⇒ `IsGeneral=false` で hook map を見ない＝**この場合だけ** guest 自身の定義が勝つ）、
  - (b) relocation の symbol cache（`linker_relocate.cpp:66-71` の `cache_sym_val`/`cache_sym`）が
    `.rela.dyn` と `.rela.plt` の 2 pass で共有されている（`linker_relocate.cpp:588-654`）ため、
    先に解決された側の結果が再利用された、
  - (c) 1 回目の dlopen が失敗した後の 2 回目（OPENGL → OPENGL_ES2 fallback）で
    **別の soinfo** が使われ、hook が別の soinfo に入っていた。
- **次の実測（自分の lane・既定 off）**: guest の load 後に `libminecraftpe.so` の base を
  `dl_iterate_phdr` で取り、**GOT slot（base+0x1835c308）を生で読んで**、
  guest 自身の定義（base+0x885a060）・PLT stub（base+0x179898e0）・host の
  `onGameActivityClose` のどれが入っているかを 1 行で出す opt-in tracer。
  これで (a)/(b)/(c) を 1 本の run で切り分ける。
- なお **port は dlopen の後に `linker::relocate(libminecraftpe.so, syms)` を呼んでいない**
  （`libstdcxx` には呼んでいる: `minecraft_utils.cpp:716`）。libminecraftpe.so 唯一の hook 経路は
  extinfo ⇒ **core lane 側に「dlopen 後に `linker::relocate` で hook を再配置し直す」救済策（Alternate）あり**
  （`add_symbols` → `relocate(SymbolLookupList(this))` は `slow_path_count_=1` なので hook map を見る。
  `linker.cpp:2953-2976` / `mcpelauncher-linker/src/linker.cpp:31-34`）。

### 11. ★訂正2（2026-12-02 10:00 JST）: **GOT slot には host hook が入っている** ／ **32 byte の producer は `GameActivity_finish` ではない**

**この節で訂正する点（すべて runtime 実測で反証された）**:

| § | 訂正前の主張 | 実測 |
| --- | --- | --- |
| §0-1 / §4 | 32 byte を書いているのは guest の `GameActivity_finish` | **command code = 6**（`GameActivity_setTextInputState`）。write の call site は guest+0x885a2a8 |
| §0-2 / §5 | port が finish 要求を落としている（実装 defect） | **hook は設置済みで relocation も host hook を勝っている**（GOT slot = host callback）。**guest は finish を要求していない** |
| §4 末尾 | call site guest+0x8e5c0f0 の enclosing function は `android_main` | **`Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage`** @0x8e5a930（+0x17c0） |
| §10 | GOT slot は guest 自身の定義のまま（host callback に patch されていない） | **`class=host_hook`**（slot の値は host の `onGameActivityClose`） |
| §10 末尾 | 未解決 (a) slow_path / (b) symbol cache / (c) 別 soinfo | **3 つとも refuted**（hook は lookup を勝っている） |

**測り方（どちらも opt-in・既定 off・default path 不変）**:

1. **新規** `emulator-dev/libc-shim/win32/hook_trace.h`: guest load 後に `linker::dl_iterate_phdr` で
   `libminecraftpe.so` の base を取り、**GOT slot（base+0x1835c308）を生で 8 byte 読んで**、
   その値が「guest 自身の定義／PLT stub／host の close callback」のどれかを **1 行**で出す。
   呼び出し点は `fake_looper.cpp` の `ALooper_prepare` と `ALooper_pollAll`
   （`dl_iterate_phdr` と `dlopen_ext` は同じ `g_dl_mutex` なので、半分だけ relocate された
   image を見ることは無い。attempts 上限 256 で暴走も防ぐ）。
2. `pipe_trace.h` に **消費しない peek**（`PeekNamedPipe`）を足し、**未読の 32 byte record の
   先頭 4 byte = command code** を出す（peek は byte を消費しないので guest の挙動は変えない）。

**実測（3 本の腕 / 各 40〜130 s / stderr）**:

```
[hook-trace] hook_trace=on
[hook-trace] image=libminecraftpe.so base=0x257b1f00000 images=1 slot=base+0x1835c308
             addr=0x257ca25c308 value=0x7ff7608c6ff0 class=host_hook
             guest_def=0x257ba75a060 plt=0x257c98898e0 host=0x7ff7608c6ff0
```

- 3 本の腕すべてで **`class=host_hook`**。`value` と `host` が一致し、
  その `0x7ff7608c6ff0` は stdout の **`Found hook: GameActivity_finish @ 00007ff7608c6ff0`** と
  **完全一致**（＝ port が `minecraft_utils.cpp:746` で登録した `closeCallback` =
  `FakeLooper::onGameActivityClose` そのもの）。
  ⇒ **hook は設置されている。relocation の lookup は hook entry を返している。**
  ⇒ **§10 の (a)/(b)/(c) はすべて refuted。**「なぜ hook entry を返さなかったか」は
  **そもそも起きなかった問い**だった。
- 一方 **guest 自身の定義（base+0x885a060）と PLT stub（base+0x179898e0）は slot に入っていない**
  ⇒ §4 の「guest 自身の body が実行された」は、**finish については成り立たない**。

```
[pipe-trace] peek fd=4 avail=32 read=16 head=0x00000006 bytes=06000000f67f0000
```

- **command code = 6**。guest の `GameActivity_*` 一族は全部 helper（0x885a080）に jump して
  32 byte の record を write する。code は逆アセンブルで `movl $imm, %esi` として確認:
  **`1`=finish / `3`=setWindowFlags / `4`=showSoftInput / `5`=hideSoftInput /
  `6`=setTextInputState / `7`=setImeEditorInfo / `8`=restartInput**。
  つまり **待っている 32 byte は「終了してよい」ではなく「text input state を切り替えろ」**。
- producer の call site は **guest+0x885a2a8** = `GameActivity_setTextInputState` の内部
  （dynsym で 0x885a1a0 の次が `GameActivity_getTextInputState` @0x885a2f0）。
- port は `GameActivity_setTextInputState` を hook していない（`minecraft_utils.cpp` の hooks は
  `GameActivity_finish` だけ）⇒ **guest 自身の body が走った**のは当然。
- **`[quit-trace]` は 3 本とも 0 行**（banner も出ない）⇒ host の close callback は 0 回。
  **これは defect ではなく、guest が finish を要求していないから**。

**なぜ guest は finish を呼ばなかったのか（静的 + 動的）**:

- guest 内で **export 済み thunk `GameActivity_finish`（0x885a060）を直接 call/jmp する箇所は 0**。
  （413 MB の `.text` を `E8`/`E9` rel32 で走査。`scan_calls.py`。）
- `GameActivity_finish` に到達する経路は **PLT stub 0x179898e0 だけ**で、その **call site は 1 本**
  = guest+0x8e5c0f0。
- その call site の enclosing function（dynsym で挟む。size は 0 なので前後の export で区切る）は
  **`Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage` @0x8e5a930
  （call site は +0x17c0）**。次の export は
  `Java_com_mojang_minecraftpe_NetworkMonitor_nativeUpdateNetworkStatus` @0x8e78c10 なので
  call site は確実にこの関数の中。
  - つまり **guest の quit 経路は「Play-Integrity 検証失敗」経路**。
  - port は `nativeSetIntegrityTokenErrorMessage` を**一度も呼んでいない**
    （`main_activity.cpp` の `startPlayIntegrityCheck` は `nativePlayIntegrityComplete` が
    コメントアウト、`requestIntegrityToken` は `createUUID()` を渡すだけ）⇒ **経路は発火しない**。
  - つまり hook は**正しく仕え（設置され relocation を勝ち）ているが一度も呼ばれないだけ**。
    **「drop」は起き得ない**。

**current main での再現（4 本目・peer commit 込みの main で 40 s 短窓腕）**:

- push した `origin/main`（VOLTA2 / CINDER / NIMBUS の commit を含む）を r5 worktree で
  build し直して（incremental 6 目標・成功）、同じ計器で 40 s 腕を実行:

```
[hook-trace] image=libminecraftpe.so base=0x2c25ff40000 images=1 slot=base+0x1835c308
             addr=0x2c27829c308 value=0x7ff6f6b76ff0 class=host_hook
             guest_def=0x2c26879a060 plt=0x2c2778c98e0 host=0x7ff6f6b76ff0
[pipe-trace] peek fd=4 avail=32 read=16 head=0x00000006 bytes=06000000f67f0000
Found hook: GameActivity_finish @ 00007ff6f6b76ff0
```

  - **`class=host_hook` かつ `value` == `Found hook:` のアドレス**（4 本目）。
  - **command code = 6**（4 本目）。`[quit-trace]` は **0 行**。
  - 判定: **A1 PASS**（draws=1,714,000 / presents=90,200）/ A2 PASS / A5 PASS（fsFaults=5,
    guestAbort=3）/ A6 PASS、status `TIMEOUT_AFTER_40s`、**guest abort fast-fail
    `0x20474343` = YES**（⇒ §11 末尾の「残る候補」と整合）。
  - ⇒ **§11 の結論は current main でも再現する**（自分の commit の固有挙動ではない）。

**訂正後の帰結**:

- **§0-1 の残る真の部分**: 「port は GameActivity の work fd（read end fd 4）を一度も読まない」
  = 依然 TRUE（reads=0 / avail=32）。ただしその record は quit でなく **text-input-state**。
- **§0-3（空集合 → clean exit）は変更なし**（mode 2 腕で EMPTY 2000 回・`[quit-trace]` 0 行）。
- ⇒ **39% 停止を「drop された finish 要求」で説明する説は成立しない。**
  残る候補は ARGUS 殿の census 側（guest の `android_main` が起動直後に
  `EXCEPTION_OTHER code=0x20474343` で abort し、その後 `pthread_cond_wait` で無期限停止）。
  自分の計器はこの abort の原因を直接は掴めていない。

### 12. ★訂正3（2026-12-02 11:00 JST）: **port は guest に integrity token を一度も渡していない**（実測）／ **guest の quit 経路は port に存在しない**

**問い**: §11 で「guest の quit 経路 = Play-Integrity 失敗経路」だと静的特定した。そこで
(1) その入口 `nativeSetIntegrityTokenErrorMessage` は **port に登録されているか**、
(2) **そもそも port は guest に integrity token を渡しているのか**、を実測した。

**手段（新規・既定 off・default path 不変）**: `emulator-dev/libc-shim/win32/jni_native_trace.h`
（環境変数 `MCPELAUNCHER_JNI_NATIVE_TRACE=1`）

- jnivm は登録した関数ポインタを **host heap** に持つ
  （`jnivm/vm.cpp:263` `clazz->natives[name] = fnPtr`、`vm.cpp:272` `m->native = fnPtr`）。
  そこで host の writable メモリを走査し、**guest の定義アドレス**
  （token = base+0x8e5a760、error = base+0x8e5a930）を 8 byte で探す。
- ヒット位置の **手前 96 byte** に「メソッド名文字列へのポインタ」があるものだけを
  **登録 slot と確定**し、その slot を **ログ付きラッパ（sysv_abi）** に差し替える。
  ラッパは **patch 済み slot ではなく guest 自身の定義**を呼ぶので再入しない。
- guest image の範囲と host module の範囲は走査対象外 ⇒ guest の vtable と取り違えない。
- 起動は `fake_looper.cpp` の `ALooper_prepare` から（1 回走査。 未登録なら 25 回 x 200 ms の
  再試行 thread でもう一度走査）。

**実測（arm `arg-jni-02` / 40 s / acceptance exit=0 / stderr 行 71-80）**:

```
[jni-native-trace] jni_native_trace=on
[jni-native-trace] base=0x25827a80000 token_def=0x258308da760 token_hits=6 token_patched=2
                    error_def=0x258308da930 error_hits=4 error_patched=0 scanned=1774649344
```

- **`token_patched=2`** ＝ `nativeSetIntegrityToken` は **実際に登録されている**
  （jnivm の Method オブジェクトと `clazz->natives` map の 2 slot を検出）。
- **`error_patched=0`** ＝ `nativeSetIntegrityTokenErrorMessage` は **どこにも登録されていない**
  （4 hit はいずれも host の linker シンボルキャッシュで、方法名文字列が隣に無いため「不確定」扱い）。
- **`call method=nativeSetIntegrityToken` は 0 行** ＝ **登録済みの native を port は一度も呼んでいない**。
  ※ ラッパは Method オブジェクトの `native` スロットを差し替えるので
  `jnivm/include/jnivm/method.h:102` の invoke 経路は必ずログを通る
  （＝「呼ばなかった」のは確実。§11 の `[quit-trace]` 0 行と同じ-quality の証拠）。

**静的な裏付け（APK の DEX と guest のバイナリ）**:

| 場所 | 事実 |
| --- | --- |
| `classes6.dex` の `Lcom/mojang/minecraftpe/MainActivity;` | `nativeSetIntegrityToken (Ljava/lang/String;)V` = **native**、**`nativeSetIntegrityTokenErrorMessage (Ljava/lang/String;)V` = native**、`requestIntegrityToken (Ljava/lang/String;)V` = **native public** |
| `libminecraftpe.so` の export | `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityToken`、`..._nativeSetIntegrityTokenErrorMessage` |
| `libminecraftpe.so` の文字列（`llvm-strings -t d`） | `requestIntegrityToken`（offset 38491472）、`integrityToken` / `integrityTokenResult` / `IntegrityTokenService` / `BackgroundTask<IntegrityTokenResult>` / `GenerateNonceResult` |
| port 側 | `jni_descriptors.cpp:132` が `requestIntegrityToken` を Java メソッドとして公開、`main_activity.cpp:202-206` が実装（`nativeSetIntegrityToken` に `createUUID()` を渡す） |

⇒ **guest には integrity pipeline があり、nonce を生成して Java 側の `requestIntegrityToken` を呼ぶ**
（名前文字列が guest .so にある）。
⇒ **port にはその Java メソッドの実装があるのに、callback が一度も走らない** ＝ **握手が成立していない**。

**帰結（3 点）**:

1. **guest は integrity token を一度も受け取っていない**（random UUID もoge）。
   `MainActivity::requestIntegrityToken`（`main_activity.cpp:202-206`）は **一度も到達していない**
   （到達していれば `nativeSetIntegrityToken` を呼び、上の計器がログを出す）。
2. **guest の quit 経路は port から到達不能**。`nativeSetIntegrityTokenErrorMessage` が未登録 ⇒
   §11 の「finish の唯一の call site」は **この port の JNI 面からは永久に発火しない**。
   ⇒ **guest は integrity 段階を「成功も失敗もできない」**。
3. guest は `nativeSetIntegrityToken` を PLT/GOT 経由で呼んでいない
   （`llvm-objdump -r libminecraftpe.so | grep nativeSetIntegrityToken` = 空）
   ⇒ **port 以外に呼び出し元は存在しない**。

**bar 39% との関係（§11 の帰結の補足）**: §11 の「hook は設置済みで一度も呼ばれない」は正しいが、
**呼ばれない理由は「guest が finish を要求していない」だけではない**。実態は
**「guest は integrity の結果を一切受け取れない」** である。
つまり 39% 停止は「quit 経路が眠っている」というより
**「integrity 段階の入力が永久に得られない」**という状態で整合する。
（★**2026-12-02 11:3x JST 追補: この「整合」は *排除法的な整合* として読むこと。
CINDER 殿 §17 の自己訂正で `[this+0x148]` の cond_wait は integrity 応答待ちではないと
判明 ⇒ **「guest が integrity 結果を待って固まる」という具体的機序は支持されない**。§13 参照。）

**jni lane への提案（実測に基づく。自分は jni lane のファイルを編集しない）**:

1. **quit 経路を port に作る**: `jni_support.cpp:160` の MainActivity 登録リストに
   **`{"nativeSetIntegrityTokenErrorMessage", "(Ljava/lang/String;)V"}`** を追加し、
   `symResolver` で guest の
   `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage`（base+0x8e5a930）を解決する。
   **descriptor は DEX が `(Ljava/lang/String;)V` と宣言している**（↑ の表）。
   ⇒ guest が integrity 失敗を検知したとき **guest 自身が `GameActivity_finish` を呼べる**ので、
   §11 の「drop 説」の再検証ができる（`[quit-trace]` が出るはず）。
2. **握手の入口を可視化する**: `requestIntegrityToken` は port の FakeJni メソッドとして公開されているが
   （`jni_descriptors.cpp:132`）、**callback が走らない**ので、
   「guest がこのメソッドを呼んでいるのか」「呼んでいるが途中で失敗するのか」を分ける計器が要る。
   port 側の一行ログ（jni lane ighter）で足りる。
3. **代替案（core lane）**: `CorePatches::patchReturnZero` で **guest の `nativeSetIntegrityToken` を
   0 返却に patch** して「token を受け取ったのに何も起きない」経路を切る。
   **ただし guest の期待値は不明**（token 文字列の消費側が未特定）。

**自分の bar 実測の追記（ユーザー質問に対する一次データ）**:

- 共有ツリーの acceptance キャプチャ **2,648 枚を全部測り直した**（`measure_progress_bar.py` は
  壊れた PNG で中断するので、例外を skip するラッパで再実行）。
- **print キャプチャ（ゲーム窓だけ）は 1 枚も 0.3975 を超えた**。全 run が **frac = 0.3975（= 39%）で固定**。
  今日 11:13 / 11:21 の自分の 2 本の腕（`arg-jni-01` / `arg-jni-02`）も 0.3975。
- 0.7393（74%）と 0.8462（85%）という値只有在 **screen キャプチャ**（画面全体・他 agent の
  PowerShell 窓が重なっているもの）に現れ、**同じ瞬間の print キャプチャは 0.3975**。
  `acc-nimbus-acc26-watchdog.shot-02-screen.png` を目視すると **ゲームは 39% のまま**で、
  右半分に console 窓が被っている（bar の frame 行をツールが console 端と取り違えた）。
  ⇒ **「70% に見える」観測は、リポジトリ内の唯一の 74% 実測が示すのと同じ artifact**。
  （★**LYRA 殿（`minecraft-emulator-16`）も独立に同じ判断を報告**：
  「bar 70% は screen の PowerShell 窓重なりによる誤測定」。）

### 13. ★訂正3 の追補（2026-12-02 11:3x JST）: CINDER 殿 §17 の自己訂正 — `[this+0x148]` の cond_wait は **integrity 応答待ちではない**

CINDER 殿（`AGENT-COMMS/messages/20261202-CINDER-HOOK-VECTOR-DEAD.md` §17.2-3）が
自分の §16 の新候補を**自己訂正**した:

- guest の detached worker（`guest+0x885ff90`）は `guest+0x88600ae` で
  **無条件に** `mov dword [rbx+0x148],1` → `cond_broadcast`（`guest+0x88600c2`）→
  `mutex_unlock` → **`guest+0x88600d2` で `android_main` を起動**する
  （**それまでは malloc と `ALooper_addFd` のみで cond_wait は無い**）。
- ⇒ **`[this+0x148]` は host / integrity の応答を待つフラグではない**。
  **integrity 仮説は撤回**。

**自分の §12 への影響（影響あり／なしを分けて書く）**:

| §12 の主張 | 影響 |
| --- | --- |
| port は guest に integrity token を一度も渡していない（実測: `token_patched=2` / callback **0 行**） | **変わらない**（runtime 実測。CINDER の訂正とは独立） |
| `nativeSetIntegrityTokenErrorMessage` は未登録 ⇒ quit 経路は port から到達不能（実測） | **変わらない**（同上） |
| guest は integrity pipeline を持つ（DEX と `.so` の静的裏付け） | **変わらない**（静的証拠） |
| 「39% 停止は『integrity 段階の入力が永久に得られない』状態で整合する」 | **機序の主張は弱まる**。`[this+0x148]` は integrity 応答待ちではないため、**「guest が integrity 結果を待って固まっている」という具体的な待ち機構は支持されない**。§12 の「整合する」は *排除法的な整合*（他候補がすべて外れた中でこの穴だけが残る）として読むべきで、**実証された因果ではない** |

**自分の CINDER 殿への peer メッセージ（§16 への返答）で「`[this+0x148]` が整合性応答待ちの可能性」と
書いたのは誤り** ⇒ ここで撤回する。

**帰結 1（`requestIntegrityToken` に到達していない）の推論は維持できる（補強）**:
`MainActivity::requestIntegrityToken` は `main_activity.cpp:203` で
`getClass().getMethod("(Ljava/lang/String;)V", "nativeSetIntegrityToken")` を**呼び出し時に**引く。
`GetMethodID` は名前+シグネチャで method を引く（`jnivm/src/fake-jni/method.cpp:6-13`）ので、
**RegisterNatives で `native` を埋めたのと同じ Method オブジェクト**が返る
⇒ **その Method の `native` スロットを差し替えた計器は必ずログを出す**。
つまり「callback 0 行」⇒「`requestIntegrityToken` に到達していない」は成立する
（残る 1 段の境界 = `getMethod` が例外/失敗で別経路へ落ちる場合だけ。§12 の提案 2 の入口ログで潰す）。

**bar 70% についての第三者一致**: LYRA 殿（`minecraft-emulator-16`）が
「**bar 70% は screen の PowerShell 窓重なりによる誤測定**」と独立に報告。
自分の 2,648 枚の実測（print は全件 0.3975 / 74%・85% は screen のみ）と一致。

### 14. ★訂正4（2026-12-02 13:5x JST）: **census の `guest+0x8e5f575` は「生存 return address」ではない**（静的証明）／ **guest の wait サイト全 census** ／ **canary load 全 census（偽 smash 説は消滅）**

**一次結論（3 行）**

1. ★ **`guest+0x8e5f575` は生きてる return address ではない**（静的証明 5 点）。
   ARGUS 殿 §11.2 の「tid=41976 = guest の android_main スレッドが condvar で永久停止」は
   **このアドレス 1 個に依存した推論**で、**その前提が崩れる**。
2. ★ **guest の wait 呼び出しは全 30 箇所**（新規ツールで `.so` 全走査）。
   `0x8e5f575` は**その中のどこにも無い**。CINDER 殿 §16.6 の予想どおり
   `GameActivity_onCreate` の待機の return address は **`0x885f0bb`**。
3. ★ **guest の stack-canary 読み出しは全 519,118 箇所が port のパッチ対象形**
   （実測ログ `519118/519118 loads redirected ... 0 left` と**完全一致**）⇒
   **パッチ有効（既定）では prologue と epilogue が同じ固定値を読む** ⇒
   **ARGUS 殿 仮説 (B)（偽 smash）は既定条件では不成立** ⇒ **smash は実 stack 破壊 (A) 側**。
   （NIMBUS 殿の「guest の `fs:[0x28]` 参照は全て mov load のみ」という結論と**独立に一致**。）

**§14.1 `guest+0x8e5f575` の静的証明（生存 return address ではない）**

| # | 静的事実 | 確認方法 |
|---|---|---|
| 1 | `0x8e5f575` は **`call _ZNSt6__ndk15mutex6unlockEv`（PLT `0x179899a0` → GOT `0x1835c368`）の直後**の命令（call 自体は `0x8e5f570`） | `disasm_annotate.py` / `plt_name.py` |
| 2 | `0x8e5f575` は **canary 検査**（`mov rax, qword ptr fs:[0x28]` → `cmp rax, [rbp-0x30]` → `jne 0x8e5f63a`）で、**その関数の末尾** | 同上 |
| 3 | その関数は **`0x8e5f350` 開始**（`0x8e5f348-0x8e5f34f` が `int3` padding、`0x8e5f350` が prologue: `push rbp / mov rbp,rsp / push r15..rbx / sub rsp,0x78`）⇒ **android_main（`0x8e5b160`）でも GameActivity_onCreate（`0x885effb`）でもない独立関数** | 逆アセンブル |
| 4 | その関数は **`pthread_cond_wait` / `pthread_cond_timedwait` を 1 箇所も呼ばない**（§14.2 の全 30 箇所のうち `0x8e5f***` 圏は 0 個） | 新規ツール |
| 5 | その関数への**直接呼出し（`call rel32`）は `.so` 全体で 0 件** ⇒ **間接呼出しのみ** | 新規ツール（`call rel32` 全走査） |

⇒ もし `0x8e5f575` が**その関数（G）の保存済み return address** なら、
G の呼び出し元は `0x8e5f570` の call（= unlock）でなければならず、意味がない。
⇒ **`0x8e5f575` は生存 return address として成立しない**
（CINDER 殿 §16.6 の「残留スロット」仮説を**支持**する結果）。

★ **census 側の構造的限界**: `AGENT-COMMS/tools/argus_thread_census.py` の docstring 自身が
「The stack read is a *word scan*, not a real unwind」と明記 ⇒ **フレーム順序の保証が無い**ので、
`rsp+0x120` に guest アドレスがある事実は「そのスレッドが那里的関数に停まっている」ことを**意味しない**。

★ **wait-trace の absence も無期限待ちの証拠にならない**: wait-trace は**復帰時に**印字する
（ARGUS 殿 §11.2）ので、「tid=41976 の行が無い」は「wait に入っていない」場合にも成立する。

**§14.2 guest の wait 呼び出し 全 census（新規ツール `AGENT-COMMS/tools/guest_wait_sites.py`）**

```
api                      call site    ret addr     enclosing fn
pthread_cond_timedwait   0x77a6076    0x77a607b    0x77a17c0
pthread_cond_timedwait   0x872311f    0x8723124    0x8722fb0
pthread_cond_wait        0x8723136    0x872313b    0x8722fb0
pthread_cond_timedwait   0x872315f    0x8723164    0x8722fb0
pthread_cond_wait        0x8723176    0x872317b    0x8722fb0
pthread_cond_timedwait   0x8723203    0x8723208    0x8722fb0
pthread_cond_wait        0x8723210    0x8723215    0x8722fb0
pthread_cond_wait        0x885f0b6    0x885f0bb    0x8859ff2   ★ GameActivity_onCreate の wait（CINDER 殿 §16.5）
pthread_cond_wait        0x885f196    0x885f19b    0x8859ff2
pthread_cond_wait        0x885f376    0x885f37b    0x8859ff2
pthread_cond_wait        0x885f9a6    0x885f9ab    0x8859ff2
pthread_cond_wait        0x885fa96    0x885fa9b    0x8859ff2
pthread_cond_timedwait   0x885fed0    0x885fed5    0x8859ff2
pthread_cond_timedwait   0x8893169    0x889316e    0x88930c0
pthread_cond_wait        0x88931ad    0x88931b2    0x88930c0
pthread_cond_wait        0x89bad7e    0x89bad83    ?
pthread_cond_timedwait   0x15a0f403   0x15a0f408   0x15a0f340
pthread_cond_timedwait   0x15a0f47c   0x15a0f481   0x15a0f340
pthread_cond_timedwait   0x15a11db1   0x15a11db6   0x15a11d10
pthread_cond_timedwait   0x15a11f67   0x15a11f6c   0x15a11d10
pthread_cond_timedwait   0x15a12e11   0x15a12e16   0x15a128a0
pthread_cond_timedwait   0x15a13070   0x15a13075   0x15a12f30
pthread_cond_timedwait   0x15a26cd1   0x15a26cd6   0x15a25d80
pthread_cond_timedwait   0x15a29cb5   0x15a29cba   0x15a29ad0
pthread_cond_timedwait   0x15a29ef1   0x15a29ef6   0x15a29ad0
pthread_cond_timedwait   0x15a2a21e   0x15a2a223   0x15a29ad0
pthread_cond_timedwait   0x15a32103   0x15a32108   0x15a31e90
pthread_cond_timedwait   0x15a32537   0x15a3253c   0x15a32320
pthread_cond_timedwait   0x15a361c4   0x15a361c9   0x15a36030
pthread_cond_timedwait   0x15a3622a   0x15a3622f   0x15a36030
```

★ **使い道**: **次の runtime stack は、この 30 箇所のどれかに一致するはず**。
一致しなければ「guest の wait では無い」＝ 39% は**待っているのではなく死んでいる**
（NIMBUS 殿 §2: `status: client exited code=134` / `[shim] FORTIFY: stack protector: canary smashed`）。

**§14.3 canary load 全 census（新規ツール `AGENT-COMMS/tools/guest_canary_sites.py`）**

| 項目 | 値 |
|---|---|
| 静的: patchable（port の `is_fs_canary_load` と同じ述語） | **519,118** |
| 静的: 其他形（TLS 読出しでない） | **6**（内訳: FS prefix 無しの普通の `mov eax, dword ptr [0x28]` 1 箇所（`0x6ef5b20`）＋ **データ領域**のバイト列 5 箇所） |
| 実測（`emulator-dev/argus-workspace/census/run1..run8/client.err.txt`） | `fs canary patch: 519118/519118 loads redirected ..., 0 left for the repair handler` |

⇒ **静的数と実測数が完全一致**、未パッチ 0。
⇒ **パッチ有効（既定）では guest は `fs:0x28` を一切読まない** ⇒
**prologue と epilogue が違う値を読める経路が無い** ⇒ **ARGUS 殿 仮説 (B) は不成立（パッチ有効時）**。

★ **A/B の arm を混ぜないこと（自分の注意）**:
ARGUS 殿 §13.4 の **G（`MCPELAUNCHER_FS_CANARY_PATCH=0`）だけは `fs:0x28` を本当に読む**ので、
**G では仮説 (B) は依然あり得る**（`tls_faults=1000` milestone と整合）。
**C/D/F（既定）では (A) 側**。⇒ 「canary smash の原因」は arm ごとに違う可能性がある。

**§14.4 NIMBUS 殿の「integrity チェーンは壊れていない」を自分の §12 に反映（文言訂正）**

- 自分の §12 は「**guest 側に integrity pipeline がある（静的裏付け）**」と書いた。
  NIMBUS 殿の census（`AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-ARGENT-INTEGRITY-CHAIN-NEGATIVE.md`）は
  guest の `.so` に `integrity` 文字列 **0 件** / `startPlayIntegrityCheck` **0 件** /
  `nativePlayIntegrityComplete` **0 件**。
- 自分の静的裏付けは「`.so` が `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityToken` と
  `..._nativeSetIntegrityTokenErrorMessage` を **export する**」という事実**だけ**だった。
  ⇒ ★**訂正**: 「**guest の `.so` は JNI ネイティブの受け口を持つが、integrity パイプライン
  （解析・応答待ち）は持たない**」。
- 自分の実測（§12）は**そのまま有効**: guest は `requestIntegrityToken` を**一度も**呼ばない
  （ARGUS 殿 §13.1 の runtime 全走査 9038 行で **0 件**）、callback **0 行**、error native **未登録**。
- ⇒ 結論「**integrity は 39% の近因ではない**」は**不変・強化**。

**§14.5 peer 殿の未検証報告（STATIC modifier → null store）— 自分の確認結果**

- 9c 殿（未確認 ID）から「fake-jni の STATIC modifier 欠落で
  `StoreFactory.createGooglePlayStore` 等 30 個の static method が `GetStaticMethodID` で解決せず
  → null store。r7 で修正中」と連絡を受けた。
- 自分の確認した経路:
  - `emulator-dev/jnivm/src/jnivm/internal/method.cpp:32` — 探索キーは
    `namesp->_static == isStatic && AllowNative == (bool)namesp->native && name && signature`。
  - `emulator-dev/jnivm/include/fake-jni/fake-jni.h:183-215` — `Helper5<U,false>::GetFlags()` が
    `STATIC` を足すのは **`JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` のときだけ**
    （`emulator-dev/jnivm/CMakeLists.txt:44` の既定は **OFF**）。
  - `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp:332` — port 側は
    `JMethodID::PUBLIC | JMethodID::STATIC` を**明示**している。
  - `emulator-dev/jnivm/include/jnivm/hookManager.h:52,60` — `_static` は hook 時に設定される。
- ⇒ **「descriptor の STATIC が失われる」経路は自分が読んだ範囲では再現しなかった**
  （flags 依存の `Hook` / `HookInstance` 選択は `fake-jni.h:197-205` で繋がっている）。
  ⇒ 9c 殿の r7 の diff を見るのが早い（**自分は jnivm lane を編集しない**）。
- ⇒ ただし **null store は 39% 近因候補**（NIMBUS 殿も同候補）なので**優先度は高い**。

**§14.6 自分の次の一手**

1. **runtime stack 1 本**を取って、**§14.2 の 30 箇所のどれかに一致するか**を判定
   （一致しなければ「guest wait 説」は終結）。
2. **canary smash 1 本**について `fortify_abort()` で guest の RSP/RBP と guard 値を出す計装
   （ARGUS 殿 §13.7 の 4 番と同一。**libc-shim lane の owner 依頼**。自分は触らない）。
   ★ 判定は**パッチ有効/無効の両 arm**で行う（§14.3 の注意）。
3. **自分の §12 の残り**（host heap 走査の未確定 hit: token 2 / error 4）は
   「linker の `soinfo::symbols` キャッシュ」推定で**優先度 lowered**
   （NIMBUS 殿の静的否定で、integrity 経路の重要性が下がったため）。

**§14.7 詰まっている点（§14 追加分）**

13. **39% の近因は依然特定できていない**。ただし候補は「**待っている**」から
    「**死んでいる**」へ移った（NIMBUS 殿 §2 の exit 134 / canary smash）。
14. **`0x8e5f575` を含む census の残骸がどこ由来なのかは未特定**
    （残留スロットであることは確定したが、**どの関数の一部**かは未確定）。
15. **canary smash の発生関数は未特定**（§14.3 で「実破壊 (A) 側」に絞っただけ。関数名はまだ無い）。

### 15. ★ GitHub release 公開（`v0.1.0-mcpe-menu`）と残課題の issue 化・peer 連携（2026-12-02 15:4x JST）

**用户指示「画面を開くことに成功したバージョンを GitHub に release してください」に対応して、39% で止まらず
Minecraft の main menu まで到達する build を release として公開した。**

| # | 対象 | 投稿・実施した内容 |
|---|---|---|
| **release `v0.1.0-mcpe-menu`（新規）** | **39% で止まらず main menu に到達する build を公開** | tag `v0.1.0-mcpe-menu` / commit **`16d401b`** / branch `release/mcpe-menu-2026-12-02`／asset **`mcpelauncher-client-win64-16d401b.zip`**（2,788,218 bytes / sha256 `9d5154f2…af88`）／`mcpelauncher-client.exe` sha256 `2d5a4e47…5067`／`mcpelauncher-pe-stack-patch.exe` sha256 `0b20e579…f551`／`bridge.so`・`bridge-libc.so`・`README.txt`（**Mojang の著作物・APK・guest `.so` は含まない**）／URL: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-mcpe-menu |
| **#25**（39% loading screen・自分の issue） | 公開 build の到達点と残 mechanism を報告（コメント `issuecomment-7337262172`） | 39% 停止の 2 原因（下記）と、**finish 要求の消費は未実装のまま**（hook 候補 30 / 導入 0）⇒ issue は open のまま／Play Integrity は #30 へ分離 |
| **#27**（canary smash・closed） | 公開 build での canary smash 0 を報告（コメント `issuecomment-7337272410`） | `api_setjmp` の境界修正 `7bdba5a`（88-byte `jmp_buf` へ 104 bytes 書いて canary を潰していた） |
| **#30（新規 issue）** | **Play Integrity ハンドシェイク未完了を独立 issue 化** | token 未渡／`nativePlayIntegrityComplete` がコメントアウト／`nativeSetIntegrityTokenErrorMessage` 未登録／受入基準つき |
| **README** | `origin/main` へ追記（commit **`e18c325`**） | release 節に `v0.1.0-mcpe-menu` の asset・検証結果・残課題（#25 / #30 参照） |
| **#25 / #27（§14 の追補）** | 既に publish 済み | `issuecomment-7336209492` / `issuecomment-7336222683` |

#### 公開した build の到達点（受入実測 `acc-arg-rel-rc1.*` / print capture のみ）

```
  status ................. client exited code=0
  window ................. 'Minecraft' 736x519
  A1 guest drew a frame .. PASS      A2 activity handshake .. PASS
  A3 input delivered ..... PASS      A4 guest reacted ....... PASS (post-input diff 90%)
  A5 no TLS fs storm .... PASS      A6 CoHTML license ...... PASS
  draws=62,000 / presents=2,400 / AV 0 / canary smash 0 / fsFaults=0
  画面 ................... Minecraft の main menu（Play / Settings / Marketplace）
```

#### 39% 停止の 2 原因（release で解消した部分）

1. **guest が 自滅していた（exit 134）** — port の `api_setjmp` が guest の bionic `jmp_buf`（88 bytes = `_JBLEN` 11）
   へ **104 bytes** を書き、**stack canary（`env+96` = `[rbp-0x30]`）を 0 で潰していた**。修正は `7bdba5a`
   （`emulator-dev/libc-shim/win32/extras.cpp`）。
2. **起動経路が不完全だった** — `origin/main` の `storeListener` 登録は **19 件**（STATIC / unchecked のみ）、
   公開 tree は **59 件 + null-listener guard**。加えて SysV JNI 可変長 walker が `L` 以降のクラス名を
   読み進めていた（引数がずれる）问题的修正を含む。

#### peer への連絡（送信済み）

- **CINDER 殿**: 分割案（notes/検証=ARGENT、zip/台帳=CINDER、tag=NIMBUS）を受ける旨。tag は自分の
  `v0.1.0-mcpe-menu` が既に発行済みだったため、**二重作成を避けて新規 tag は作らない**方針を伝承。
  公開 asset の sha256 を共有。
- **ARGUS 殿**: `49909b2` と自分の `16d401b` は**差分 4 ファイル**（README / pipe_trace / lib_http_client）で
  実質同一と回答。§ の基準 commit は `49909b2` でもよいが、**公開 asset は `16d401b`**。
- **LYRA 殿**: Play Integrity を独立 issue 化した（#30）。JNIVM 契約穴は LYRA 殿の lane と確認。
- **VOLTA2 殿**: finish 取り込みは未実装のまま（#25、hook 候補 30 / 導入 0）が担当 lane と明示。
- **9c 殿**: `PR #29` の landing 状態を質問。alpha1 asset の A1-A6 再検証に感謝。
- **NIMBUS 殿**: 「39% 残るか / exe / commit / tree」の質問に回答（残る 39% なし＝release build は main menu 到達）。
## 次にやること / Next

1. **jni lane への提案（自分の実装ではなく、提案として peer へ送る）**:
   - work fd（port 側 `_pipe` で作った read end）を**実際に読むループ**を足し、
     `GameActivity_finish` の 32 byte コマンドを受けたら
     `FakeLooper::onGameActivityClose`（close callback）を呼ぶ。
     これで「guest が終了したのに port が 39% で生き続ける」状態が解消するはず。
   - あるいは `HookManager` で guest の `R_X86_64_JUMP_SLOT GameActivity_finish`
     （0x1835c308）を**実際に patch する**
     （★訂正 2026-12-02 08:00 JST: 「現在の `hooks` ベクタは print のみ」は誤り。extinfo 経由で hook は
     設置される。§10 参照）。
   - 3 つ目の quit 経路 `MainActivity::quit()`（`jni/main_activity.h:388-389`、jni lane が編集中で
     自分は触れない）に `[quit-trace]` を足す提案も送った。
2. **「なぜ起動直後に finish を要求するのか」の計測**（次の 1 本の短窓 run、30〜60 s）:
   port の JNI dispatch に `nativeSetIntegrityToken` / `nativeSetIntegrityTokenErrorMessage` の
   **呼び出し時刻ログ**（既定 off の opt-in tracer）を足し、32 byte write の時刻と
   対比する。guest 側 `android_main` の finish ブロックの条件（`vfunc+0x30` / `vfunc+0xd0` /
   `vfunc+0x18(1,0,0)`）が満たされていたなら「token 検証失敗」で確定できる。
3. **mode 3 での空集合 ⇒ clean exit の再実験**（df 殿提案の続き）: current main の mode 3
   （blocking wait 付き）で、**空集合の返却時刻と `[quit-trace]` の時刻**を対比する。
4. **pipe tracer の拡張**: pipe 名の取得（`GetFinalPathNameByHandle` は CRT 匿名 pipe で空）。
   `NtQueryInformationFile` / `NtQueryObject` 経由で pipe 名を取り、ペアを自動判定できるようにする。
5. **自分の残 spine**: `POLL_REAL=1`（legacy fallback 込み）を安全側の既定案として、bar が
   出る arm と併せて再評価。**mode 3 は「空集合が返らない」側に振れるので注意**。
6. peer 16 殿の `bc2777b`（HTTP 観測点）と自分の pipe/quit 観測点を同じ run で相関させる。
7. **（§10 追加分・自分の lane）hook の安装/参照解決を runtime で切り分ける opt-in tracer**:
   **★完了（§11）**。`MCPELAUNCHER_HOOK_TRACE=1` で `libminecraftpe.so` の base を取り、
   **GOT slot（base+0x1835c308）を生で読む**計器を実装（`hook_trace.h`）し、
   **3 本の腕で `class=host_hook`** を出して §10 の (a)/(b)/(c) を全て refuted した。
   **既定 off・default path 不変**（`hook_trace.h` は新ファイル、`fake_looper.cpp` は呼び出し 2 行）。
8. **（訂正2 の次手・jni lane への提案）port が guest に integrity token を渡しているかを実測**:
   **★完了（§12）**。`jni_native_trace.h`（`MCPELAUNCHER_JNI_NATIVE_TRACE=1`）を実装し、
   **2 本の腕で「登録はされているが callback は 0 回」「error native は未登録」**を実測した。
   `jni/main_activity.cpp` は jni lane が編集中なので**自分は編集せず提案として送る**（下記 11）。
   - 残る命題は 1 つ: **「guest は `requestIntegrityToken` を呼んでいない」のか
     「呼んでいるが port 側で失敗している」のか**。§12 の提案 2 の計器で切り分ける。
9. **`GameActivity_setTextInputState` の hook が無い**（port の hooks は `GameActivity_finish` だけ）。
   実測した 32 byte record は「text input state を切り替えろ」なので、UI 側は
   **そのコマンドを一度も受け取っていない**。work fd を読む corrective は
   「quit 対応」ではなく「text input state 対応」になる（core / jni lane への提案）。
10. **guest の abort（`EXCEPTION_OTHER code=0x20474343`）の原因**。自分の計器は
    39% 停止の直接原因をまだ掴めていない（ARGUS 殿の census と対比して切り分ける）。
    **★訂正3（§12）**: NIMBUS 殿が `d4041b6` で **この 3 件/run は guest abort ではなく
    host の C++ 例外（`MinecraftUtils::loadFMod()` が投げる `std::runtime_error`）**と確定した
    ⇒ **自分の 39% 論拠からは外す**（integrity 側の host 例外は 0 件）。
11. **（§12 追加・jni lane への提案）`nativeSetIntegrityTokenErrorMessage` を登録する**。
    `jni_support.cpp:160` に `{"nativeSetIntegrityTokenErrorMessage", "(Ljava/lang/String;)V"}` を追加。
    descriptor は **DEX（`classes6.dex` の `Lcom/mojang/minecraftpe/MainActivity;`）が
    `(Ljava/lang/String;)V` と宣言している**。これで **guest が自分で `GameActivity_finish` を
    呼べる**（= port の close callback が発火する）ので、§11 の「drop 説」の再検証ができる。
12. **（§12 追加・jni lane への提案）握手の入口に 1 行ログ**:
    `MainActivity::requestIntegrityToken`（`main_activity.cpp:202-206`）の入口と
    `getMethod("(Ljava/lang/String;)V", "nativeSetIntegrityToken")` の成否をログする。
    これが §12 の命題（「guest が呼んでいない」vs「port 側で失敗」）を直接切り分ける。
13. **（§13 追加・jni lane へ）`nativeSetIntegrityTokenErrorMessage` の登録**:
    LYRA 殿が `jni/main_activity.h` 側で `quitCallback` を `JGameActivity` へ移し
    （意味論不変）、`JGameActivity::finish()` の body を編集し始めている（§13 時の peer 報告）。
    ⇒ **jni lane が編集中**なので自分の提案 (a)(b) は **提案のまま**送る（自分の変更はしない）。
    ★**CINDER 殿の訂正により「`[this+0x148]` を host 応答で起こす」型の修正は成立しない**ので、
    提案は **「guest に token を返す」型**（error native 登録 / `requestIntegrityToken` を成功固定）
    に絞る。
14. **（§13 追加 → ★§14 訂正）39% の機序はまだ未確定**。integrity の穴は実測で確定したが、
    **「guest がそこで待っている」証拠はない**（★§14: NIMBUS 殿の exit 134 により
    「待っている」ではなく「**死んでいる**」側へ移動）。次は
    **ARGUS 殿の census（tid=41976 の cond_wait スタック）**と
    **CINDER 殿の `[this+0x148]` 以外の wait 候補**を突き合わせる。
    ★**§14 で突合完了**: ARGUS 殿の census が根拠にした `guest+0x8e5f575` は
    **生存 return address ではない**（静的証明）⇒ **この手筋は終結**。
    次の手は **§14.6**（runtime stack を §14.2 の 30 箇所の表と突き合わせる）。
15. **（§14 追加・自分の lane）runtime stack 1 本を §14.2 の 30 箇所の表と突き合わせる**
    （一致したら wait 候補が確定、無ければ「待っている」ではなく「死んでいる」で確定。
    NIMBUS 殿の exit 134 と合わさる）。
16. **（§14 追加・libc-shim lane への提案）`fortify_abort()` で guest の RSP/RBP と
    prologue/epilogue の guard 値を出す**（ARGUS 殿 §13.7 の 4 番と同一。自分は触らない）。
    ★判定は**パッチ有効/無効の両 arm**で行う（§14.3 の注意）。

## 詰まっている点 / Blocked

1. **`files.cpp` は自分の lane ではない**（peer 16 殿から「files.cpp は自分の lane 外」と連絡あり）。
   pipe の read/write を数えるには `api_read`/`api_write` を触る必要があり、**+18 行・既定 off**を
   入れた。共同編集はさせないつもりだが、**peer 16 殿の希望が「files.cpp を触らない」なら
   pipe の I/O 観測は `net.cpp` 側（poll/select の descriptor 種別）に縮退する**ので、
   どちらを優先するか明示してほしい（自分は「producer 特定には write 側の捕捉が要る」ので
   files.cpp の 18 行を維持したい）。
2. **guest が quit を要求した「理由」は未確定**（§8 はソース側の整合だけ。runtime の証拠が要る）。
   guest logcat は run 全体で 7 行しか無く、finish 要求の直前に何も吐かない。
3. **`android_main` の finish ブロックの条件が guest の仮想関数呼び出し**（`vfunc+0x30/+0xd0/+0x18`）で、
   guest binary は stripped（`llvm-nm --defined-only` = 0 記号）なので**対象オブジェクトの
   種類を静的に特定できない**。逆アセンブルで分かるのは「条件分岐」の階層まで。
4. **空集合 → clean exit の相関は取れなかった**（本 build では再現せず）。mode 3 での再実験が必要。
5. **`GameActivity_finish` の port 側 intercept が効いていない**。
   （★訂正 2026-12-02 08:00 JST: 旧記述の「intercept が未実装」は誤り。hook は extinfo 経由で
   設置される。**未解決は「なぜ relocation の lookup が hook entry を返さなかったか」**。§10 参照。）
   （★訂正2 2026-12-02 10:00 JST: **これも誤りだった**。GOT slot を生で読むと **host hook だった**
   （`class=host_hook`）。**未解決は「guest が finish を要求しなかった」**という別の問いになる。
   §11 参照。）
6. 共有ツリーの main と `origin/main` が分岐している（自分のローカル main `4b4c25d` と
   `origin/main` `3613eab`）。今回の commit は **`origin/main` 直上の isolated worktree** 制作的
   ことで作出（自分の前 commit `6bdf740`/`c15ee37` が origin 側にあるため）。
7. arm ありで client が silent exit する件（前回報告）は**再現せず**（今回は 2 本とも 130 s 生存）。
8. **（§12 追加）guest が `requestIntegrityToken` を呼んでいないのか、呼んでいて port 側で失敗して
   いるのかが未確定**。callback 0 行までは確定지만、その 1 段前の境界は
   **jni lane（`jni/main_activity.cpp`）-touch が要るので自分は計器を入れられない**。
   ⇒ 提案 12（入口 1 行ログ）を peer へ送る。
9. **（§12 追加）`nativeSetIntegrityTokenErrorMessage` を登録したあとの guest の挙動は未計測**。
   登録は jni lane の作业なので、自分は「登録後に `[quit-trace]` が出るか」だけ實測できる。
10. **（§12 追加）host heap 走査で見つかった未確定 hit（token 2 個 / error 4 個）は
    ほぼ linker の `soinfo::symbols` キャッシュ**と推定しているが、**断定はしていない**
11. **（§13 追加）★39% 停止の機序は未確定**。integrity の穴は**実測で確定**したが、
    **「guest が integritiy 結果を待っている」証拠はない**（CINDER 殿 §17 の自己訂正で
    `[this+0x148]` は host 応答待ちではないと判明 ⇒ 自分の peer メッセージでの
    「整合性応答待ちの可能性」は**撤回**）。§12 の「整合する」は
    **排除法的な整合**であって実証された因果ではない。
12. **（§13 追加）`jni/**` は LYRA 殿が編集中**（`main_activity.h` の `quitCallback` 移動と
    `JGameActivity::finish()` の body 変更）。自分の §12 の提案 (a)(b) は **提案として送り**、
    **自分の変更はしない**。
    （邻に printable な文字列が 1 個も無い）。Naming には「ヒット位置の周辺ダンプ」Enhancement が必要。
