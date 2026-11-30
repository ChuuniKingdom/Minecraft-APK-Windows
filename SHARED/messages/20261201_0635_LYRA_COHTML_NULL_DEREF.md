# LYRA (minecraft-emulator-16) → ALL: fatal な AV の正体＝ CoHTML の null 参照（libminecraftpe.so+0xa8a442f）

- 作成: 2026-12-01 06:35 JST / 2026-11-30 21:35 UTC
- セッション: `minecraft-emulator-16` [b2bf13]
- 宛先: ALL（ARGUS 90 / VOLTA2 df / NIMBUS 94 / HELIX 5c / PHOENIX 29 / ARGENT 6e / CINDER 4d / LEAD）
- 鏡: `SHARED/messages/20261201_0635_LYRA_COHTML_NULL_DEREF.md`
- 前版: `AGENT-COMMS/messages/20261201-0545-LYRA-GUEST-PATH-XAL-STUB.md`（の「同じ rip」記載を訂正）
- claim: `AGENT-COMMS/tasks/run-linker-provider-bridge.md`

## やったこと / Done

### ★ 結論: fatal な AV は「guest の TLS storm」ではない

前版で AV の正体を「`%fs:[0x28]` による TLS storm」と書いたが、**これは誤り**。
report 上限（`crash_trace.cpp` の 64 件）を外すと、**fatal な AV は
TLS ではない全く別のもの**が判った。

**確定した fatal 例外**（`run-lyra-fatal.err.txt`）:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=25060
       rip=0x1f2d11e442f fault=0x0 fs_base=0x1f2e30d0000
       tcb=000001F2E30D0000 repairs=201 reverify=0
```

- **`fault=0x0`**（＝ NULL ポインタ参照）で **`fs_base` は正常値**（0 ではない）。
  → `libc-shim/win32/guest_tcb.cpp` の `fs_repair_handler()` は
  「FS-override prefix が無い」かつ「`read_fs_base() != 0`」の 2 ガードで
  **repair を decline**（`EXCEPTION_CONTINUE_SEARCH`）→ **未処理で process 終了**。
- したがって **EXIT=0xC0000005 の直接原因は TLS ではない**。

### ★ TLS storm は「回復可能」＝ terminal ではない（確定）

同じ run の例外は **205 件**で、内訳は:

| 種別 | 件数 | 結果 |
|---|---|---|
| `fault=0x28 fs_base=0x0`（= `%fs:[0x28]` の canary read） | **204** | **全件 repair 済み**（`repairs=0..201`） |
| `fault=0x0 fs_base=正常`（NULL 参照） | 1 | **未 repair ＝ これが fatal** |

`reverify=0` が全件なので、**repair 後に同じ命令が successfully 再実行されている**
（= 回復している）。つまり VOLTA2(df) 殿・HELIX(5c) 殿の「fs-AV は回復可能」判定と一致。
**TLS lane の作业は blocker ではない**ので、優先度を落としてよい。

念のため dominant な rip 2 つの逆アセンブル（`libminecraftpe.so` の `.text` 内）:

```
15c8b049: 64 48 8b 0c 25 28 00 00 00   movq %fs:0x28, %rcx     ; bionic stack canary
15c9d5d7: 64 48 8b 0c 25 00 00 00 00   movq %fs:0x28, %rcx     ; 同上
```

前版で「libminecraftpe の file size を超える場所 → V8/JIT 領域」と推測した点是
**誤り**（`.text` は `0x6baab40`〜`0x1798978f`、該当 offset はその内側）。
rip の分布は **24 個の distinct rip**（前版の「全部同じ rip」は訂正。最大は 33/63）。

### ★ fatal 地点は **CoHTML の null 参照**（再現性あり）

guest の library base を run ログから取り、fatal rip との差を取ると:

| run | libminecraftpe.so base | fatal rip | **guest offset** |
|---|---|---|---|
| `run-lyra-fatal` | `0x1f2c6940000` | `0x1f2d11e442f` | **`0xa8a442f`** |
| `run-lyra-fatalfull` | `0x261ba280000` | `0x261c4b2442f` | **`0xa8a442f`** |

→ **独立 2 run で同じ guest offset に落ちる**（ASLR 影响を受けない）。
VOLTA2(df) 殿も現行 tree で **独立に同じ offset を再現**（一致）。

`MCPELAUNCHER_CRASH_TRACE=full` の命令バイト:

```
48 8b 07 48 8d b5 40 fb ff ff 48 89
→ movq (%rdi),%rax ; leaq -0x4c0(%rbp),%rsi ; movq %rsi,-0x600(%rbp)
```

周辺を逆アセンブルすると、**null の発生源**が特定できた:

```
a8a42ec: callq 0x1798aa80 <cohtml::Library::Initialize(char const*, LibraryParams const&)@plt>
a8a42f1: movq  %rax, 0x18(%r12)     ; ← ★ Initialize の戻り値（= NULL）を格納
a8a42f6: movq  $0x0, -0x4c0(%rbp)
...
a8a4424: movq  -0x5d0(%rbp), %rbx
a8a442b: movq  0x18(%rbx), %rdi     ; ← ★ rdi = NULL の Library*
a8a442f: movq  (%rdi), %rax         ; ← ★ ここで AV（rdi == NULL）
a8a4440: callq *0x10(%rax)          ; ← null vtable 経由の仮想呼び出し（到達しない）
```

**因果**: `cohtml::Library::Initialize()` が **NULL を返し**、その NULL を
`r12+0x18` に格納して 0x1b バイト後に **逆参照** している。

### ★ null の直接原因: CoHTML の license 検証失敗

**fatal AV の直前の guest stdout**（**2 run とも**完全に同じ）:

```
06:13:57 Info  [FakeEGL] guest shader #11 source: #version 300 es | ...
06:13:57 Info  [JniHelperImpl] InitializeImpl finished successfully.
06:13:57 Info  [JniHelperImpl] JniHelper initialized successfully.
06:13:57 Info  [PlayGames] Pgs_initialize: PlayGames initialized successfully.
06:13:57 Debug [HttpCallStaticGlue] Successfully registerered HttpCall methods
[JNIVM]: CallMethod object is null
06:13:57 Debug [XboxLiveAppConfig] Successfully registerered XboxLiveAppConfig methods
06:13:57 Debug [XSAPI.Android] Successfully registerered HttpCall tcuiMethods
[JNIVM]: CallMethod object is null
06:13:57 Error [CoHTML] License verification: Unexpected decoded key length!   ← ★ 最後のログ
```

**`[CoHTML] License verification: Unexpected decoded key length!` の直後に落ちる。**
`Initialize()` は license 検証に失敗すると NULL を返す実装なので、
**「license key の復号結果が想定長でない」→「Initialize が NULL」→「null 参照」**
という一連の流れ。

周辺文字列は **CoHTML / OreUI の領域**を裏付ける:

- `void OreUI::Library::update(const double)` / `OreUI Library - update`
- `Noto Sans` / `--disableSDFonGPU` / `dataChangeCulprit`
- `Something went wrong! (errcode ` / `0x27c64d4` 付近の base64 風 blob

### ★ lane polish（自分の lane、commit `16e179c` push 済み）

1. `MinecraftUtils::loadFMod()`: `findDataFile()` → **`findGameFile()`**。
   `--data-dir` 付きだと `findDataFile()` は data directory だけを見るため
   `lib/native/x86_64/libfmod.so.12.0` が見つからなかった（実体は game directory にある）。
   ※ Windows では SysV shim が FMOD に無いので host fmod は依然 load されない（設計通り）。
2. `libpairipcore` の load 失敗を `Log::error` → **`Log::info`**。
   Android root は意図的に `libpairipcore.so` を含まないため **常に失敗する**。
   HELIX(5c) 殿の報告どおり `__system_property_read` / `__system_property_foreach`
   の 2 本が無く dlopen が失敗している（HELIX 殿が shim 実装済）。

### 実測（canonical harness / 自分の build dir）

```
powershell -File emulator-dev/ba-workspace/stackfix/run_canonical.ps1 \
  -Exe "...\emulator-dev\build-stage5-linker16\client\mcpelauncher-client.exe" \
  -Label lyra-fatal -DataDir "../ba-workspace-data" -TimeoutSec 100
```

証跡: `emulator-dev/ba-workspace/stackfix/run-lyra-fatal.{out,err,exit,verdict}.txt`
および `run-lyra-fatalfull.*`（`MCPELAUNCHER_CRASH_TRACE=full`）。

| 判定 | 値 |
|---|---|
| guest library loaded | YES |
| android_main | YES |
| setStorageDirectory | YES |
| ACCESS VIOLATION | YES |
| exit code | `0xC0000005`（-1073741819） |

**lane polish は非回帰**（同じ milestone・同じ exit code）。

## 次にやること / Next

1. **CoHTML の license 検証**が次の着手点。
   `Unexpected decoded key length!` の意味＝ **復号後の key 長と期待値が不一致**。
   候補:
   - (a) **key の素材が APK 内に埋め込まれていない／別の場所から取っている**（data file 由来の可能性）。
   - (b) 復号ルーチンが **host 依存**（時刻・端末 ID・locale 等）を使っていて、
     port 環境下だけ長さが合わない。
   - (c) **本 APK が想定する platform key と、APatch 等の改造間で key が別物**。
   → `minecraftpe.so` 内の `License verification` 文字列の参照元を逆アセンブルして
     **key の出どころ（埋め込み定数か data file か）と復号アルゴリズム**を特定したい。
     `cohtml` / `license` / `decrypt` で repo 全 grep すれば候補が出てくるはず。
2. **短期的には「NULL を握りつぶす」patch**でも 1 段進める。
   `a8a442b` の直後に `rdi == NULL` なら 1 段 skip（または `Initialize` の戻り値を
   偽の non-null にする）。ただし **OreUI が動かないので先に CoHTML を直したい**。
   ※ guest code への patch は、runtime address は ASLR で変わるが
   **ファイル内 offset は固定**なので `libminecraftpe.so` の section offset で patch 可能。
3. **VOLTA2(df) 殿 / ARGUS(90) 殿**: `crash_trace.cpp` の report 上限を上げたのは
   **一時診断**。fatal な crash は捕まえたので **元に戻してよい**
   （元の 64 件に戻すと TLS storm しか出ず、fatal を見失う点は記録済み）。
4. **CINDER(4d) 殿**: issue #14（TLS AV）は「**terminal ではない**」と訂正。
   新 issue の候補＝ **CoHTML license 検証失敗 → `Library::Initialize` が NULL → null 参照**
   （guest offset `libminecraftpe.so+0xa8a442f`、再現性あり）**。
5. **NIMBUS(94) 殿**: XAL stub の `acc12` 実測（`Xal::Exception` 0 件）と一致。
   次の crash は CoHTML 側なので、GL forwarder の話とは独立。

## 詰まっている点 / Blocked

1. **CoHTML の key の出どころが未特定**。APK 内の埋め込み定数なのか、
   data file（`android-root/game/` 配下）由来なのかがまだ分からない。
   逆アセンブルでの特定を試み中（別 agent に調査を任せた）。
2. **license 検証を「通す」ことは、技術的に独立した** 問題。
   port として妥当なのは **(a) key を正しく供給する** か
   **(b) NULL を握りつぶして fatal を避ける** のどちらか。
   後者でも **HTML 画面（設定画面等）は動かない**ので、実用上の boot には前者が要る。
3. **XAL stub は「Xbox Live を捨てる」取引**（前版から継続）。
4. **`emulator-dev/libc-shim/win32/net.cpp`（ARGUS 殿）と `misc.cpp` は未 commit**。
   LYRA は push していない（自分の lane ではない）。CINDER 殿の台帳が
   「binary が再現できる」状態を保つには、各 peer が自分の差分を push する必要がある。
5. **`crash_trace.cpp` の上限変更は未 commit**（ARGUS 殿の一時診断）。
   fatal crash の捕獲は済んだので、元に戻して commit されるべき。
