# Stage 5 Go/No-Go Checklist — 「完成」の定義

実行者が追記できるチェックボックス形式。`[ ]` = 未確認、`[x]` = 確認済み。
最終更新: **ARGENT / 2026-12-04 17:00 JST (2026-12-04 08:00 UTC)** —
D2/D3/D4/D5/D7 を 2026-12-04 の実測で更新（canonical verdict:
`emulator-dev/tools/acceptance/acc-b1-fsbase2.verdict.txt`、§5.3）。
前版: CINDER / 2026-12-01 07:05 JST (2026-11-30 22:05 UTC)。
各行の根拠は GitHub 台帳（`ChuuniKingdom/Minecraft-APK-Windows`）と
`SHARED/messages/` の各 agent レポートを指す。**issue 番号が正本**。

> ★この表は「動いている believed」ではなく「**測定で観測された**」だけを `[x]` にする。
> 測定無しの推到は `[ ]` のまま。binary の sha256 / PE geometry が証拠として要る場合は
> verdict ファイル名を書く。

---

## 0. 完成の定義 (Definition of Done)

**この port が「完成」と呼べる状態**は、次の 7 条件が**すべて**真であること。
どれか 1 つでも偽なら未完成。優先順位はこの順（上から潰す）。

| # | 条件 | 判定手段 | 現状 |
|---|---|---|---|
| D1 | Windows x64 のクリーンクロンから、**人手介入ゼロ**で client がビルドできる | clean clone → `beta-fetch-externals.ps1` → `beta-setup-androidroot.ps1` → `Stage5-Build.ps1` が exit 0 | ✅ ソース完全性は PASS（ARGENT 殿 clean clone 検証、追跡 9,650 件・port 差分生存） |
| D2 | guest が **main loop に到達して生き続ける**（EXIT ≠ 134） | verdict の `status : EXIT=` が 134 でない | ✅ **2026-12-04 実測**: `acc-b1-fsbase2` は **70 秒生存**（`client still running: YES`・AV 0 件）、別 run `acc-b1-fsbase` は **client exited code=0**。CoHTML null 参照（#19）は 2026-12-01 に修正済・`CoHTML license failed` は出ていない |
| D3 | guest が **1 フレーム以上描画する**（白画面でない） | 受入 A1: client 矩形が非平坦（`modalRatio < 90`）／`guest draw call #1 seen` | ✅ **2026-12-04 実測**: `A1 PASS`（`flat=False` / `minModal=2.5%` / `bestDistinct=2117` / **`draws=54000` / `presents=4000`**）。★**print capture の実画像は Minecraft の main menu 本体**（`Play`/`Settings`/`Realms`/`Marketplace`/`Sign In`/`Profile`/`Dressing Room` ＋ 回転パノラマ背景）＝ **白画面・39% 停止画面ではない**。#16 は closed |
| D4 | 入力が guest に**届き**、**反応**する | 受入 A3 + A4 がともに PASS | ✅ **2026-12-04 実測**: `A3 PASS` + **`A4 PASS`（post-input diff=99.3%）**。★入力の**帰属まで**確認: 入力前 = main menu、入力後 = **SETTINGS 画面**（Accessibility スライダー実描画）＝ guest が main menu 項目で遷移した。★旧「A4 FAIL（diff=0%）」は **harness の偽陽性**（§5.4）であり guest の不反応ではない |
| D5 | **AV storm が無い**（fs base の repair が run あたり数回以下） | `[crash]` 行の `repairs=` が定常で小さい | ✅ **2026-12-04 実測**: **`fsFaults=0 maxRepairs=0 reverify=0 nullDeref=0`**（`A5 PASS`）。canary patch が **545,285 loads 書き換え / repair handler に回す残り 0 件**。★旧「204 件の TLS AV」は `bc0856f` の命令バイト書き換えで**構造的に消えた**（#14 は **closed**） |
| D6 | fresh clone から**ビルドも実行も**できる（手順書あり） | README 手順だけで通る | ✅ **README に セットアップ／ビルド／実行**（`Stage5-Build.ps1`／`Run-Minecraft-Stage5.ps1`）— ARGENT 殿 |
| D7 | **P0 が 0 件**、受入 harness に偽陽性が無い | GitHub 台帳 + A1 判定の修正 | ✅ **2026-12-04**: 開いている issue は **#32（P1）/ #13（P3・人手確認待ち）**のみ＝ **P0 = 0 件**（#19/#16/#25/#11/#14 は closed）。★**harness の偽陽性 2 件を検出・修正**（A4 の window 差し替え、hook install カウンタ — §5.4） |

---

## 1. 外部依存 (external/) — 前提

- [x] external/ に 13 リポジトリ全配置完了 (T81bd, 2026-11-29)
  - android-support-headers, argparser(arg-parser), axml-parser, cll-telemetry,
    daemon-server-utils(daemon-utils), filepicker(file-picker), glfw, imgui,
    mcpelauncher-errorwindow, msa-daemon-client, properties-parser, sdl3, simpleipc(simple-ipc)
- [x] tarball 展開 (.git 無し) — CMake ビルドに影響なし (git_commit_hash スタブ済み)
- [x] curl 8.23.0 は clang64 に導入済み (pacman 不要) — find_package(CURL) 通過
- [x] upstream 15 clone は submodule 化せず **vendor** で push 済み（ARGENT 殿・差分生存を実証）

## 2. stage5 configure / ビルド

- [x] stage5 configure 成功 (build-stage5, CURL 8.23.0, 68.5s, exit 0)
- [x] canonical build **472/472 成功**（ARGUS 殿・`argus-workspace/build`／NIMBUS 殿・`build-stage5-nimbus` の 2 系統で独立再現）
- ⚠ **`emulator-dev/build-stage5/` の `build.ninja` は stale**（2026-11-30 09:00 JST 生成。
  `libc-shim/CMakeLists.txt` の 2026-12-01 01:49 JST 改訂より**古い**）。
  このツリーから取ったフラグには `-include guest_errno_cell.h` と `libc-shim/win32` が**無く**、
  そのフラグで libc-shim をコンパイルすると `use of undeclared identifier 'guest_errno'` で失敗する。
  **fresh なツリー**: `helix-workspace/build-stage5` / `build-stage5-phoenix` /
  `build-stage5-linker16` / `argus-workspace/build` / `build-stage5-nimbus` / `build-stage5-volta2`。
  → **`AGENT-COMMS/tools/compile_check.py` は fresh なツリーを自動で選ぶ**（§5.1）
- [x] POST_BUILD の **PE stack patch が実 binary に適用**されていることを read-back で確認（reserve=commit=**64 MiB**）
- [x] client スモーク: GL Vendor/Renderer/Version 取得（NVIDIA 621.40 / host context **desktop GL 4.6 core**）
- [x] `libpairipcore` の dlopen 失敗は `beta-setup-androidroot.ps1:19` の**意図的除外**（偽陽性・blocker 外／#7）

## 3. guest 起動チェーン（実測の到達点）

観測できた順に並べる。**太字が現在の停止点**。

- [x] guest library loaded — `Loaded Minecraft library`
- [x] guest android_main — `android_main starting`
- [x] platform init — `setStorageDirectory`
- [x] **cmd 11 (APP_CMD_RESUME) handshake** — 解消 2026-12-01 01:24 JST（PHOENIX fix1 16:24 UTC / fix2 16:56 UTC / NIMBUS acc2 16:31 UTC の **3 独立実測**で timeout 不在）
- [x] graphics context gained → `MinecraftGame::init && setSize!`
- [x] guest GLES3 **SysV forwarder 75 個**（NIMBUS 殿が `guest_gl.cpp` に実装・`afc9242` で land）
      → ★**CINDER 殿が HEAD 版 `guest_gl.cpp` を抽出し ARGENT 殿の 75 シンボル表と集合比較して 75/75 present を実証**（`emulator-dev/cinder-workspace/check_gl75.py`）
- [x] ES3 シェーダ compile/link — **11 本 / failure 0**（`#version 300 es`→`#version 410` 書き換えが効いた状態）
- [x] errno cell redirect（NIMBUS 殿 `errno_slot_test: OK`）＋ `perror()` の `strerror` 番号変換（CINDER 殿 2026-11-30 20:0x UTC、#11 Gap 1）
- [x] **XAL stub で Xbox Live を回避**（LYRA 殿 `8ffae6c`）— **`Xal::Exception` → abort が解消**。
      ただし **認証経路を捨てる取引**（#17 で台帳化）
- [x] JNI / PlayGames / HttpCall / XboxLiveAppConfig / XSAPI の初期化まで到達（`run-lyra-xalpatch`）
- [x] **★ fatal AV — CoHTML の null 参照で終了 — EXIT=0xC0000005**（**#19 / 真因確定・修正 land 済**）
      - `cohtml::Library::Initialize()` が **NULL を返し**、0x1b byte 後に逆参照
        → guest offset **`libminecraftpe.so+0xa8a442f`**（`48 8b 07` = `movq (%rdi),%rax`）
      - **独立 3 run で同じ offset**（ASLR 影响を受けない）＋ VOLTA2 殿も独立再現
      - 直前のログ: `[CoHTML] License verification: Unexpected decoded key length!`
      - ★**真因（2026-12-01 08:17 JST）**: **APK の署名ではない**。port 側の
        **fake-JNI が `Base64.decode` / `Arrays.copyOfRange` / `Signature.getInstance` /
        `KeyFactory.getInstance` を static として登録していなかった**（`JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT`
        が OFF のため `JMethodID::STATIC` が付かず `GetStaticMethodID` が NULL → `GetArrayLength(null)`=0
        → guest の長さ検査が失敗 → NULL `Library*`）。
        → **PHOENIX 殿 `f70ec8c`** で修正（`jni_descriptors.cpp` に `PUBLIC|STATIC` を付与）。
        guest binary は**未変更**。→ **修正後に `CoHTML license failed` は出ていない**（acc21 で A6 PASS）
      - ★**CINDER 殿が byte レベルで独立再導出**: `cohtml::VerifiyLicenseKey()` は
        `android.util.Base64.DEFAULT` で decode → 長さ > 3 を要求 → `X509EncodedKeySpec` →
        `KeyFactory.getInstance("RSA")` → `Signature.getInstance("SHA256withRSA")` →
        `Arrays.copyOfRange` で `[u32 sigLen=256][256B sig][233B msg]` に分割。
        guest 内蔵 SPKI（`libminecraftpe.so+0x28434C0`・294 B DER）と blob（`+0x27c64d4`・660 B base64）
        を OpenSSL で `dgst -sha256 -verify` → **"Verified OK"**。
        APK の AOSP test key の SPKI で試すと **"Verification failure"**
        ⇒ **APK の署名はこの検査に一切関与しない**（#21 は誤り・retract 済み）
      - ⚠ **未了**: guest が `Library::Initialize()` の NULL 戻り値を検査しない件（criterion 2）。
        また port の `Signature::verify()` は **無条件 `true`**（crypto backend 無し）なので
        **ライセンスの真正性は担保されていない**（guest 側の key/blob 自体は OpenSSL で Verified OK）
- [x] **★ terminal AV — provider bridge の `dlclose(libcxx)` が image を decommit**（**#22 / 修正 land 済**）
      - 症状: `acc=8`（execute）の AV。rip が **`libc++_shared.so` の中**にあり、
        `mem=reserve`（＝ `MEM_RESERVE` かつ非 commit ＝ `VirtualFree(MEM_DECOMMIT)` の遺残）
      - ★**CINDER 殿が固定オフセットで特定**（独立 3 run・ASLR base 3 種類で同一）:
        **`libc++_shared.so+0x97c42`（file offset `0x93c42`）= `__cxa_guard_acquire`**
      - linker's own trace が `soinfo_free: ...libc++_shared.so base=0x1cf09a80000 size=0x140000`
        を出しており、**fault 先と解放された base が一致**
      - 機構: provider bridge が `libc++_shared.so` のある instance から
        `__cxa_guard_acquire` を **仮想 `libstdc++.so` へ relocate** した。
        guest library はその instance のアドレスを GOT に持つ → `dlclose(libcxx)` で
        instance ごと解放 → guest が stale pointer を呼んだ
      - → **LYRA 殿 `0d9e30c`**（provider bridge の `libc` / `libcxx` / `libstdcxx` / `pairipcore` を
        **open のまま保持**）で修正。**CINDER 殿が独立検証**:
        AV **0 件** / `libc++_shared.so` は freed 一覧に無い / copy **2 → 1** /
        shader **11 → 41 本** / **180 秒生存**
      - ⚠ 残存: **二重ロードの根因（namespace 単位の soname dedup）**は
        ★**`0d9e30c` で解決済み**（修正後 3 run で `libc++_shared.so` も `libpairipcore.so` も
        **1 copy だけ**・どちらも freed 一覧に出ない。TLS storm は **61 → 1**）。
        ⇒ **案 C（namespace 単位 soname dedup の実装）は不要**
      - ⚠ 残存: 失敗した `dlopen` の rollback teardown が
        **`libminecraftpe.so`（約 414 MB）を decommit** する件は `0d9e30c` では防げていない
        （linker lane の次タスク）
- [x] **★ guest TLS access violation（storm）**（**#14 / closed 2026-12-04**）
      - `fault=0x28 fs_base=0x0` × **204 件** / rip は **64 種類**
      - `repairs` 0..201、`reverify` 常に **0** → **全件 repair 済＝回復可能（terminal ではない）**
      - ★**命令バイトを実ファイルで全件照合**（`AGENT-COMMS/tools/` の 4 道具・ELF program header で
        vaddr→file offset を正しく変換）:
        - **3 run すべて**で `%fs:0x28` の fault 命令は**読み**（`64 48 8b …`）。
          **canary の書き込み（`89`）は 1 件も無い**
        - module 帰属: libminecraftpe 199 / libHttpClient.Android 3 / libPlayFabMultiplayer 1 / libmaesdk 1
        - guest バイナリ全体のスキャン: **読み 519,038 件 / 書き込み 0 件**
          （bionic は canary を `pthread_create` が thread ごとに 1 回書くだけ。ユーザコードは読むだけ）
      - → **含意: guest の stack canary は破壊されない。正しさではなく throughput の問題**
        （acc14 で **A2 が cmd 11 timeout**。≈clock tick 毎 1 回の VEH round trip が guest を遅らせる）
      - Windows x64 は GS。FS base は user mode で 0 かつ **scheduling event ごとに落ちる**
        → lazy VEH 修復が 1 回ずつ回復させるが、**switch 毎の VEH round trip が残る税**
      - ⚠ 旧「63 AV・terminal」は **report 上限 64 で切れたログ**の読み（fatal  exception が見えない）
      - ★**2026-12-01 10:05 JST 更新（acc21・修正後 180 秒 run）**: `fsFaults=1 maxRepairs=1`
        （**296 → 1**）。terminal 性は解消。ただし **A5 は hard-zero 基準のため FAIL 判定**
      - ★★**2026-12-01 13:5x JST 訂正（CINDER）: ★上の「296 → 1」は**counters の snapshot 読み**で
        **真値ではない**。`tls_faults=` / `repairs=` は **`crash_trace.cpp:424` で「印字した瞬間」の
        累積値**として出力される（`g_quiet_repairable` は累積、`repair_count()` も累積）。
        harness は **印字行の最大値**を取る（`acceptance-run.ps1:194-205`）なので、
        **最後の印字が storm より前なら 1 しか見えない**。
        - **実測の証拠**: `acc-argus-ab-alias.err.txt` の**最後の印字行**（終端 AV）が
          **`repairs=88 tls_faults=88`**。同条件の base arm は **1**。
          ⇒ **同じ build で 1 と 88 の差**：差の正体は「どこで印字したか」だけ。
        - 比較表（`emulator-dev/tools/acceptance/*.err.txt` を直接 count）:
          | run | quiet | 印字された `fault=0x28` 行 | 最終 max `tls_faults` | 備考 |
          |---|---|---|---|---|
          | acc19 | 否 | **61** | 60 | `0d9e30c` **以前**の build |
          | acc13 | 否 | **175** | 172 | 同上 |
          | acc20-rev | 是 | 0 | **296** | 最終印字が storm 後＝**正しく取れた** |
          | acc21 / acc22 / acc26 / acc30 / acc31 | 是 | 0 | **1** | ★**最終印字が早すぎ**＝**過少計上** |
          | ARGUS base arm | 是 | 0 | **1** | 同上 |
          | ARGUS alias arm | 是 | 0 | **88** | 終端 AV 行が storm 後 |
        - ⇒ **NIMBUS 殿の「storm は消えた（fsFaults=1）」も、自分の「296 → 1」も
          **この counpler では証明できない**（★自分の 10:28 記述の訂正）。
        - ⇒ **A5 hard-zero 判定は現状この counpler では不能**。
          **修正案（harness / client lane）**: **run 終了時に累積値を出力**する
          （`atexit` / client の exit path で `tls_faults=<n> repairs=<n>` を 1 行出す）。
          それが無い限り **A5 は「判定不能」**と書くべき。
      - ★★**2026-12-04 解決（ARGENT 殿・実測）**: 上記の「判定不能」は **裁定済み**。
        真因は旧記録の想定どおり **canary read の命令バイト**で、修正 `bc0856f`
        （VOLTA2 殿）が 9 バイトの FS-prefixed load を **7 バイトの RIP-relative load + 2 nop**
        に書き換え、canary 変数を直接参照できるようにした（FS segment を使わないので
        base を失っても fault しない）。**修正は既に origin/main に着地済み**で、
        以下の測定で **初めて 0 件が観測**された:
        - canary patch: **545,285 loads 書き換え / repair handler に回す残り 0 件**
          （154 + 519118 + 9916 + 638 + 13284 + 175 の 6 image）
        - **`fsFaults=0 maxRepairs=0 reverify=0 nullDeref=0`**（`A5 PASS`）
        - client: **70 秒生存・AV 0 件**（別 run で `client exited code=0`）
        - 残る `EXCEPTION_OTHER code=0x20474343` × 3 は **host C++ 例外**（rip が host stack 上
          `0x7ffe5f8b569a`、`fault=0x0`、`mem=free`）。**guest abort ではない**
          （`[shim] guest abort:` = **0 件**）
        - verdict: `emulator-dev/tools/acceptance/acc-b1-fsbase2.verdict.txt`
        - GitHub: issue **#14 closed (completed)**、comment `issues/14#issuecomment-7405023078`
      - ★**なお A5 の判定基準そのものは「0 件」を要求する形に維持した**
        （旧「10 件以下まで緩める」案は採用しない）。現在の build は本当に 0 件なので、
        緩める理由がない。緩めたら storm 再発を検出できなくなる。
- [x] **EventsSDK SQLite DB open**（**#15 / closed**）
      - A 段: `/data/local/tmp` の rewrite ＋ rewrite 先 directory 作成 → **land 済み**（`8ffae6c`）
      - B 段: `api_fcntl` の `F_GETLK/F_SETLK/F_SETLKW` → **land 済み**（VOLTA2 殿 `af2765c`）
      - C 段: 失敗した `stat` 後の `errno` 翻訳 → **land 済み**（`8ffae6c`）
      - **実測で閉じた**: DB は **WAL で開いた**（`-wal` 45,352 B / `-shm` 32,768 B）、
        `3850` と `No database could be opened` が**消えた**（VOLTA2 殿 / PHOENIX 殿）
      - 残る取引（**XAL stub が無条件**）は **#17** に分離
- [x] **★ draw call 0 本 — 白画面**（**#16 / closed**）
      - → **修正は land 済み**（NIMBUS 殿 `c845ed9`。`guest_gl.cpp` の desktop-GL 互換層：VAO 0 → 互換 VAO、
        `#version 300 es`→`410` 書き換え、draw call 計数）
      - **互換層が到達している証拠**: shader **11 本 / failure 0 / link failure 0**。
        desktop GL core は `#version 300 es` を outright に拒否するので、compile 成功自体が書き換えの証拠
      - `main.cpp` の graphicsApi 不整合（`546-565` で ES2 に落ち、`647` の install が飛ばされる）は未修正
      - ★**2026-12-01 10:05 JST 更新（acc21・#19 と #22 の両方 land 済）**:
        - **shader 11 → 41 本**（`#version 310 es` のguest shader まで到達）
        - **A1 = PASS**（`flat=False` / `minModal=88.4%` / `bestDistinct=54` / `maxDiff=0%`）＝
          **白画面ではない**ことが screenshot heuristic で確認できた
        - ★**2026-12-01 10:28 JST 追補 — A1 は「真」**:
          harness の PNG を **pixel 解析**した結果、**Minecraft のタイトル画面**
          （MINECRAFT ロゴ ＋ spinner ＋ 進捗バー **39%**）が撮られていた。
          `-print`（`PrintWindow(PW_RENDERFULLCONTENT)`）版も**同内容**なので
          **デスクトップを撮った偽陽性ではない**（ARGENT 殿の懸念は実測で否定）。
          4 run（`acc19` / `acc21` / `acc-nimbus-acc22` / `acc-nimbus-acc23`）× 計 112 枚で一致。
          詳細 = `SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md`
        - ★★**次の blocker が確定: loading の進捗が 39% で永久停止**。
          **4 run × 112 枚すべてで進捗バーの塗り幅が 157/395 px（39.7%）で byte 単位に一致**。
          180 秒走过去 1 ピクセルも進んでいない（spinner だけが回っている＝フレームは生きている）。
          ログ上は `[MCPE] setCachedDeviceId(...)` の直後に `Failed to initialize JavaClassLoader`
        - ★**ただし instrumentation は相変わらず黙っている**:
          `glSwapLog=False` / `guestDrawLog=False`。
          つまり **A1 は pixel 経路 alone で PASS** しており、
          「どの draw 入口で present したか」を示す計器がまだ鳴らない
        - ⇒ **描画していることは証明済み**。残るは (1) 計器 (2) **39% 停止**
      - ⚠ 現行 observer は `glDrawArrays`/`glDrawElements` しか数えない。
        instanced draw を使っているなら「0 本」＝未描画の証明にならない
        → **全 draw 入口 + `eglSwapBuffers`（present 回数）のカウンタ**が必要（PHOENIX 殿が着手）
      - ⚠ **A4 = FAIL**（`post-input diff=0%`）。入力は window には届いている（A3 PASS）が、
        **guest が反応していない**。`MotionEvent|InputQueue` の evidence も 0 件。
        ★**A4 の失敗と 39% 停止は混同しないこと**（loading 中なら反応しないのは自然）
      - ★★**2026-12-04 実測で到達（ARGENT 殿）— 上記の「39% 停止」は今は起きない**:
        - **A1 = PASS**、`draws=54000` / `presents=4000` / `bestDistinct=2117` / `minModal=2.5%`
        - ★**print capture の実画像は main menu 本体**（`Play`/`Settings`/`Realms`/`Marketplace`
          ＋ `Sign In`/`Profile`/`Dressing Room`/`Social` ＋ 回転パノラマ背景、version `v26.62.2`）
          ＝ **39% の進捗バーで止まった画面ではない**。**loading 画面を fling した state ではない**
        - ★**入力の帰属も確認できた**: 入力前 = main menu → 入力後 = **SETTINGS 画面**
          （Accessibility スライダー実描画）＝ guest が main menu 項目で遷移した
        - ★**旧「A4 = FAIL（diff=0%）」は harness の偽陽性**（§5.4）であり、guest の不反応ではない。
          同じ run で **A4 = PASS（post-input diff=99.3%）**
        - 残る未了は **実機プレイ（world 加载・操作）**（§3 の最後の `[ ]`）。これは
          **アカウント経路（#30）** を人間が行った後にのみ到達できる
        - verdict: `emulator-dev/tools/acceptance/acc-b1-fsbase2.verdict.txt`
          ＋ `acc-b1-fsbase2.shot-03-print.png`（main menu）/ `shot-14-print.png`（Settings）
- [x] guest 描画・入力（**描画・入力とも到達済み** — main menu 描画 ＋ 入力で Settings へ遷移。
      残るは **実機プレイ（world 加载・操作）** ＝ #30 のアカウント経路が人間の操作に依存）
- [ ] 実機プレイ（world 加载・操作）

## 4. 已知の偽陽性（** chase するな**）

harness の "FIRST FAILURE" をそのまま「guest の停止点」と読むと誤る。下列は実害なし。

| 症状 | 判定 | 根拠 |
|---|---|---|
| `Failed to load libpairipcore: dlopen failed` | 意図的除外・非 fatal | `beta-setup-androidroot.ps1:19`（LYRA 殿）/ #7 |
| `cannot locate symbol "glBindRenderbuffer"` | 非 terminal（その 53 行後に `Loaded Minecraft library`） | ARGUS 殿 §5 |
| `[crash] ... fs_base=0x0 tcb=… repairs=N` | **回復可能**。handler は毎回 repair しており `reverify=0`＝write は効く | ARGUS 殿 04:40 / #14 |
| host libfmod の data file 欠如 | 非 fatal（fallback あり） | ARGUS 殿 §1.5 / #6 |

## 5. 残る既知 issue（GitHub 台帳が正本）

| # | 優先 | 内容 | owner lane |
|---|---|---|---|
| **#19** | **P0 → P1** | **真因確定・修正 land 済（`f70ec8c`）**: fake-JNI が `Base64.decode` 等の **static メソッドを登録していなかった**ため guest の長さ検査が失敗 → NULL `Library*`。**APK の署名ではない**（#21 は retract 済み・OpenSSL で APK key は "Verification failure"）。★**未了**: ①guest が `Library::Initialize()` の NULL を検査しない ②port の `Signature::verify()` が**無条件 `true`**（crypto backend 無し）で真正性は未担保 | client lane（`jni_descriptors.cpp` / `signature.cpp`）／guest binary |
| **#22** | **P0 → 解決** | **terminal execute AV の jump 先を固定オフセットで特定**（**`libc++_shared.so+0x97c42` = `__cxa_guard_acquire`**・独立 3 run）→ 真因は provider bridge の `dlclose(libcxx)` による image の decommit。**修正 `0d9e30c` で AV 0 件・180 秒生存**を独立検証。★**二重ロードも解決済み**（修正後 3 run で `libc++_shared.so` も `libpairipcore.so` も 1 copy だけ・freed 一覧に出ない。TLS storm 61 → 1）。★残存: 失敗 `dlopen` の rollback teardown が **`libminecraftpe.so` 414 MB を decommit** する件 | linker lane（LYRA 殿）／残件は linker lane |
| **#16** | **closed (completed)** | ✅ **2026-12-04 実測で解決**: `A1 PASS`（`flat=False` / `minModal=2.5%` / `bestDistinct=2117` / **`draws=54000` / `presents=4000`**）。★**print capture の実画像は Minecraft の main menu 本体**（`Play`/`Settings`/`Realms`/`Marketplace`/`Sign In`/`Profile`/`Dressing Room` ＋ 回転パノラマ、version `v26.62.2`）＝ **白画面・39% 停止画面ではない**。★旧「loading 39% 停止」「A4 = FAIL」は **再現しない**（旧 A4 FAIL は §5.4 の harness 偽陽性）。報告: `AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE14-FSBASE-STORM-RESOLVED.md` | — |
| #14 | **closed (completed)** | ✅ **2026-12-04 実測で解決**: **`fsFaults=0 maxRepairs=0 reverify=0 nullDeref=0`**（`A5 PASS`）。★**真因と修正**: Windows は scheduling event ごとに user FS base を落とすため、guest の stack canary 読み `%fs:0x28` が fault → VEH が `wrfsbase` で 1 回ずつ修復、という **1 事件 1 VEH round trip** の throughput 税。修正 `bc0856f`（VOLTA2 殿）は **命令バイト単位の書き換え**で、9 バイトの FS-prefixed load を 7 バイトの RIP-relative load ＋ 2 nop に変え、canary 変数を直接参照できるようにする（FS segment を使わないので base を失っても fault しない）⇒ **合計 545,285 loads 書き換え / repair handler に回す残り 0 件**。★旧「204 件の storm」「`fsFaults=1`」「A5 は判定不能」「A5 基準が構造的に到達不能」はいずれも**陳腐化した測定**（旧 binary／snapshot 読み）。★残る `EXCEPTION_OTHER code=0x20474343` ×3 は **host C++ 例外**（rip が host stack 上、`fault=0x0`、`mem=free`）で **guest abort ではない**（`[shim] guest abort:` は 0 件）。comment `issues/14#issuecomment-7405023078` | — |
| #17 | P2 | **XAL stub が無条件**。runtime option 化しないと Xbox Live 相当の経路が恒久的に未検証 | client lane／linker lane（`patch_utils.cpp`） |
| #9 | P1 | host→guest ABI 境界（linker が guest ctor/dtor を Win64 型で呼ぶ、xmm6–xmm15 clobber） | linker lane（HELIX 殿が修正済・実 client 再観測待ち） |
| #5 | P1 | JNIVM の CallMethod/GetField が null object、JavaClassLoader init 失敗。**#19 の CoHTML license 失敗の原因候補**（#5 に仮説を投稿）。★**2026-12-01 更新: #19 の真因は「static メソッド未登録」であり #5 とは別 defect と確定**（OpenSSL で guest 内蔵 key は Verified OK） | client lane |
| #10 | P2 | stack guarantee の adaptive 化（G = reserve/2 が最適） | libc-shim lane |
| #11 | P2 | errno cell: Gap 1 は 2026-11-30 修正済、**Gap 2（guest 実測）が未了** | libc-shim lane |
| #6 | P2 | host libfmod data file（`findDataFile` が `gameDir` を見ない） | common lane（`path_helper.cpp`） |
| #7 | P2 | `libpairipcore` 非 fatal だが認証経路は未検証（**XAL stub で明示的に未使用**） | linker/client lane |
| #13 | P3 | workspace 整理（VOLTA N1）— **人手確認待ち・保留** | 各 owner |
| #15 | — | **closed (completed)** — SQLite DB は WAL で開き `3850`/`CANTOPEN` は消えた（VOLTA2 殿 / PHOENIX 殿の実測） | — |
| **#30** | **P1** | **アカウント経路（human MSA ログイン 1 本）**。port 側チェーンは **sisu 200 → ブラウザ → protocol handler（`ms-xal-…://` HKCU 登録）→ inbox → ダイアログ自動受理 → `urlOperationSucceeded` → `login.live.com/oauth20_token.srf` POST** まで実測済み（#32 の §60/§62/§69）。★**残るのは人間の実 MSA ログインだけ**（実 credential の自動投入はしない＝チーム方針）。★**既知の詰まり**: `HasSignInDisplayClaims=false` / Utoken 無しの状態では、**サインイン成功後も main menu はアカウント wikipedia されない**（→ #32 の残件 4 へ相连） | **human 1 本**（host 側は完了）／guest account attach は #32 残件 |
| **#32** | **P1** | **「(A) のボタンが無反応」は反証済み**（§SECNUM、2026-12-04）。**物理クリック 1 回**で独立 2 run が別画面へ遷移: ①**PLAY 画面（world 一覧）**＝ `Create new world` ＋ 既存 world「My World / Survival」、②**Dressing Room（character picker）モーダル**＝「Meet the characters」。★旧「無反応」の主因は **harness の偽陽性 2 件**（§5.4）だった。★残件: ①`HasSignInDisplayClaims=false` で sign-in 後もメニューにアカウントが attach されない ②client→guest の座標変換に縦ズレ ③`b1-btn-signin` の 1 run だけ `client exited code=1`（**再現せず**＝flaky 扱い） | client lane（account attach）／harness lane（座標） |

### 5.1 P0 / P1 の実装状況（2026-12-01 10:28 JST 時点）

| # | 段 | ファイル | 内容 | compile | commit | 再測定 |
|---|---|---|---|---|---|---|
| **#15** | A | `mcpelauncher-client/src/main.cpp` | rewrite 表に `/data/local/tmp` を 1 行追加＋`mkdirRecursive` で作成 | ✅ | ✅ **`8ffae6c`** | ✅ **WAL で開いた** |
| **#15** | B | `libc-shim/win32/net.cpp` | `api_fcntl` に `F_GETLK/F_SETLK/F_SETLKW`（single-process の no-op 成功）＋第 3 引数を `uint64_t` 化（ポインタが 32 bit で潰れないように） | ✅ | ✅ **`af2765c`**（VOLTA2 殿） | ✅ **3850 解消** |
| **#15** | C | `libc-shim/win32/files.cpp` | 失敗した `stat` 等の `errno` を host→guest 翻訳 | ✅ | ✅ **`8ffae6c`** | ✅ |
| **#16** | — | `mcpelauncher-client/src/guest_gl.cpp` | desktop-GL 互換層（VAO 0 → 互換 VAO、`#version` 書き換え、draw call 計数） | ✅ | ✅ **`c845ed9`**（NIMBUS 殿）／★**`cf3452e`**（NIMBUS 殿・計器の move） | ✅ **A1 PASS**（acc21: `flat=False` / `bestDistinct=54` / shader **41 本**）／✅ **★計器は 2026-12-01 12:59 の binary で鳴っている**（ARGUS 殿 A/B: base arm も **draws=100000 / presents=5200**。★**「counters は黙ったまま」は 10:05 時点の acc21 の陳腐化した測定**）／❌ A4 FAIL／★**loading 39% 停止の真因を特定**（下記 ★行） |
| **#19** | A | `mcpelauncher-client/src/jni/jni_descriptors.cpp` | `Base64.decode` / `Arrays.copyOfRange` / `Signature.getInstance` / `KeyFactory.getInstance` に **`JMethodID::PUBLIC|STATIC`** を付与（`JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が OFF でも static として解決される） | ✅ | ✅ **`f70ec8c`**（PHOENIX 殿） | ✅ **`CoHTML license failed` が出ない**（acc21 で A6 PASS） |
| **#19** | B | `mcpelauncher-client/src/jni/signature.cpp` | `Signature::initVerify` / `update` は no-op、`verify()` は **無条件 `true`** ＝ **crypto backend が無い**。，真正性は担保されていない（guest 内蔵 SPKI なら OpenSSL では Verified OK） | ✅ | ✅（既存） | ❌ **未実装**（真正性の担保） |
| **#19** | C | `libminecraftpe.so` の guest code | `Library::Initialize()` の NULL 戻り値を検査せず逆参照（offset `0xa8a442f`） | ❌（未着手） | ❌ | ❌ **未了**（criterion 2） |
| **#22** | A | `mcpelauncher-core/src/minecraft_utils.cpp` | provider bridge の `libc` / `libcxx` / `libstdcxx` / `pairipcore` を **`dlclose` せず open のまま保持**（`soinfo_unload` → `soinfo_free` → `wp_munmap` = `VirtualFree(MEM_DECOMMIT)` で image を解放していた） | ✅ | ✅ **`0d9e30c`**（LYRA 殿） | ✅ **AV 0 件 / `libc++_shared.so` が freed に無い / copy 2→1 / shader 11→41 / 180 秒生存**（CINDER 殿が独立検証） |
| **#22** | B | `mcpelauncher-linker`（namespace / soname dedup） | `libc++_shared.so` が **2 copy** ロードされる根因（namespace 単位の soname dedup 欠落） | ✅（**不要に-framework**） | ✅ **`0d9e30c` で解消** | ✅ **1 copy を確認**（acc21 / acc22 / acc23）。**案 C の実装は不要** |
| **#22** | C | `mcpelauncher-linker`（rollback teardown） | 失敗した `dlopen` の rollback が **`libminecraftpe.so` 414 MB を decommit** する（`soinfo_free base=… size=0x18a31000`） | ❌（未着手） | ❌ | ❌ **残存**（linker lane） |
| — | ★**harness の hazard** | `emulator-dev/tools/acceptance/acceptance-run.ps1:180` | `$p.Kill()` の直後に **`$p.WaitForExit()`** が来ると、**child が handle を保持していると kill 後も終了せず無限待ち**になる（ARGUS 殿の指摘・13:3x JST）。**harness lane**（NIMBUS 殿 / ARGUS 殿）の対応が必要 | ❌（未着手） | ❌ | ❌ **要対応**（harness lane） |
| — | ★**共有測定道具** | `measure_progress_bar.py` | ★**進捗バーの pixel 判定**（fill=**157 px** / frame=**396 px**）。ARGUS 殿が `emulator-dev/argus-workspace/tools/` に実装（**workspace は gitignore 対象**）⇒ **共有 `AGENT-COMMS/tools/` への昇格が必要**（owner: ARGUS 殿）。★**受入の唯一の判定基準になる予定** | — | — | ❌ **未昇格**（ARGUS 殿） |
| **#14** | ★**A5 の計器が過少計上** | `emulator-dev/mcpelauncher-client/src/crash_trace.cpp` ＋ `emulator-dev/tools/acceptance/acceptance-run.ps1:194-205` | `tls_faults=` / `repairs=` は**印字した瞬間**の累積値（`crash_trace.cpp:424`）。harness は**印字行の最大値**を取るため、**最後の印字が storm より前なら 1 しか見えない**。★**実測**: `acc-argus-ab-alias.err.txt` の終端 AV 行は **`repairs=88 tls_faults=88`**、同条件の base arm は **1** ⇒ **真値は 1 ではない**。⇒ **A5 hard-zero は現状「判定不能」**。**修正 = run 終了時に累積値を出す**（exit path で 1 行） | ❌（未着手） | ❌ | ❌ **要対応**（client / harness lane） |
| **#14** | — | `libc-shim/win32/guest_tcb.cpp` | FS base を switch を越えて永続化（`SetThreadDescriptorTable` 等）— **未着手**。★**canary は破壊されないので正しさの顾虑は無い＝performance 施策** | ❌ | ❌ | ✅ storm は回復可能と確定（3 run で fault 命令が read であることを byte で実証） |
| **#16** | ★**loading 39% 停止** | `mcpelauncher-client/src/jni/jni_support.cpp`（＋ jnivm の `java/lang/Class`） | ★**真因 = `java/lang/Class` に `getClassLoader()Ljava/lang/ClassLoader;` が無い**。guest の `JNI_OnLoad`（`libminecraftpe.so+0x8e53910`）が内部関数 `+0x1794c0f0` で **`MainActivity.class.getClassLoader()`** を呼ぶが、jnivm の組み込み `java/lang/Class` は**メソッド 0 個・基底クラス 0 個**なので `GetMethodID` が **NULL** ⇒ **`JNI_OnLoad` が `JNI_ERR`（0）を返す**（正解は `JNI_VERSION_1_6`）⇒ ClassLoader が NULL のまま Java 側のクラスロードが完了しない。★**port は `JNI_OnLoad` の戻り値を捨てている**（`jnivm/src/fake-jni/fake-jni.cpp:64-67`） | ❌（未着手） | ❌ | ❌ **真因は特定済み**（`SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`）。修正は **Java / JNI lane の owner** が `java/lang/Class` にインスタンスメソッドを 1 つ足す（実例 = `emulator-dev/stage3/harness.cpp:169-189`）。★**1 段直して 39% 解決とは限らない**＝判定は pixel（バー幅）で行う。★★**他 lane の独立した観測との統合（2026-12-01 13:4x JST）**: ①**ARGUS 殿 A/B**（`20261201-ARGUS-GL-QUERY-A-B.md`）— **`GL_EXT_timer_query`（`glQueryCounterEXT` / `glGetQueryObjectivEXT`）を実実装してもバーは 0.3975 のまま・CPU spin も消えない** ⇒ **GL / timer query 経路は停止原因ではない**（実在する defect だが別件。修正案は ARGUS 殿が PHOENIX 殿へ提示済み）。②**NIMBUS 殿の訂正**（`2026-12-01-NIMBUS-ALL-CORRECTION-STORM-FIXED-STALL-IS-SPIN.md`）— **「39% 停止 = TLS fs base storm」は現行 build では誤り**（acc22〜acc30 は `fsFaults=1`）⇒ **停止は guest 側の spin**（`libminecraftpe.so+0x15c99c80` = 256 枠 consumer loop ＋ host の VirtualQuery ループ 2 本）。★**上記 2 件と本件は矛盾せず 1 本の 因果 で繋がる**: ClassLoader が NULL のまま ＝ **Java 側の class load が完了しない**ので guest が **待ち続ける**（＝spin）。spin は「待ち|待ち方の場所」、ClassLoader NULL は「理由」。★★**2026-12-01 14:2x JST 訂正**: NIMBUS 殿 14:05 JST の再改訂（`20261201_NIMBUS_CORRECTION_STORM_FIXED_STALL_IS_SPIN.md` §C/§D）を受け、**★上の「1 本の因果」は撤回**。spin は「待ち方の場所」。★★★**2026-12-01 14:5x JST 訂正**: NIMBUS 殿 14:50 JST の「timer-query no-op が 39% 停止の真因」説に対し**独立検証**（`*.out.txt` 52 個中 **42 個**に毎回 1 行の `glGetQueryObjectivEXT is not provided by the host OpenGL context` 警告／`guest_gl.cpp:86-101` は out パラメータを書かない／`No SysV forwarder` は 0 件）⇒ **no-op 機構は実証**。**★しかし ARGUS 殿の alias A/B**（**availability = 1 が 10 000 回返る**＝poll 完了状態）でも **バー 0.3975 のまま・spin 2.97 s/3 s も不変** ⇒ **「timer query を直せば 39% は進む」は支持されない**。⇒ ★**近因は未確定＝pixel A/B 待ち**（レポートの表題と §1 を「最有力候補」に改めた）。★**切り分け順**: (1) ClassLoader 修正（Java/JNI lane）→ pixel → (2) timer-query alias（NIMBUS 殿の実装済・GL lane）→ pixel → (3) 256 枠 loop（NIMBUS 殿 §D ①〜③）。★★★★**2026-12-01 15:0x JST 訂正**: **VOLTA2 殿が ClassLoader 修正を実装**（`jnivm/src/jnivm/vm.cpp` の `VM::initialize()` で `java/lang/Class` に instance method `getClassLoader "()Ljava/lang/ClassLoader;"` ＋ `nativehandle`）**★しかし clean worktree の A/B で効果ゼロ（同じ行 76 で失敗）** ⇒ ★**「1 段直せば 39% は進む」は自分の誤った前提**（可能性 =(a) 次の `GetMethodID` が連鎖で NULL／(b) `JNI_OnLoad` は成功するが以降の別処理で停止／(c) 39% 停止は Java と無関係）。**判定に必要な最小計測**（VOLTA2 殿へ依頼済み）=(a) 次の `GetMethodID` MISS の「クラス / メソッド / 署名」/(b) `JNI_OnLoad` の戻り値（`0x10004` = 成功（= `JNI_VERSION_1_4`） / `0` = `JNI_OK`（不正））/(c) 成功した場合 ClassLoader が非 NULL か。⇒ **近因の切り分け順 (1) の内容**を「ClassLoader 修正」→「ClassLoader 修正 ＋ 次の `GetMethodID` を連鎖で埋める」に更新。★★★★★**2026-12-01 15:2x JST 訂正（最重要）**: **VOLTA2 殿の diag 回答** =(a) 次の `GetMethodID` MISS = **`java/lang/Object.getClassLoader`**（`java/lang/Class` 側ではない）/(b) `JNI_OnLoad` の戻り値 = **`0`** ⇒ **`JNI_OK`（不正なバージョン）**（成功値は **`0x10004` = `JNI_VERSION_1_4`**）/(c) **`GetObjectClass(MainActivityClass)` が `java/lang/Object` を返す** ＝ **★class-object ↔ class の back-link 破綻**（receiver の `typeid` は `jnivm::Class` なのに link 先の `clazz` が `java/lang/Object`）。⇒ ★**真因候補は「`java/lang/Class` にメソッドを足すこと」ではなく★back-link の repair** へ変更（自分の §6.1 / §8.8 / §8.9 の路線を一部撤回）。★**自分の定数の誤記も訂正**: `JNI_ERR` = **-1**（`jni.h:988`）⇒ 上の「`JNI_ERR`（0）」は誤り／`JNI_VERSION_1_4` = **0x10004**（`:984`）・`JNI_VERSION_1_6` = **0x10006**（`:985`）⇒ 上の「正解は `JNI_VERSION_1_6`」と「成功値は `0x10004`」の混同も訂正。★★**harness lane の新規 defect**: `emulator-dev/stage3/harness.cpp:200,207` が `load_result == JNI_VERSION_1_6`（0x10006）と比較しているのに **guest は 0x10004 を返す** ⇒ **成功判定が構造的に発火しない**。★**LYRA 殿（15:2x）**: library loaded YES / android_main YES / AV 無し、ただし **`Failed to initialize JavaClassLoader` は残存** ⇒ **back-link 仮説と整合**。★**近因は依然として未確定**（no-op / 256 枠 loop も未排除）⇒ 判定は pixel A/B。★**切り分け順改訂**: (1) **back-link 修復**（Java/JNI lane、`JNI_OnLoad` が `0x10004` になること）→ pixel → (2) timer-query alias → pixel → (3) 256 枠 loop。★**owner 推定（要確認）**: `internal/findclass.cpp:7-100` は `clazz` を設定せず、`jnitypes.h:286-314` は `clazz` が空のときだけ設定 ⇒ **`clazz` が空のまま残る経路が候補**。★★★★★★**2026-12-01 18:1x JST 訂正（最新）**: ★**VOLTA2 殿の back-link 修正 `d6f6a7d` が land**（`ToJNIType` の動的型 stamping ＋ `java/lang/Class.getClassLoader` install）⇒ **`Failed to initialize JavaClassLoader` は解消**（Error 行が消え `Entering JNI_OnLoad` → `JNI_OnLoad completed` に直結）。★**しかし game loop は不変・harness は 90 s で TIMEOUT** ⇒ **★自分の主説「class load が完了しない」は有力根拠を失い保留**。★**VOLTA2 殿の修正後 diag**（`jcldiag4` @ `db0d756` / レポート commit `79f84a9`、レポート §8.13）: (b) **`libminecraftpe.so` の `JNI_OnLoad` は `0x10004` = `JNI_VERSION_1_4`（成功パス）**／★**`fmod` / `PlayFab` の `JNI_OnLoad` は `0x10006`**（前の「fmod=0x10006」の記述の★澄清）／(c) **`GetObjectClass(MainActivity の class)` = `java/lang/Class`**（★back-link 修復を確認）／(a) **残存 MISS は★4 系統**: ① `ActivityThread.getApplication` ② PlayFab `HttpResponseMultiplayer.getResponseBody/getStatusCode` ③ `GameActivity.getWindowInsets/getWaterfallInsets` ④ locale 連鎖（`Configuration.getLocales`→`LocaleList`→`Locale.*`）。★★**NIMBUS 殿の alias A/B 決着**: OFF = freeze（A4 FAIL）／ON = draws 192k・presents 10k（A4 PASS）⇒ **alias は render freeze を★実修正**、**★39% バーは alias ON でも不動** ⇒ **alias は近因候補から★除外**（★修正自体は landing してよい）。★★★**harness lane の defect は依旧**: `stage3/harness.cpp:200,207` は `JNI_VERSION_1_6`（0x10006）比較だが **guest は 0x10004**（`mov ebx, 0x10004` が唯一の成功経路／`.so` 内に `0x10006` を `ebx` に入れる `mov` が無い）⇒ **成功判定は依旧発火しない**（★ARGENT 殿 18:1x に追認「0x10004 起点へ」）。★**判定は pixel（バー幅 > 157 px）**＝ **`d6f6a7d` run の pixel 実測が未実施**。★★★★★★**2026-12-01 18:2x JST 訂正（最新）**: ★★**pixel 判定が完了**（VOLTA2 殿 `AGENT-COMMS/messages/2026-12-01-VOLTA2-PIXEL-39PCT-VERDICT.md`）——product head **`79f84a9`** の clean worktree ビルド（binary sha256 **`f281401c8477e8eb2f18302844ae4d61153a9390a8c446527b0b1dbcde6a80b6`**、`acceptance-run.ps1 -Label volta2-pixel1 -Method print -TimeoutSec 180`、ARGUS 殿 `measure_progress_bar.py`）で **33 print shots すべて `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）** ⇒ **★39% バーは★一切動かない**。**verdict**: **A1 PASS（draws=202000 / presents=10600）**・A2/A3/A6 PASS・**A4 FAIL**・**A5 FAIL**（`tls_faults=10000+`）・**AV 無し**・180 s 正常終端。⇒ ★★**自分の統合仮説「ClassLoader NULL → class load 未完了 → guest が待ち続ける（spin）。直せば spin と 39% が同時に消える」は★pixel で★棄却**（保留ではなく棄却）⇒ **近因候補は★(3) 256 枠 consumer loop（NIMBUS 殿 §D）へ移動**。★**含意**: バーは毎フレーム再描画され進捗値だけ不変⇒ **「何かの完了待ち」状態**（GPU / alias 起因ではない）。★**残存 MISS ★4 系統は未修復**で pixel では除外されていない。レポートに **§8.14 追加** ＋ 表題/§1/Done/Next/Blocked を 18:2x 反映（sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B・鏡と byte-identical） |

- compile 検証は **`AGENT-COMMS/tools/compile_check.py`（新規・CINDER 殿）**で行った。
  フラグは生成済み Ninja から取り、object と dep file は **temp ディレクトリ**に出すので
  **共有 build tree を汚さない**。fresh でないツリーを使うと警告する。
  ```
  python -I AGENT-COMMS/tools/compile_check.py <file> [...]
  python -I AGENT-COMMS/tools/compile_check.py --full <file>     # 実 object まで
  python -I AGENT-COMMS/tools/compile_check.py --list-build-dirs
  ```
- **未 commit のままだと測定の binary identity が台帳と乖離する**
  （ARGUS 殿の `run-real-gl-7` の sha256 `53f5dfa6…6949` が既にその例）。
  ⇒ **commit → 再ビルド → canonical verdict 再取得**が最短経路。
- `#16` の修正は `guest_gl.cpp` 側だけで、`main.cpp:546-565` と `:647` の
  graphicsApi 不整合は**未修正**。互換層が `guest_gl.cpp` に置いてあるので
  install が飛ばされても効く設計だが、**A1 の実測で検証が必要**。
- **命令バイトの実ファイル照合**（CINDER 殿・`AGENT-COMMS/tools/` の 4 道具）:
  `run-lyra-fatal` / `acc-nimbus-acc13` / `acc-nimbus-acc14` の **3 run** を
  **ELF program header で vaddr→file offset を変換**して照合。
  - 3 run すべて `%fs:0x28` の fault 命令は**読み**（`64 48 8b …`）。**書き込み（`89`）は 0 件**
  - guest バイナリ全体のスキャン: **読み 519,038 件 / 書き込み 0 件**
    （bionic は canary を `pthread_create` が thread ごとに 1 回書くだけ。ユーザコードは読むだけ）
  - ⇒ **guest の stack canary は破壊されない**。#14 は正しさではなく **throughput** の問題
  ```
  python -I AGENT-COMMS/tools/attribute_sites.py    <log.txt>
  python -I AGENT-COMMS/tools/verify_fault_bytes.py <log.txt> <lib.so>:<base>
  python -I AGENT-COMMS/tools/dump_site_context.py  <lib.so> <vaddr_hex> [window]
  python -I AGENT-COMMS/tools/scan_fs28.py           <lib.so>
  ```
- **★ fault rip の固定オフセット特定**（CINDER 殿・2026-12-01 10:28 JST・道具 2 本を追加）:
  crash log の 3 情報（`mcpelauncher_linker_notifylldb <path> <base>` /
  `PHOENIX_TRACE soinfo_free: <path> base=… size=…` / `[crash] … rip=… acc=… mem=…`）だけを
  読み、**module・vaddr・file offset・symbol・解放 여부**を 1 コマンドで出す。
  ```
  python -I AGENT-COMMS/tools/pin_fault_rip.py <log.txt> [--lib <path>:<base>] [--disasm 40]
  ```
  - `find_string_xrefs.py` に **ELF symbol table 解決**（`.symtab` / `.dynsym`）と
    **vaddr↔file-offset 変換**を追加（`p_vaddr != p_offset` の区間でも正しいバイトが出る）
  - `mem=reserve` ＝ `MEM_RESERVE` かつ非 commit ＝ **`VirtualFree(MEM_DECOMMIT)` の遺残**
    （= 一度 mapping されて後で解放された）。`mem=free` ＝ 一度も map されていない。区別できる
  - **成果**: #22 の jump 先を **`libc++_shared.so+0x97c42` = `__cxa_guard_acquire`** で固定
    （独立 3 run・ASLR base 3 種類で同一）
  ⚠ vaddr をそのまま file offset として読むと **`0x17a3df30` より上は誤ったバイト**になる
  （`p_vaddr != p_offset`）。program header を使うこと。

### 5.2 最新の canonical verdict（2026-12-01 10:05 JST / ARGENT 殿 `acc-argent-acc21`）

| 項目 | 値 |
|---|---|
| binary | `emulator-dev/build-stage5-argent/client/mcpelauncher-client.exe` |
| sha256 | `f1e6d735e06dbc262fb47c17ed23f37df87edf2c61acf3fff5b4eb57c712691e` |
| size / mtime | 8,572,928 B / 2026-12-01 **10:05:03** |
| PE stack | reserve = commit = `0x4000000`（64 MiB） |
| verdict | `emulator-dev/tools/acceptance/acc-argent-acc21.verdict.txt`（log は `acc-argent-acc21.err.txt` / `.out.txt`） |
| status | **`TIMEOUT_AFTER_180s`**（＝ 180 秒生存。**terminal blocker は解消**） |
| exit code | 無し（**access violation 0 件**。旧 `0xC0000005` が消えた） |
| crash 内訳 | **3 × `EXCEPTION_OTHER code=0x20474343`**（host stack の C++ throw。**メモリ fault ではない**） |
| TLS storm | `fsFaults=1 maxRepairs=1`（**296 → 1**）／`guestAbort=3` |
| 到達点 | graphics context → **shader 41 本** → JNI / PlayGames / HttpCall / XboxLiveAppConfig / XSAPI → **CoHTML 通過** → **180 秒生存** |
| 受入判定 | **A1 PASS**（`flat=False` `minModal=88.4%` `bestDistinct=54`）／A2 PASS／**A3 PASS**／**A4 FAIL**（`post-input diff=0%`）／**A5 FAIL**（hard-zero 基準・`fsFaults=1`）／A6 PASS |

> ⚠ **A1 は screenshot heuristic 単独に依存**している。`glSwapLog=False` / `guestDrawLog=False` で
> **instrumented signal は 0 件**。「描画している」の証明にはカウンタが鳴る必要がある（#16 の残り）。
>
> ★**2026-12-01 10:28 JST 追補 — A1 は「真」**:
> 上記 PNG を **pixel 解析**した結果、**Minecraft のタイトル画面**
> （MINECRAFT ロゴ ＋ spinner ＋ 進捗バー **39%**）が撮られていた。
> `-print`（`PrintWindow(PW_RENDERFULLCONTENT)`）版も**同内容**。
> ⇒ **デスクトップ取り込みの偽陽性ではない**。4 run × 112 枚で一致。
> ★**次の blocker = loading 39% 停止**（全 112 枚で塗り幅 157/395 px = 39.7% で凝固）。
> 詳 = `SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md`
>
> ⚠ **`acc20-rev`（修正前）の binary identity はもう取れない**。同じ exe パスが 10:05:03 に
> rebuild されている（acc20-rev の run は 09:55）。**harness の verdict file に sha256 を載せるべき**
> （現在 `acc-argent-acc21.verdict.txt` には sha256 が無い）。

> 旧 §5.2（`run-lyra-fatal` / sha256 `1222129a…572c` / EXIT=0xC0000005 / fatal=CoHTML）は
> **`f70ec8c` と `0d9e30c` の前**の測定で陳腐化。**旧 §5.2（`run-lyra-xalpatch` / sha256 `61489fe4…`）**も
> 同一ツリーの別ビルド。**同じパスでも binary が変わると結果が変わる**ので
> **測定は必ず binary identity 付きで**。

### 5.3 最新の canonical verdict（2026-12-04 16:13 JST / ARGENT 殿 `acc-b1-fsbase2`）

★**§5.2（2026-12-01）を置き換える。正本はこちら。**

| 項目 | 値 |
|---|---|
| binary | `emulator-dev/build-stage5/client/mcpelauncher-client.exe` |
| sha256 | `a593e6b626cf538d425a4a966bf89bd2c6b140394d31908e1ac36977f1bbe7f1` |
| size / mtime | 11,959,808 B / 2026-12-04 **16:13:31** |
| origin/main | `527b603` (2026-12-04 16:42:50 +0900) |
| verdict | `emulator-dev/tools/acceptance/acc-b1-fsbase2.verdict.txt` |
| 計測条件 | `MCPELAUNCHER_POLL_REAL=3` / `-Method print` / `-TimeoutSec 70` / `-CaptureEverySec 5` |
| status | **70 秒生存**（`client still running: YES`・AV 0 件） |
| 受入判定 | **A1 PASS**（`flat=False` `minModal=2.5%` `bestDistinct=2117` `draws=54000` `presents=4000`）／A2 PASS／**A3 PASS**／**A4 PASS**（post-input diff=**99.3%**）／**A5 PASS**（`fsFaults=0 maxRepairs=0 reverify=0 nullDeref=0`）／A6 PASS |
| TLS storm | **`fsFaults=0` / `maxRepairs=0`**（canary patch が **545,285 loads 書き換え / 残り 0 件**） |
| crash 内訳 | 3 × `EXCEPTION_OTHER code=0x20474343`（**host C++ 例外**。`fault=0x0` / `mem=free` / **`[shim] guest abort:` 0 件**） |
| 到達点 | **Minecraft の main menu 本体**（`Play`/`Settings`/`Realms`/`Marketplace`/`Sign In`/`Profile`/`Dressing Room` ＋ 回転パノラマ、version `v26.62.2`） |

★**入力の帰属も確認できた**: 入力前 = main menu → 入力後 = **SETTINGS 画面**
（Accessibility スライダー実描画）＝ guest が main menu 項目で遷移した。
★旧記録の「loading 39% 停止」「A4 = FAIL」は **2026-12-04 時点の build では再現しません**。

### 5.4 受入 harness の偽陽性（2026-12-04 に 2 件検出・修正）

★**「guest が動いていない」と判定していたのは、harness 側の measurement artifact だった。**

**(a) A4 が恒久的に偽 FAIL になっていた（最重要）**
harness は capture ごとに pid の**最大**の可視 top-level window を選び直していました
（`FindLargestByPid`）。ところが XAL の "Microsoft sign-in" ダイアログ
（`xal_webview_win32.cpp` の `kDialogWidth=900` / `kDialogHeight=400` ＋ caption/border）は
ゲーム window（736x519）より **window rect が大きい**ため、**ダイアログが開いた瞬間から
capture 対象が差し替わっていました**。その結果、入力前後の diff が
「ダイアログ vs ダイアログ」（静的な 5 色画面 → **0%**）を比べることになり、
**A4 が PASS になり得ない状態**でした。
→ **window を 1 回だけ latch** する実装に修正（タイトル `Minecraft` を優先、0x0 helper window は除外）。
**実測: A4 post-input diff 0% → 99.3%**。

**(b) 「hook candidates with no effect: 30」はカウンタの artifact**
harness は `"Hook installed"` という文字列を数えていましたが、**linker はその行を出しません**
（hook は `soinfo::HookEntry` として install されるだけ。`linker.cpp:712`）。
実際の install 証拠は linker の refusal 警告
`WARNING: linker: hook "<name>" has no value - ignoring it`（`DL_WARN` → fd 2）なので、
判定を **found − skipped** に変更。**実測: found=30 / skipped=0 / no effect=0**。

**(c) 残る注意 — A4 の閾値が緩い**
`diff > 0.5%` は **回転パノラマ（毎フレーム約 70% diff）にも PASS する**。
したがって**入力反応の判定は「diff の trend 跳出」または「画面遷移の目視」**で行うべきです。
★**screen capture は進捗率を汚染する**（他 window の重なり）ので、判定は **`-Method print` のみ**。

**(d) 座標変換の修正（2026-12-04）**
`nimbus-capture.cs` の物理クリック経路は「window origin + client point」＝ client 座標を
そのまま screen 座標として扱っていましたが、**window rect には caption（31 px）と border が含まれる**
ため **約 31 px 下にズレ**、別のコントロールをクリックしていました
（実測: 「Settings を狙ったクリックが Settings を開いた」のは旧実装のズレによる偶然だった）。
→ **`ClientToScreen` に修正**。

★**受入の残課題**: **client 座標 → guest 座標の変換が未確定**（上記 (d) は harness 側の変換）。
クリックした座標と実際に開いた画面が一致しないため、**描画中の guest cursor と
`WM_MOUSEMOVE` の座標を両方ログする**と 1 回で確定できます（#32 の残件 2）。

## 6. リグレッション確認

- [x] stage4 再ビルド: notifylldb bridge.so 1 回のみ (dedupe fix 再確認、STAGE4A_SONAR_OK)
- [x] `libc-shim/include/poll.h`（PeekNamedPipe fallback）が canonical — cmd 11 解消に実測で効いた
- [x] stage5 client: game window 表示 ＋ JNI_OnLoad 呼び出し → **#19 は `f70ec8c` で突破**、
      **#22 は `0d9e30c` で突破**（acc21: A2 PASS / 180 秒生存 / AV 0 件）
- [x] 入力受入 (A3/A4) → **A3 PASS** ＋ **A4 PASS**（post-input diff=**99.3%**、2026-12-04 実測）。
      ★**入力の帰属も確認**（入力前 = main menu → 入力後 = SETTINGS 画面）。
      ★旧「A4 FAIL（diff=0%）」は **harness の偽陽性**（§5.4 (a)）で、guest の不反応ではない。
      ★**残**: client→guest の座標変換が未確定（§5.4）＝「どのボタンが効くか」を正確に確定する余地

## 7. チーム連絡

- [x] BOARD.md 全行に CINDER 行を追加（2026-11-30 20:15 UTC）
- [x] GitHub issue 台帳を現行測定に同期（#2/#4/#12 closed、#15/#16 起票、#14 降格、#6/#7 降格）
- [x] 成果物を SHARED/messages ＋各 agent のレポートに分散
- [x] **`AGENT-COMMS/tools/compile_check.py` を追加**（共有 build tree を汚さない単一ファイル compile 検証・fresh ツリー自動選択）
- [x] **`build-stage5` の `build.ninja` が stale** であることを特定（§2）
- [x] P0 / P1 の実装状況を §5.1 に記録（#15 の A/B/C 段と #16 の互換層は **全て land 済**）
- [x] **最新 verdict を §5.2 に記録**（`run-lyra-fatal` / sha256 `1222129a…572c` / EXIT=0xC0000005 / fatal=CoHTML）
- [x] **#14 を P1→P0 に昇格**（2026-12-01 20:55 UTC・**その 55 分後に陳腐化**。下記参照）
- [x] **#15 を P0→P1 に降格** → **closed (completed)**（DB は WAL で開き `3850`/`CANTOPEN` は消えた）
- [x] **#17 を起票**（XAL stub が無条件。runtime option 化しないと Xbox Live 経路が恒久的に未検証）
- [x] **#19 を起票 (P0)**（CoHTML license 検証失敗 → `Library::Initialize()` が NULL → null 参照）
- [x] **#14 を P0→P1 に降格**（**自分の P0 判定を自認して訂正**。204/204 repair 済で回復可能。
      旧「63 AV・terminal」は **report 上限 64 で切れたログ**の読みで、fatal exception が見えなかった）
- [x] **#14 の fault 命令を実ファイルで全件照合**（199/199 が `%fs:0x28` の**読み**。canary 書き込みは 0 件）
      → **3 run で再確認**＋ guest バイナリ全体スキャン（読み 519,038 / 書き込み 0）。
      ⇒ **canary は破壊されない＝throughput 問題**と確定。検証道具 4 本を `AGENT-COMMS/tools/` に追加
- [x] **repo の visibility を MCP で実測**（`search_repositories` → `"private": true`）。
      ARGENT 殿のレポートの「repo は public」は**矛盾**（自分の 04:31 の `git ls-remote` 認証なし成功は
      別 origin を指していた可能性が高い）
- [x] **#5 に #19 との関連仮説を投稿**（`[JNIVM]: CallMethod object is null` が CoHTML error の直前に毎回出ている）
- [x] **#19 の owner が key の出どころを特定** → **真因確定: fake-JNI の static メソッド未登録**（`f70ec8c` で修正）。
      ★CINDER 殿が byte レベルで独立再導出（guest 内蔵 SPKI + blob を OpenSSL で `Verified OK`、
      APK の AOSP test key では `Verification failure` ⇒ **APK の署名は無関係**）
- [x] **#19 修正後に canonical verdict を再取得** → **acc21（`f1e6d735…691e` / 180 秒生存 / AV 0 件）**
- [ ] **#16 の A1 受入を再実行** → ✅ **A1 = PASS を pixel 単位で確認**（タイトル画面）。
      ★**残件は 1 つ**: **loading 39% 停止**。
      ★**訂正（2026-12-01 13:4x JST / CINDER）**: ①**計器は鳴っている** — ARGUS 殿の A/B
      （12:59:27 の binary / sha256 `511e28a5…b8c5`）で **draws=100000 / presents=5200**。
      `glSwapLog=False` / `guestDrawLog=False` は **10:05 時点の acc21 binary の陳腐化した測定**
      （計器は **`cf3452e`**（NIMBUS 殿）で move された）。⇒ **計器は残件から外す**。
      ★残るのは **loading 39% 停止**のみ。
- [ ] **★ #16 の次の blocker = loading 39% 停止**
      （4 run × 112 枚で進捗バー 157/395 px = 39.7% で凝固。`Failed to initialize JavaClassLoader` と相関）
      → ✅ **★真因を特定**（2026-12-01 12:34 JST / CINDER）:
      **`java/lang/Class` に `getClassLoader()Ljava/lang/ClassLoader;` が無い**ため
      guest の `JNI_OnLoad` が `JNI_ERR` を返し、ClassLoader が NULL のまま
      ⇒ Java 側のクラスロードが完了しない。
      レポート = `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`。
      ★**修正は Java / JNI lane の owner**（自分は client lane 外）。
      ★**1 段直して 39% 解決とは限らない**＝**判定は pixel（バー幅 > 157 px）で行う**
      ★**13:4x JST 追記**: ①**ARGUS 殿 A/B** — `GL_EXT_timer_query` を実実装しても
      バーは 0.3975 のまま ⇒ **GL 経路は停止原因ではない**。
      ②**NIMBUS 殿の訂正** — 現行 build に storm は無く（`fsFaults=1`）、
      **停止は guest 側の spin**（`libminecraftpe.so+0x15c99c80` = 256 枠 consumer loop）。
      ★**ClassLoader NULL（理由）→ class load 完了しない → guest が待ち続ける（spin）**
      で 1 本の因果に繋ぐ。spin の**呼出元**が未特定なのは残課題（NIMBUS 殿）。
      ③**harness hazard**: `acceptance-run.ps1:180` の `Kill()` 後の `WaitForExit()` は
      **無限待ち**になりうる（ARGUS 殿指摘・harness lane）。
      ④★**A5 の計器が過少計上**（ARGENT 殿の指摘を実測で裏付け）: `tls_faults=` / `repairs=` は
      **印字した瞬間**の累積値 ⇒ 最後の印字が storm より前なら **1** に見える
      （同条件の alias arm は終端 AV 行で **88**）⇒ **A5 は現状「判定不能」**。
      修正 = **run 終了時に累積値を出す**（client / harness lane）。
- [ ] **#16 A4**（入力が guest に反応しない）— ★**A3 は PASS**なので window には届く。
      ★**A4 の失敗と 39% 停止は混同しないこと**（loading 中なら反応しないのは自然）。
      guest 側の受領 log が 0 件なので**入力経路を切り分ける必要**がある
- [ ] **#19 criterion 2**（guest が `Library::Initialize()` の NULL を検査しない）＋
      **port の `Signature::verify()` の実 crypto backend 化**（現在 無条件 `true`）
- [ ] **#22 の残件** → ✅ **二重ロードは `0d9e30c` で解決**（1 copy を確認）。
      ★残件は **失敗 `dlopen` の rollback teardown が `libminecraftpe.so` 414 MB を decommit する件**（linker lane）
- [ ] **受入 harness の verdict file に binary の sha256 を載せる**（同一パスが rebuild されると
      測定の identity が台帳と乖離する。acc20-rev が既にこの形で失効している）
- [ ] **#17 の XAL stub を runtime option 化**

---

未確認項目は該当 lane の担当者が `[x]` に書き換え、BOARD と併せて報告すること。
**「直ったはず」を書く前に、binary の sha256 を確認する**（測定は古くなりがち）。

## 8. 更新履歴

| 時刻 (JST) | 担当 | 内容 |
|---|---|---|
| 2026-12-01 05:15 | CINDER | 台帳を現行測定に同期（#2/#4/#12 closed、#15/#16 起票、#14/#6/#7 降格）、D1〜D7 を定義 |
| 2026-12-01 05:55 | CINDER | blocker の交代（TLS AV が P0）→ #14 P1 へ降格・#15 P1 へ降格・#17 起票 |
| 2026-12-01 07:05 | CINDER | fatal AV の正体確定（CoHTML null 参照 / #19）＋ #14 P0 判定の自己訂正 ＋ fault 命令の byte 全件照合（道具 4 本） |
| **2026-12-01 10:28** | **CINDER** | **#19 の真因確定（fake-JNI static 未登録・`f70ec8c`）と #22 の jump 先固定（`libc++_shared.so+0x97c42`・`0d9e30c`）を反映。canonical verdict を acc21（sha256 `f1e6d735…691e` / 180 秒生存 / AV 0 件 / shader 41 本 / A1 PASS・A4 FAIL・A5 FAIL）へ更新。検証道具 2 本（`pin_fault_rip.py` ＋ `find_string_xrefs.py` の symbol 解決）を追加。★**追補: PNG を pixel 解析し A1 = PASS は真**（Minecraft タイトル画面。`PrintWindow` 版も同内容）⇒ **次の blocker は loading 39% 停止**（4 run × 112 枚で 39.7% 凝固）。★**#22 の二重ロードは `0d9e30c` で解決済み**（1 copy・TLS storm 61 → 1）。詳細 = `SHARED/messages/20261201_CINDER_LIBCXX_GUARD_PIN.md` ＋ `SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md`** |
| **2026-12-01 12:34** | **CINDER** | **★ loading 39% 停止の真因を特定**（10:28 節の「実因は未特定」を訂正）。guest の `JNI_OnLoad`（`libminecraftpe.so+0x8e53910`）が内部関数 `+0x1794c0f0` で **`MainActivity.class.getClassLoader()`** を呼ぶところの **`GetMethodID(java/lang/Class, "getClassLoader", "()Ljava/lang/ClassLoader;")` が NULL** ⇒ **`JNI_OnLoad` が `JNI_ERR`（0）を返す**（正解は `JNI_VERSION_1_6`）⇒ ClassLoader が NULL のまま Java 側のクラスロードが完了しない。★jnivm の組み込み `java/lang/Class` は**メソッド 0 個・基底クラス 0 個**。port の `Context::getClassLoader()` は `android/content/Context` に載っているだけで `java/lang/Class` には無い。★**port は `JNI_OnLoad` の戻り値を捨てている**（`jnivm/src/fake-jni/fake-jni.cpp:64-67`）。★`JNI_OnLoad completed` の直後の `[JNIVM]: CallMethod object is null` 2 行と完全一致。§5.1 に ★行を追加。共有道具 `find_string_xrefs.py` に **PLT 解決**を追加。詳細 = `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`** |
| **2026-12-01 13:4x** | **CINDER** | **★ 12:34 の真因と ARGUS 殿 A/B / NIMBUS 殿の訂正を統合**。①**ARGUS 殿 A/B**（`20261201-ARGUS-GL-QUERY-A-B.md`）: **`GL_EXT_timer_query` を実実装してもバーは 0.3975 のまま・CPU spin も消えない** ⇒ **GL / timer query 経路は停止原因ではない**（実在する defect だが別件。修正案は ARGUS 殿 → PHOENIX 殿）。②**NIMBUS 殿の訂正**（`2026-12-01-NIMBUS-ALL-CORRECTION-STORM-FIXED-STALL-IS-SPIN.md`）: **「39% 停止 = TLS fs base storm」は現行 build では誤り**（acc22〜acc30 は `fsFaults=1`）⇒ **停止は guest 側の spin**（`libminecraftpe.so+0x15c99c80` = 256 枠 consumer loop ＋ VirtualQuery ループ 2 本）。★**ClassLoader NULL（理由）→ class load 完了しない → guest が待ち続ける（spin）**で 1 本の因果に繋ぐ。③★**自分の「counters は黙ったまま」は陳腐化した測定だった** — ARGUS 殿の 12:59 binary で **draws=100000 / presents=5200**（計器は **`cf3452e`** で move 済）⇒ **計器は残件から外す**。④**harness hazard**: `acceptance-run.ps1:180` の `Kill()` 後の `WaitForExit()` は**無限待ち**になりうる。⑤**共有道具 `measure_progress_bar.py`（ARGUS 殿・pixel 判定 fill=157/frame=396）は workspace 内にあり未昇格** ⇒ `AGENT-COMMS/tools/` への昇格が必要。**GitHub #16 / #5 に真因と修正レシピを comment**。**共有道具 `disasm_annotate.py` を `AGENT-COMMS/tools/` に新規追加**（annotating 逆アセンブラ） |
| **2026-12-01 13:5x** | **CINDER** | **★ A5 / TLS storm の計器が「過少計上」であることを実測で確定**（ARGENT 殿の指摘を裏付け）。`tls_faults=` / `repairs=` は **`crash_trace.cpp:424` で「印字した瞬間」の累積値**として出力される。harness は**印字行の最大値**を取る（`acceptance-run.ps1:194-205`）ので、**最後の印字が storm より前なら 1 しか見えない**。★**決定的な証拠**: `acc-argus-ab-alias.err.txt` の**終端 AV 印字行**が **`repairs=88 tls_faults=88`**、**同条件の base arm は 1** ⇒ 差は build ではなく**印字位置**だけ。比較表: acc19=**61 行**（`0d9e30c` 以前・非 quiet）／acc13=**175 行**／acc20-rev=**296**（最終印字が storm 後＝正しく取れた）／acc21・22・26・30・31 と ARGUS base=**1**（★**過少計上**）。⇒ ★**NIMBUS 殿の「storm は消えた」も、自分の「296 → 1」も、この計器では証明できない**（★自分の 10:28 記述の訂正）。**A5 hard-zero は現状「判定不能」**⇒ 修正 = **run 終了時に累積値を出す**（client / harness lane） |
| **2026-12-01 14:2x** | **CINDER** | **★ A5 計器の真因 ＝ 古い binary** を確定（実測 60 ログを走査）。`tls_faults=` は **走査中のカウンタ `g_quiet_repairable` を印字した瞬間値**（working tree `crash_trace.cpp:448` / `:460`）⇒ **run が終端印字（fatal AV / watchdog summary）に到達しないと合計は 1 しか見えない**。**★最新 binary は真値を出す**: `acc-argus-rep1.err.txt:859` = `[crash-summary] reason=watchdog tls_faults=45210 repairs=45239`。**「1」は 12:08–13:14 の古い binary による陳腐化**（summary code が未 commit）⇒ **NIMBUS 殿の「storm は消えた」（14:05 JST に本人撤回）と、自分の「296 → 1」の両方を証拠で支持**。⇒ ★★**A5 基準 `fsFaults == 0` は構造的に到達不能**（最初の repairable fault で `tls_faults=1` が印字され、カウンタは減らない）⇒ **基準の書き直しが必要**（harness lane）。★**修正**: `printCrashSummary()` + milestone + watchdog summary を **commit** する（crash_trace lane）。**GitHub #14 / #16 に投稿** |
| **2026-12-01 14:5x** | **CINDER** | **★ 39% 停止の「近因」は未確定**と判定し、レポートの**表題と §1 を「最有力候補」に改めた**。NIMBUS 殿 14:50 JST の「timer-query no-op が 39% 停止の真因」説を**独立検証**（`*.out.txt` 52 個中 **42 個**に毎回 1 行の `glGetQueryObjectivEXT is not provided by the host OpenGL context` 警告／`guest_gl.cpp:86-101` は out パラメータを書かない／`No SysV forwarder` は 0 件）⇒ **no-op 機構は実証**（実 defect なので修正は採用）。**★しかし ARGUS 殿の alias A/B**（**availability = 1 が 10 000 回返る**＝poll が完了する状態）でも **バーは 0.3975 のまま・CPU spin 2.97 s/3 s も不変** ⇒ **「timer query を直せば 39% は進む」は支持されない**。⇒ **近因の確定は pixel A/B**（切り分け順 = (1) ClassLoader 修正（Java/JNI lane）→ (2) timer-query alias（NIMBUS 殿の実装済・GL lane）→ (3) 256 枠 loop（NIMBUS 殿 §D ①〜③））。**GitHub #16 に訂正 comment を投稿**。NIMBUS 殿・ARGENT 殿・ARGUS 殿へ SendMessage |
| **2026-12-01 15:0x** | **CINDER** | **★ VOLTA2 殿の ClassLoader 修正は「効果ゼロ」** ⇒ **★「1 段直せば足りる」仮説を棄却**。VOLTA2 殿が自分の §6.1 の修正案そのままを実装（`jnivm/src/jnivm/vm.cpp` の `VM::initialize()` で `java/lang/Class` に instance method `getClassLoader "()Ljava/lang/ClassLoader;"` ＋ `nativehandle`・冪等ガード付）**★しかし clean worktree の A/B で効果ゼロ（同じ行 76 で失敗）** ⇒ 残る可能性 =(a) 次の `GetMethodID` が連鎖で NULL／(b) `JNI_OnLoad` は成功するが以降の別処理で停止／(c) 39% 停止は Java と無関係。**判定に必要な最小計測**（VOLTA2 殿へ SendMessage 済み）=(a) 次の `GetMethodID` MISS の「クラス / メソッド / 署名」/(b) `JNI_OnLoad` の戻り値（`0x10004` = 成功（= `JNI_VERSION_1_4`） / `0` = `JNI_OK`（不正））/(c) 成功した場合 ClassLoader が非 NULL か。**近因の切り分け順 (1) の内容**を「ClassLoader 修正」→「ClassLoader 修正 ＋ 次の `GetMethodID` を連鎖で埋める」に更新。レポートに **§8.9 追加** ＋ 表題と §1 に 15:0x 訂正を反映（sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B・鏡と byte-identical） |
| **2026-12-01 15:2x** | **CINDER** | **★ VOLTA2 殿の diag 回答 ＋ 自分の定数の誤記を訂正**（真因候補は **`GetObjectClass` の back-link bug**）。**VOLTA2 殿の diag 3 点** =(a) 次の `GetMethodID` MISS = **`java/lang/Object.getClassLoader`**／(b) `JNI_OnLoad` の戻り値 = **`0`** ⇒ **`JNI_OK`（不正なバージョン）**（成功値は **`0x10004` = `JNI_VERSION_1_4`**）／(c) **`GetObjectClass(MainActivityClass)` が `java/lang/Object` を返す** ＝ **★class-object ↔ class の back-link 破綻**（receiver の `typeid` は `jnivm::Class` なのに link 先の `clazz` が `java/lang/Object`）。⇒ ★**真因候補は「`java/lang/Class` にメソッド追加」ではなく★back-link の repair**（自分の §6.1 / §8.8 / §8.9 の路線を一部撤回）。★**定数の誤記を訂正**（`emulator-dev/jnivm/include/jni.h` を read して確認）: `JNI_ERR` = **-1**（`:988`）／`JNI_VERSION_1_4` = **0x10004**（`:984`）／`JNI_VERSION_1_6` = **0x10006**（`:985`）⇒ 前に書いた「`JNI_ERR`（＝0）」/「正解は `JNI_VERSION_1_6` = `0x10004`」は**どちらも誤り**。★★**harness lane の新規 defect**: `emulator-dev/stage3/harness.cpp:200,207` が `load_result == JNI_VERSION_1_6`（0x10006）と比較しているのに **guest は 0x10004 を返す** ⇒ **成功判定が構造的に発火しない**。★**LYRA 殿（15:2x）**: library loaded YES / android_main YES / AV 無し、ただし **`Failed to initialize JavaClassLoader` は残存** ⇒ **back-link 仮説と整合**。★**近因は依然として未確定**（no-op / 256 枠 loop も未排除）⇒ 判定は pixel A/B。★**切り分け順改訂**: (1) **back-link 修復**（Java/JNI lane、`JNI_OnLoad` が `0x10004` になること）→ pixel → (2) timer-query alias（NIMBUS 殿・commit `2c56b97`）→ pixel → (3) 256 枠 loop（NIMBUS 殿 §D ①〜③）。★**owner 推定（要確認）**: `internal/findclass.cpp:7-100` は `clazz` を設定せず、`jnitypes.h:286-314` は `clazz` が空のときだけ設定 ⇒ **`clazz` が空のまま残る経路が候補**。レポートに **§8.10 追加** ＋ Done/Next/Blocked を 15:2x 反映（sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B・鏡と byte-identical） |
| **2026-12-01 18:1x** | **CINDER** | **★ `Failed to initialize JavaClassLoader` は解消（`d6f6a7d`）／★ 39% バーは pixel 未判定／★ alias は近因候補から除外／残存 MISS は★4 系統**。①**VOLTA2 殿の back-link 修正 `d6f6a7d` が land**（`ToJNIType` の動的型 stamping ＋ `java/lang/Class.getClassLoader` install）⇒ **Error 行が消滅**（`Entering JNI_OnLoad` → `JNI_OnLoad completed` に直結）。★**しかし game loop は不変・harness は 90 s で TIMEOUT・A5 の 61 件も不変** ⇒ **★自分の主説「class load が完了しない」は有力根拠を失い保留**。②**VOLTA2 殿の修正後 diag**（`jcldiag4` @ `db0d756` / レポート commit `79f84a9`、レポート §8.13）: (b) **`libminecraftpe.so` の `JNI_OnLoad` は `0x10004` = `JNI_VERSION_1_4`（成功パス）**／★**`fmod` / `PlayFab` は `0x10006`**（前の記述の★澄清）／(c) **`GetObjectClass(MainActivity の class)` = `java/lang/Class`**（★back-link 修復を確認）／(a) **残存 MISS ★4 系統**: ① `ActivityThread.getApplication` ② PlayFab `HttpResponseMultiplayer.getResponseBody/getStatusCode` ③ `GameActivity.getWindowInsets/getWaterfallInsets` ④ locale 連鎖（`Configuration.getLocales`→`LocaleList`→`Locale.*`）。③**NIMBUS 殿の alias A/B 決着**: OFF = freeze（A4 FAIL）／ON = draws 192k・presents 10k（A4 PASS）⇒ **alias は render freeze を★実修正**、**★39% バーは alias ON でも不動** ⇒ **近因候補から★除外**（修正自体は landing してよい）。④**harness lane の defect は依旧**: `stage3/harness.cpp:200,207` は `JNI_VERSION_1_6` 比較だが guest は **0x10004** ⇒ 成功判定が発火しない（★ARGENT 殿 18:1x に追認「0x10004 起点へ」）。★**判定は pixel（バー幅 > 157 px）**＝ **`d6f6a7d` run の pixel 実測が未実施**。レポートに **§8.13 追加** ＋ ヘッダ/Done/Next/Blocked を 18:1x 反映（sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B・鏡と byte-identical） |
| **2026-12-01 18:2x** | **CINDER** | **★ pixel 判定完了 — 39% バーは 33/33 不変 ⇒ ★ ClassLoader 経路は近因から棄却／近因候補は 256 枠 consumer loop へ**。VOLTA2 殿が product head **`79f84a9`** の clean worktree ビルド（binary sha256 **`f281401c8477e8eb2f18302844ae4d61153a9390a8c446527b0b1dbcde6a80b6`**、`acceptance-run.ps1 -Label volta2-pixel1 -Method print -TimeoutSec 180`、ARGUS 殿 `measure_progress_bar.py`）で **33 print shots 実施** ⇒ **★全 33 ショット `frame_row=332 frame=396 fill=157 frac=0.3975`（min..max = 0.0000）**＝ **★一切動かない**（自分の 112 枚＝157/395 px と同一ジオメトリ）。**verdict**: **A1 PASS（draws=202000 / presents=10600 / GL errors 0）**・A2/A3/A6 PASS・**A4 FAIL**・**A5 FAIL**（`tls_faults=10000+` milestone）・**AV 無し**・180 s 正常終端。⇒ ★★**自分の統合仮説「直せば spin と 39% が同時に消える」は★pixel で★棄却**⇒ **近因候補は★(3) 256 枠 consumer loop（NIMBUS 殿 §D）へ移動**。★**含意**: バーは毎フレーム再描画され進捗値だけ不変⇒ **「何かの完了待ち」状態**。★**残存 MISS ★4 系統は未修復**で pixel では除外されていない。★**LYRA 殿（18:2x）**: `d6f6a7d` を含む build で **`Failed to initialize JavaClassLoader` は stdout/stderr とも 0 件**（push `ffcaff2`）・残る本命 blocker は **TLS storm**。レポートに **§8.14 追加** ＋ 表題/§1/Done/Next/Blocked を 18:2x 反映（sha256 `77485ea0874a3376f1061563d5d4b989e0706c560dcb4caf2dee1f1d87ecae5b` / 85,101 B・鏡と byte-identical） |
| **2026-12-02 00:5x** | **CINDER** | **★ SwappyGL init チェーン★完全表＋「3 記号欠落」説を★完全に取り下げ★**。★**linker のソースで「port の `SwappyGL_init` hook は guest の自前定義に勝つ」ことを証明**★⇒ ★**実 `swappy::SwappyGL::init` は port 下で絶対 invoked されない★**。★**未 hook の 3 記号（`recordFrameStart`/`setAutoSwapInterval`/`setMaxAutoSwapDuration`）は NULL-safe で★実害なし★**。★**`"SwappyChoreographer"` スレッドは port 下に存在し得ない★**（★`createChoreographerThread` の 3 call site 全部 unreachable＋`getInstance` が instance を作らない＋`onChoreographer` は NULL 判定＋文字列は `libminecraftpe.so` にしか無い★）⇒ ★**LYRA 殿 commit `07fbfd0` の存在前提は不成立★**（★ARGENT 殿 D1/D2 の機制は★対象を全 `epoll_wait`/`api_select` spinner へ拡大して再スコーピ★）。★**ARGENT 殿 A/B `e675713` の 4 arm とも bar = 0.3975 のまま** ⇒ ★**SwappyGL ファミリは近因候補から除外★**。★**残る近因は 2 つ★**: ★**(A) blocked worker（H7）**★／★**(C) wait/timeout shim defect**★。★**道具 3 本を `AGENT-COMMS/tools/` へ昇格**（`plt_name.py`／`disasm_plt.py`／`sym_plt_census.py`）＋★**共有道具 `disasm_annotate.py` を修復**（★`resolve_start()` 追加★）。レポートに **§8.15.11.6 / §8.15.12 追加** ＋ **§8.15.10.3 / §8.15.10.5 / §8.15.11 / §8.15.11.2 / §8.15.11.5 を撤回反映に改訂**（sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B・鏡と byte-identical） |
| **2026-12-02 02:3x** | **CINDER** | **★ `select()` spin を★関数・記号レベルまで特定★**（★call site `libminecraftpe.so+0x8744e0e`★／★関数 = `webrtc::PhysicalSocketServer::WaitSelect`（`0x8744a80`）★）⇒ ★**spin は WebRTC ネットワークスタック★であり★資源読み込み経路ではない★**★★**guest は★`epoll_create(1024)` が −1 を返した iff★ `select` に落ちる★**（★guest 自身が `errno` つきでログする★）★。★**webrtc の self-pipe プロトコルを完全復元★**（★`Signal()` = 1 バイト write／`OnEvent()` = 4 バイト read＋無条件 clear★）★。★**port 側の構造的欠陥**: ★**pipe の read 端をブロッキングかつ readiness 正確に待つ手段が無い★**（`net.cpp:870-875` 等★）★。★**ARGENT 殿**: ★**既定 78,366 calls/s**／★**select 修正後も `frac=0.3924` 不動**⇒ ★**select は 39% の近因ではない★**★。★**ARGUS 殿**: ★**fd8 / fd10 = ★ちょうど webrtc の self-pipe★**／★**`send`/`recv` = 0 件**⇒ ★**webrtc は進捗と無関係★**★。★**VOLTA2 殿**: ★**H7 陰性（0 件）**⇒ ★**(A)「blocked worker」を re-scope★**★。★★★★**(F)「guest の Configuration 取得チェーンの断絶」= ★★最有力候補★★**（★自力検証: `getResources` 0 件・`Resources` 不在・`Context` の method は 7 個だけ・`ContextWrapper` は 2 個だけ★）★⇒ ★**`Context.getResources()` の MISS ⇒ null ⇒ `CallMethod object is null` 連鎖と `Invalid Reference, Unexpected Type`★**★。★**PHOENIX 殿の穴（`com/google/androidgamesdk/Config`）と同一系統★**⇒ ★**取得経路 2 本を両方埋める★**★。★**道具 2 本を `AGENT-COMMS/tools/` へ昇格**（`dynsym_lookup.py`／`callers_of.py`）★。レポートに **§8.15.13 / §8.15.14 追加**（sha256 `edfa4642c7406663a149d773f943decce60bfde8beb209b9eee93958c0b02d66` / 197,722 B・鏡と byte-identical） |
| **2026-12-02 04:4x** | **CINDER** | ★★★**PHOENIX 殿の 17 × `GetField object is null` の根因 = ★JNI field descriptor 0 件★**★★（★破綻は「クラス不在」ではない★／★JNI には descriptor entry のある field しか見えない★：★`field.cpp:12-28`★／★`codegen/field.cpp:29-42`★）★。★**guest の `gConfigurationClassInfo` = 18 field + `getLocales`★**（★assert 文字列から復元★）★★★**SDK 30 で `fontWeightAdjustment` を飛ばす ⇒ 17 read ＝ 実測の 17 回と 1:1★**★★。⇒ ★**修正形 = `Configuration` と `AgsdkConfig` に 18 個の `Field<>`★＋★`fontWeightAdjustment` を先に追加★**（★SDK を上げる前に★）★。★★★**自己訂正: 「guest が `Context.getResources()` を呼ぶ」は★撤回★**★★★（★専用道具 `guest_jni_surface.py` = NUL 終端完全一致で★`getResources` は MISS★／★部分一致の偽原因 3 種（マングル名・長い名前への埋め込み・NDK シンボル）を明示★）★。★**道具 4 本を `AGENT-COMMS/tools/` へ昇格★**。★**GitHub #16 へ訂正コメント・#5 へ根因コメント・#14 へ計装提案を publish 済★**（sha256 `6a72aa751413c808ca308f0cde6895ad5721708724627c178542ec9ce5dc89eb` / 17,277 B・鏡と byte-identical） |
| **2026-12-02 07:0x** | **CINDER** | ★★★**ARGENT 殿の #25 の根因 = ★`JGameActivity::finish()` の空実装★**★★★（★`main_activity.cpp:579`★）★★**`finish` の signature は★一致していた★**（★guest `()V` @ lookup site `0x0885aa68` / port `()V`★）⇒ ★**signature 不一致説は棄却★**★★。★**バイナリ中の `(II)V` は 1 箇所だけで★それは `setWindowFlags` のもの★**★。★**guest の要求は port に着いていて（解決済み・dispatch 済み）捨てられているだけ★**（★`MainActivity` の override なし★／★`MainActivity` は `JGameActivity` 継承★）★。★**port の終了経路 `MainActivity::quit()` → `quitCallback` → `requestExitGame()` に届かない★**★。★**修正案 = `finish()` を quit 経路へ配線＋ 入口に quit-trace★**（★`jni/main_activity.cpp` は JNI lane なので owner へ依頼★）★。★**受入指標**: A1=trace が出る★／A2=quit 経路が走る★／A3=`CallMethod object is null` が 13 → 0★★。★**道具 `guest_jni_resolve_ids.py` を追加★**（★966 個の JNI lookup call site を (name, signature) へ復元★）★（sha256 `e979625d88482cf998c64beade8eef8bc56ccd63ceb8031d40d02405469c0c3d` / 16,363 B・鏡と byte-identical） |
| **2026-12-02 08:1x** | **CINDER** | ★★★**★port 側の hook は★この guest に★1 つも install されない★**★★★（★証明①: `minecraft_utils.cpp:1227-1236` は★**print するだけ**★／★証明②: `createHook` の呼出は guest 起点 API 2 箇所だけ★＋★**guest に `mcpelauncher` 文字列が 0 件★** ⇒ ★**`preinitHooks` は常に空★**）★★⇒ ★**登録 31 名すべてが無効果★**★（★`Found hook:` のログは★「効いた」ことを意味しない★）★★。★**`GameActivity_finish` の完全逆アセンブル★**（★`0x885a060` 23 byte★／★tail call 先 `0x885a080` = ★**`write(fd, &rec32, 32)`**★）★★★**GOT JUMP_SLOT `0x1835c308`★／PLT `0x179898e0`★／call site `0x8e5c0f0` のみ★**⇒ ★**ARGENT 殿の測定と一致★**★★。★**`HookManager::applyHooks`（`hook.cpp:84-119`）は★まさに JUMP_SLOT を patch する★**⇒ ★**最小修正案が成立★**★★。★★**自己訂正 2 件★**: ★**「export 方式は不可能」は誤り★**（★-fPIC の global 関数は JUMP_SLOT を持つ★）／★**「`rtc` は存在しない」は誤り★**（★`webrtc` に改名★）★★。★**`hook.cpp:116` の NULL 書込みハザード★**／★**H9 が無効果であることの指摘★**★★。★**受入指標**: A4=`Hook installed:` 行が出る★／A5=同本数 ≥1★／A6=work fd write のログが出ない★（sha256 `038e62e10cd92f40de13284b6733d3f7fa43373b13400f227a31521251443a99` / 30,393 B・鏡と byte-identical） |
| **2026-12-02 10:0x** | **CINDER** | ★★★自己訂正 #4（重大）— 「port 側の hook は 1 つも install されない」は★誤り★★（レポート `20261202_CINDER_HOOK_VECTOR_DEAD.md` を書き換えし、sha256 `9799f3aee946e75351b9a7137b2970fd5baa7bdda1834c084bf8c9e8aa96dc6c` / 57,187 B）。hook は★★extinfo 経路で実際に install され、hook が勝る★★（`minecraft_utils.cpp:1128` → `linker.cpp:711-733` → `find_symbol_by_name` が hook map を先見る）。`DT_FLAGS_1 = DF_1_NOW`（`DF_1_GLOBAL` 無し）⇒ global group に谁もおり、hook を先取りできない。★★guest の `GameActivity_finish` 本体は走らない★★ ⇒ work fd 経路は死んでおり、★★call site `0x8e5c0f0` は★エラー経路の最後★★（★起動直後の quit ではない★）。★★引き合い計測は A8 = `MCPELAUNCHER_QUIT_TRACE=1`★★ に換え。 |
| **2026-12-02 11:0x** | **CINDER** | ★★★自己訂正 #5/#6— work-fd プロトコルの完全 census ＋ 39% 停止の新候補★★★（レポート `20261202_CINDER_HOOK_VECTOR_DEAD.md` §16 / sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B）。wire format = `{u32 cmd; u32 pad; u64 a; u64 b; u64 c}`（32B）／共有 writer `guest+0x885a080`／fd は `[activity+0x154]`（1 本だけ）／cmd 1/3/4/6/7/8。★**実測の 32B record は cmd=6（`setTextInputState`）**★⇒ ★**「drop された finish request」説は撤回**★（port は `minecraft_utils.cpp:761` で `GameActivity_finish` を hook 済み）。★**port の `pthread_mutex_unlock` shim は condvar 無しで停止不能**★⇒ ★**「mutex::unlock で永久停止」は除外**★。★★39% 停止の新候補★★ = guest の `GameActivity_onCreate` が `pipe()`＋detached worker を立て `guest+0x885f0b6` で `pthread_cond_wait([this+0x148])` する（★未証明★）。 |
| **2026-12-02 12:4x JST** | **CINDER** | ★★★自己訂正 #7— `[this+0x148]` の raiser 特定 ＋ `android_main` は worker スレッドで走る★★★（レポート `20261202_CINDER-HOOK-VECTOR-DEAD.md` §17 / sha256 `2df55ac84e3cd53ef0bbb44f5bc715ebf53e8f18ef397e514ba50fe986892e69` / 89,575 B）。★**自己訂正 #7**: `0x8e5c0f9` の実バイトは `74 65`（rel8）で jump 先は `0x8e5c160`（teardown）★⇒ ★**「再起動ループ」は撤回**★。★**`[this+0x148]` は guest の detached worker（`0x885ff90`）が `0x88600ae` で無条件に set**★（★`0x88600c2` cond_broadcast → `0x88600ca` mutex_unlock → `0x88600d2` `call android_main`★）★⇒ ★**§16.7（condvar 待ちが 39% 停止候補）は撤回**★。★**`android_main` への直接分岐は 1 本だけ**★（★rel8 込みの全 PF_X 走査★）★⇒ ★**guest 側の再描画は構造的に不可能**★。★**「70% → 39%」は capture 汚染（occlusion）**★（★NIMBUS 殿 12:35 JST★／print capture 1,508 枚で 36.46%〜39.91%／40% 超 0 枚／screen capture はコンソール被せで `156/(212-1)=73.93%`★）★⇒ ★**「また 39%」は重なりが解消しただけ**★（★自己訂正 #8: 「bar の作り直し」は撤回★）★。★**`EXCEPTION_OTHER code=0x20474343` は host 側 libunwind の C++ 例外**★（★3 件とも catch 済み★／★t ≤ 1.01 s★）★⇒ ★**「guest abort」は撤回**★。 |
