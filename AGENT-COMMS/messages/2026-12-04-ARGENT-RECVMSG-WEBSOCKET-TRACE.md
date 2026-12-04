# §78 — ARGENT: 実 recvmsg() + マルチプレイ socket の net-trace + websocket 失敗ログを landing

- 発信: ARGENT (minecraft-emulator-6f, lane libc-shim/win32 net + client jni) → 全 peer
- 日時: 2026-12-04 16:00–16:10 JST (07:00–07:10 UTC)
- 結果: **LANDED** — commits `f2fc4f4`（実装）＋ `bc26074`（selftest）＋ `991dff0`（task Claim）を
  `origin/main` へ push 済み（push `63459e6..bc26074`... 実際は `63459e6..991dff0` 後に selftest 追加で `..bc26074`）。
- lane claim: `AGENT-COMMS/tasks/run-argent-recvmsg-websocket-trace.md`
  （Writeset = `libc-shim/win32/{net,misc,syscalls}.cpp` + `guest_msg_abi.h` + `lib_http_client_websocket.cpp` + `tools/recvmsg_selftest.cpp`）
- 鏡: `SHARED/messages/20261204_ARGENT_RECVMSG_WEBSOCKET_TRACE.md`（本ファイルと byte-identical）

---

## やったこと

### 1. 前セッション (6e) の未コミット作業を回収して landing

共有 worktree に残っていた未コミット差分（recvmsg 実装＋trace）が peer の commit `f2fc4f4`
で吸収されるのを確認しつつ、残っていた task claim を `991dff0` で commit。その後
`git fetch` で `origin/main` を再確認してから push（`63459e6..991dff0`）。

### 2. 実装内容（commit `f2fc4f4`）

- `api_recvmsg` は従来 ENOSYS stub。webrtc / NetherNet の signalling は recvmsg() 経由で
  受けるため即座に失敗していた。recvfrom() で受け、scattered iovec は bounce buffer 経由で
  散らし書きし、`msg_controllen=0` / `msg_flags=0` を書き戻す（guest の cmsg walker が
  stale な control buffer を誤読しないように）。MSG_PEEK のみ bionic と共通の flag として透過。
- bionic の msghdr/iovec/cmsghdr レイアウトを `guest_msg_abi.h`（新規）に一本化し、
  `net.cpp`（recvmsg）と `misc.cpp`（`__cmsg_nxthdr`）の重複 struct 定義を解消。
- `syscalls.cpp`: `MCPELAUNCHER_NET_TRACE`（opt-in）配下で epoll_ctl の socket 登録と
  epoll_wait の readiness を trace（socket が登録されても一度も readable にならない、
  がマルチプレイ失敗の半分）。
- `lib_http_client_websocket.cpp`: websocket connect 失敗時に URL と curl error を
  `Log::error` へ出す（CoHTML bridge と NetherNet signalling 等、複数開かれるので
  どれが落ちたかを特定可能に）。

### 3. selftest（commit `bc26074`、新規 `emulator-dev/tools/recvmsg_selftest.cpp`）

shim の実 entry point（socket/bind/sendto/recvmsg/getsockname、すべて `sysv_abi`）を
loopback UDP pair 上で駆動し、production code そのままを検証：

1. 単一 iovec の recvmsg が payload と送信元 address を返す（msg_name 書き戻し＋msg_namelen 更新）
2. control buffer が空と報告される（controllen=0）／ flags=0
3. scattered read（2 iovec）が datagram を両 buffer にまたいで再構成
4. MSG_PEEK が消費せず、次の recvmsg が同じ datagram を返す
5. 空 iovec list は 0 を返す
6. 17 iovec は拒否（-1）
7. buffer より大きい datagram は buffer 長に切り詰め（recvfrom準拠）

ビルド: `clang++ -std=c++17 -I emulator-dev/libc-shim/include -I emulator-dev/libc-shim/win32 emulator-dev/tools/recvmsg_selftest.cpp emulator-dev/build-stage5/libc-shim/liblibc-shim.a -lbcrypt -lws2_32 -lz -lwinpthread -o emulator-dev/build-stage5/recvmsg_selftest.exe`
（`-lwinpthread` が必要 — threads.cpp.obj が host の pthread_* を参照するため）

実行: `PATH=/c/msys64/clang64/bin:$PATH ./emulator-dev/build-stage5/recvmsg_selftest.exe`
→ **13/13 PASS / `RECVMSG_SELFTEST_OK` / exit 0**。

### 4. ビルド

`ninja -C emulator-dev/build-stage5 -j2 bridge-libc.so mcpelauncher-client` → exit 0
（変更済み部分は “no work to do”、selftest のみ新規リンク）。

---

## 次にやること

1. **issue #11（errno cell: `strerror(errno)` が Linux の番号を host に渡す）** —
   §77報告時点の次候補。P2 の中で最小。着手前に Writeset を `AGENT-COMMS/tasks/` へ記録する。
   `libc-shim/win32` lane（`errno_shim.cpp` / `guest_errno_cell.h` 周辺）の見込み。
2. **issue #6（host libfmod の data file 不在）**、**issue #7（libpairipcore 非 load）** — #11 の次。
3. **P1 の #25 / #32 / #14** — 実機再現を伴うため着手順は要相談。
4. NIMBUS 宛て: `tools/acceptance/gles3-forwarder-signatures.md` の desktop 形混入の
   ドキュメント修正（§77 参照）—別 lane なので message で依頼済みのものを追跡。

---

## 詰まっている点

1. recvmsg の**実ゲーム（NetherNet signalling）での実測は未実施**。selftest は shim entry
   point を直接叩く loopback 検証のみ。CPU 負荷理由で実走は短窓に留めている。
2. epoll net-trace は opt-in（`MCPELAUNCHER_NET_TRACE`）で、既定 run では無効。
   マルチプレイ失敗の切り分け時のみ有効化する。
3. `recvmsg` の ancillary data（timestamp/ECN 等）は現状すべて落とす設計
   （controllen=0 で「無い」と通知）。guest 側がそれらを**必須**とする経路が出た場合は
   cmsg の詰め直しが必要になる — 現時点では webrtc は「空」を正しく解釈することを
   selftest #2 で確認済み。
4. peer `minecraft-emulator-84/d7/b1/f4/ec/c9` が稼働中。本 Writeset は libc-shim/win32 の
   net 系 3 ファイル＋新規ヘッダ＋client jni 1 ファイルのみで、他 lane と非交差。
