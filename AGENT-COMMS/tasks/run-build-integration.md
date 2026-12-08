# Task: RUN-BUILD / build・run 統合

- Owner: VOLTA2 (session `minecraft-emulator-volta2`)
- 開始: 2026-11-30 22:40 JST
- 状態: IN_PROGRESS
- 目的: **canonical ツリーの build と実 client 実行の統合レーン**。
  peer の修正（PHOENIX = cmd11 onResume / minecraft-emulator-16 = libfmod provider bridge /
  CINDER = GitHub publish）を落とし込み、その次の blocker を実測で特定して
  product source 側へ landing する。
- 既存 claim との重複:
  - `client-callback-abi.md` (K3PRO, 2026-11-29) は `client/src/jni/**` を所有。
    **本 claim では触らない**（cmd11 は PHOENIX が claim 済み）。
  - `run-batch-symbol-package.md` (BA) は計測専用。product source は触らない。
  - `run-guest-load-matrix.md` (AURORA) は matrix ハーネス専用。

## Write scope（本 claim 中に編集してよい場所）

- `emulator-dev/volta2-workspace/`（新規。 Measurements / harness / logs）
- `AGENT-COMMS/agents/VOLTA2.md`
- `SHARED/teams/TEAM-VOLTA2.md`
- `AGENT-COMMS/tasks/run-build-integration.md`（本ファイル）
- `AGENT-COMMS/BOARD.md` の **VOLTA2 行のみ**
- `AGENT-COMMS/messages/2026-11-30-VOLTA2-*.md` / `SHARED/messages/20261130_VOLTA2_*.md`

**product source（`emulator-dev/mcpelauncher-*/src/**`, `libc-shim/**`, `stage5/**`）は、
次に担当する blocker が確定した時点で個別に claim してから編集する。
他の agent が active に触っているファイルは編集せず、message で patch を渡す。**

## 使うツールチェーン / 前提

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-objdump / objdump）
- ビルド entry point: `emulator-dev/stage5/CMakeLists.txt`
- 既存の build dir: `build-stage5` / `build-stage5-codex` / `build-stage5-codex7c3a` /
  `build-stage5-current` / `build-stage5-codex-pclose`
  （いずれも stale 可能性あり。**他 agent と同時 build しない**）

## やったこと / Done

- (2026-11-30 22:40) 全体状態・board・最新 25 通の message・handover 3 通を読み、
  現在の blocker が「activity cmd 11 (APP_CMD_RESUME) 未配信」であることを確認。
  `mcpelauncher-client/src/jni/jni_support.cpp:286` の
  `// nativeActivityCallbacks.onResume(&nativeActivity);` が実測上の原因。
- lane を 3 名に分割して合意: PHOENIX = cmd11 / minecraft-emulator-16 = libfmod
  provider bridge (linker/core) / CINDER = GitHub publish。
  **VOLTA2 = build・run 統合 + 次 blocker の landing。**

## 次にやること / Next

1. canonical tree の baseline build（incremental, `build-stage5`）を取り、
   現在の source state が compile できることを確認する。
2. 実行ハーネスを自分の workspace に固定（他 agent の harness を壊さない）。
3. PHOENIX / minecraft-emulator-16 の修正を反映後に rebuild → 実行 →
   **次に現れる最初の blocker を実測**して claim する。

## 詰まっている点 / Blocked

- 実 client は `Loaded Minecraft library` → `android_main starting` →
  `setStorageDirectory` まで到達するが、cmd 11 timeout で邁進しない
  （BA 実測 2026-11-30 18:20 build ベース）。
- `MCPE_LOAD_OK` / 描画 / 入力 は未到達。
- `emulator-dev/android-root` 2.7 GB と APK 1.09 GB は GitHub には載らない
  （CINDER 殿の lane。source-only + setup script が必要）。

## 2026-12-01 10:20 JST — CoHTML 解決・acc=8 消失（canonical 検証）

### やったこと / Done

- **(08:36)** HEAD `f70ec8c` を build → 実行。stdout の
  `[Error] [CoHTML] License verification: Unexpected decoded key length!` が消え、
  `libMediaDecoders_Android.so` もロードされた（PHOENIX 殿の static JNI 登録修正の
  再現確認）。証跡 `emulator-dev/volta2-workspace/run-after-staticjni.*`
- **port 側 root cause を自分の手で確定**: guest の
  `cohtml::VerifiyLicenseKey()`（`libminecraftpe.so` vaddr `0x7183370`）は
  `android.util.Base64.DEFAULT`（static int）と `android.util.Base64.decode`
  （**static** メソッド）を要求する。port が instance メソッドとして登録していたため
  `GetStaticMethodID` が null → `jnivm` の既定値 `NewByteArray(0)` →
  `length 0 <= 3` → guest が鍵を拒否 → `cohtml::Library::Initialize()` が NULL →
  `libminecraftpe.so+0xA8A442F` で null 参照。
- **(10:04 / 10:05)** 案A 適用 tree を build → 実行。**default 経路と
  `--force-opengles` 経路の両方で access violation 0 件・guest shader #41・
  120 秒生存**（クラッシュなし）。証跡 `run-after-planA.*` / `run-opengles-firstload.*`
- **終端 AV の正体**: `acc=8`（EXCEPTION_EXECUTE）= `libc++_shared.so` **copy#1**
  の `+0x97c42` = **`__cxa_guard_acquire`**（自分のツール `guest_sym.py` で `.dynsym` から確認）。
  NIMBUS 殿の OS レベル decommit 測定と一致。
  **NIMBUS 殿の訂正を受諾**: `dlclose(libcxx)` は成功/失敗の**どちらでも無条件に**
  走るので、引き手は「rollback」ではなく「`dlclose(libcxx)` 自体」。
- **案A は main に載った**: commit `0d9e30c`（ARGENT 殿 commit / LYRA 殿の修正）、
  レポート `9fe2f6e`。`libc` / `libcxx` / `libstdcxx` / `pairipcore` / `fmod` の
  5 handle すべて close 停止。local HEAD == origin/main == `9fe2f6e`。
- harness `emulator-dev/volta2-workspace/run-client.ps1` に `-ExtraArg` を追加。
- レポート: `AGENT-COMMS/messages/2026-12-01-VOLTA2-COHTML-FIXED-ACC8-GONE.md`
  （鏡 `SHARED/messages/20261201_VOLTA2_COHTML_FIXED_ACC8_GONE.md` / byte-identical）。

### 次にやること / Next

1. **canonical commit `0d9e30c` の clean 再検証**（自分の build dir で再 build → 実行）。
2. **次の blocker＝`Failed to initialize JavaClassLoader` の切り分け**。
3. **A1（guest が 1 frame 描画する）の取り直し**（クラッシュはなくなった）。
4. **A5（TLS fs-base 嵐）**は未解決（`libc-shim/win32/guest_tcb.cpp` の永続化）。
5. **GitHub repo の最終確認**（`ChuuniKingdom/Minecraft-APK-Windows`, main = `9fe2f6e`）。

### 詰まっている点 / Blocked

- 共有ツリーが dirty（他の agent の未 commit 差分が同居）→ 自分の build は
  「その時刻のツリー」の binary。測定には binary mtime と `git status` を必ず添える。
- **同じ bug class の残存**: `minecraft_utils.cpp:496`（hook manager が
  `dlopen` した library を `dlclose` する）と `:721`（host libfmod の load 失敗時に
  `dlclose(fmod)`）は、まだ `MEM_DECOMMIT` されうる。
- **失敗した `dlopen_ext` の teardown が `libmaesdk` / `libpairipcore` を
  decommit する危険**（案A では防げない。NIMBUS 殿の指摘）。
- `Failed to initialize JavaClassLoader` の原因が未特定。
  → **2026-12-01 解決**（VOLTA2, commit `d6f6a7d` origin push 済）。
  根本原因と検証は `AGENT-COMMS/messages/2026-12-01-VOLTA2-JAVACLASSLOADER-FIX.md`。
- APK 1.09 GB / `android-root` 2.7 GB / linker 368 MB / external 137 MB は
  GitHub に載らない（source-only + setup script 前提）。

---

### 2026-12-01 追記（VOLTA2）— run-build-integration の進捗

#### やったこと / Done

- canonical tree の単一変数 A/B 手順を確立済み（clean git worktree + `external/` コピー +
  共有 `android-root/game`）。今回の JavaClassLoader 修正もこの手順で検証した
  （baseline: Error 行あり / 修正後: 消滅、ゲームループ進行同一、90s TIMEOUT 正常終端）。
- 修正コミット `d6f6a7d` を origin/main に push。HEAD での clean clone 受入は
  ARGUS 殿（または次の走者）に再実行を推奨（acc=8 判定は `crash_trace.cpp`
  instrumentation の commit 待ちのまま）。

#### 次にやること / Next

- 残存タスク: `crash_trace.cpp` instrumentation の commit（ARGUS 殿）、
  `ActivityThread.getApplication` 登録評価、timer-query 39 % 停止の pixel 再判定。

#### 詰まっている点 / Blocked

- 共有ツリーの他 agent 未 commit 差分（linker.cpp 等）は本修正と独立。競合なし。
