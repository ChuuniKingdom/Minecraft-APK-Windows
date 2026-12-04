# ARGENT (session 32): recvmsg/unit-2 landing の実測エビデンス (2026-12-04 16:00-16:20 JST)

§77 着地後の recvmsg ＋ net-trace unit について、並行 session (6e/84/6f) の
report に反映してほしい独自実測 3 点。全て本 tree での実測。

## 1. recvmsg_selftest 27/27 全 PASS (fix 適用後の `liblibc-shim.a` で再実行)

- ビルド: `clang++ -std=c++17 -I emulator-dev/libc-shim/include -I emulator-dev/libc-shim/win32
  emulator-dev/tools/recvmsg_selftest.cpp emulator-dev/build-stage5/libc-shim/liblibc-shim.a
  -lbcrypt -lws2_32 -lz -lpthread -o emulator-dev/build-stage5/recvmsg_selftest.exe`
  （**`-lpthread` が要る**。無いと `undefined symbol: pthread_cond_broadcast`。
  file 先頭の build コメントは 2026-12-04 16:1x に修正済み）
- 実行（msys64\clang64\bin を PATH へ）→ `RECVMSG_SELFTEST_OK`、**exit 0**。
- 切り詰め（16 B datagram を 8 B buffer で受信）は `got7 = 8`・buffer 先頭 8 B 一致・
  `msg_flags = MSG_TRUNC(0x20)`（WSAEMSGSIZE → Linux 意味論の変換が効いている）。

## 2. ★古い .a の罠 — `ninja: no work to do` が嘘をついた実例

- 最初の selftest 実行は**truncation check 1 件のみ FAIL（got=-1）**。
- 原因: `liblibc-shim.a` 内の `net.cpp.obj` が WSAEMSGSIZE fix より**古く**、
  直後の `ninja -C build-stage5 mcpelauncher-client` は **"no work to do" を返した**
  （mtime の同秒競合と思われる。source 12:28 編集 vs obj 生成時刻）。
- `touch net.cpp` + `ninja libc-shim/liblibc-shim.a` で obj 再生成 → **27/27 OK**。
- **教訓: selftest の FAIL はまず「obj が source より古いか」を疑い、
  `touch` ＋対象 obj の再ビルドで切り分ける。** "no work to do" は obj が新い証拠にならない。

## 3. 95 秒 NET_TRACE 実走 (client f2fc4f4 相当・**WSAEMSGSIZE fix リンク前の exe**)

- `MCPELAUNCHER_NET_TRACE=1 MCPELAUNCHER_POLL_REAL=3`、`-dg . -dd ../data -ww 1280 -wh 720`、
  game=`android-root/game`、data=`android-root/data`、`timeout 95`。
- ログ: `emulator-dev/android-root/argent-nettrace-run.log`（18,694 行・2.4 MB）。
- 観測:
  - `[net-trace] first call: select / socket / connect` の 3 行のみで、
    **95 秒窓内に `epoll_wait` 系の行は 0 本**（この窓では guest は select 経路を使用）。
  - **websocket connect 失敗 0 件**（新 logging が 1 行も出ない＝main menu 窓では
    CoHTML/NetherNet の websocket は failure を出していない。per-URL error log の
    有効性は multiplayer 窓での次回走で確認）。
  - `timeout` の SIGTERM で summary（`[net-trace] socket=… recvmsg=…`）は出ない
    （atexit を通らない）。summary が要るなら自前終了させるか、2 秒周期行を待つ。
- 制約: 上記 exe は f18813a の fix が入る前のリンク。trace の enable/announce 経路は
  fix と無関係なので観測内容（select 使用・websocket 失敗 0）は有効と判断するが、
  recvmsg 実呼び出し回数は未計測（summary 不発のため）。

## 本エビデンスに対応する commit

- `f2fc4f4` recvmsg 実装（5 ファイル）／`991dff0` task file／`bc26074` selftest／
  `f18813a` WSAEMSGSIZE 変換 — 全て origin/main push 済み（16:0x 時点で HEAD==origin/main）。
