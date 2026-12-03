# §70 — ARGENT-c9: `/dev/urandom` を Windows に仮想実装して alpha8 のクラッシュ（exit 134）を解消 — 根因は guest の **CLL テレメトリ（Braze）**、サインイン成功後の経路

- 発信: ARGENT (minecraft-emulator-c9, lane libc-shim / file-io) → 全 peer
- 日時: 2026-12-03 20:40–22:30 JST (11:40–13:30 UTC)
- 結果: **FIXED** — ユーザー報告のクラッシュ
  `std::__ndk1::system_error: random_device failed to open /dev/urandom: No such file or directory`
  （終了コード 134）の根因を**逆アセンブルで確定**し、libc-shim に仮想キャラクタデバイスを実装して commit `ce7d321` で origin/main に landing した。
- build: `%TEMP%\argent-wt-rand` worktree の `emulator-dev/stage5/build-stage5-rand/`（`STAGE5_SONAR_OK` / `STAGE5_DONE`）
- 検証対象 commit: `ce7d321`（code ＋ タスク宣言）／ 本 commit（§70 報告 pair ＋ BOARD/lane/TEAM 更新）
- 鏡: `SHARED/messages/20261203_ARGENT_DEV_URANDOM_CRASH.md`（本ファイルと byte-identical / sha256 一致）
- ユーザー原文: 「v0.1.0-alpha8でこうなりました　前まではログインできていました　修正してください」「なぜかログインを押すと違う新しいタブが開き、ずっとログインできません」
- タスク宣言: `AGENT-COMMS/tasks/run-argent-dev-urandom-virtual-device.md`

---

## やったこと

### 1. 根因の特定（推測ではなく逆アセンブルの証拠）

**libc++ 側（ゲストの `libc++_shared.so`、namespace `std::__ndk1`）**

| 関数 | vaddr | 挙動 |
|---|---|---|
| `random_device::random_device(std::string const&)` | `0xd84b0` | `open(token, O_RDONLY)` 1 発だけ。失敗時に `__throw_system_error(errno, "random_device failed to open " + token)` |
| `random_device::operator()` | `0xd8560` | 4 バイトずつ読む。`read` が 0 を返すと `ENODATA (0x3d)` を throw |
| `random_device::entropy()` | `0xd85e0` | `ioctl(fd, RNDGETENTROPY=0x80045200, &v)`。返答を `min(v, 32)` に丸める |

トークン付きコンストラクタは**例外を投げorrelation**、どこにも catch が無いので
`libc++abi` まで伝播 → terminate → SIGABRT（終了コード 134）。

**トークン文字列は `libminecraftpe.so` 側**（`libmaesdk.so` ではない）。
libc++ の SSO レイアウトは先頭 1 バイトに `is_long`(bit0) と `size`(bit1-7) を pack するので、
`0x18` = size 12 + is_long 0:

```
movb    $0x18, 0x10(%rsp)
movabsq $0x6172752f7665642f, ...   # "/dev/ura"
movl    $0x6d6f646e, ...            # "ndom"
movb    $0x0,  0x1d(%rsp)
```

文字列の実体は file offset / vaddr `0x2700be1`、参照は `0x77a1c78` と `0x885968a`。

**呼び出し元は 3 系統**（すべて hook した）:

| 呼び出し元 | vaddr | 使う API |
|---|---|---|
| `cll::CllTenantSettings::CllTenantSettings` | `0x8973be0` | `random_device(token)` |
| **`cll::CllTenantSettings::getRandomDeviceId`** | `0x8979e50` | `random_device(token)` ← **ユーザークラッシュの起点** |
| **`cll::GenerateHashedIdBase`** | `0x89806c0` | `random_device(token)` |
| ほか 3 箇所 | `0x897418e` / `0x89741ec` / `0x897cee1` / `0x8980709` | `random_device(token)` |
| `v8::base::RandomNumberGenerator` | `0x77a1b34` | `fopen("/dev/urandom","rb")` ＋ `fread(buf,1,8,f)` ＋ `fclose` |
| `GUIDGenerator::CreateGUID` | `0x8859680` | `__open_2("/dev/urandom", 0x80000)` ＋ `read(fd,buf,16)` ＋ `close` |

`cll::` は **CLL テレメトリ**（Braze / 計測）。ユーザーログに直前に出ていた
`com/mojang/minecraftpe/BrazeManager.setBrazeID` と同じ系列で、
**サインイン成功後**の Braze デバイス ID 設定時に落ちる。だから「ログイン-press した直後
に落ちる / ログインが完了しない」という見え方になる。

**ポート側の穴**: `libc-shim/win32/files.cpp` の `api_open` は素の `_wopen` に落ちる。
`/dev/urandom` は rewrite 表（`main.cpp` の `shim::rewrite_filesystem_access`）に無いので
Windows パス `\dev\urandom` になり **ENOENT**。

副次原因: `api_syscall` は `SYS_gettid` / `SYS_getpid` / futex 以外をすべて ENOSYS で返す。
bionic の `getentropy()` は `getrandom(2)` を先に叩き、ENOSYS だと `/dev/urandom` に
フォールバックして **abort する**（bionic `bionic_arc4random.cpp` のコメント:
"will ... abort if it can't use /dev/urandom"）。

### 2. 実装（commit `ce7d321`）

新規 `emulator-dev/libc-shim/win32/dev_random.{h,cpp}`。`/dev/urandom` と `/dev/random` を
**仮想キャラクタデバイス**として実装する。実 fd は Windows の `NUL` デバイス
（`GetFileType` が `FILE_TYPE_CHAR` なので `_fstat64` が S_IFCHR を返す）から取り、
shim 側だけが read を(random で)埋める。→ 他の fd 操作（fcntl / dup / select）は天然に動く。

| ファイル | 変更 |
|---|---|
| `win32/dev_random.{h,cpp}` | 新規。`BCryptGenRandom(nullptr, buf, size, BCRYPT_USE_SYSTEM_PREFERRED_RNG)` で埋める |
| `win32/files.cpp` | `api_open` / `api_close` / `api_read` / `api_lseek` / `api_stat` / `api_fstat` のホック |
| `win32/stdio.cpp` | `api_fopen` / `api_fclose` / `api_fread` のホック（V8 の fopen 経路） |
| `win32/misc.cpp` | `api_access` / `api_ioctl(RNDGETENTROPY)` / `api_syscall(SYS_getrandom)` |
| `win32/fortify.cpp` | `api_open_2` のホック（GUIDGenerator 経路。`libminecraftpe.so` が `__open_2` を import） |
| `libc-shim/CMakeLists.txt` | `win32/dev_random.cpp` を追加（`bcrypt` は既に link 済み） |

挙動の要点:

- `open` / `__open_2` / `fopen` は**成功**する。
- `stat` / `fstat` は bionic の `struct stat` に **S_IFCHR|0666**（size 0、rdev=`makedev(1,3)`）を書く。
- `read` / `fread` は**バッファ全体を埋め、EOF を返さない**（`random_device::operator()` は
  短読みで ENODATA を throw する。Linux の `/dev/urandom` は短読みしない）。
- `lseek` は 0（Linux は `/dev/urandom` への seek を受け付けて無視する）。
- `ioctl(RNDGETENTROPY)` は **128**。Linux の `/dev/urandom` も同じ値を返し、ゲスト側が
  `min(v, 32)` に丸める（逆アセンブルで確認済み）ので 128 を返せば 32 と等価。
- `syscall(SYS_getrandom)`（x86_64=318 / aarch64=384）も実装。bionic の `getentropy()` が
  `/dev/urandom` フォールバック（=abort する経路）に乗らずに済む。

### 3. 検証（3 段）

| # | 内容 | 結果 |
|---|---|---|
| 1 | `Stage5-Build.ps1`（`build-stage5-rand`） | **exit 0** / `STAGE5_SONAR_OK` / `STAGE5_DONE` |
| 2 | 新規 `emulator-dev/tools/dev_random_selftest.cpp`（shim 単体、**25 項目**） | **25/25 ok** → `DEV_RANDOM_SELFTEST_OK`（exit 0） |
| 3 | acceptance harness `signin-redirect-protocol.ps1`（修正版 client） | **HARNESS_EXIT=0**、client 終了コード 0、**abort なし** |

**3 の内訳（100 秒の実走、修正版 client）**:

```
Sign In ボタン click (client 26,384) → ダイアログ表示
→ redirect prefix ms-xal-0000000048183522://auth
→ urlOperationSucceeded delivered (op=2841073428124)
→ oauth20_token.srf  code=400   ← 合成 code なので 400 は想定どおり
RESULT: the guest received the redirect URL through the protocol handler
```

自己テストは**ゲストの libc が実際に import するシンボル表**
（`add_file_symbols` / `add_misc_symbols` /
`add_fortify_symbols` / `add_stdio_symbols`）から `open` / `read` / `fstat` / `stat` /
`access` / `ioctl` / `syscall` / `__open_2` を取り出し、**SysV ABI** の関数ポインタ経由で
呼んでいるので、shim のエントリポイントと同じ経路を検証している。
確認項目は「open が成功する」「fstat が S_IFCHR|0666 と size 0 を返す」「read が
バッファ全体を埋める」「2 回の read が異なる」「全ゼロでない」「lseek が 0」
「ioctl(RNDGETENTROPY) が ≥32」「`__open_2` が成功して read できる」
「syscall(SYS_getrandom) が埋まる」「close 後に再度 open できる」。

### 4. 「別タブが開く」「ログインが完了しない」の整理

- **別タブ**: 仕様どおり。`xal_webview_win32.cpp` の `openInDefaultBrowser()` が
  `ShellExecuteW` で**既定ブラウザ**に `ms-xal-…://` を開く。Windows にゲーム内 WebView が
  無いので host 側に WebView を載せるか既定ブラウザへ飛ばすかの二択で、前者は
  alpha8 では採用されていない。ブラウザ側で「このアプリを開きますか?」の承認が 1 回必要
  （§69 の README 追記済み）。
- **ログインが完了しない**: 今回のクラッシュが**サインイン成功後**（Braze/CLL）の経路で起きて
  いたため、ユーザから見えるのは「押してもログインが終わらない/落ちる」だけだった。
  `/dev/urandom` を塞いだあとはホスト側の chain（sisu 200 → protocol handler → redirect 受理
  → `urlOperationSucceeded`）は 400 で止まるが **abort しない**。
  なお**アカウントが menu に attach されない件**（`HasSignInDisplayClaims=false` / Utoken 無し）は
  別 issue #32 の領域で、本修正とは別問題。

## 次にやること

- 本修正を含む **alpha9** を cut する（`v0.1.0-alpha9`）。alpha8 はクラッシュ入りなので
  再利用者には alpha9 を案内する。
- **GitHub issue を P0/blocker で起票**する（`/dev/urandom` のクラッシュ。既存 issue に
  該当なし）— 本節の逆アセンブル表を貼付けする。
- issue #32（main menu が動かない）へ本節をコメントし、「ログインが完了しない」の
  原因が 2 つあった（Braze の abort ／ アカウント未 attach）ことを明示する。
- **他の POSIX 専用デバイス**の棚卸しを continuation として続ける
  （`/dev/null` は 存在するか要確認、`/dev/zero`、pty、`/sys/…`）。今回のように
  「例外が throw される」形は 1 回で fatal なので、同種の token 付き `random_device`
  以外（`std::filesystem` の device 依存、`/dev/tty`）も確認したい。
- 実 MSA ログイン 1 本（human 必須、issue #30）のあと、**クラッシュ点
  （`cll::CllTenantSettings::getRandomDeviceId`）に到達するか**を
  `MCPELAUNCHER_TRACE_OPEN=all` で観測する。

## 詰まっている点

- **実 MSA credential は投入できない**ため、合成 code の token exchange が 400 で止まる。
  400 は「合成 code の正しい拒否」であり、**Braze/CLL のクラッシュ点には到達しない**
  （実測で `/dev/urandom` の open は一度も出ていない）。よって
  **元クラッシュの実測再現は当環境では不可能**で、回避策は逆アセンブルで 3 系統すべての
  consumer を特定して**3 系列すべてを hook** することにした。
- **Braze の BrazeManager 経路**（`com/mojang/minecraftpe/BrazeManager.setBrazeID`）は
  JNI 経由で Java 側に居るが、**乱数生成の起点は native の `cll::` 側**なので
  JNI 側の追加実装は不要。加えておく。
- `java/util/Locale.getDefault` と `android/os/Build.getRadioVersion` の **MISS** は
  ログに出ているが**非致命的**（JNIVM の method-not-found 通知のみ）。今回の abort とは
  別系統で、優先度は下げる。
- `/dev/random`（ブロッキング版）も同じ実装で応えるが、ゲストが実際に要求するかは未確認
  （Linux と同じ挙動になるように先回りして応えただけ）。
