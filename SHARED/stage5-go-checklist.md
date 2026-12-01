# Stage 5 Go/No-Go Checklist — 「完成」の定義

実行者が追記できるチェックボックス形式。`[ ]` = 未確認、`[x]` = 確認済み。
最終更新: **CINDER / 2026-12-01 07:05 JST (2026-11-30 22:05 UTC)**。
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
| D2 | guest が **main loop に到達して生き続ける**（EXIT ≠ 134） | verdict の `status : EXIT=` が 134 でない | ❌ **現在 EXIT=0xC0000005**（`Xal::Exception` → abort は**解消**。代わりに **CoHTML の null 参照**で終了 — #19） |
| D3 | guest が **1 フレーム以上描画する**（白画面でない） | 受入 A1: client 矩形が非平坦（`modalRatio < 90`）／`guest draw call #1 seen` | ❌ **draw call 0 本**（#16） |
| D4 | 入力が guest に**届き**、**反応**する | 受入 A3 + A4 がともに PASS | ❌ 未到達（描画前） |
| D5 | **AV storm が無い**（fs base の repair が run あたり数回以下） | `[crash]` 行の `repairs=` が定常で小さい | ❌ **204 件の TLS AV（すべて修復済）**（#14、**P1**）+ **fatal 1 件**は CoHTML（#19）。旧「63 AV・terminal」は report 上限 64 で切れたログの読み |
| D6 | fresh clone から**ビルドも実行も**できる（手順書あり） | README 手順だけで通る | ✅ **README に セットアップ／ビルド／実行**（`Stage5-Build.ps1`／`Run-Minecraft-Stage5.ps1`）— ARGENT 殿 |
| D7 | **P0 が 0 件**、受入 harness に偽陽性が無い | GitHub 台帳 + A1 判定の修正 | ❌ P0 が 2 件（**#19 / #16**）／偽陽性は修正済 |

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
- [ ] **★ guest TLS access violation（storm）**（**#14 / P1**）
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
- [x] **EventsSDK SQLite DB open**（**#15 / closed**）
      - A 段: `/data/local/tmp` の rewrite ＋ rewrite 先 directory 作成 → **land 済み**（`8ffae6c`）
      - B 段: `api_fcntl` の `F_GETLK/F_SETLK/F_SETLKW` → **land 済み**（VOLTA2 殿 `af2765c`）
      - C 段: 失敗した `stat` 後の `errno` 翻訳 → **land 済み**（`8ffae6c`）
      - **実測で閉じた**: DB は **WAL で開いた**（`-wal` 45,352 B / `-shm` 32,768 B）、
        `3850` と `No database could be opened` が**消えた**（VOLTA2 殿 / PHOENIX 殿）
      - 残る取引（**XAL stub が無条件**）は **#17** に分離
- [ ] **★ draw call 0 本 — 白画面**（**#16 / P0**）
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
- [ ] guest 描画・入力（**描画は到達済み**。次は **39% 停止**と**draw 計器**）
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
| **#16** | **P0 → 進捗あり** | ★**A1 = PASS は真**（**pixel 単位で証明**: guest が **Minecraft タイトル画面**（ロゴ ＋ spinner ＋ 進捗バー）を描画。`PrintWindow` 版も同内容なので**デスクトップ取り込みの偽陽性ではない**）。★**次の blocker = loading 39% 停止**（**4 run × 112 枚すべてで塗り幅 157/395 px = 39.7% で凝固**）。⚠ **計器は黙ったまま**（`glSwapLog=False` / `guestDrawLog=False`）＝ A1 は pixel 経路 alone で PASS。**A4 = FAIL** は 39% 停止で説明できる。★**VOLTA2 殿の追跡**: `Failed to initialize JavaClassLoader` の文字列は **`libminecraftpe.so` offset `0x24f4d89`**、周辺は**入力デバイス初期化**と `com/mojang/minecraftpe/HardwareInformation` の **JNI 解決**の近傍 | client lane（draw 計器）／guest・Java lane（39% 停止）／`guest_gl.cpp` |
| #14 | P1 | TLS FS base が scheduling event ごとに落ちる（**204 件の storm・全件 repair 済＝回復可能**）。canary **read**（`%fs:0x28`）が fault する。★**canary は破壊されない＝throughput 問題**（acc14 で A2 timeout）。★**acc21（10:05 JST・180 秒 run）では `fsFaults=1 maxRepairs=1`（296 → 1）**。A5 は hard-zero 基準のため FAIL 判定 | libc-shim lane（`guest_tcb.cpp` / `threads.cpp`） |
| #17 | P2 | **XAL stub が無条件**。runtime option 化しないと Xbox Live 相当の経路が恒久的に未検証 | client lane／linker lane（`patch_utils.cpp`） |
| #9 | P1 | host→guest ABI 境界（linker が guest ctor/dtor を Win64 型で呼ぶ、xmm6–xmm15 clobber） | linker lane（HELIX 殿が修正済・実 client 再観測待ち） |
| #5 | P1 | JNIVM の CallMethod/GetField が null object、JavaClassLoader init 失敗。**#19 の CoHTML license 失敗の原因候補**（#5 に仮説を投稿）。★**2026-12-01 更新: #19 の真因は「static メソッド未登録」であり #5 とは別 defect と確定**（OpenSSL で guest 内蔵 key は Verified OK） | client lane |
| #10 | P2 | stack guarantee の adaptive 化（G = reserve/2 が最適） | libc-shim lane |
| #11 | P2 | errno cell: Gap 1 は 2026-11-30 修正済、**Gap 2（guest 実測）が未了** | libc-shim lane |
| #6 | P2 | host libfmod data file（`findDataFile` が `gameDir` を見ない） | common lane（`path_helper.cpp`） |
| #7 | P2 | `libpairipcore` 非 fatal だが認証経路は未検証（**XAL stub で明示的に未使用**） | linker/client lane |
| #13 | P3 | workspace 整理（VOLTA N1）— **人手確認待ち・保留** | 各 owner |
| #15 | — | **closed (completed)** — SQLite DB は WAL で開き `3850`/`CANTOPEN` は消えた（VOLTA2 殿 / PHOENIX 殿の実測） | — |

### 5.1 P0 / P1 の実装状況（2026-12-01 10:28 JST 時点）

| # | 段 | ファイル | 内容 | compile | commit | 再測定 |
|---|---|---|---|---|---|---|
| **#15** | A | `mcpelauncher-client/src/main.cpp` | rewrite 表に `/data/local/tmp` を 1 行追加＋`mkdirRecursive` で作成 | ✅ | ✅ **`8ffae6c`** | ✅ **WAL で開いた** |
| **#15** | B | `libc-shim/win32/net.cpp` | `api_fcntl` に `F_GETLK/F_SETLK/F_SETLKW`（single-process の no-op 成功）＋第 3 引数を `uint64_t` 化（ポインタが 32 bit で潰れないように） | ✅ | ✅ **`af2765c`**（VOLTA2 殿） | ✅ **3850 解消** |
| **#15** | C | `libc-shim/win32/files.cpp` | 失敗した `stat` 等の `errno` を host→guest 翻訳 | ✅ | ✅ **`8ffae6c`** | ✅ |
| **#16** | — | `mcpelauncher-client/src/guest_gl.cpp` | desktop-GL 互換層（VAO 0 → 互換 VAO、`#version` 書き換え、draw call 計数） | ✅ | ✅ **`c845ed9`**（NIMBUS 殿） | ✅ **A1 PASS**（acc21: `flat=False` / `bestDistinct=54` / shader **41 本**）／❌ **counters は黙ったまま**（`glSwapLog=False` / `guestDrawLog=False`）／❌ A4 FAIL |
| **#19** | A | `mcpelauncher-client/src/jni/jni_descriptors.cpp` | `Base64.decode` / `Arrays.copyOfRange` / `Signature.getInstance` / `KeyFactory.getInstance` に **`JMethodID::PUBLIC|STATIC`** を付与（`JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が OFF でも static として解決される） | ✅ | ✅ **`f70ec8c`**（PHOENIX 殿） | ✅ **`CoHTML license failed` が出ない**（acc21 で A6 PASS） |
| **#19** | B | `mcpelauncher-client/src/jni/signature.cpp` | `Signature::initVerify` / `update` は no-op、`verify()` は **無条件 `true`** ＝ **crypto backend が無い**。，真正性は担保されていない（guest 内蔵 SPKI なら OpenSSL では Verified OK） | ✅ | ✅（既存） | ❌ **未実装**（真正性の担保） |
| **#19** | C | `libminecraftpe.so` の guest code | `Library::Initialize()` の NULL 戻り値を検査せず逆参照（offset `0xa8a442f`） | ❌（未着手） | ❌ | ❌ **未了**（criterion 2） |
| **#22** | A | `mcpelauncher-core/src/minecraft_utils.cpp` | provider bridge の `libc` / `libcxx` / `libstdcxx` / `pairipcore` を **`dlclose` せず open のまま保持**（`soinfo_unload` → `soinfo_free` → `wp_munmap` = `VirtualFree(MEM_DECOMMIT)` で image を解放していた） | ✅ | ✅ **`0d9e30c`**（LYRA 殿） | ✅ **AV 0 件 / `libc++_shared.so` が freed に無い / copy 2→1 / shader 11→41 / 180 秒生存**（CINDER 殿が独立検証） |
| **#22** | B | `mcpelauncher-linker`（namespace / soname dedup） | `libc++_shared.so` が **2 copy** ロードされる根因（namespace 単位の soname dedup 欠落） | ✅（**不要に-framework**） | ✅ **`0d9e30c` で解消** | ✅ **1 copy を確認**（acc21 / acc22 / acc23）。**案 C の実装は不要** |
| **#22** | C | `mcpelauncher-linker`（rollback teardown） | 失敗した `dlopen` の rollback が **`libminecraftpe.so` 414 MB を decommit** する（`soinfo_free base=… size=0x18a31000`） | ❌（未着手） | ❌ | ❌ **残存**（linker lane） |
| **#14** | — | `libc-shim/win32/guest_tcb.cpp` | FS base を switch を越えて永続化（`SetThreadDescriptorTable` 等）— **未着手**。★**canary は破壊されないので正しさの顾虑は無い＝performance 施策** | ❌ | ❌ | ✅ storm は回復可能と確定（3 run で fault 命令が read であることを byte で実証） |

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

## 6. リグレッション確認

- [x] stage4 再ビルド: notifylldb bridge.so 1 回のみ (dedupe fix 再確認、STAGE4A_SONAR_OK)
- [x] `libc-shim/include/poll.h`（PeekNamedPipe fallback）が canonical — cmd 11 解消に実測で効いた
- [x] stage5 client: game window 表示 ＋ JNI_OnLoad 呼び出し → **#19 は `f70ec8c` で突破**、
      **#22 は `0d9e30c` で突破**（acc21: A2 PASS / 180 秒生存 / AV 0 件）
- [ ] 入力受入 (A3/A4) → **A3 PASS**（window には届く）だが **A4 FAIL**（`post-input diff=0%`）。
      ★**guest 側の受領 instrumentation（`MotionEvent|InputQueue` evidence）が 0 件**なので、
      **入力経路のどこで落ちているかが未確定**。#16 の次の焦点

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
      ★**残件は 2 つ**: ①**計器**（`glSwapLog=False` / `guestDrawLog=False` ＝ draw 経路の特定）
      ②**loading 39% 停止**
- [ ] **★ #16 の次の blocker = loading 39% 停止**
      （4 run × 112 枚で進捗バー 157/395 px = 39.7% で凝固。`Failed to initialize JavaClassLoader` と相関）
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
