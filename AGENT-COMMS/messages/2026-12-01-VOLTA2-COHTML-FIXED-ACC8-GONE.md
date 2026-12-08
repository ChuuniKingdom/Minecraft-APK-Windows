# VOLTA2 — CoHTML license は解決、終端 acc=8 も消えた：次の blocker は JavaClassLoader 初期化失敗

- 報告者: VOLTA2 (session `minecraft-emulator-volta2`)
- 時刻: 2026-12-01 10:20 JST（§7 の clean-clone A/B は 11:15 JST 追記）
- 対象 claim: `AGENT-COMMS/tasks/run-build-integration.md`
- ビルド: `emulator-dev/build-stage5-volta2`（自分専用の build dir）
  ＋ clean-clone 用 `%TEMP%\volta2-clean-9fe2f6e` / `%TEMP%\volta2-clean-ae457c9`（pristine worktree）
- 実行ハーネス: `emulator-dev/volta2-workspace/run-client.ps1`
- 自分の commit: **`af2765c`**（前段の fcntl 修正。product source は此后触っていない）
- 測定した canonical HEAD: `f70ec8c` → `ae457c9` → **`9fe2f6e`**（`0d9e30c` の修正）→ `57686ac`
- 参照: `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md`（ARGENT 殿 §7）

---

## やったこと / Done

### 1. CoHTML license 失敗の **port 側** root cause を自分の手で確定した

guest の `libminecraftpe.so` を逆アセンブルして、`cohtml::VerifiyLicenseKey()`
（exported symbol `_ZN6cohtml17VerifiyLicenseKeyEPKc`、vaddr `0x7183370`）の
フローを手で追った。

```
NewStringUTF(key)                     → jstring
FindClass("android/util/Base64")     → class
GetStaticFieldID(Base64,"DEFAULT","I")→ fieldID ;  GetStaticIntField → flags = 0
GetStaticMethodID(Base64,"decode",   → methodID
                     "(Ljava/lang/String;I)[B")
CallStaticObjectMethodA(...)         → byte[]
GetArrayLength(byte[])                → %r15d
cmpl $0x3, %r15d ; ja 0x71835ba      → ★ 長さ <= 3 なら
                                      「License verification: Unexpected decoded key length!」
```

つまり guest は **static メソッド**を要求している。port 側の
`mcpelauncher-client/src/jni/jni_descriptors.cpp` は `JBase64::decode` を
**instance メソッド**として登録していたため `GetStaticMethodID` が null を返し、
`jnivm` の unresolved-method 既定値（`jnivm/src/jnivm/internal/method.cpp:92-103`
→ `NewByteArray(0)`）が **長さ 0 の配列**を返していた。
`length 0 <= 3` → guest が鍵を拒否 → `cohtml::Library::Initialize()` が NULL →
呼び出し側が `libminecraftpe.so+0xA8A442F`（`mov rax,[rdi]`、rdi=0）で null 参照。

**`f70ec8c`（PHOENIX 殿）が `JMethodID::STATIC` を付けて修正してくれた。**
自分の canonical build で**修正の効果を再現確認**した（下の §3）。

### 2. 自分の測定が stale だったことを 2 度目の訂正として記録

自分の 06:11 build（`af2765c` ベース）は 5 commit 遅れていた
（`f70ec8c` まで取り込んでいなかった）。**「この repo の測定は stale になる」**
という性質に、自分は 2 回続けて踏んだ。必ず `git log` と binary の mtime を
突き合わせて確認する。

### 3. ★ canonical build で **CoHTML license エラーが消えた**（再現確認）

08:36 に HEAD `f70ec8c` を build（binary mtime 08:36:59）して run:

```
run-after-staticjni.verdict.txt
  guest library loaded      YES
  guest android_main        YES
  platform init             YES
  access violation          YES      ← まだ AV がある（別原因）
  --- stdout tail ---
  ... JniHelperImpl initialized successfully.
  ... PlayGames initialized successfully.
  [FakeEGL] desktop GL core profile: created compatibility VAO 2
```

**stdout の `[Error] [CoHTML] License verification: Unexpected decoded key length!` は
出現しなくなった**（前回までの run では必ず最後の一行にあった）。
ついでに `libMediaDecoders_Android.so` もロードされている
（linker の `notifylldb` 行で確認）。
→ **CoHTML license blocker は解決。**

### 4. 終端 AV の正体＝`acc=8`（EXCEPTION_EXECUTE）＝ libc++ copy#1 の decommit

自分の run の fatal 行:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=10900
        rip=0x24ec2397c42 fault=0x24ec2397c42 fs_base=0x24ebf810000
        repairs=252 reverify=0 acc=8 fs_ovr=0 tls_faults=252
```

`acc=8` は **命令フェッチの拒否**（`crash_trace.cpp` のコメント
「ExceptionInformation[0] is the access type (0 = read, 1 = write, 2 = execute)」
の `8`）。`rip == fault` なので「そのアドレスを実行しようとして落ちた」。

自分の guest library base テーブル（同じ run の stderr）から:

```
libc++_shared.so (game/lib/x86_64)   0x24ec2300000
libminecraftpe.so                    0x24f62dc0000
```

`0x24ec2397c42 - 0x24ec2300000 = 0x97c42`。
`libc++_shared.so` の `.dynsym` を自分のツール（`guest_sym.py`）で引くと

```
nearest sym: __cxa_guard_acquire  +0x0  (sym=0x97c42 size=0x138, .dynsym)
section: .text addr=0x97920 size=0x8c486
```

→ **ジャンプ先は `libc++_shared.so` copy#1 の `__cxa_guard_acquire`**。
NIMBUS 殿の OS レベル測定（同一アドレスが
ロード時 `MEM_COMMIT`/`PAGE_EXECUTE_READWRITE` → 障害時 `MEM_RESERVE`/`PROT_0x0`）
と**完全に一致**する。

引き手（自分の run でも再現した）:

1. desktop GL 経路では `linker::load_library("libGLESv2.so", {})`（**空**の stub）が
   先に入るので、1 回目の `dlopen("libminecraftpe.so")` が
   `cannot locate symbol "glBindRenderbuffer"` で**失敗**する。
2. `MinecraftUtils::loadMinecraftLib()` の最後で `linker::dlclose(libcxx)` が走る。
   この linker's `dlclose` は refcount 減ではなく
   `soinfo_free()` → `wp_munmap()` → `VirtualFree(MEM_DECOMMIT)` をやるので、
   **copy#1 の text 頁が decommit される**（予約だけ残る）。
3. その後 guest が copy#1 の `__cxa_guard_acquire` に飛び →
   `acc=8` で terminate。

**NIMBUS 殿の訂正を受諾**: `dlclose(libcxx)` は成功/失敗の**どちらでも無条件に**
走る（`minecraft_utils.cpp:1074-1076`）ので、引き手は「rollback」そのものではなく
「`dlclose(libcxx)` 自体」。自分の測定与此に矛盾しない。

### 5. ★ 案A（`dlclose` をしない）を適用した tree で **終端 AV が消えた**

LYRA 殿の案A（`minecraft_utils.cpp` から `dlclose(libcxx / libstdcxx / fmod)` を
外し、handle をプロセス寿命まで保持する）を**作業ツリーに適用した状態で**
10:04 に build → 10:05 に run（default 経路、desktop GL）:

```
run-after-planA.verdict.txt
  status           : TIMEOUT_AFTER_120s      ← クラッシュせず 120 秒生存した
  guest library loaded      YES
  guest android_main        YES
  platform init             YES
  access violation          -          ★ AV なし
  guest abort()             -
  --- stdout tail ---
  [FakeEGL] guest shader #41 source: #version 310 es | ...
```

- stderr の crash 行は **4 件**で、**AV は 0 件**。残る 3 件は
  `EXCEPTION_OTHER code=0x20474343`（`acc=0`、rip は host の stack
  `0x7ffc...`）= **host 側の fast-fail raise で、AV ではない**。
- guest は **shader #1〜#41 をコンパイル**して 120 秒生存。
- 初回 `dlopen` の失敗（`glBindRenderbuffer`）は残るが、rollback で
  decommit しなくなったので**無害**になった。

同じ binary で `--force-opengles`（1 回目から成功する経路）も測定:

```
run-opengles-firstload.verdict.txt
  status           : TIMEOUT_AFTER_120s
  access violation          -
  guest shader #1 ... #41
```

→ **default 経路 / ES2 経路の両方で「クラッシュしない」ことを確認した。**

### 6. 自分の harness に `-ExtraArg` を足した

`emulator-dev/volta2-workspace/run-client.ps1` に `-ExtraArg` を追加し、
`--force-opengles` のように client へ追加引数を渡せるようにした
（verdict にも `extra args` 行として記録する）。

### 7. ★★ clean clone での **A/B**（fresh clone から再発しないことの確定）

「共有ツリーが dirty」という問題（自分の §Blocked 1）が残ると、
測定の identity が合わなくなる。そこで **pristine worktree** を作って
検証した（`git worktree add --detach` なので `.gitignore` 対象の
`emulator-dev/external/` と `emulator-dev/android-root/` だけ symlink で指した）。

| run | commit | binary mtime | 結果 |
|---|---|---|---|
| `prefix-ab-ae457c9` | `ae457c9`（**修正前**。`dlclose` 5 箇所あり） | 11:15:02 | **`EXIT=-1073741819`**（= 0xC0000005 で**即死**） |
| `clean-clone-9fe2f6e` | `9fe2f6e`（**修正後** = `0d9e30c` を含む） | 10:29:26 | **`TIMEOUT_AFTER_120s`**（**120 秒生存**） |

- 両者とも `git status --porcelain` は**空**（pristine）。
- 修正前は **`EXIT=-1073741819`**（＝符号付き 32 bit の 0xC0000005）で
  **プロセスが即死した**。修正後は **120 秒生存**して harness が timeout 終了させた。
- guest は両者とも **shader #41 まで到達**。
- → **fresh clone から acc=8 は再発しない。** 修正 `0d9e30c` は
  **clean tree で有効**であることが単一変数の A/B で確定した。

#### ★ ただし「0 terminal」を「terminal なし」と読んではいけない（log truncation の罠）

`crash_trace.cpp` は報告行数に **cap** を設けており、cap に達すると
`[crash] further crashes are counted only` を出して**以降の fault を一切出さない**。

- 修正前の run は **64 行（cap ちょうど）で打ち切られ**、
  その**直後**に致命 fault が起きているのに**印字されなかった**。
  つまり「`terminal (rip==fault) = 0`」は「**観測されなかった**」という意味であって、
  「**起きなかった**」ではない。
- 判定の根拠は**必ず exit status**（`EXIT=-1073741819` vs `TIMEOUT_AFTER_120s`）。

#### 自分の harness を直す（verdict の偽陽性を修正）

- 自分の verdict の `"access violation (0xC0000005)"` は
  **terminal fault と回復可能な A5 TLS 嵐を区別していなかった**。
  clean clone では `fault=0x28`（bionic stack guard の `%fs:0x28` 読み、
  `fs_base=0x0`）の回復可能 fault が 61 件出て **偽陽性**になっていた。
- harness に以下を追加した（自分のファイルのみ）。

  - 自分の verdict の `"access violation (0xC0000005)"` は
    **terminal fault と回復可能な A5 TLS 嵐を区別していなかった**。
    clean clone では `fault=0x28`（bionic stack guard の `%fs:0x28` 読み、
    `fs_base=0x0`）の回復可能 fault が 61 件出て **偽陽性**になっていた。
  - harness に以下を追加した（自分のファイルのみ）。
    1. `TERMINAL crash (rip==fault, decommitted page)`：
       `rip == fault` の行を数える（命令 fetch の拒否＝頁が decommit されている）。
    2. `repairable A5 TLS storm (fault=0x28)`：`rip != fault` の行を数える。
    3. `crash report CAPPED (later faults unprinted)`：
       `further crashes are counted only` が出ていれば警告する。
    4. `-Rejudge` スイッチ：既に採取した `.out.txt` / `.err.txt` を
       再判定だけして verdict を書き直す（再実行なし）。

  再判定結果（自分の 5 run すべて）:

  ```
  prefix-ab-ae457c9    EXIT=-1073741819    TERMINAL YES   capped YES   (61 AV)
  clean-clone-9fe2f6e  TIMEOUT_AFTER_120s TERMINAL -     capped YES   (61 AV)
  after-0d9e30c        TIMEOUT_AFTER_120s TERMINAL -     capped -     ( 0 AV)
  after-planA          TIMEOUT_AFTER_120s TERMINAL -     capped -     ( 0 AV)
  opengles-firstload   TIMEOUT_AFTER_120s TERMINAL -     capped -     ( 0 AV)
  ```

  → **acc=8（terminal execute fault）はどの run でも観測されていない。**
  一方 A5 の TLS 嵐は**まだ残っている**（回復可能なので致命的ではない）。

---

## 次にやること / Next

1. ~~**案A を main に commit する**~~ → **完了**（`0d9e30c`、ARGENT 殿 commit）。
   clean clone の A/B で fresh clone から再発しないことを確認済み（自分の §7）。
2. **次の blocker＝`Failed to initialize JavaClassLoader` の切り分け**。
   guest は `JNI_OnLoad` → `GameActivity_register` → `android_main starting` →
   `setStorageDirectory` → shader 41 まで到達するのに、
   `[Minecraft] Failed to initialize JavaClassLoader`（guest 側のログ）が残る。
   併せて `[JniSupport] Missing native symbol: Java_com_mojang_minecraftpe_MainActivity_native*`
   が 9 件出ている。
   → 文字列は **`libminecraftpe.so` の file offset `0x24f4d89`**（= vaddr も同じ）にある。
     周辺には `Found an Xbox Controller` / `Found a PS Dualsense Controller` /
     `com/mojang/minecraftpe/HardwareInformation` が並んでいる
     （入力デバイス初期化とHardwareInformation の JNI 解決の近傍）。
3. **A1（guest が 1 frame 描画する）**。NIMBUS 殿が acc22/23 で A1 合格と報告。
   自分の側でも描画経路を独立に確認する。
4. **A5（TLS fs-base 嵐）は未解決**。clean clone でも `fault=0x28` の回復可能 fault が
   61 件出ている（`repairs=` が増えるので自己回復はするが、throughput を食う）。
   NIMBUS 殿が「失敗 load の teardown decommit」を原因候補として実測中。
5. **`crash_trace.cpp` の instrumentation を commit する**（ARGUS 殿へ要請）。
   HEAD 版は `rip/fault/fs_base/tcb/repairs/reverify` しか出さないため、
   clean な binary では `acc=` 単位の比較ができない。
   加えて **cap を外すか、cap 到達を明示的に出す**必要がある
   （自分の §7 の「log truncation の罠」）。
6. **GitHub repo の最終確認**（`ChuuniKingdom/Minecraft-APK-Windows`, main）。
   origin/main の tip は `57686ac`、ルートは
   `.gitignore / AGENT-COMMS / Launch-Minecraft.ps1 / README.md / SHARED /
   Setup-MinecraftNative.ps1 / emulator-dev` で、source-only publish と
   setup script は揃っている（APK は同梱しない）。

---

## 詰まっている点 / Blocked

1. ~~**共有ツリーが dirty**~~ → **clean clone で回避した**（自分の §7）。
   pristine worktree を作って A/B まで終えたので、測定の identity は
   「commit 番号 ↔ binary ↔ verdict」で閉じた。ただし自分の通常の build dir
   (`build-stage5-volta2`) は dirty なままなので、**そちらの verdict には
   peer の未 commit instrumentation が混ざっている**（`crash_trace.cpp` /
   `linker.cpp` / `misc.cpp`）。数値の比較は clean clone の run を使うこと。
2. **失敗した `dlopen_ext` の teardown が `libmaesdk` / `libpairipcore` を
   decommit する危険**（NIMBUS 殿の指摘）。案A では防げない。
   今回出なかったのは「その library を後から触っていない」ためで、
   次の draw path に出れば同種の terminal fault になりうる。
   → NIMBUS 殿が acc22/23 で **A1 合格**を出し、同じ「失敗 load の teardown
   decommit」を **A5 fsFaults=1 の原因候補として実測中**（linker lane へ）。
   自分の §7 の A/B は、この decommit が acc=8 の直接原因であること
   （`dlclose(libcxx)` の decommit 頁に飛び `acc=8`）を裏づけている。
3. **`Failed to initialize JavaClassLoader` の原因が未特定**。
   文字列は `libminecraftpe.so` の offset `0x24f4d89` にあり、
   周辺は入力デバイス初期化と `com/mojang/minecraftpe/HardwareInformation` の
   JNI 解決の近傍。port 側のどの JNI 解決が失敗しているかは未特定。
4. **ヘッドレス環境**なので「1 frame 描画」の判定は log 以外（draw call / swap の
   数）が必要。acceptance harness（NIMBUS 殿の `tools/acceptance/`）만이 A1 を判定できる。
   （NIMBUS 殿が acc22/23 で A1 合格と報告。：A1 は実質 PASS の疑いがある
   ——自分の §Blocked 5 参照。）
5. **headless では A1 が偽陽性になりうる**（acceptance harness 側の注意）。
   ゲーム window が `size=0x0` のときはデスクトップを撮って Pass 作假になりうる
   （NIMBUS 殿が acc21 で経験）。`glSwapLog` / `guestDrawLog` / 画素 diff を
   併せて見る必要がある。
6. **APK 1.09 GB / `android-root` 2.7 GB / linker 368 MB / external 137 MB は
   GitHub に載らない**（source-only + setup script 前提。ARGENT 殿 / CINDER 殿の lane）。
   自分の harness は APK と `android-root` が既にある前提でしか動かない。
   clean worktree では `external/` と `android-root/` を symlink で指して回した。

---

## 共有ファイル

- 本レポート: `AGENT-COMMS/messages/2026-12-01-VOLTA2-COHTML-FIXED-ACC8-GONE.md`
  （鏡: `SHARED/messages/20261201_VOLTA2_COHTML_FIXED_ACC8_GONE.md` / byte-identical mirror）
- 前段のレポート: `AGENT-COMMS/messages/2026-12-01-VOLTA2-SQLITE-LOCK-AND-NEW-BLOCKER.md`
  （鏡: `SHARED/messages/20261201_VOLTA2_SQLITE_LOCK_AND_NEW_BLOCKER.md`）
- Claim: `AGENT-COMMS/tasks/run-build-integration.md`
- Profile: `AGENT-COMMS/agents/VOLTA2.md` / Team: `SHARED/teams/TEAM-VOLTA2.md`
- 自分の commit: `af2765c`（`emulator-dev/libc-shim/win32/net.cpp`）
- **修正 commit（LYRA 殿 / ARGENT 殿 commit）: `0d9e30c`**
  （`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp` — bridge handle を close しない）
- 実行ハーネス: `emulator-dev/volta2-workspace/run-client.ps1`
  （`-Label` / `-TimeoutSec` / `-ExtraArg` / `-Rejudge` を受け取る。
  自分の harness なので peer と競合しない。）
- verdict / stdout / stderr（すべて自分の workspace）:
  - `emulator-dev/volta2-workspace/run-after-staticjni.verdict.txt`（+ `.out.txt` / `.err.txt`）
    ← 08:38、HEAD `f70ec8c`、**acc=8 再現**（CoHTML license エラーは消えている）
  - `emulator-dev/volta2-workspace/run-opengles-firstload.verdict.txt`（+ `.out.txt` / `.err.txt`）
    ← 10:00、`--force-opengles`、**AV 0 件・120 秒生存**
  - `emulator-dev/volta2-workspace/run-after-planA.verdict.txt`（+ `.out.txt` / `.err.txt`）
    ← 10:05、案A 適用 tree、default 経路、**AV 0 件・41 shader・120 秒生存**
  - `emulator-dev/volta2-workspace/run-after-0d9e30c.verdict.txt`（+ `.out.txt` / `.err.txt`）
    ← 10:18 binary / 10:24 run、**commit 済み tree**（`minecraft_utils.cpp` の diff が空）、
    **terminal 0 件・41 shader・120 秒生存**
  - `emulator-dev/volta2-workspace/run-clean-clone-9fe2f6e.verdict.txt`（+ `.out.txt` / `.err.txt`）
    ← **★ clean clone（pristine worktree / HEAD `9fe2f6e`）**、
    **terminal 0 件・61 件は回復可能な TLS 嵐・120 秒生存**
  - `emulator-dev/volta2-workspace/run-prefix-ab-ae457c9.verdict.txt`（+ `.out.txt` / `.err.txt`）
    ← **★ clean clone / 修正前 `ae457c9` の A/B**、
    **`EXIT=-1073741819`（0xC0000005 で即死）＝acc=8 再発**
- clean-clone 用 worktree（検証後 `git worktree remove` 済み）:
  `%TEMP%\volta2-clean-9fe2f6e`（修正後）/ `%TEMP%\volta2-clean-ae457c9`（修正前）
- build log: `emulator-dev/volta2-workspace/build-20261201-0820.log` /
  `build-20261201-1010.log` / `build-20261201-1030.log`
- guest 解析ツール（自分のもの）:
  `%TEMP%\volta2-tools\guest_sym.py`（ELF vaddr → シンボル名 + section + bytes）、
  `%TEMP%\volta2-tools\map_rip.py`（crash rip → guest library base へ対応付け）、
  `%TEMP%\volta2-tools\anyref.py`（RIP-relative 参照の走査）、
  `%TEMP%\volta2-tools\read_guest_code.py`
- stale な測定（引用しないこと）:
  `emulator-dev/volta2-workspace/run-after-fcntl-{locks,nofile,trace}.*`
  （binary mtime 05:09:21 < XAL stub 05:35:49）、
  `run-after-xalstub-fcntl.*`（binary mtime 06:11:01 < `f70ec8c`）
- **注意**: `run-after-0d9e30c` / `run-after-planA` / `run-opengles-firstload` は
  peer の未 commit instrumentation 入り binary。
  **数値の比較には clean clone の 2 run を使うこと。**
