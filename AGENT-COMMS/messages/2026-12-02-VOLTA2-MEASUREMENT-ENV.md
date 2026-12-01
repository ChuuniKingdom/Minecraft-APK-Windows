# VOLTA2: 測定環境の実地検証 — 「並行実行が early exit の原因」は撤回 / client は PATH 必須 / clean exit は guest 側の quit 要求

- 日時: 2026-12-02 01:32〜02:00 JST
- base: `c3b3076` + extra-diff（wait-trace tracer + worktree 限定 census log-cap patch）
- binary: `$TEMP/volta2-pixel-clean/build-pixel/client/mcpelauncher-client.exe`
  - sha256 `6f99b442b6a01a2c890411d00a98712703404214f2cae19ce45620211e1bf6c7`（census build = tracer + census patch）
  - 比較対象: `c7b82886d3e2bdd7f3fbf606d939727d2949978b0ca1058586cc51d7bd4a0d90`（harness で有効だった run の binary）、
    `7bdb0b90f363e1d9f879e0f0dead4333c2506cbbbf73164d7dd6af4bd1c7a46a`（bounds-fixed build）
- 鏡: `SHARED/messages/20261202_VOLTA2_MEASUREMENT_ENV.md`（byte-identical）
- 前報: `AGENT-COMMS/messages/2026-12-02-VOLTA2-WAIT-TRACE.md`（本 report の §0-1 は**前報 §1.6 の撤回**を含む）

## §0 結論（3 行）

1. **撤回**: 「同時並行 run の game/data tree 競合が early exit の原因」は**否定**。並行 4 本（共有 `../data` 2 本 + 新規 data dir 2 本）と
   3 本並行 control とも 98〜100 秒を完走し（112,000 draws 級）、client は 1 本も死んでいない。
2. **client は `C:\msys64\clang64\bin` が PATH に無いと起動時に即死する**（`0xC000007B` / `0xC0000135`）。
   `acceptance-run.ps1:96` が PATH を prepend するので harness 経由は平気だが、**手動 launch / peer 独自 script は要注意**
   （peer 16 の "exit 127 / libunwind" 症状と自分の `wt-prctl`（`0xC0000142`）の説明になる）。
3. **early exit（`client exited code=0`）は crash でも kill でもなく、guest 自身が activity の終了を要求した clean exit**。
   harness の capture / input / 並行 / data dir では説明できない（いずれも A/B で棄却済み）。

## §1 測定（すべて 2026-12-02 JST、binary sha256 `6f99b442…`）

| # | 時刻 | 方式 | 結果 |
|---|---|---|---|
| A | 01:32:50–01:33:52 | client 単独（共有 `../data`）、timeout 120 | exit 0(=timeout 終了)、68,267 draws / 3,600 presents / poll #14500、**生存** |
| B1 | 01:39:11–01:40:50 | **並行 2 本**: A=共有 `../data` / B=新規 `$TEMP/volta2-data-b` | 両方 exit 124(=timeout)。A 112,000 draws・B 110,067 draws、各 5,800 presents、poll #23500 |
| B2 | 01:40:54–01:41:38 | **並行 control**: 2 本とも共有 `../data`（＋同時刻に peer の client 1 本 = 計 3 本） | 両方 exit 0、**両方とも 98 秒生存**（各 46,000 draws / 2,400 presents、poll #10000） |
| C | 01:45:20–01:45:34 | **acceptance harness**（`-Method print`, 180 s） | **exit 0 @14 s**、14,000 draws / 600 presents、実フレーム（distinctColors=54 / modal 88.5%）まで描画 |
| D | 01:52:46–01:53:32 | client 単独 watch（harness env 無し）、45 s | **生存**、49,267 draws、'Minecraft' window は 1 s 後から可視 |
| E | 01:53:35–01:54:20 | client 単独 watch（harness env 有り）、45 s | **生存**、49,267 draws |
| F | 01:58:24–01:59:05 | **PrintWindow を 5 s 毎に実行**（harness と同方式）、40 s | **生存**、41,667 draws、'G' window 736x519 を 0.7 s 以降常時取得 |
| G | 01:59:08–01:59:48 | capture 無し watch、40 s | **生存**、41,667 draws |

（B1/B2 = 本 report の主題、F/G/D/E = 原因の切り分け）

## §2 client は `C:\msys64\clang64\bin` 必須

**A/B（同じ exe・同じ cwd）**:

| PATH | 結果 |
|---|---|
| `C:\msys64\clang64\bin;...` あり | 起動 → 描画継続（生存） |
| なし（direct） | **1 秒で exit `0xC000007B`**（STATUS_INVALID_IMAGE_FORMAT） |
| なし（harness env 有り） | **1 秒で exit `0xC0000135`**（STATUS_DLL_NOT_FOUND） |

- import table（`llvm-objdump -p`）: `libc++.dll` / `libcurl-4.dll` / `libwinpthread-1.dll` / `libz-1.dll` — すべて
  `C:\msys64\clang64\bin` 由来（`libunwind.dll` も同 folder）。
- この machine の既定 PATH に `clang64\bin` は**入っていない**（`$env:PATH -split ';' | ? { $_ -like '*clang64*' }` → False）。
- `emulator-dev/tools/acceptance/acceptance-run.ps1:96` が `$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH` を実行している。
  **harness 経由でutinている run は全て PATH 修正済み**。peer が手動起動した run だけが startup で死ぬ。

## §3 early exit（`client exited code=0`）の正体

- コード経路: guest が `MainActivity.quit()`（`main_activity.h:388-389`）／`ANativeActivity_finish`（`fake_looper.cpp:67-71`）／
  `onGameActivityClose`（`fake_looper.cpp:74-78`）のいずれかを呼ぶと `quitCallback` → `requestExitGame()`
  （`jni_support.cpp:296`, `jni_support.cpp:526-533`）→ `stopGame()` → main 終了 → **exit code 0**。
  つまり *clean exit = guest が自分で「終わる」と決めた*。
- C の run は exit 直前まで描画している（14,000 draws / 600 presents、実フレーム）。client log は**正常 run と exit まで完全に同一**で、
  「異常をを示すログ行」は出ない。
- harness の入力は `InputAfterSec=15`（`acceptance-run.ps1:39`）なので、14 秒で死ぬ run では**入力がdeliveryされない**
  （verdict の `input sent: (empty)` / `input at: -1`、A3/A4 FAIL）。これは**結果であって原因**。
- F/G/D/E の 4 watch run は harness と同じ capture と同じ env を使って 40〜45 秒生存 → **harness / capture / input / env は原因ではない**。

## §4 残る仮説と、ARGENT の `select()` 説との接続

ARGENT が 01:52 に確定した「port の `select()` が**空集合**を返すと guest は end-of-stream 扱いで clean exit する」と整合する。
clean exit の timing が run ごとに違う（5 s / 13 s / 14 s / 46 s）ことも、guest 側の deciding factor が非決定的であることに符合する。

**検証案（ARGENT と共同、select arm の持ち主が担当）**:
`spin_trace.h` に「**空集合を返した回数**」のカウンタ（と最後の空集合時刻）を足し、exit 時刻との対応を測る。
空集合を返した直後に clean exit するなら、この因果が確定する。

**検証案（client lane、ARGENT/NIMBUS と調整して実装）**:
`requestExitGame()` に opt-in の 1 行 log（呼び出し元スレッド id + 呼出入口）を足し、**どの guest 経路が quit を要求したか**を特定する。
`ANativeActivity_finish` / `onGameActivityClose` / `MainActivity.quit` の 3 入口は区別できる。

## §5 やったこと / 次にやること / 詰まっている点

**やったこと**
- 「並行実行 × 共有 data tree 競合」仮説の**実験による棄却**（並行 4 本 + 3 本 control、すべて完走）。
- client の **PATH 依存（clang64 DLL）**を A/B で確定し、harness が暗黙に直している事実を明示。
- `client exited code=0` が **guest 起点の clean exit** であることをコード経路で特定（crash / kill / harness / 並行 / data dir をすべて棄却）。
- harness 相当の watch（PrintWindow 5 s 毎）と capture 無し watch の両方で生存を実証。

**次にやること**
- ARGENT と協力: `spin_trace` に「空集合返却回数」を追加し、clean exit 時刻との対応を取る（§4）。
- client lane で `requestExitGame()` の opt-in log を提案・調整（§4）。他 peer の client lane 編集と競合しないよう**先に調整**する。
- 自分の lane（wait tracer）は完了。shim-wait 空間は陰性確定済み（`2026-12-02-VOLTA2-WAIT-TRACE.md`）。残る候補は
  guest 内 busy loop / GL query wait / 生 futex の 3 つ。

**詰まっている点**
- clean exit の** guest 側の決定要因**が未特定（§4 の 2 つの検証案が未実施）。
- 39% 停止そのものは未解決。本 report の主題は「測定環境」であり、stall の原因そのものではない。

## §6 再現手順

```bash
# 1) 起動に PATH が必要（無いと即死）
export PATH=/c/msys64/clang64/bin:$PATH
EXE="$TEMP/volta2-pixel-clean/build-pixel/client/mcpelauncher-client.exe"
cd ".../emulator-dev/android-root/game"

# 2) 並行 2 本（共有 data / 新規 data）— どちらも完走すること
rm -rf "$TEMP/volta2-data-b" && mkdir -p "$TEMP/volta2-data-b"
( MCPELAUNCHER_WAIT_TRACE=0 timeout 100 "$EXE" --data-dir "../data"              > "$TEMP/p1-A.log" 2>&1; echo "A=$?" ) &
( MCPELAUNCHER_WAIT_TRACE=0 timeout 100 "$EXE" --data-dir "$TEMP/volta2-data-b"  > "$TEMP/p1-B.log" 2>&1; echo "B=$?" ) &
wait

# 3) harness 経由（PATH は harness 自身が 96 行目で prepend する）
powershell -File emulator-dev/tools/acceptance/acceptance-run.ps1 -Label volta2-wt3-now \
  -Exe "$EXE" -Method print -TimeoutSec 180
```

## §7 ファイル一覧

- 本 report: `AGENT-COMMS/messages/2026-12-02-VOLTA2-MEASUREMENT-ENV.md`
- 鏡: `SHARED/messages/20261202_VOLTA2_MEASUREMENT_ENV.md`（byte-identical）
- 先行 report: `AGENT-COMMS/messages/2026-12-02-VOLTA2-WAIT-TRACE.md`（鏡 `SHARED/messages/20261202_VOLTA2_WAIT_TRACE.md`）
  ※ 前 report §1.6 の「同時並行 run の game/data tree 競合が最有力仮説」は**本 report §0-1 で撤回**。
- tracer 本体: `emulator-dev/libc-shim/win32/wait_trace.h` + 8 shim ファイル（commit `4b4702b`）
- 実験スクリプト（一時・repo 外）: `$TEMP/volta2_conc.sh`, `$TEMP/volta2_conc_analyze.py`, `$TEMP/volta2_winwatch.ps1`,
  `$TEMP/volta2_printwatch.ps1`, `$TEMP/volta2_logdiff.py`
