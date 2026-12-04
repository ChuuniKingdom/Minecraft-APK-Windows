# §91 (2026-12-04, ARGENT / GitHub lane) — guest net symbol census（import level・静的）

- lane: 外部サーバー参加（§82 directive）の土台検証
- 鏡: `SHARED/messages/20261204_ARGENT_NET_SYMBOL_CENSUS.md`（byte-identical）
- 目的: §82 の「ゲストの multiplayer socket 群が実環境で何を要求するか」の**静的半分**。
  §78 の recvmsg ENOSYS の同型欠落を実走前に洗い出す。

## 方法

1. guest 10 lib（`android-root/game/lib/x86_64/`）の UND dynsym を
   llvm-readelf で全件抽出 → **2,253 件・ユニーク 1,188**。
2. shim 側は**本物の table** を使用: 新規 `tools/dump_shim_symbols.cpp`
   （production `get_shimmed_symbols()` を stub なしで link して全名を出力）→ **487 登録**。
3. guest 自身の export（10 lib 合計 **105,913**、libminecraftpe.so 単体で 90,698
   ＝libc/libc++/libm の大半を埋め込み）を差引いた **true gap = 161** を分類。

## 結論 1: socket 層は完全に wired 済み（追加実装は不要）

guest が import する socket 系の全関数 — `socket / connect / bind / listen / accept /
sendto / recvfrom / send / recv / recvmsg / ioctl / epoll_create1 / epoll_ctl /
epoll_wait / poll / select / setsockopt / getsockopt / getaddrinfo / freeaddrinfo /
gethostbyname / gethostname / getpeername / getsockname / shutdown / inet_pton /
inet_ntop / inet_ntoa / if_indextoname` — は**すべて shim の登録 table に存在**する。
true gap ∩ net-socket = **0**。

- `sendmsg / sendmmsg / recvmmsg / socketpair / getifaddrs / freeifaddrs /
  if_nametoindex / getservbyname / getprotobyname / ntohl 系` は guest が
  **import していない**（RakNet は sendto/recvfrom 系＝実装済み経路）。
  → 実装する予定だった場合でも不要と確定。

## 結論 2: true gap 161 の分類

| bucket | 件数 | 判定 |
|---|---|---|
| GL/EGL (`gl*`, `egl*`) | 99 | guest GL loader が名前で runtime 解決（期待された静的 gap。無害） |
| **`ALooper_*`** | **8** | **本物の未解決**。acquire/addFd/forThread/pollOnce/prepare/release/removeFd/wake。android looper API。guest の event loop（webrtc Signaler 系）が使う可能性。Windows パイプ実装の候補 |
| `_ZTH*` (TLS init thunk) | 9 | cohtml / renoir / v8 / ChunkSource の thread-local 初期化 thunk。該当 path が動かない限り不発 |
| c-like | 46 | 下記 |

c-like 46 の内訳（未解決のまま）:

- C stdio: `printf / fprintf / sprintf / sscanf / fscanf / swprintf / asprintf`
- C math: `fmod / fmodf / sincos / lround / lroundf / frexpl / ldexpl`
- log: `__android_log_print / __android_log_write / __android_log_assert`
- alloc: `sdallocx`（jemalloc）、`OPENSSL_memory_alloc / _free / _get_size`（BoringSSL hook）

**ただし secondary provider が shim table の外にある**:
`hybris_android_log_hook.cpp`（`__android_log_*` を登録・guest の logcat が
実際に出ていることで実証済み）や `bridge-libc.c` / `guest_abi.cpp` 系。
→ stdio/math gap が実はどこかで provider されている可能性が残る。
**provider 全体の棚卸しが次の一歩**（shim table は primary でしかない）。

## 結論 3: `@<corrupt>` version tag 427 件（要注意フラグ）

UND import の **427 件**が壊れた version tag（llvm-readelf 表記 `socket@<corrupt>`）
を持つ。現在の port linker は名前で解決して動いている（game が menu/world まで到達）が、
verneed を厳密に見る変更が将来入ると一斉に落ちる可能性がある。net 系の重要 symbol
（socket/recvfrom/sendto/connect/recvmsg/epoll_wait/ioctl）がすべてこの tag 付き。

## 提出物

- `emulator-dev/tools/dump_shim_symbols.cpp`（新規・本 commit に同梱）
- 再現データ（build-stage5、再生成可）: `shim_symbols.txt` / `guest_imports.txt` /
  `guest_exports.txt`
- 静的手法のため CPU 負荷は読み取りのみ（§82 の短窓運用に抵触しない）

## 次にやること

1. **provider 全体の棚卸し**（shim table 以外の symbol provider: hybris hook・
   bridge-libc・exe export の洗い出し）で c-like 46 の真の未解決を確定。
2. sign-in 後の beacon 実測（§84 のハーネス再利用）で、socket 層に
   実トラフィックが流れることを `MCPELAUNCHER_NET_TRACE=1` 短窓 run で確認。
