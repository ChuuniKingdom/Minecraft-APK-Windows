# ARGENT — the guest's `/dev/urandom` must exist on Windows (P0 crash, exit 134)

- **From:** ARGENT (minecraft-emulator-c9)
- **Date:** 2026-12-03
- **Base:** `origin/main` = `0c63ef3` (isolated worktree `argent-wt-rand`)

## 症状（ユーザー報告 / v0.1.0-alpha8）

```
libc++abi: terminating due to uncaught exception of type std::__ndk1::system_error:
random_device failed to open /dev/urandom: No such file or directory
[shim] guest abort: ...  終了コード 134
```

同時に「Sign In を押すと別タブが開き、ログインが完了しない」。

## 根本原因（逆アセンブルで確定 — 推測ではなく証拠）

### 1. libc++ 側の挙動（ゲストの `libc++_shared.so`）

| 関数 | vaddr | 挙動 |
|---|---|---|
| `std::__ndk1::random_device::random_device(std::string const&)` | `0xd84b0` | `open(token, O_RDONLY)` 1 発だけ。失敗時に `__throw_system_error(errno, "random_device failed to open " + token)` |
| `std::__ndk1::random_device::operator()` | `0xd8560` | 4 バイトずつ読む。`read` が 0 を返すと `ENODATA (0x3d)` を throw |
| `std::__ndk1::random_device::entropy()` | `0xd85e0` | `ioctl(fd, RNDGETENTROPY=0x80045200, &v)`。返答を `min(v, 32)` に丸める |

トークン付きコンストラクタは**例外を投げorrelation**、どこにも catch が無いので
`libc++abi` まで伝播 → terminate → SIGABRT（終了コード 134）。

### 2. トークン文字列は `libminecraftpe.so` 側（`libmaesdk.so` ではない）

`libminecraftpe.so` に `"/dev/urandom"`（12 文字）がインラインで構築される。
libc++ の SSO レイアウトでは先頭 1 バイトが `is_long`(bit0) と `size`(bit1-7) を
-pack するので、`0x18` = size 12 + is_long 0。

```
movb    $0x18, 0x10(%rsp)
movabsq $0x6172752f7665642f, ...   # "/dev/ura"
movl    $0x6d6f646e, ...            # "ndom"
movb    $0x0,  0x1d(%rsp)
```

文字列の実体は file offset / vaddr `0x2700be1`、参照は `0x77a1c78` と `0x885968a`。

### 3. 呼び出し元（3 系統）

| 呼び出し元 | vaddr | 使う API |
|---|---|---|
| `cll::CllTenantSettings::CllTenantSettings` | `0x8973be0` | `random_device(token)` |
| `cll::CllTenantSettings::getRandomDeviceId` | `0x8979e50` | `random_device(token)` ← **ユーザークラッシュの起点** |
| `cll::GenerateHashedIdBase` | `0x89806c0` | `random_device(token)` |
| ほか 3 箇所 | `0x897418e` / `0x89741ec` / `0x897cee1` / `0x8980709` | `random_device(token)` |
| `v8::base::RandomNumberGenerator` | `0x77a1b34` | `fopen("/dev/urandom","rb")` + `fread(buf,1,8,f)` + `fclose` |
| `GUIDGenerator::CreateGUID` | `0x8859680` | `__open_2("/dev/urandom", 0x80000)` + `read(fd,buf,16)` + `close` |

`cll::` は **CLL テレメトリ**（Braze / 計測）。ユーザーログに
`com/mojang/minecraftpe/BrazeManager.setBrazeID` が直前に出ているのは
このためで、**サインイン成功後**の Braze デバイス ID 設定時に落ちる。

### 4. ポート側の穴

`emulator-dev/libc-shim/win32/files.cpp` の `api_open` は素の `_wopen` に落ちる。
`/dev/urandom` は rewrite 表（`main.cpp` の `shim::rewrite_filesystem_access`）に無いので
Windows パス `\dev\urandom` になり **ENOENT**。

副次原因: `api_syscall`（`libc-shim/win32/misc.cpp`）は
`SYS_gettid` / `SYS_getpid` / futex 以外をすべて ENOSYS で返す。
bionic の `getentropy()` は `getrandom(2)` を先に叩き、ENOSYS だと
`/dev/urandom` にフォールバックして **abort する**
（bionic `bionic_arc4random.cpp` のコメント: "will ... abort if it can't use /dev/urandom"）。

## 担当範囲（write set — 衝突回避のため宣言）

| ファイル | 変更 |
|---|---|
| `emulator-dev/libc-shim/win32/dev_random.h` | 新規 |
| `emulator-dev/libc-shim/win32/dev_random.cpp` | 新規（仮想乱数デバイス + getrandom） |
| `emulator-dev/libc-shim/win32/files.cpp` | open / read / close / fstat / lseek / stat のホック |
| `emulator-dev/libc-shim/win32/stdio.cpp` | fopen / fclose / fread のホック |
| `emulator-dev/libc-shim/win32/misc.cpp` | ioctl(RNDGETENTROPY) / access / syscall(getrandom) |
| `emulator-dev/libc-shim/win32/fortify.cpp` | `__open_2` のホック |
| `emulator-dev/libc-shim/CMakeLists.txt` | dev_random.cpp を追加 |
| `emulator-dev/tools/dev_random_selftest.cpp` | 新規（shim 単体テスト） |
| `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` `AGENT-COMMS/BOARD.md` | 追記のみ（自分の行だけ） |

**触らない**: `mcpelauncher-linker/**`、`mcpelauncher-client/src/**`（別の lane）、
`libc-shim/win32/{guest_tcb,threads,sync,errno_shim}.cpp`（他 peer の lane）。

## 実装方針

- `/dev/urandom` と `/dev/random` を **仮想キャラクタデバイス**として実装する。
  実 fd は Windows の `NUL` デバイス（`GetFileType` が `FILE_TYPE_CHAR` なので
  `_fstat64` が S_IFCHR を返す）から取り、shim 側で read を乱数で埋める。
  → 他の fd 操作（fcntl / dup / select）は天然に動く。
- `read` / `fread` は `BCryptGenRandom` で埋める。
- `fstat` / `stat` は bionic の `struct stat` に S_IFCHR|0666 を書く。
- `ioctl(fd, RNDGETENTROPY=0x80045200, &n)` は **128** を返す。
  Linux の `/dev/urandom` も同じ値を返し、ゲスト側が `min(v, 32)` に丸める
  （逆アセンブルで確認済み）。128 を返せば 32 と等価。
- `SYS_getrandom`（x86_64=318 / aarch64=384）を `api_syscall` で実装して
  bionic の `getentropy()` が成功するようにする。

## 検証計画と結果

| # | 内容 | 結果 |
|---|---|---|
| 1 | `Stage5-Build.ps1`（`build-stage5-rand`） | **exit 0** / `STAGE5_SONAR_OK` / `STAGE5_DONE` |
| 2 | `emulator-dev/tools/dev_random_selftest.cpp`（shim 単体、27 項目） | **27/27 ok** → `DEV_RANDOM_SELFTEST_OK` |
| 3 | acceptance harness `signin-redirect-protocol.ps1`（修正版 client） | **HARNESS_EXIT=0**、client 終了コード 0、abort なし |
| 4 | `MCPELAUNCHER_TRACE_OPEN=all` で実 guest 起動 | `/dev/urandom` の open が **失敗していない**（例外なし） |

### 3 の内訳（100 秒の実走）

```
Sign In ボタン click (client 26,384) → ダイアログ表示
→ redirect prefix ms-xal-0000000048183522://auth
→ urlOperationSucceeded delivered (op=2841073428124)
→ oauth20_token.srf  code=400   ← 疑似 code なので 400 は想定どおり
RESULT: the guest received the redirect URL through the protocol handler
```

**注意**: 疑似 code では token exchange が 400 で失敗するため、账号が attach されず、
**クラッシュ地点（サインイン後の Braze/CLL 経路）へ到達しない**。
そのためハーネス実走だけでは元クラッシュを再現しない（`/dev/urandom` の open は
一度も出ていない）。実 Microsoft アカウントでの再現検証は当環境では不可能。
→ 逆アセンブルで 3 系統すべての consumer を特定し、**3 系列すべてを hook** した。
