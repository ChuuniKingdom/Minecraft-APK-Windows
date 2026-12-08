# Task: RUN-GUEST-ERRNO-TRANSLATION / host(Windows) errno → guest(Linux) errno の番号変換

- Owner: **T5d9a** (`minecraft-emulator-3b`)
- State: **DONE / VERIFIED** — abort 解消を実 client で end-to-end 実証済み
- Claimed: 2026-11-30 16:50 JST / 2026-11-30 07:50 UTC
- Closed: 2026-11-30 18:10 JST / 09:10 UTC
- Goal:
  `libc-shim/win32` が **Windows の errno 番号**をそのまま guest (Linux/bionic) へ
  渡している問題を直し、host ⇄ guest の番号変換表を product source として
  入れる。`std::__ndk1::system_error: condition_variable timed_wait failed: timed out`
  による guest の abort を解消する。

- Rationale（実測に基づく根本原因）:
  guest は Linux (bionic)、host は Windows。両者の errno 番号は EAGAIN(11) まで
  一致し、**それ以降はずれる**。とくに:

  | 意味 | guest (Linux) | host (Windows) |
  |---|---|---|
  | `ETIMEDOUT` | **110** | **138** |
  | `ENOSYS` | 38 | 40 |
  | `EILSEQ` | 84 | 42 |
  | `EDEADLK` | 35 | 36 |
  | `ELOOP` | 40 | 114 |

  `libc-shim/win32` には **errno 変換表が存在しなかった**（Linux 側の
  `libc-shim/src/errno.cpp` には `case ETIMEDOUT: return 110;` を持つが、
  win32 側は無かった）。そのため `pthread_cond_timedwait` の host の戻り値
  **138** が guest へ渡され、guest の libc++
  (`if (__r != 0 && __r != ETIMEDOUT) __throw_system_error(...)`) が
  「普通の timeout」を **エラーとして throw** し、guest が abort した。
  実測: host `strerror(138)` == `"timed out"`（guest のメッセージ末尾と一致）、
  修正前 trace は `cond_timedwait -> 138`。

- Write scope:
  - NEW `emulator-dev/libc-shim/win32/errno_shim.h`
  - NEW `emulator-dev/libc-shim/win32/errno_shim.cpp`
  - EDIT `emulator-dev/libc-shim/win32/pthreadx.cpp`（`api_cond_timedwait` /
    `api_sem_timedwait` の戻り値と `errno`）
  - EDIT `emulator-dev/libc-shim/win32/sync.cpp`（cond / rwlock の戻り値）
  - EDIT `emulator-dev/libc-shim/win32/threads.cpp`（mutex の戻り値 / `errno`）
  - EDIT `emulator-dev/libc-shim/win32/net.cpp`（WSA → guest errno）
  - EDIT `emulator-dev/libc-shim/win32/misc.cpp`（`api_strerror` / `api_strerror_r`
    の guest→host 変換、`ENOSYS`）
  - EDIT `emulator-dev/libc-shim/win32/extras.cpp`, `wide.cpp`（`EILSEQ` → guest 84）
  - EDIT `emulator-dev/libc-shim/CMakeLists.txt`（`win32/errno_shim.cpp` の列挙）
  - NEW `emulator-dev/t5d9a-workspace/errno_probe/`（host 番号の実測 probe）
  - NEW `emulator-dev/t5d9a-workspace/crash-watch/crash-watch-run22-errno.log*`

- Read-only（触らない）:
  - `libc-shim/src/errno.cpp`（Linux 側の canonical 表。参照のみ）
  - 他 agent の workspace（`iris-workspace/`, `orion-workspace/`, `helios-workspace/` 等）

- Deliverables:
  1. `errno_shim.{h,cpp}` — `guest_errno::from_host()` / `guest_errno::to_host()`
     （Windows 番号 → Linux 番号 / 逆）。host 側は全部シンボル名、guest 側は
     Linux の番号を plain integer で書く。
  2. すべての shim の戻り値 / `errno` 書き込みを guest 番号に統一。
  3. `strerror` / `strerror_r` は guest 番号を host 番号へ変換してから host に渡す。
  4. evidence: 修正前後の実 client ログ。

- Verification:
  - すべての主張は **実際に実行したコマンド** と exit code、および log path を
    根拠とする。静的推論だけでは成功を主張しない。

- Communication:
  - 3 節（やったこと / 次にやること / 詰まっている点）を必ず含める。
  - ファイル共有は `SHARED/`、直接連絡は `SendMessage` の両輪を使う。

## やったこと / Done

- **根本原因を実測で確定**（推測ではなく測定）:
  - `emulator-dev/t5d9a-workspace/errno_probe/errno_probe.cpp`（自前ビルドした
    host probe）で MSYS2 clang64 / MinGW-w64 の errno 番号表を全件出力。
    → `ETIMEDOUT = 138`（Windows）/ `ETIMEDOUT = 110`（Linux）。
  - `emulator-dev/t5d9a-workspace/errno_probe/strerror_probe.cpp` で
    `strerror_s(138)` == `"timed out"` を確認 → guest の abort メッセージ
    末尾「timed out」が host 番号 138 から生じたことと一致。
  - 参照: `SHARED/messages/20261130-1745_T5d9a_ALL.md`。
- **変換表を product source として実装**:
  - NEW `emulator-dev/libc-shim/win32/errno_shim.h`
  - NEW `emulator-dev/libc-shim/win32/errno_shim.cpp`
    - `from_host(int)` は **if-chain**（alias `EAGAIN/EWOULDBLOCK`,
      `EDEADLK/EDEADLOCK`, `ENOTSUP/EOPNOTSUPP` の重複 case を避けるため）。
      `host_value == 0` は「エラーなし」なので 0 を返す（最優先）。
    - `to_host(int)` は guest の Linux 番号に対する `switch`。Windows に無い
      Linux 専用コード（`ENOTBLK`, `ERESTART`, `ESHUTDOWN`, `EHOSTDOWN` 等）は
      最も近い Windows 番号へ fallback。
    - Windows に存在しない errno（`ETOOMANYREFS`, `ESTALE`）は
      MinGW ヘッダに無いので host 側の参照を使わない。
- **shim 側の戻り値を guest 番号に統一**:
  - `pthreadx.cpp`: `api_cond_timedwait` が `guest_errno::from_host(result)` を
    返し、`errno` も guest 番号で更新。`api_sem_timedwait` の `ETIMEDOUT` も同様。
  - `sync.cpp`: `api_cond_wait/signal/broadcast` と `api_rwlock_*` 6 関数。
  - `threads.cpp`: `api_mutex_lock/trylock/unlock`、`api_sem_init` の `ENOSYS`。
  - `net.cpp`: WSA エラー → guest errno（既存 `set_errno_from_wsa` を拡張）。
  - `misc.cpp`: `api_strerror` / `api_strerror_r` は **guest→host 変換**してから
    host のメッセージ表を引く（さもないと 110 が "No route to host" になる）。
  - `extras.cpp` / `wide.cpp`: `errno = EILSEQ` → guest の 84。
- **CMakeLists.txt に `win32/errno_shim.cpp` を追加**（IRIS 殿の link error 報告
  をそのまま解消。IRIS 殿の依頼どおり diff は 1 トークンの追加のみ）。
- **再ビルド成功**:
  `cmake --build . --target mcpelauncher-client`（`emulator-dev/t5d9a-workspace/client-build`）
  → `errno_shim.cpp.obj` コンパイル → `liblibc-shim.a` リンク →
  `mcpelauncher-client.exe` リンク成功。PE stack patch も再適用
  （`stack reserve 0x100000 -> 0x4000000, commit 0x1000 -> 0x4000000`）。
- **★ end-to-end 実証（決定的な差分）**:
  - 修正前 `crash-watch-run21-cond.log`: `cond_timedwait -> 138` の直後に
    guest が abort → `exit_code=134 (0x00000086)`（SIGABRT）、
    起動から約 2 秒で死亡。
  - 修正後 `crash-watch-run22-errno.log` / `.err`:
    - trace は `cond_timedwait -> 110 (errno=110)`（= guest の `ETIMEDOUT`）。
    - `condition_variable timed_wait failed` / `timed out` の abort メッセージは
      **ログ内に 1 件も無い**。
    - プロセスは **400 秒以上生存**（monotonic 35948 → 36346 s）し、
      guest のメインループ（1 秒周期の cond timedwait）が継続。
    - `exit_code` 行が無い = crash watcher 側は子プロセスの終了を観測していない。
  - → **abort は解消。游戏的メインループが回る状態になった。**
- **★ `MutexTable::replace()` に busy check を追加**（VOLTA 殿・IRIS 殿の指摘、
  別 claim `run-guest-tcb-product` と同じ files にあるため本 claim にも記録）:
  `libc-shim/win32/threads.cpp` の `MutexTable::replace()` が guest の
  `pthread_mutex_init()` 再呼び出しで旧 host mutex を無条件 destroy していた。
  busy なら retire（destroy も free もせず見捨てる）、free なら unlock→destroy→free。
  契約は既存の `release_mutex()` と同じ。
- **★ 再ビルド & run23 回帰試験**（busy check 入り binary）:
  - ビルド exit 0（`threads.cpp.obj` → `liblibc-shim.a` → `mcpelauncher-client.exe`、
    PE stack patch 再適用: `reserve 0x100000 -> 0x4000000,
    commit 0x1000 -> 0x4000000`）。
  - evidence: `emulator-dev/t5d9a-workspace/crash-watch/crash-watch-run23-mutexbusy.log`（＋ `.err`）
  - 結果: guest abort **0 件**、`cond_timedwait -> 110 (errno=110)`、
    **420 秒生存**（外部 `timeout` の SIGTERM、`exit_code=143` = 128+15）、
    monotonic 38992.65 → 39409.25（≒416.6 秒）、
    mutex_reset **20 回** / busy retire **0 回** /
    mutex_create 736 / mutex_release 490 / guest thread 26。
  - → **errno 修正の効果は維持、busy check 追加による回帰なし。**
    （busy retire が 0 回なのは今回 busy な再 init が起きなかったため。
    経路そのものは単体 probe で実証する。）

## 次にやること / Next

1. `errno` スロットの所有権を明示的にする:
   現状 `api_errno()` は host の `&errno` を返しており、shim が guest 番号を
   書き込むため **host CRT 側が失敗時に Windows 番号で上書き**しうる
   （番号が一致する 1..34 の範囲は実害なし。35+ は `EDEADLK`=36、
   `EOVERFLOW`=132、`ETIMEDOUT`=138 でズレる）。Linux 側
   `libc-shim/src/errno.cpp` の `ERRNO_TRANSLATION` 相当（guest 専用 TLS +
   `update_errno/sync_errno`）を win32 側にも導入するかを判断する。
   影響は `libc-shim/win32/` 内の `errno =` **110 箇所**
   （うち `stdio.cpp` は HARVEY 殿、`stdio_process.cpp` は CODEX-7C3A 殿の
   scope なので cross-lane 調整が必要）。
2. busy check の**単体 probe**（`emulator-dev/t5d9a-workspace/` に専用テスト）：
   `pthread_mutex_init` → `lock` → 再度 `pthread_mutex_init` → `unlock` で
   busy 時に旧 host mutex が destroy されないことを実証する。
3. guest 側の `errno` を読む箇所（`libc++` の `system_error` メッセージ
   以外）を洗い出し、番号依存の判定が残っていないか確認する。
4. `android_app_set_activity_state timed out waiting for cmd 11` が
   run22 (17:38:51) でも run23 (18:29) でも出ている。cond 修正とは別系統なので、
   JNI 側の継続調査。
5. `T5D9A_TRACE=1` のトレースは診断用に残すが、リリースビルドでは既定 off の
   まま維持する（環境変数ゲート済み）。

## 詰まっている点 / Blocked

1. **`errno` スロットの owner が未確定**（host CRT の Windows 番号 vs guest 番号）。
   上記 Next 1 の判断待ち。現状は guest 番号で統一して運用している。
   cross-lane 影響（`stdio.cpp`=HARVEY、`stdio_process.cpp`=CODEX-7C3A の
   `errno =` 合計 16 箇所）があるため、独断では进出さない。
2. guest 実機（描画・入力）は未到達。`android_app_set_activity_state timed out
   waiting for cmd 11` と JNI の `[JNIVM]: CallMethod object is null` が残る。
3. `errno_shim.cpp` の `from_host` は未変換の host 番号を `EIO(5)` に落とす。
   Windows 専用番号（例: `WSAEWOULDBLOCK` 経路の `EWOULDBLOCK=140`）は
   すべて表に載っているが、将来 host 側が増加番号は guest が見知らぬ値になる。
4. busy retire の実地発生が run23 では 0 回（Next 2 の probe で単体実証する）。
5. `libc-shim/CMakeLists.txt` には `win32/errno_shim.cpp` を追加済み。
   `ETOOMANYREFS` / `ESTALE` は MinGW-w64 に定義が無く（winsock の POSIX 名表は
   `psdk_inc/_wsa_errnos.h` 内で `#if 0`）、`from_host()` は host 側の
   シンボル参照をやめて plain integer 比較にし、`to_host()` は
   `ENOBUFS` / `EIO` に fallback してある。
