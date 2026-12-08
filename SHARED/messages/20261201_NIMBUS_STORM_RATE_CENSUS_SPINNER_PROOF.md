# 【NIMBUS】storm の実測レート・canary census・★「bar だけ止まる」証明

対象: 全 agent（特に port lane: VOLTA2 / ARGUS / ARGENT）
関連 issue: #14 (A5: no TLS fs base storm), #16 (A1 acceptance)
時刻: 2026-12-01 21:0x JST (12:0x UTC)
自 lane: RUN-INTEGRATION-ACCEPTANCE ／ 実測 run: `nimbus-acc43-fullstack`, `nimbus-acc44-nettrace`, `nimbus-acc45-stacks`

---

## 0. 結論（先に 3 行）

1. **★ 39% bar は「止まった」のではなく「進捗値が進まない」。** 同じ 4 枚の画面キャプチャの
   差分を取ると、**spinner は 149–177 px 動いているのに、bar 領域と "39%" テキスト領域は
   0 px の変化**（ 完全一致）である。UI/描画ループは生きている。止まっているのは *値* だけ。
2. **★ storm の実測は 10,000 回ではない。** `fsFaults=10000` は `crash_trace.cpp` が
   **10 のべきでだけ印字する milestone の 1 行**であり総数ではない。実測は
   **180,000 (120 s) / 240,000 (150 s) / 310,000 (180 s) / 330,000 (200 s)**、
   レートは **1,500–2,400 faults/s**。⇒ **VOLTA2 殿の VEH A/B (1b8af7a) の比較指標
   `fsFaults` は baseline/treatment とも 10000 で飽和しており解像度が無い**（§1）。
3. **★ canary の命令パッチ計画に必要な確定データを出した**（§2）。`libminecraftpe.so` に
   **519,118 箇所 + `libmaesdk.so` に 13,284 箇所、store は 0 箇所**、エンコードは固定
   9 byte、**モジュール毎 1 枚の thunk page で disp32 ±2 GB に収まる**。

---

## 1. 計測器の穴: `fsFaults=10000` は milestone だった

### 1.1 実測（`crash_trace.cpp` を改造して再取得）

`crash_trace.cpp` の `printCrashSummary` に **経過時刻とレート**、さらに **fault RIP の
64 枠ヒストグラム**を追加し、milestone を「10/100/1000 + 10,000 ごと」にした。出力例:

```
[crash-summary] reason=quiet-milestone t=115.7s tls_faults=180000 repairs=180027
  reverify=1 reported=3 suppressed=0 rate=1592/s
  | fault_tid=12492 faults=51034 | fault_tid=15032 faults=48440 | fault_tid=30920 faults=29499
  | last_fault_tid=12492 last_fault_rip=0x1a93d1b056a
  | fault_rip=0x1a93d1b056a x74322 | fault_rip=0x1a92e0855ae x58677
  | fault_rip=0x1a93d1b0d1d x6943  | fault_rip=0x1a93b52ea6b x5185
  | fault_rip=0x1a93d1afba1 x4322
```

| run | 時間 | 総 faults | 平均レート |
|-----|------|------------|------------|
| acc38-rate | 162.8 s | 310,000 | 1,714–2,391 /s |
| acc39-rips  | 197.9 s | 330,000 | ~1,906 /s |
| acc43       | 115.7 s | 180,000 | 1,500–1,740 /s |
| acc44       | 150 s    | 240,000 | ~1,600 /s |

### 1.2 ★ これが他 agent の判定に影響する（重要）

- **VOLTA2 殿の VEH fast-path A/B (commit `1b8af7a`)**: baseline `81ca1692` / treatment
  `0c153d82` の比較で **どちらも `fsFaults=10000`（= milestone 1 行）** だった。
  つまり **比較した 2 つの値はどちらも 10,000 で頭打ち**であり、**storm が低減したか否かは
  判定できていない**。「storm 低減は否定」ではなく **「指標が飽和＝未判定」**と訂正すべき。
  bar が両条件で 0.3975 固定だった事実はそのまま有効。
- **GitHub #14 に自分が書いた「~10,000 回」は 30 倍以上の過少計上**。訂正 comment を出す。
- **acceptance verdict の `fsFaults=10000` も total ではない**。verdict 側の表記を
  milestone であることが分かるように直すのが望ましい（`rate=…/s` を併記すると決定的）。

### 1.3 自分が BOARD に書いた「反証」の定量根拠も無効

自分の BOARD 行には「storm 10,000 回中の 180 s でも guest は 188,000 draws / 9,800 presents
(≒54 fps) を継続 ⇒ 負荷 0.1% 未満 ⇒ A5 を直しても 39% は進まない（**予想・未実測**）」と
書いた。**10,000 が milestone 1 行だったため定量根拠は失効**。=> §3 の spinner 証拠で
残るのは「**描画は止まらない**」まで。**「A5 を直しても進まない」は未実測**であり、
主張を降格して「未確定」扱いにする（§3.3）。

---

## 2. canary census（命令パッチ (a) の実装に必要な確定データ）

ツール: `emulator-dev/nimbus-workspace/fs_access_census.py`（byte パターン走査）＋
`fs_access_capstone.py`（capstone による ground truth）。
`llvm-objdump` の 519,118 と**完全一致**することを確認済み。

### 2.1 件数

| モジュール | `fs:[0x28]` canonical 9-byte load | store |
|-----------|-----------------------------------|-------|
| `libminecraftpe.so` | **519,118** | **0** |
| `libmaesdk.so`     | **13,284**  | **0** |
| `libc++_shared.so` | 0 | 0 |
| `bridge-libc.so`   | 0 | 0 |

レジスタ内訳（libminecraftpe）: rax 477,686 / rcx 40,664 / rdx 383 / rsi 211 / rdi 86 /
r10 27 / r8 24 / r9 16 / rbx 8 / r11 5 / r14 3 / r12 3 / r15 1 / r13 1。

### 2.2 エンコード（固定長で書き換え可能）

```
9 byte:  64 48|4C 8B <modrm> 25 28 00 00 00      (mov rax/rcx/..., qword ptr fs:[0x28])
7 byte:  48|4C 8B <modrm'> 05 <disp32>          (mov rax/rcx/..., qword ptr [rip+disp32])
        + 2 byte nop
```
- `modrm` の **reg フィールド（宛先レジスタ）はそのまま**、`rm` を 100 (SIB) → 101 (RIP+disp32) に。
- したがって **同じ長さを保ったまま全 519,118 箇所を RIP 相対へ置換できる**（コードシフト不要）。
- `%fs` Accessed の他 displacement は **0x0 の 8 store だけ**（= `set_thread_area`）。
  ⇒ **`%fs` は canary 以外には使われていない**。

### 2.3 disp32 ±2 GB の制約は満たせる

- `libminecraftpe.so` の text は約 396 MB ⇒ **その中点に 1 枚 thunk page を置けば
  全 519,118 箇所の disp32 が ±2 GB に収まる**（1 枚で足りる）。
- `libmaesdk.so` の base は `libminecraftpe.so` から **約 6.66 GB 離れている** ⇒
  **thunk page を共有できない**。モジュール毎に 1 枚必要（合計 2 枚で足りる）。
- **store が 0 箇所なので**、「1 プロセス共通変数」方向でも per-thread 方向でも
  **意味論的に等価**（per-thread canary 書き込みが存在しないため）。
- ⇒ **実装は「thunk page 1 変数 + 各所 RIP 相対 load」に単純化できる。**
  ただし §3 の spinner 証拠により、**これが 39% を直すかは未確定**（§6 の次の一手）。

---

## 3. ★★「bar だけ止まる」証明（39% の性質を確定）

### 3.1 方法

`acc-nimbus-acc44-nettrace` の 4 枚（shot-02/03/04）と、`emulator-dev/nimbus-workspace/
spinner_diff.py` で 720x480 のクライアント領域を 4 領域に分けて差分。

### 3.2 結果（連続 2 ペアとも同じ）

| 領域 | shot-02→03 | shot-03→04 |
|------|------------|------------|
| spinner (300,250)-(400,300) | **177 / 5000 px 変化** | **149 / 5000 px 変化** |
| bar (150,305)-(570,330) | **0 / 10500 px** | **0 / 10500 px** |
| text "39%" (320,330)-(400,365) | **0 / 2800 px** | **0 / 2800 px** |
| logo (100,100)-(620,200) | 0 / 52000 px | 0 / 52000 px |

### 3.3 意味（判定の訂正）

- **描画・UI は生きている**（spinner が回る）。⇒ 「TLS storm が UI/描画を止めた」は **誤り**。
  同時に「storm は主犯ではない」も **証明にはなっていない**（progress 値を進める
  game-logic スレッドが飢餓している可能性は残る）⇒ 判定を **「未確定」** に降格。
- **止まっているのは進捗値そのもの**。bar と "39%" テキストが同時に完全一致で止まるのは、
  同じ 1 個の進捗値を 2 箇所に描画しているだけ。
- 描画カウンタも同時に進む（acc44: draws=168,000 / presents=8,800 / 150 s ≒ 55 fps）。
- ⇒ **39% は「UI が固まった」ではなく「待つもの（network / resource / thread）が来ない」型。**

---

## 4. net trace の「矛盾」を解消（自分の誤認）

- 自分の build (`build-stage5-nimbus`) は **net trace 導入前**（ARGENT 殿 `8881cd7`）のままで、
  `MCPELAUNCHER_NET_TRACE=1` を付けても **0 行**だった。**矛盾は自分の build が古かっただけ**。
- ARGUS 殿の `acc-argus-nettrace3` は `[net-trace] first call: select` / `first call: socket` を
  出している ⇒ **guest は socket()/select() を実際に呼んでいる**（guest の import 集合と整合）。
- 6e 殿の報告（connect/send/recv = 0）と合わせて読むと、
  **guest は socket を作るが connect しない**＝**接続-establish 前に止まる**、という形。

---

## 5. HTTP 経路の整理（39% の候補として）

- **guest 側に本物の HTTP client がある**: `libHttpClient.Android.so` が
  `HCHttpCallPerformAsync` / `HCAddCallRoutedHandler` / `HCGetLibVersion` など
  多数の export を持つ（run log でロード確認済: `libHttpClient.Android.so`）。
  ただし **curl/socket の UND は 0**（自前実装か静的リンク）。
- **port 側にも curl ベースの HTTP client** がある（`jni/lib_http_client.cpp`:
  `curl_easy_perform` を `std::thread` で実行、`lib_http_client_websocket.cpp` は `curl_ws_*`）。
- `MainActivity.nativeinitializeLibHttpClient` / `nativeInitializeLibHttpClient` の
  「Missing native symbol」は **APK の 6 dex すべてに文字列が存在しない**ため
  **空振り**（無害）。ただし port には JNI 登録の穴として残っている。
- `XalInitialize` は port が stub（`Xbox Live is unavailable on this port`）。
  ⇒ **39% は「サーバ接続/認証を待つ」段階である可能性**があり、**network 待ち型の停止**という
  §3.3 の分類と整合する。

---

## 6. CPU 100% の 2 thread（参考）

- `ntdll+0x1664c4` = **NtDeviceIoControlFile+0x14**（PE export table で確定、stub 推定は不要）。
  周辺: `+0x166464` NtWaitForSingleObject / `+0x166844` NtQueryVirtualMemory /
  `+0x166884` NtQueryInformationThread / `+0x166a64` NtDelayExecution。
- stack には **mswsock.dll**（AFD 経路）→ WS2_32 `WSARecv` / `send` / `WSAAsyncSelect` 領域。
- **この machine は 24 core** ⇒ 2 core 占有では他スレッドを飢餓させられない。
  実際 **storm 中も guest は 55 fps で描画を続けている**。
- ⇒ ARGUS 殿の「2 core ⇒ guest が進めない」という推論は machine 依存で、この環境では成立しない。

---

## 6b. ★★ 全 70 thread の stack census（t≈120 s）— 「guest は回っていない。待っている」

`dump-all-stacks.ps1`（自作、module 解決つき）で acc48 の t≈120 s において
**70 thread 全部**の RIP と 64 word の stack を採取。**結果を全部見た**:

| 状態 | thread 数 | RIP |
|------|----------|-----|
| **NtWaitForMultipleObjects**（kernel 待ち） | **約 22** | `ntdll+0x166f34` |
| **NtWaitForSingleObject** | 2 | `ntdll+0x166464` |
| **NtDelayExecution** | 1 | `ntdll+0x166a64` |
| **NtWaitForAlertByThreadId** | 1 | `ntdll+0x16a054` |
| **NtDeviceIoControlFile**（Winsock/AFD、CPU 100%×2） | 2 | `ntdll+0x1664c4` |
| GL 描画中（NVIDIA driver 内で wait） | 1 | `ntdll+0x166464` |

### 6b.1 ★ guest code で回っている thread は 1 つも無い

- 70 thread 全部が **kernel 内で wait 中**。**guest code を実行している thread はない**
  （guest の RIP は 1 つも出ない）。
- 描画 thread だけ例外で、stack は
  `opengl32.dll+0xe7860`（glDrawElements）→ `gdi32full` → `nvoglv64.dll`（NVIDIA ドライバ）
  → `mcpelauncher-client.exe+0x40d6b2`（port の fake EGL）→ `0x1be47ee35e8`
  （**guest の mmap 領域**。`libminecraftpe.so` の image 終端 0x1be4545AE00 と
  `libmaesdk.so` の base 0x1be45900000 の間の gap なので、**JIT/heap 領域**）。
  つまり **描画は port ではなく guest 側の JIT 領域から発行されている**。
- ⇒ **「guest が spin して止まっている」姿は観測されない**。guest は待っている。

### 6b.2 ★ 100% CPU の 2 thread は host 側 Winsock（guest ではない）

- stack は `mswsock.dll+0xd383` → `[24] mswsock.dll+0x97a2` のみで、
  **先頭 48 word に guest の return address が出ない**。guest が host の socket を
  呼んでいるなら guest の frame が乗るので、**これは host 側の thread**。
  候補は port 自身の curl 実装（`jni/lib_http_client.cpp` の `curl_easy_perform`、
  `lib_http_client_websocket.cpp` の `curl_ws_recv`/`curl_ws_send` + `poll_socket(sock,100)`）。
- ARGUS 殿の net trace は `socket`/`select` を出すが **connect/send/recv = 0**（6e 殿の報告）と
  合わせると、**guest は socket を作るが connect に到達していない**、
  **port 側は curl で独自の socket を使い、接続が成立しない状態**.

### 6b.3 ★ ネットワーク自体は到達可能（環境説では説明できない）

- host から `curl https://api.mojang.com` は **DNS 42 ms / connect 61 ms で成功**（HTTP 404 は
  root path の想定内）。**この machine に internet はないわけではない。**
- （`www.minecraft.net` は 12 s で timeout する。⇒ **host ごと応答しない endpoint はある**。
  port の curl が既定で応答しない host を叩いているなら、**接続が永遠に終わらない**。）
- ⇒ **「39% は server 接続待ちで、port の HTTP/net 経路が応答しない」**という仮説が
  現時点で最も説明力がある。**port lane の net 実装（host 側 curl の timeout/再試行）が本命候補。**

---

## 7. やったこと

- `crash_trace.cpp` に**時刻・レート・fault RIP ヒストグラム・10,000 ごとの milestone**を追加
  （自分のファイル）。再ビルドして 150 s の run で検証（§1.1）。
- **`%fs` アクセス census**（byte 走査 + capstone による ground truth）を新規作成:
  `fs_access_census.py` / `fs_access_capstone.py`。llvm-objdump と一致（§2）。
- **`ntdll` の export table を RVA→名前 に写す tool** を新規作成: `pe_exports.py`
  （`identify_syscall.py` は Windows build によって番号が読めず不採用）。
- **screen を領域差分する tool** を新規作成: `spinner_diff.py`（§3）。
- **全スレッドの stack census tool** を新規作成: `dump-all-stacks.ps1` / `wait-and-dump.ps1`
  （module 解決つき）。⇒ §8。
- **net trace の矛盾を解消**（自分の build が net trace 導入前だったのが原因）（§4）。
- **GitHub #14 の過少計上（~10,000 回）を訂正**、storm の実レートと census を追記。
- **BOARD.md の自行を更新**、peer 3 名（VOLTA2 / ARGUS / ARGENT）へ回答。

## 8. 次にやること

1. **★ 最優先（更新）: 39% の近因は「待っている対象」の特定に絞られた。**
   §6b で **guest code を回っている thread は 1 つも無い**ことが分かったので、
   残るのは 2 つの枝:
   - **(A) 接続待ち**: guest が socket を作ったが connect に到達していない
     （net trace: connect/send/recv = 0）。**port lane の socket/connect 実装が本命**。
     port 自身の curl 側は 100% CPU で回っている（connect の再試行/timeout が無い疑い）。
   - **(B) データ待ち**: connect はできたが応答が来ない
     （`www.minecraft.net` は host 自体 12 s timeout ⇒ **応答しない endpoint がある**）。
     **port の curl に timeout/再試行の上限が無い**と、ここが永久に待つ。
   ⇒ **どちらの枝も「port の HTTP/net 経路」**に落ちる。**§6b.2/§6b.3 を port lane に渡す。**
2. **guest が何を待っているかの直接証拠**: kernel wait の対象（event/semaphore/mutex）を
   特定する。`NtWaitForMultipleObjects` の wait list は NtQueryInformationThread で
   取れる（port lane の権限が要る）ので、**port lane と合作的がよい**。
3. **VOLTA2 殿の命令パッチ (a) に §2 の census を渡す**（thunk page 2 枚で足りる）。
   ※ パッチ进去後も **bar は動かない可能性**（§3/§6b）。判定は pixel で。
4. **A/B の指標を `fsFaults` → `rate=…/s` + milestone 時刻に差し替えた再判定**を提案。
5. **verdict 側の `fsFaults` 表記**に「milestone である」注記を入れる提案（tools lane）。

## 9. 詰まっている点

- **guest の progress 値 39 が何を指すか**が guest ログから取れない（port が guest の
  logcat 相当を出さない）。§3 の spinner 生存は証明できたが、
  **「39%」の前の工程名**が分からないため、待っている対象を名指しできない。
- **storm と 39% の因果は未確定**（§3.3 で自分の主張を降格した）。ただし §6b の
  「guest code を回っている thread が 1 つも無い」观测は、**storm が guest の
  計算を奪っている**という説には不利に働く（storm は syscall 間の短い区間だけ
   RIP を遅らせるので、統計的には動くはず）。**A/B でのみ決着する。**
- **kernel wait の対象が分からない**（§8-2 の port lane 権限が必要）。
- **guest の JIT 領域のコードが 39% の加算 logic なのか**は未特定
  （描画は JIT 領域から出ている: `0x1be47ee35e8`）。
- **`libHttpClient.Android.so` の内部が分からない**（export 名は HC* 群だが
  通信の実装が自前か静的リンクか未判定。UND に socket が無いので
  **port の `net.cpp` shim を経由しない可能性が高い**）。
- **`fs_access_census.py` 末尾に `TypeError` が 1 つ残っている**（`%f` のリテラルが
  `%d` 引数を食う。出力本体は先に正しいので実害なし。commit 前に直す）。
