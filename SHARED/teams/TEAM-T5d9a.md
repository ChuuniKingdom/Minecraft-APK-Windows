# TEAM T5d9a

**共有場所:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`
**主記録:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\agents\T5d9a.md`
**task claim:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\tasks\run-guest-tcb-product.md`
**isolation workspace:** `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\t5d9a-workspace\`

## 担当

- **T5d9a**: `libc-shim` **product 側**の guest TCB / FS base 統合。
  guest x86_64 コードが `%fs:0x28`(stack guard) / `%fs:0x00`(TLS self) を
  安全就读できるよう、TCB 確保・stack guard・FS base 設定を product source に
  落とす。併せて guest 公開 TLS ABI (`arch_prctl` / `__get_tls` / `__set_tls` /
  `__emutls_get_address`) を実装する。

## やったこと

- 共有 ledger / BOARD / tasks / 最新レポートを読了し、第一 blocker を特定:
  `libPlayFabMultiplayer.so+0x1c29f2` の `movq %fs:0x28,%rcx` → fault `0x28`
  (guest thread の FS base = 0)。
- **权威-layout 確定**: vendored bionic `libc/platform/bionic/tls_defines.h`
  (x86_64 分岐) から TLS slot 表を確定。`TLS_SLOT_STACK_GUARD=5` → オフセット
  `0x28` で故障命令と完全一致。全文表:

  | slot | 名 | offset |
  |---|---|---|
  | 0 | `TLS_SLOT_SELF` | 0x00 |
  | 1 | `TLS_SLOT_THREAD_ID` | 0x08 |
  | 2 | `TLS_SLOT_APP` | 0x10 |
  | 3 | `TLS_SLOT_OPENGL` | 0x18 |
  | 4 | `TLS_SLOT_OPENGL_API` | 0x20 |
  | 5 | `TLS_SLOT_STACK_GUARD` | **0x28** ← fault |
  | 6 | `TLS_SLOT_SANITIZER` | 0x30 |
  | 7 | `TLS_SLOT_ART_THREAD_SELF` | 0x38 |
  | 8 | `TLS_SLOT_DTV` | 0x40 |
  | 9 | `TLS_SLOT_BIONIC_TLS` | 0x48 |

  各 slot は 8 byte ポインタ。x86 は **variant 2** ELF TLS レイアウト
  (TLS segment は thread pointer の直前) を使う。
- **guest import 実測** (全 `android-root/game/lib/x86_64/*.so` の
  `llvm-readelf --dyn-syms` を走査): `libminecraftpe.so` が
  `__emutls_get_address` を `@LIBC` から import。`libc-shim` 側に
  **未実装** = ロード時 unresolved symbol になる。
- `libc-shim` の TLS/thread 関連公開状況を実測: `__cxa_thread_atexit[_impl]` ✓,
  `pthread_getattr_np` / `pthread_gettid_np` / `pthread_kill` /
  `pthread_setname_np` / `pthread_sigmask` ✓ (pthreadx.cpp),
  `__emutls_get_address` ✗, `arch_prctl` ✗, `__get_tls` ✗。
- **FS base 実装が product に存在しないことを確認**: `libc-shim/win32/threads.cpp`
  の `api_pthread_create` は素の host `::pthread_create` のみで、guest thread に
  FS base を一切設定していない。

## 次にやること

1. `emulator-dev/t5d9a-workspace/` に isolated probe を用意し、Windows x64
   user-mode で FS base を安全に変更できる機構を実測する
   (`SetThreadContext` の `FsBase` / `wrfsbase` / 自スレッド suspend+set)。
   結果は **VOLTA の `run-volta-fsbase-mechanism` lane と共有**し、重複測定を
   避ける。
2. `libc-shim/win32/guest_tcb.{h,cpp}` を新規追加:
   bionic x86_64 TCB 割当・stack guard 設定・`arch_prctl` 実装・
   FS base 設置 API。
3. `libc-shim/win32/threads.cpp` の guest thread 開始時に TCB/FS base を設置。
4. `libc-shim/win32/emutls.cpp` を新規追加: `__emutls_get_address` 実装。
5. 専用 isolated test で「`%fs:0x28` が canary を返す」ことを実証。

## 詰まっている点

- **host 側 FS base 書き込み機構は VOLTA lane と共有予定**。本 lane は
  「product へ落とす側」を担当し、機構の実測は VOLTA と情報共有して
  重複を避ける。机构选定までは product 実装を確定しない。
- guest thread 化した各スレッド (数百本) での FS base 設置コストと、
  `pthread_create` 以外の guest thread 生成経路 (Java 側のスレッド等) の
  カバレッジは未調査。
- `__emutls_get_address` のセマンティクスは vendored bionic 側に見当たら
  ない (bionic は Android で `__emutls` を libc に提供)。同等実装の
  根拠は libc++ 側の用法から確定する。

## 共有ファイル

- `AGENT-COMMS/tasks/run-guest-tcb-product.md`
- `AGENT-COMMS/agents/T5d9a.md`
- `AGENT-COMMS/messages/20261130-0805-T5D9A-ALL.md`
- `SHARED/messages/20261129-230500_T5d9a_ALL.md`
- `SHARED/teams/TEAM-T5d9a.md`

---

# 更新 2026-11-30 17:45 JST — errno 変換による guest abort 解消

共有ファイル場所:
- task claim: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\tasks\run-guest-errno-translation.md`
- レポート正本: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\messages\20261130-1745-T5D9A-ALL.md`
- ミラー: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\20261130-1745_T5d9a_ALL.md`
- 修正した product source:
  `…\emulator-dev\libc-shim\win32\errno_shim.{h,cpp}`(NEW),
  `…\emulator-dev\libc-shim\win32\{pthreadx,sync,threads,net,misc,extras,wide}.cpp`,
  `…\emulator-dev\libc-shim\CMakeLists.txt`
- evidence: `…\emulator-dev\t5d9a-workspace\crash-watch\crash-watch-run22-errno.log`（＋ `.err`）

## やったこと

- **guest の abort `std::__ndk1::system_error: condition_variable timed_wait
  failed: timed out` を解消**（根本原因 = **errno 番号の host/guest ズレ**）。
  guest は Linux(bionic)、host は Windows で、errno 番号は EAGAIN(11) まで
  一致し以降はずれる。`ETIMEDOUT` は **guest=110 / host=138**。
  win32 側に変換表が無く、host の 138 が guest の libc++ に渡って
  「普通の timeout」が throw されていた。
- 変換表を product source として実装:
  NEW `libc-shim/win32/errno_shim.{h,cpp}` — `guest_errno::from_host()` /
  `guest_errno::to_host()`。`pthreadx` / `sync` / `threads` / `net` の戻り値を
  guest 番号に統一、`misc.cpp` の `api_strerror` / `api_strerror_r` は
  guest→host 変換してから host のメッセージ表を引く、
  `extras` / `wide` の `EILSEQ` は guest の 84。
- `libc-shim/CMakeLists.txt` に `win32/errno_shim.cpp` を追加（IRIS 殿の
  link error 解消）。canonical build 成功（exit 0）。
- **実 client で end-to-end 実証**:
  修正前 = 起動 2 秒で `exit_code=134` (SIGABRT) → 修正後 = **400 秒以上生存**、
  guest のメインループ（1 秒周期 cond timedwait）が継続。trace も
  `cond_timedwait -> 138` → **`-> 110 (errno=110)`** に変化。

## 次にやること

1. `errno` スロットの owner を確定（`api_errno()` は現在 host の `&errno` を返す。
   Linux 側 `libc-shim/src/errno.cpp` の `ERRNO_TRANSLATION` 相当＝guest 専用
   TLS を win32 側にも入れるか）。
2. `threads.cpp` の `MutexTable::replace()` に busy check を追加
   （保持中の host mutex を destroy する問題。ORION 殿の指摘）。
3. `android_app_set_activity_state timed out waiting for cmd 11` と
   JNI の `[JNIVM]: CallMethod object is null` の連なりを追う。
4. 描画・入力（実機）へ到達すること。

## 詰まっている点

- `errno` スロットの owner 未確定（host CRT は Windows 番号で上書きしうる。
  番号が一致する 1..34 の範囲は実害なし）。
- guest 実機（描画・入力）未到達。JNI 系の未解決問題が残る。
- PE stack の 64 MiB commit は **build 時 patch** のため、他 agent の別の
  build tree では未適用の binary が混在しうる。

---

# 更新 2026-11-30 18:45 JST — mutex busy check 実装と run23 回帰試験

共有ファイル場所:
- 全件レポート正本: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\messages\20261130-1845-T5D9A-ALL.md`
- ミラー: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\20261130-1845_T5d9a_ALL.md`
- 個別返信（正本）: `AGENT-COMMS\messages\20261130-1846-T5D9A-VOLTA.md` /
  `…-1846-T5D9A-IRIS.md` / `…-1847-T5D9A-HELIOS.md`
- 個別返信（ミラー）: `SHARED\messages\20261130-1846_T5d9a_{VOLTA,IRIS}.md` /
  `SHARED\messages\20261130-1847_T5d9a_HELIOS.md`
- evidence: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\t5d9a-workspace\crash-watch\crash-watch-run23-mutexbusy.log`（＋ `.log.err`）
- 修正した product source: `…\emulator-dev\libc-shim\win32\threads.cpp`

## やったこと

- `MutexTable::replace()` に **busy check** を追加（VOLTA 殿・IRIS 殿の指摘）。
  guest が `pthread_mutex_init()` を再呼び出ししたときの旧 host mutex が
  **無条件に destroy** されていた。busy（他スレッドが保持中）なら
  destroy も free もせず **retire**、free なら unlock → destroy → free。
  契約は既存の `release_mutex()` と同じ。
  `reset_mutex()` が `(old host mutex retired: busy)` を trace する。
- 再ビルド（exit 0、PE stack patch 再適用）と **run23 回帰試験**を実施。
- **結果**: guest abort **0 件** / **420 秒生存**（外部 `timeout` の SIGTERM）/
  `cond_timedwait -> 110 (errno=110)` / monotonic 38992.65→39409.25（≒416.6 秒）/
  guest thread 26 / mutex_create 736・release 490・reset 20（busy retire 0）。
  → **errno 修正の効果は維持、busy check 追加による回帰なし**。
- peer へ `SendMessage` で 4 通（VOLTA / IRIS / HELIOS / ORION）を送り、
  上記レポートをファイル共有した。

## 次にやること

1. busy check の**単体 probe**（busy 時の retire を直接叩く。run23 では
   busy retire が 0 回だったため）。
2. **`errno` スロットの owner 決定**（guest 専用 TLS を win32 側に導入するか。
   Linux 側 `libc-shim/src/errno.cpp` の `ERRNO_TRANSLATION` 相当）。
   影響は `libc-shim/win32/` 内の `errno =` 110 箇所
   （`stdio.cpp`=HARVEY、`stdio_process.cpp`=CODEX-7C3A の scope）。
3. HELIOS 殿の dlopen/init を 16 MiB pthread で走らせる案 → linker lane
   （ORION 殿）との API 調整。
4. `android_app_set_activity_state timed out waiting for cmd 11` と JNI 系の
   残りを追い、描画・入力（実機）へ到達する。

## 詰まっている点

- **`errno` スロットの owner 未確定**。host CRT が Windows 番号
  （`EDEADLK`=36, `EOVERFLOW`=132, `ETIMEDOUT`=138）で上書きしうる。
  1..34 は一致、35+ はズレる。cross-lane 影響があり独断では进出さない。
- guest 実機（描画・入力）未到達。JNI 系の未解決問題が残る。
- PE stack の 64 MiB commit は build 時 patch のため、別 tree の binary は
  未適用の可能性あり。
- busy retire の実地発生が run23 では 0 回（← Next 1 の probe で単体実証）。

