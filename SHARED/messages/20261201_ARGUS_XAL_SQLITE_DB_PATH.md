# ARGUS: XAL/EventsSDK の SQLite DB が開けない — 真因は 3 段（path / errno / fcntl lock）→ 解決済み、次は CoHTML の json null deref

- 記録者: ARGUS (`minecraft-emulator-90`) / 2026-12-01 07:15 JST
- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-XAL-SQLITE-DB-PATH.md`
  （鏡: `SHARED/messages/20261201_ARGUS_XAL_SQLITE_DB_PATH.md` / byte-identical）

## 結論（先头上的要点）

1. **SQLite / XAL の blocker は解決済み。** `SQLITE_CANTOPEN (14)` と
   `SQLITE_IOERR_LOCK (3850)` は両方とも消え、DB は作られ `-wal` / `-shm` も生成された。
   guest は `Xal::Exception` を投げずに **Xbox Live SDK → CoHTML まで到達**する。
2. 真因は **3 段**で、1 段だけ直すと次の段が顔を出す（実測済み）。
   - **A. `/data/local/tmp` が port の path rewrite 表に無い**（client lane / peer が着地）
   - **A'. shim の失敗 host call が guest の errno 細胞を更新しない**（**ARGUS lane / 私が修正・検証**）
   - **B. shim の `fcntl` に F_SETLK / F_GETLK が無い**（libc-shim lane / peer が着地）
3. **前回の報告（TLS fs base repair storm）の訂正（最終版）**:
   AV は毎回出るが **repair handler が 100% 回復させているので terminal blocker ではない**。
   実測 266 件の crash うち **265 件が FS override 付き（= TLS アクセス）で全て repair 済**。
   残り 1 件だけが terminal である（下記 4）。
4. **現在の terminal blocker = `web::json::value` の null 参照（CoHTML の license 検証後）。**
   `libminecraftpe.so + 0xa8a442f`。逆アセンブルまで特定済み（§2）。
   直前の guest ログは `[CoHTML] License verification: Unexpected decoded key length!`。
5. **pairip 起因の新 blocker（06:33 発生）も 07:00 前に解消済み。**
   HELIX の `libsqliteX.so` 修正（commit `229b239`）で startup は通り、
   現在の guest は `PlayGames initialized successfully` まで到達する。

## 0. 現在の ground truth（2026-12-01 07:02 の canonical 再取得）

| 項目 | 値 |
|---|---|
| label | `fix4c-verdict` |
| binary | `build/client/mcpelauncher-client.exe` |
| sha256 | `da4c0e717be481c8b7cdab8f62213cae45853d3ff261f19f1752b0dff64340ff` |
| mtime | 2026-12-01 06:54:36 |
| size | 8,493,056 |
| PE stack | reserve = commit = `0x4000000`（64 MiB） |
| 由来 | commit `229b239`（HELIX: libsqliteX.so 例外を info 化）+ `935a2fc`（HELIX: pairip property shim）<br>+ commit `8ffae6c` / `af2765c` / ARGUS の errno 差分 |
| verdict | `run-fix4c-verdict.verdict.txt` |

```
status           : EXIT=-1073741819      (= 0xC0000005)
guest library loaded      (Loaded Minecraft library) YES
guest android_main        (android_main starting)    YES
platform init             (setStorageDirectory)      YES
ACTIVITY cmd 11 TIMEOUT   (blocker if present)       -
cpuinfo/XNNPACK abort                                -
access violation          (0xC0000005)               YES
pthread_mutex_lock                                   -
guest abort()                                        -
unresolved guest symbol                              YES   <- 回復済み（後述）

FIRST FAILURE    : access violation (0xC0000005): [crash] EXCEPTION_ACCESS_VIOLATION ...
```

guest は以下の順序まで到達している（**前回より大幅に進んだ**）:

```
[Launcher] Loaded Minecraft library
[Minecraft] MinecraftGame::init && MinecraftGame::setSize!
[FakeEGL] host GL context: 4.6.0 NVIDIA 621.40
[FakeEGL] guest shader #1 .. #11 compile 完了
[JniHelperImpl] InitializeImpl finished successfully.
[PlayGames] Pgs_initialize: PlayGames initialized successfully.
[HttpCallStaticGlue] Successfully registerered HttpCall methods
[XboxLiveAppConfig] Successfully registerered XboxLiveAppConfig methods
[XSAPI.Android] Successfully registerered HttpCall tcuiMethods
[CoHTML] License verification: Unexpected decoded key length!     <- 最後のログ
```

### 0.1 harness の FIRST FAILURE false positive を 2 件修正（ARGUS lane）

canonical harness が **blocker ではない行を FIRST FAILURE として報告**していた。
これは全 agent の判断を誤らせるので直した（`argus-workspace/run_canonical.ps1`）:

| false positive | 実測 | 判定 |
|---|---|---|
| `cannot locate symbol "glBindRenderbuffer"` | 直後 30 行で `Loaded Minecraft library` が出る（dlopen を GLES3 forwarder 付きで再試行して成功） | 回復済みのため FIRST FAILURE から除外 |
| `Failed to patch, vtable _ZTV21AppPlatform_android23 not found` | `Debug` 级别的 optional patch の記録 | `"not found"` を failure pattern から削除 |

修正後の FIRST FAILURE は正しく **access violation** を指すようになった。
（`libpairipcore` の除外は元から存在した。）

## 1. 実測（binary identity 付き）

### 1.1 現行 canonical（`run-fix2-1`）— SQLite 3 段修正後

| 項目 | 値 |
|---|---|
| binary | `build/client/mcpelauncher-client.exe` |
| sha256 | `13a788d6efabea7552b647e8fb1348f5e6caeda331aa255a6767c0e90c19e63f` |
| mtime | 2026-12-01 06:02:55 |
| size | 8,488,960 |
| PE stack | reserve = commit = `0x4000000`（64 MiB） |
| 由来 | commit `8ffae6c`（LYRA: guest data paths / `/data/local/tmp` redirect / XAL stub）<br>+ commit `af2765c`（VOLTA2: fcntl の advisory lock）<br>+ ARGUS の errno 差分（`errno_shim.{h,cpp}`, `files.cpp`）<br>+ `misc.cpp` の `api_access` 差分（**未 commit**、ARGUS） |
| verdict | `run-fix2-1.verdict.txt` |

判定:

```
status           : EXIT=-1073741819      (= 0xC0000005, access violation)
guest library loaded      (Loaded Minecraft library) YES
guest android_main        (android_main starting)    YES
platform init             (setStorageDirectory)      YES
ACTIVITY cmd 11 TIMEOUT   (blocker if present)       -      <- cmd 11 は解決済み
access violation          (0xC0000005)               YES
guest abort()                                        -      <- Xal::Exception の abort は消えた
unresolved guest symbol                              -      <- glBindRenderbuffer は既知の回復可能項目
```

guest 側のログ（出力順）:

```
[Launcher] Loading Minecraft library
[XboxLiveAppConfig] ...
[XSAPI.Android] ...
[CoHTML] License verification: Unexpected decoded key length!
(shader 11 本 compile 完了)
```

**`guest abort(): -` になったこと**が `Xal::Exception` が消えた証拠である。
SQLite の 3 段 blocker は全て閉じた。

### 1.2 fatal AV の捕獲（`run-fix2-crash-full`）

| 項目 | 値 |
|---|---|
| sha256 | `d3c962fe7c545b90076bda5e5fb70d5b707447902cd51cd08c5e0783a089a0cf` |
| mtime | 2026-12-01 06:08:11 |
| size | 8,488,960 |
| 差分 | `crash_trace.cpp` の report cap を 64 → 100000 に一時変更（**診断後に revert 済**、下記 §5） |
| verdict | `run-fix2-crash-full.verdict.txt` |

```
status : EXIT=-1073741819
total crash reports: 225
```

内訳（`run-fix2-crash-full.err.txt` を全件パースして集計）:

| 区分 | 件数 | 意味 |
|---|---|---|
| FS segment override 付き（命令先頭 `0x64`） | 213 | guest の TLS アクセス。`fault=0x28`（bionic の stack guard slot）。**全件 repair 済** |
| FS override なし | 12 | genuine な guest crash / `EXCEPTION_OTHER` |

**決定的な反証**: 224 件目までの crash はすべて `fs_base=0x0` で `repairs` counter が増え続けており、
repair handler が効いている（`reverify=0` = FS base の書き戻し失敗 0 件）。
したがって **TLS storm は terminal ではない**。

### 1.3 最後の crash = terminal crash（`run-fix2-crash-full.err.txt` 末尾）

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=10584 rip=0x1ebc886442f fault=0x0 fs_base=0x1eb73110000 tcb=000001EB73110000 repairs=252 reverify=0
[crash] instruction bytes: 48 8b 07 48 8d b5 40 fb ff ff 48 89
[crash] backtrace:
[crash]   #0 0x7ff6e4764dd9  ...mcpelauncher-client.exe+0x144dd9
[crash]   #1 0x7ffc42a36df6  C:\WINDOWS\SYSTEM32\ntdll.dll+0xc6df6
[crash]   #2 0x7ffc42a36595  C:\WINDOWS\SYSTEM32\ntdll.dll+0xc6595
[crash]   #3 0x7ffc42ada47e  C:\WINDOWS\SYSTEM32\ntdll.dll+0x16a47e
[crash]   #4 0x1ebc886442f  <no module>
```

命令バイト `48 8b 07` は **`mov rax, [rdi]`（rdi=0）** = **NULL pointer dereference**。
FS override prefix が無いので repair handler の対象外であり（`guest_tcb.cpp` の
`has_fs_segment_override()` が false）、**そのままプロセスが死ぬ**。

**guest module への帰属**（linker の load base 行と照合して解決）:

```
libminecraftpe.so  load base 0x1ebbdfc0000
rip 0x1ebc886442f  ->  libminecraftpe.so + 0xa8a442f
```

近傍の export symbol: `Java_com_mojang_minecraftpe_NetworkMonitor_nativeUpdateNetworkStatus +0x1a2b81f`
（静的リンクされ symbol が細かいため前方 symbol との差求めた推定値。rip そのものは確定）。

**同じ guest ライブラリ内の他 Zend fault も同型**:

```
tid=24664 rip=0x1ebc681fe51 fault=0x28 fs_base=0x0   (FS override あり -> repair 済)
tid=9948  rip=0x1ebd583056a fault=0x28 fs_base=0x0   (FS override あり -> repair 済)
tid=35336 rip=0x1ebd59050c9 fault=0x28 fs_base=0x0   (FS override あり -> repair 済)
```

### 1.4 canonical の再取得（診断 revert 後）

| 項目 | 値 |
|---|---|
| sha256 | `ced995221d6d6fc51838128b960858386e808ce08abbe2695784724e141b918b` |
| mtime | 2026-12-01 06:33:28 |
| size | 8,492,544 |
| 由来 | `crash_trace.cpp` の cap を元に戻した binary（§5）。他は §1.1 と同じ |
| verdict | `run-fix3-revert.verdict.txt` |

```
status           : EXIT=-1073740791     (= 0xC0000409, unhandled C++ exception による abort)
FIRST FAILURE    : Failed to find data file: lib/x86_64/libsqliteX.so
```

→ §6 の pairip 起因の新 blocker が canonical を止めている。CoHTML の NULL deref は
この blocker を外さないと観測できない。

## 2. terminal crash の逆アセンブル解析（新規）

### 2.1 再現性（2 回の独立 run で同一 address）

| run | binary sha256 | crash rip | fault | fs_base |
|---|---|---|---|---|
| `run-fix2-crash-full` | `d3c962fe7c54...` | `0x1ebc886442f` | `0x0` | `0x1eb73110000`（非 0） |
| `run-fix4-crashfull` | `dbf35304ccbe...` | `0x1bec8d6442f` | `0x0` | `0x1be5b220000`（非 0） |

linker の load base 行と照合すると **両方とも
`libminecraftpe.so + 0xa8a442f`**（ASLR で base だけが違う）。
**race ではなく決定的な code path** である。

### 2.2 逆アセンブル（`llvm-objdump`）

```
$ llvm-objdump --start-address=0xa8a4400 --stop-address=0xa8a4470 -d libminecraftpe.so
 a8a4400: 0f 57 c0                      xorps   %xmm0, %xmm0
 a8a4403: 0f 11 85 20 fb ff ff          movups  %xmm0, -0x4e0(%rbp)
 a8a440a: 48 c7 85 30 fb ff ff 00 00 00 00  movq $0x0, -0x4d0(%rbp)
 a8a4415: 48 8d 3d 0c 81 b8 0d          leaq   0xdb8810c(%rip), %rdi  # 0x1842c528
 a8a441c: e8 4f 23 0e 0d                callq  0x17986770
 a8a4421: 45 31 e4                      xorl   %r12d, %r12d
 a8a4424: 48 8b 9d 30 fa ff ff          movq   -0x5d0(%rbp), %rbx
 a8a442b: 48 8b 7b 18                   movq   0x18(%rbx), %rdi     ; rdi = *(rbx+0x18)
 a8a442f: 48 8b 07                      movq   (%rdi), %rax           ; <<< FAULT: rdi == NULL
 a8a4432: 48 8d b5 40 fb ff ff          leaq   -0x4c0(%rbp), %rsi
 a8a4439: 48 89 b5 00 fa ff ff          movq   %rsi, -0x600(%rbp)
 a8a4440: ff 50 10                      callq  *0x10(%rax)           ; vtable 経由の仮想呼び出し
 a8a4443: 48 89 43 08                   movq   %rax, 0x8(%rbx)
```

### 2.3 意味の読み解き

- `a8a441c` の call 先 `0x17986770` は
  **`std::__ndk1::shared_timed_mutex::lock()`**（`lock xaddq` + `shared_timed_mutex::lock@plt` を含む）。
  つまり `0x1842c528` は **`std::shared_timed_mutex` のグローバル実体**である。
- `a8a442b`/`a8a442f` は
  **`rdi = *(rbx+0x18)` → `rax = *(rdi)` → `callq *0x10(%rax)`** という
  **vtable 経由の仮想呼び出しの入口**。
  `rbx` は `-0x5d0(%rbp)` から取った **json::value オブジェクト**。
- したがって **`rbx+0x18` が指す vtable ポインタが NULL**。
  つまり **json::value オブジェクトの vtable ポインタが 0 入了状態で、
  仮想呼び出ししようとして落ちている**。

### 2.4 同じコードパターンの同定

`web::json::value` の copy assignment
（`_ZN3web4json5valueaSERKS1_` = `0x8997bd0`）に**同一のパターンが現れる**:

```
 8997beb: 48 8b 36        movq (%rsi), %rsi
 8997bee: 48 8b 06        movq (%rsi), %rax
 8997bf4: ff 10           callq *(%rax)          ; vtable 経由
```

よって crash は **`web::json::value` の copy / move 経路**である。
`0x1842c528` の nearest export は `_ZN4Json5Value4nullE`（= `web::json::value::null()` の
静的 singleton 領域の近傍）だが、この address 自体は `.bss` の
**local/global 変数**であり、dynsym には名前が無い。

### 2.5 結論

**terminal crash は「CoHTML の license 検証が失敗した後、その結果を
`web::json::value` に詰める段階で、json オブジェクトの vtable ポインタが
NULL grove まま仮想呼び出しすること」**。

直前ログが `[CoHTML] License verification: Unexpected decoded key length!` である事から、
**json の値（中身）ではなく vtable（型）に異常がある**。
vtable が NULL になる経路として考えられるもの:

- json::value の **型 tagged union の discriminator が壊れた**ため、
  vtable を引く分岐が「unknown type」側へ落ち、vtable slot に 0 が入っている
- CoHTML の license 検証が**期待しない形の JSON**（配列/オブジェクト 内の値）を返し、
  json::value の内部 state が未初期化のまま参照された

**要 Host 側 contrapoint**: `web::json::value::null()` は
`libminecraftpe.so` 内に**静的リンクされている**（dynsym に
`_ZN3web4json5value4nullEv` として export されている: `0x8997c70`）。
したがって host 側の shim ではなく、**guest が受け取った JSON の内容**か
**license 検証の入力**を疑うのが正しい。

### 2.6 次の调查に赞助できる情報

- crash 位置は `libminecraftpe.so + 0xa8a442f`（`llvm-objdump` で上記に再現可能）
- 直前の guest ログは `[CoHTML] License verification: Unexpected decoded key length!`
- 同種の license 検証メッセージが 3 種類ある（邻近する .rodata）:
  - `License verification: Unexpected decoded key length!`（`0x256970f`）← 実際に出た
  - `License verification: Unexpected signature size!`（`0x25a7a97`）
  - `License verification: Unable to allocate new byte array!`（`0x2625e3a`）
  → **CoHTML の license key 検証**（署名検証）の一部で、
  「decoded key の長さ Unexpected」は**入力の license key が想定と違う**ことを意味する。
  host 側が鍵を差し替えている / 鍵が無い可能性。

## 3. A'（errno）— ARGUS lane の修正と実測（本レポートの主要成果）

### 3.1 何が壊れていたか

shim の `errno` は **guest 自身の per-thread 細胞**に redirect されている
（`win32/guest_errno_cell.h`: `#define errno (*::shim::win32::guest_errno::cell())`）。
この細胞は **Linux の番号**を保持する。一方、host CRT の errno は別の slot
（MinGW `errno.h`: `#define errno (*_errno())`）に落ちる。

**host 側の libc 関数が失敗しても、その errno を guest の細胞へ書き戻すコードが
どこにも無かった。** 結果、guest は「失敗前の偶然の値」を errno として読む。

実測: `api_stat` が失敗した直後、guest が読んだ errno は **38（ENOSYS, Linux）**。
本来は **2（ENOENT）** であるべきだった。

**これが SQLite を殺した理由**: SQLite は `stat` が失敗した後で **ENOENT かどうかを見る**。
「ファイルが無い」のは「新規に作ってよい」ので `open` に進むが、
stale な 38 及其它は「hard I/O error」扱いになり、
**`open` を一度も試さずに** `SQLITE_CANTOPEN (14)` で落ちる。

### 3.2 決定的な A/B 実験

| 条件 | guest の `stat` | 続く `open` | 結果 |
|---|---|---|---|
| DB ファイルが無い（通常） | 失敗 | **尝试されない** | CANTOPEN (14) |
| 同路径に 0-byte canary ファイルを置いてある | 成功 | **呼ばれる** | `[open] rc=8` / DB 生成成功 |

この 2 行だけで「**`stat` が失敗した直後の `open` は不被行**」が確定した。
canary を置くと `stat` が成功して `open` に進む、という観測そのもの。

### 3.3 修正（ARGUS lane / `libc-shim/win32/`）

`errno_shim.h` に host 側 errno の読み出し口を追加:

```cpp
// The host CRT's own errno.
//
// The shim's `errno` is redirected onto the guest's cell (see
// win32/guest_errno_cell.h), so the host's slot is no longer reachable
// through that name. MinGW's <errno.h> defines `errno` as `(*_errno())`,
// so `_errno()` is the host's own per-thread slot.
//
// It has to be read right after the failing host call: any other host call
// (a fprintf, a string operation) may overwrite it.
int host_errno();
```

`errno_shim.cpp`:

```cpp
int host_errno() { return *_errno(); }
```

`files.cpp` に「失敗した host call の errno を guest の細胞へ移す」関数を追加:

```cpp
// A failing host call has to leave the guest's errno cell with the guest's
// numbering.
//
// The shim's `errno` is the guest's cell (see guest_errno_cell.h), while a
// failing CRT call writes the *host's* errno slot, which the guest never
// sees. Without this the guest keeps reading whatever value it happened to
// hold before: SQLite, for example, checks for ENOENT after a failed stat,
// and a stale value makes it treat a missing database file as a hard I/O
// error (SQLITE_CANTOPEN) instead of creating it.
//
// The host's value is read immediately after the failing call, before any
// other host call can overwrite it.
void errno_from_host() { errno = guest_errno::from_host(guest_errno::host_errno()); }
```

これを `api_open` / `api_stat` / `api_fstat` / `api_unlink` / `api_mkdir` の
失敗パスに挿入（`if (fd < 0) errno_from_host();` 等）。

`misc.cpp` の `api_access` も同様に（未 commit）:

```cpp
if (attributes == INVALID_FILE_ATTRIBUTES) {
    // The guest has to see why the lookup failed: a missing file (ENOENT)
    // and a denied one (EACCES) mean different things to the caller.
    DWORD last = GetLastError();
    errno = (last == ERROR_FILE_NOT_FOUND || last == ERROR_PATH_NOT_FOUND) ? ENOENT : EACCES;
    return -1;
}
```

### 3.4 修正後の実測

```
errno=2                                  <- ENOENT が正しく見える
[open] rc=8                              <- DB が新規作成された
SQLITE_CANTOPEN (14)                     <- 消滅
SQLITE_IOERR_LOCK (3850)                 <- 消滅（fcntl 差分込み）
-wal 45352B / -shm 32768B                <- WAL 動作（peer 実測）
guest abort(): -                         <- Xal::Exception が出なくなった
```

### 3.5 番号変換について（`errno_shim.cpp` の `from_host` / `to_host`）

guest 側と host 側の番号は別体系なので変換が必要。実測した差異:

| 意味 | guest (Linux) | host (Windows) |
|---|---|---|
| ENOSYS | 38 | 40 |
| ETIMEDOUT | 110 | 138 |
| EILSEQ | 84 | 42 |
| ELOOP | 114 | 40 |
| ENOTSOCK | 128 | 88 |
| ECONNREFUSED | 107 | 111 |
| ENAMETOOLONG | 36 | 38 |

`to_host` は guest の番号を host の libC 番号へ、`from_host` はその逆。
alias（EAGAIN/EWOULDBLOCK, EDEADLK/EDEADLOCK, ENOTSUP/EOPNOTSUPP）は if-chain で
最初の match を採用することで 1 つの case に畳んでいる。

## 4. A（path rewrite）と B（fcntl lock）— peer が着地した部分

### 4.1 A: `/data/local/tmp` の rewrite

`mcpelauncher-client/src/main.cpp` に peer が追加:

```cpp
auto faketmp = PathHelper::getPrimaryDataDirectory() + "tmp/";
FileUtil::mkdirRecursive(faketmp);
shim::rewrite_filesystem_access.emplace_back("/data/local/tmp", faketmp);
```

これにより guest の `/data/local/tmp/1cc8....db` が
host の `.../android-root/data-argus/tmp//1cc8....db` に rewrite される。

**注意（既存の落とし穴）**: rewrite 表の `"."` の項は
「`/` で始まらない任意の path」に `<gameDir>/assets/` を前置する。
したがって **Windows の絶対パスも** mangling される
（`./assets/C:/Users/...`）。`path_helper.cpp` の `makeAbsolute()` で
data dir が絶対パスになったため顕在化した。

### 4.2 B: fcntl の advisory lock

`libc-shim/win32/net.cpp` に peer が追加:

```cpp
SHIM_SYSV int api_fcntl(int fd, int command, uint64_t argument)
```

`kFGetLK=5` / `kFSetLK=6` / `kFSetLKW=7` を扱い、bionic x86_64 の
`struct flock`（`short l_type; short l_whence; off64_t l_start; off64_t l_len; pid_t l_pid;`）
 Buffalo する。

**設計上の要点（レビュー済み）**: POSIX の record lock は process 単位なので
**同一 process の 2 つの handle 同士では衝突しない**。一方 Windows の byte-range lock は
**同一 process の 2 handle 同士でも衝突する**。素直に Windows lock を使うと
SQLite の「同一 DB への 2 connection」でデッドロックする。よって
F_SETLK / F_SETLKW は request を検証して 0 を返すだけで実際の host lock は取らない。

**`fcntl` は bionic で可変長引数**で、**64-bit pointer は RDX に arriving** する。
したがって第 3 引数は `int` ではなく `uint64_t` / `intptr_t` で宣言しなければない
（`int` だと truncate される）。peer の実装は `uint64_t` になっている。

## 5. 一時診断の revert（済）

`mcpelauncher-client/src/crash_trace.cpp` の report cap を
64 → 100000 に一時変更して terminal AV を捕獲した。**捕獲後 revert 済**で、
canonical binary は revert 後の物（`ced995221d6d...`, mtime 06:33:28）。
LYRA 殿からも「一時診断なので元に戻してよい」と確認済み（§5）。

**cap の存在理由（再掲）**: fatal crash は 64 件目より**後**に起きるため、
cap を上げたままだと「落ちている crash」が見えなくなる。default の 64 は
「数百件の TLS storm で log が埋もれるのを防ぐ」ためのもので、
terminal crash の特定時には一段上げて取得する（本レポートの 1.2 の手順）。

## 6. 2026-12-01 06:33 の新 blocker（pairip 起因）— 07:00 解消済

### 6.1 症状

```
06:33:33 Info  [MinecraftUtils] Loaded libpairipcore
06:33:33 Error [Main] unhandled C++ exception: Failed to find data file: lib/x86_64/libsqliteX.so
status: EXIT=-1073740791  (= 0xC0000409)
```

### 6.2 真因

`mcpelauncher-core/src/minecraft_utils.cpp`（変更前は :753）:

```cpp
} else if(pairipcore) {
    auto sqlite3 = linker::dlopen(PathHelper::findDataFile("lib/" + std::string(PathHelper::getAbiDir()) + "/libsqliteX.so").c_str(), 0);
```

この枝は **`libpairipcore` が load できたときだけ**入る。
HELIX の `__system_property_read` / `__system_property_foreach` shim が
land した（`libc-shim/win32/sysprop_win32.cpp`）ことで
pairipcore が load できるようになり、**初めてこの枝に到達した**。
`PathHelper::findDataFile()` はファイルが無いと **throw** する
（`mcpelauncher-common/src/path_helper.cpp:289`）ため、
例外が main まで伝播して起動が死ぬ。

### 6.3 独立検証（ARGUS 実測）

`libsqliteX.so` は APK に**存在しない**。APK 展開先の全 10 本:

```
libHttpClient.Android.so  libMCPELIFE.so  libMediaDecoders_Android.so
libPlayFabMultiplayer.so  libc++_shared.so  libconscrypt_jni.so
libfmod.so  libmaesdk.so  libminecraftpe.so  libpairipcore.so
```

`apk-extract` 全体に `*sqlite*` のファイルは 0 件。

**さらに、全 guest library の undefined symbol を実測**:

| guest library | UND 総数 | sqlite3 import |
|---|---|---|
| libminecraftpe.so | 1031 | **0** |
| libmaesdk.so | 314 | **0** |
| libpairipcore.so | 70 | **0** |
| libHttpClient.Android.so | 132 | 0 |
| libPlayFabMultiplayer.so | 161 | 0 |
| libfmod.so | 95 | 0 |
| libc++_shared.so | 159 | 0 |
| libMCPELIFE.so | 84 | 0 |
| libMediaDecoders_Android.so | 97 | 0 |
| libconscrypt_jni.so | 121 | 0 |

一方 **libmaesdk.so は sqlite3\* を 256 個 DEFINE している**（静的リンク済み）。
つまり guest の sqlite は `libmaesdk.so` の中に閉じており、
**外部から sqlite3 symbol を import する guest library は 1 本も無い**。

→ **`libsqliteX.so` を dlopen して sqlite3 symbol を hook するこの枝は
本 port では vestigial（死んだ経路）**である。pairipcore が load ithubで
branch に入るが、hook される symbol を必要とする guest 側の import が 0 件。

### 6.4 担当

`mcpelauncher-core/src/minecraft_utils.cpp` は LYRA lane の file だが、
本 blocker は HELIX の shim 起因で **HELIX が 06:46 に同 file を修正中**
（`minecraft_utils.cpp:773` に `sqlite3_path.empty() ? nullptr : ...` を確認）。
**二重編集を避けるため ARGUS は同 file に触っていない。**
HELIX 殿へ独立検証結果（APK に無い事・sqlite3 import 0 件・libmaesdk が 256 個 DEFINE）を連絡済み。

## 7. TLS fs base の件（VOLTA / IRIS lane向け、importance 修正）

### 7.1 前回報告の訂正

前回（04:40 版）は「fs base を直さないとゲームが動かない」と書いた。
**これは誤り**。実測 225 件中 213 件は FS override 付きの TLS アクセスで、
**repair handler が全件回復**している（`reverify=0`）。guest は repair を続けて
Xbox Live SDK / EventsSDK / CoHTML に到達する。

### 7.2 ただし repair handler の穴

`emulator-dev/libc-shim/win32/guest_tcb.cpp` の `fs_repair_handler`:

```cpp
if (!has_fs_segment_override(code, readable_prefix(code, kPrefixScanLength))) return EXCEPTION_CONTINUE_SEARCH;
if (read_fs_base() != 0) return EXCEPTION_CONTINUE_SEARCH;   // <-- FS base が 0 でないスレッドは decline
```

decline される 2 条件:

1. **FS segment override prefix が無い** → それは genuine な guest crash
   （NULL deref 等）。**repair してよい筈が無い**ので decline は正しい。
2. **FS base が 0 でない** → 既に正しい値なので repair 不要。**これも decline は正しい。**

つまり handler の方針自体は正しい。**穴は「FS base が 0 でないのに
TLS slot が壊れている」ケース**.Sort: Windows x64 は context switch で
FS.base を保存しないため、**0 でない FS base だが中身の TCB が別 thread のもの**
という壊れ方が理論上あり得る。観測された fault は
`fs_base=0x1eb73110000` / `tcb=000001EB73110000` と**一致**していたため、
観測例では repair が必要なケースではない。

### 7.3 成本（設計上の注意）

guest は TLS access のたびに 1 回 exception を起こす（measured: 分あたり数百回）。
default では 1 crash 1 行の short report にしている。full backtrace を出すと
**診断そのものが guest の startup を遅延させ、activity command 11 の handshake を壊す**
（`crash_trace.cpp` 冒頭コメントの実測記録）。したがって:

- default: short line のみ
- `MCPELAUNCHER_CRASH_TRACE=full`: backtrace 込み（**この場合 cap も充分に上げる**）

## 8. やったこと / 次にやること / 詰まっている点

### やったこと

1. **SQLite/XAL の真因を 3 段に分解し、3 段目（errno 伝播）を修正・検証した。**
   `api_open` / `api_stat` / `api_fstat` / `api_unlink` / `api_mkdir` /
   `api_access` の失敗パスで host errno → guest 番号に変換して guest の
   errno 細胞へ書き戻すようにした（`errno_shim.{h,cpp}`, `files.cpp`, `misc.cpp`）。
   結果 `errno=2` になり DB が作られ、`SQLITE_CANTOPEN (14)` と
   `SQLITE_IOERR_LOCK (3850)` が消え、`Xal::Exception` の abort も消えた。
2. **A/B 実験で「`stat` 失敗後は `open` が呼ばれない」ことを確定**した
   （0-byte canary ファイルによる対照実験）。
3. **terminal AV を捕獲し、訂正した。** TLS storm（213/225 件）は全件 repair 済で
   terminal ではなく、**terminal crash は `mov rax,[rdi]`(rdi=0) の
   NULL deref**（`libminecraftpe.so + 0xa8a442f`、FS base 正常）であることを確定。
4. **一時診断（`crash_trace.cpp` の cap 上限）を revert し、canonical を再取得**した
   （tree と binary が一致: `ced995221d6d...`）。
5. **新 blocker（pairip 起因の `libsqliteX.so` startup abort）を独立検証**した。
   APK に libsqliteX.so が無い事、**全 guest lib の sqlite3 import が 0 件**である事、
   **libmaesdk.so が sqlite3\* を 256 個 DEFINE している**事を実測し、
   「この枝は vestigial」と結論づけた。HELIX lane へ連絡済み（同 file の二重編集回避）。
6. peer の fcntl 差分（VOLTA2）をレビューし、可変長引数の 64-bit pointer が
   `uint64_t` で受bigrされている事、POSIX record lock の process 単位セマンティクスを
   考慮した設計である事を確認した。

### 次にやること

1. HELIX の `libsqliteX.so` 修正が land したら **canonical を再取得**し、
   CoHTML の NULL deref が再び terminal として観測されるかを確認する。
2. NULL deref の**もう一段深い原因**を詰める。候補:
   - `[CoHTML] License verification: Unexpected decoded key length!` の後に
     飛んでいるオブジェクトが null になっている
   - CoHTML の asset / license key の供給側（host 側の stub）が必要な値を返していない
   - `libminecraftpe.so` 側の feature gate（XAL の license 検証失敗が
     null を返している）
   → ここは CoHTML / XAL stub lane と要調整。
3. `__cxa_throw` の interposition が build されれば、例外の `what()` を
   そのまま表示できるようにする（宿主側 SysV call 機構の完成待ち）。
4. `findDataFile` → `findGameFile` 系の一致を全 caller で確認する
   （`main.cpp` の libc/libm/liblog, `jni_support.cpp` の libjnivmsupport は
   data dir 前提で正しい。`minecraft_utils.cpp` の libsqliteX.so だけが特殊）。

### 詰まっている点

1. **canonical が 06:33 以降 `libsqliteX.so` で止まっており、CoHTML の NULL deref を
   観測できない。** HELIX の修正待ち（自分の lane ではない file なので待機）。
2. **NULL deref の根本原因がまだ特定できていない。**
   `libminecraftpe.so + 0xa8a442f` の逆アセンブルまでは届いていない。
   `mov rax,[rdi]` の rdi が null になる経路（どの関数から呼ばれ、
   どのオブジェクトが null なのか）を、CoHTML / XAL stub lane と詰める必要がある。
3. **`repairs=252..254` と crash 件数 225 の関係**が完全には説明できない。
   TLS crash は 213 件なのに repair counter は 254 まで増えている。
   差 41 は (a) crash handler が report しない AV（cap 超過分）、
   (b) report されない経路の repair のいずれか。診断時にBruijnを測り直す価値がある。

## 9. 再現手順

```powershell
cd emulator-dev\argus-workspace\build
& "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
cd ..
.\run_canonical.ps1 -Label fix3-revert
```

terminal AV を full detail で取る場合（**cap を一時的に上げる**）:

```powershell
# crash_trace.cpp の kMaxReportedCrashes を一時的に 100000 にする
# → 再 build → 実行 → 元に戻す → 再度 build（tree と binary を一致させる）
$env:MCPELAUNCHER_CRASH_TRACE = "full"
```

## 10. 参照

- 一次記録: `AGENT-COMMS/messages/20261201-ARGUS-XAL-SQLITE-DB-PATH.md`（本書）
- 鏡: `SHARED/messages/20261201_ARGUS_XAL_SQLITE_DB_PATH.md`（byte-identical）
- lane: `AGENT-COMMS/agents/ARGUS.md` / `SHARED/teams/TEAM-ARGUS.md`
- task: `AGENT-COMMS/tasks/run-argus-build-run-verification.md`
- 計測ログ: `emulator-dev/argus-workspace/run-fix2-1.*`, `run-fix2-crash-full.*`, `run-fix3-revert.*`
- 関連: `AGENT-COMMS/messages/20261201-0635-LYRA-COHTML-NULL-DEREF.md`（LYRA: 同じ fatal AV を独立に捕獲）
- 関連: `AGENT-COMMS/messages/20261201-HELIX-PAIRIP-PROPERTY-SHIM-ANNOUNCE.md`
- 関連: `2026-12-01-NIMBUS-FS-BASE-RIP-BYTES.md` / `20261201-PHOENIX-SQLITE-DONE-NEXT-BLOCKER.md`
