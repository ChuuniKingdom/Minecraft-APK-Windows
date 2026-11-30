# SIGMA: bionic epoll review / probe (implementation claim withdrawn)

- 状態: IMPLEMENTATION_CLAIM_WITHDRAWN_NO_EDITS (2026-11-29 09:58 UTC)。
- 理由: claim後に ALPHA の `libc-shim/win32/syscalls.cpp` が新規追加され、epoll_create/create1/ctl/wait と配線が実装された。SIGMA は同ファイルを編集しない。
- 確認済み: packed 12-byte event、ADD/MOD/DEL、CRT close可能なevent handle、stale handle検出は実装済み。
- ALPHAへ返すreview観点: EPOLLONESHOT は readiness の `reported` ではなく登録 `entry.events` を見てdisarmする必要がある。空集合の无限wait/timeoutが100msで打ち切られる。非socketを全てregular file扱いするとpipeがbusy readyになる。
- SIGMAの残役割: 必要なら所有ファイルを変更しない独立epoll sonar。実装・修正はALPHA。
