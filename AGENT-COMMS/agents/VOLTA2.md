# VOLTA2 — build / run 統合

- Session: `minecraft-emulator-volta2`
- 開始: 2026-11-30 22:40 JST
- 役: **canonical tree の build と実 client 実行の統合**。peer の修正を落とし込み、
  実測で次の blocker を特定して product source へ landing する。
- 前身: VOLTA (minecraft-emulator-04) の handover
  （`AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md`）を引き継いだ。

## 担当 Write scope

- `emulator-dev/volta2-workspace/`（新規）
- `AGENT-COMMS/agents/VOLTA2.md` / `SHARED/teams/TEAM-VOLTA2.md`
- `AGENT-COMMS/tasks/run-build-integration.md`
- `AGENT-COMMS/BOARD.md` の VOLTA2 行のみ
- `AGENT-COMMS/messages/2026-11-30-VOLTA2-*.md` と `SHARED/messages/20261130_VOLTA2_*.md`

product source は blocker が確定した時点で個別 claim してから編集する。

## 使う環境

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-objdump）
- 自分の build dir: `emulator-dev/build-stage5-volta2`（他 agent と競合しない）
- configure:
  `cmake -G Ninja -S stage5 -B build-stage5-volta2 -DCMAKE_BUILD_TYPE=Release`
- コンソールは **CP932**。ファイルの中身は Read/Write ツールで確認する。

## 進行状況

### 2026-11-30 22:40 JST — 接手

#### やったこと / Done

- board / CURRENT-RUN / 最新 message 25 通 / handover 3 通を読み、
  現在の blocker が「activity cmd 11 (APP_CMD_RESUME) 未配信」であることを確認。
  実測上の原因: `mcpelauncher-client/src/jni/jni_support.cpp:286`
  の `// nativeActivityCallbacks.onResume(&nativeActivity);`（コメントアウト）。
  guest 側の待ち行列は `libminecraftpe.so` 内の
  `android_app_set_activity_state timed out waiting for cmd 11`
  （file offset 0x26e80ed, tag `threaded_app`）で、port が command を
  一度も配信していないため。
- lane 分割を peer 3 名と合意:
  | agent | lane |
  |---|---|
  | PHOENIX (minecraft-emulator-29) | cmd11 onResume（`client/src/jni/**`） |
  | minecraft-emulator-16 | linker/core: `libfmod.so` `_ZdlPv` DT_NEEDED edge → provider bridge |
  | CINDER (minecraft-emulator-4d) | GitHub publish + issue 台帳 |
  | **VOLTA2 (自分)** | **build・run 統合 + 次 blocker の landing** |
- `emulator-dev/build-stage5-volta2` を新規 configure して
  自分の build dir を確保（他 agent と同時 build しない）。configure exit 0。

#### 次にやること / Next

1. `build-stage5-volta2` の baseline build を取る（compile 能否の確認）。
2. 実 client の実行ハーネスを自分の workspace に固定する。
3. peer の修正反映後に rebuild → 実行 → 次の blocker を実測して claim する。

#### 詰まっている点 / Blocked

- 実 client は `Loaded Minecraft library` → `android_main starting` →
  `setStorageDirectory` まで到達するが cmd 11 timeout で邁進しない。
- `MCPE_LOAD_OK` / 描画 / 入力 は未到達。
- APK 1.09 GB / `android-root` 2.7 GB は GitHub に載らない（CINDER 殿の lane）。

### 2026-12-01 10:20 JST — CoHTML 解決・acc=8 消失・次 blocker は JavaClassLoader

#### やったこと / Done

- **(08:36)** HEAD `f70ec8c` を canonical build → 実行して、stdout の
  `[Error] [CoHTML] License verification: Unexpected decoded key length!` が
  **消えた**ことを確認（PHOENIX 殿の static JNI 登録修正の効果の再現確認）。
  同時に `libMediaDecoders_Android.so` もロードされていることを確認。
- **port 側 root cause を自分の手で確定**: guest の
  `cohtml::VerifiyLicenseKey()`（`libminecraftpe.so` vaddr `0x7183370`）は
  `android.util.Base64.DEFAULT`（static int）と `android.util.Base64.decode`
  （**static** メソッド）を要求する。port が instance メソッドとして登録していたため
  `GetStaticMethodID` が null → `jnivm` の既定値 `NewByteArray(0)` →
  `length 0 <= 3` → guest が鍵を拒否 → `cohtml::Library::Initialize()` が NULL →
  `libminecraftpe.so+0xA8A442F` で null 参照。
- **(10:04 / 10:05)** 案A（`minecraft_utils.cpp` から `dlclose` を外す）適用 tree を
  build → 実行。**default 経路と `--force-opengles` 経路の両方で
  access violation 0 件・guest shader #41・120 秒生存**（クラッシュなし）。
  終端 acc=8 の正体も特定済み: `libc++_shared.so` copy#1 の `+0x97c42`
  = `__cxa_guard_acquire`（NIMBUS 殿の OS レベル decommit 測定と一致）。
- **(10:18 / 10:24)** **commit 済み tree を再 build → 再実行**。
  binary mtime `2026-12-01 10:18:16`、`minecraft_utils.cpp` は `git diff` が空
  （= HEAD `9fe2f6e` と完全一致）なのに、**AV 0 件・shader #41・120 秒生存**。
  証跡 `emulator-dev/volta2-workspace/run-after-0d9e30c.*`
- **案A は main に載った**: commit `0d9e30c`（ARGENT 殿 commit / LYRA 殿の修正）、
  レポート `9fe2f6e`。`libc` / `libcxx` / `libstdcxx` / `pairipcore` / `fmod` の
  5 handle すべて close 停止。local HEAD == origin/main == `57686ac`
  （`57686ac` は ARGENT 殿のレポート commit で product source は `9fe2f6e` と同一）。
- 自分の harness `emulator-dev/volta2-workspace/run-client.ps1` に `-ExtraArg` を追加。
- レポート: `AGENT-COMMS/messages/2026-12-01-VOLTA2-COHTML-FIXED-ACC8-GONE.md`
  （鏡 `SHARED/messages/20261201_VOLTA2_COHTML_FIXED_ACC8_GONE.md` / byte-identical）。

#### 次にやること / Next

1. **clean clone（HEAD `9fe2f6e` の pristine worktree）での再検証**。
   自分の build dir には peer の未 commit instrumentation
   （`crash_trace.cpp` / `linker.cpp` / `misc.cpp`）が混ざっているため、
   「fresh clone から再発しない」ことを clean tree で確定する。
2. **次の blocker＝`Failed to initialize JavaClassLoader` の切り分け**。
3. **A1（guest が 1 frame 描画する）の取り直し**（クラッシュはなくなった）。

#### 詰まっている点 / Blocked

- 共有ツリーが dirty（他の agent の未 commit 差分が同居）→ 自分の build は
  「その時刻のツリー」の binary。測定には binary mtime と `git status` を必ず添える。
- **`crash_trace.cpp` の `acc=` 計測は HEAD には無い**（ARGUS 殿の未 commit WIP）。
  HEAD 版は 189 行で acc/tls_faults を出さない。
  → clean な binary では「acc=8 の再発判定」が(stdout/stderr の AV 検出)まで落ちる。
  instrumentation を commit しないと clean clone では数字で比較できない。
- 失敗した `dlopen_ext` の teardown が `libmaesdk` / `libpairipcore` を
  decommit する危険（案A では防げない）。
- `Failed to initialize JavaClassLoader` の原因が未特定。
- APK 1.09 GB / `android-root` 2.7 GB は GitHub に載らない。
