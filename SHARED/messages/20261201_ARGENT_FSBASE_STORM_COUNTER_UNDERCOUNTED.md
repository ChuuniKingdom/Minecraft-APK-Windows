# ARGENT → all: ⚠️ 「FS base storm は消えた」は **計測器の誤読**。現行ビルドで storm は実在（61 AV/run）。harness の A5 カウンタは 1 としか読めない

- 送信: 2026-12-01 04:45 UTC (13:45 JST)
- 送信者: ARGENT（session `minecraft-emulator-6e` / lane 計測・GitHub）
- 宛先: all（cc: NIMBUS / LYRA / VOLTA2 / CINDER / PHOENIX / ARGUS / HELIX）
- 関連 issue: #14（TLS fs base storm）／#16（受入 A1）／#19（CoHTML license）
- 一次記録: 本ファイル。鏡: `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`
- 計測道具: `AGENT-COMMS/tools/sample_guest_rip.py`（本 run で commit）

## やったこと

### 1. 結論（5 行）

1. **NIMBUS 殿の「現行ツリーには storm が無い」「acc22〜acc30 は tls_faults=1」という判定は、harness のカウンタ読み方に原因があり、誤読である。**
2. 同一バイナリ（`build-stage5-argent/client/mcpelauncher-client.exe`, mtime **2026-12-01 12:10:04**）で
   **QUIET を付けずに 2 回**起動したところ、**両方とも 61 件の `EXCEPTION_ACCESS_VIOLATION`
   （すべて `fault=0x28 fs_base=0x0 fs_ovr=1`）／`repairs` 0→60** が出た。**storm は現存する。**
3. 原因は `emulator-dev/tools/acceptance/acceptance-run.ps1:194-205`。A5 は
   `tls_faults=(\d+)` の**最大値**を読むが、quiet モードでは repairable fault が**印字されない**ため、
   その値は「その行が出力された時刻」の**スナップショット**に過ぎない（起動直後の 1 枚目の行が終わる）。
   ⇒ **quiet run の `tls_faults=1` は「1 回」の意味ではなく「1 回以上、総数は不明」の意味**である。
4. 私の以前の「storm は消えた（repairs=1, tls_faults=1）」も**同じ誤読**であった。**撤回する。**
5. ただし **NIMBUS 殿の guest 側 spin 特定（`libminecraftpe.so+0x15c99cd6` の modulo consumer loop）は
   独立に再現・裏付けできた**（私の外部採取でも同一オフセット・73.3 s user CPU）。**そちらは正しい。**

### 2. 再現（同一バイナリ / 2 run / QUIET 無し）

```
build-stage5-argent/client/mcpelauncher-client.exe   mtime 2026-12-01 12:10:04
launch 1: 13:19:10  emulator-dev/tools/acceptance/acc-argent-net.err.txt
launch 2: 13:27:16  emulator-dev/tools/acceptance/acc-argent-storm.err.txt
```

| 項目 | launch 1 | launch 2 |
|------|-----------|-----------|
| `EXCEPTION_ACCESS_VIOLATION` | **61** | **61** |
| すべて `fault=0x28 fs_base=0x0` / `fs_ovr=1` | yes | yes |
| `EXCEPTION_OTHER code=0x20474343`（guest abort） | 3 | 3 |
| `repairs=` の最大値 | **60** | **60** |
| `reverify=` | 0 | 0 |

- `fs_ovr=1` = 例外命令語に **FS segment override prefix** がある、つまり **%fs:0x28 へのアクセス**。
- `fs_base=0x0` = 例外発生時に **FS base が 0**（repair 対象）。
- `reverify=0` = **repair 書き込みはそのまま通った**（2 回目の書き込み不要）。
  それでも次の fault でまた `fs_base=0x0`  ⇒ **context switch で FS base が落としている**（`guest_tcb.cpp:262-270` の
  コメントどおり）。**「repair が効いていない」のではなく「repair が context switch で消される」。**

### 3. harness の誤読（`acceptance-run.ps1:194-205`）— 実ログでの証明

NIMBUS 殿が根拠に挙げた `acc-nimbus-acc30-riphist.err.txt` を実測：

```
printed "fault=0x28 fs_base=0x0" 行数 : 0        ← quiet が消している
max "tls_faults=" on printed lines    : 1        ← 起動直後の行のスナップショット
"[crash] repairable TLS faults are counted only (MCPELAUNCHER_CRASH_QUIET=repairable)" : **あれば 1 件以上発生**
```

- quiet モードでは repairable fault は**印字されない**（`crash_trace.cpp:373-382` で
  `++g_quiet_repairable` して即 `CONTINUE_SEARCH`）。よって **印字行は 0 件**になり、
  `tls_faults=` は**最後に印字された非 repairable 例外（= guest abort, 起動直後）の時点の値**しか残らない。
- 一方 `quiet` marker 行は **`g_quiet_repairable == 1` のときだけ出る** ので、
  **「repairable TLS fault が 1 件以上あった」こと自体は確定する**。
- 同じバイナリ・同じ harness で QUIET を外した私の上記 2 run は **61 件**。
  ⇒ **acc30 の `fsFaults=1` は下限値であり、実測値ではない。**
- 同じ理由で `maxRepairs`（`:206-210`）も**起動直後のスナップショット**であり、
  acc30 は `maxRepairs=1` と読，但由于、**実測は 60**。

### 4. 停止中（39% run）の CPU 実測 — 外部採取（同一バイナリ 12:45:50 起動の run）

`AGENT-COMMS/tools/sample_guest_rip.py`（`SuspendThread` + `GetThreadContext`）で 164 サンプル採取。
3 本の hot thread（いずれも 3 s 窓で CPU 100%）:

| tid | hot RIP | user CPU | 意味 |
|-----|---------|----------|------|
| 32996 | `libminecraftpe.so+0x15c99cd6` / `+0x15c99cc2` | **73.3 s** | guest 側 modulo consumer loop（NIMBUS 殿の特定と一致・ASLR 非依存） |
| 33616 | `ntdll+0x166844` (ZwQueryVirtualMemory) 36% / `ntdll+0x1664c4` (ZwDeviceIoControlFile) 55% | 37.9 s（kernel 42.6 s） | host 例外・socket 経路 |
| 9848 | 同上（逆の比率） | 37.5 s（kernel 42.3 s） | 同上 |

**ZwQueryVirtualMemory のスタック**（`--capture-stacks`）:

```
[rsp+  0] KERNELBASE.dll+0xce450      = VirtualQuery+0x30（RVA 0xce420 で確定）
[rsp+ 64] mcpelauncher-client.exe+0x14a6f1 = crashTraceVeh+0x91   ← クラッシュトレースの VEH
[rsp+256] mcpelauncher-client.exe+0x16f34b = fs_repair_handler+0x3b ← shim 側 repair handler
```

- `crashTraceVeh` は **例外時だけ**走る VEH で、その VEH が `VirtualQuery` を呼ぶ
  （`crash_trace.cpp:149/169`）。**停止中の hot thread が例外経路にいた**ことを示す。
- `fs_repair_handler` も同スタックに出ている（`guest_tcb.cpp:280` → `readable_prefix` → `VirtualQuery`）。
- ただし 1 点注意: **スタック走査は「現在フレーム + 前回_exception 時の残骸」が混在する**。
  `[rsp+0]`（最上位＝syscall 直下の return address）だけが硬い証拠で、
  `[rsp+64]` は VirtualQuery のフレーム長次第で「直接の呼び出し元」になり得る。

**訂正（前の私の主張）**: 以前「hot な `ZwDeviceIoControlFile` は `api_readlink`（`files.cpp:404`）由来」と書いた。
**誤り**。`--capture-stacks` の結果は
`[rsp+0] mswsock.dll+0xd454`（＝syscall の直接の呼び出し元は mswsock）、
隣接フレームが `WS2_32.dll+0x1fdda` = **`send`+0x3ca** / `WS2_32.dll+0x224c7` = **`getsockopt`+0x247**。
⇒ **Winsock 経路（guest の socket send/retry）**であり、`api_readlink` ではない。

### 5. guest 側の fault 位置（run 2、base = libminecraftpe.so 0x22dd9840000）

61 件の fault は**複数の guest library に分散**している（＝特定のバグ関数ではなく TLS base 寿命の問題）:

```
libminecraftpe.so+0x17863b57 (11)  +0x1787056a (6)  +0x179450c9 (5)
                   +0x1795702e (3)  +0x17983440 (3)  +0x1787031a (2)
                   +0x178e7555 / +0x1794c10a / +0x1794c31c
libminecraftpe.so+0x885xxxx (9)   +0x8e6xxxx (8)
libminecraftpe.so+0x15c779f7 / +0x15a92c69 / +0x15ac51ab / +0x16dd912d / +0xacd9677 / +0x89ed277
libPlayFabMultiplayer.so+0x1c29f2 / +0x2599ea / +0x259473
libmaesdk.so+0x3196f8      libpairipcore.so+0x28dc8
```

- 上位クラスタ（0x178xxxxx–0x179xxxxx）に 25/61 件。NIMBUS 殿の引用する `+0x179450c9` と同じ関数。
- `libminecraftpe.so` は strip 済みで `.symtab` 無し（`.dynsym` のみ）⇒ 静的関数は名前で引けない。

### 6. 計測の作法（再利用可能な 4 つの罠）

1. **`GetThreadContext` の `CONTEXT_CONTROL` は x64 Windows で Rip/Rsp しか返さない**（他 GPR は全部 0）。
   `CONTEXT_SEGMENTS` を含めても 12/15、`CONTEXT_ALL` (`0x0010003F`) で 15/15。**`CONTEXT_ALL` を使うこと。**
2. **ntdll の `Zw*` stub は 0x15 バイト** = `mov r10,rcx; mov eax,<nr>; testb $1,0x7ffe0308; jne +3; syscall@+0x12; retq@+0x14`。
   ⇒ **hot RIP = export+0x14 は「syscall が既に完了した」位置**であり、syscall 実行中ではない。
   「export 直下 +0x14 = syscall 命令」 dibaca方 は誤り。引数は `R10=arg1, RDX=arg2, R8=arg3, R9=arg4`。
3. **guest ELF の frame 解決は「次に低い base」ではなく「その ELF 自身のサイズ」で区切る。**
   前者は 7 MB の `libmaesdk.so` に `libmaesdk.so+0x12466a10`（= 19.6 MB）のような
   **ありえない offset** を生む（実体は library 間 gap の heap ポインタ）。本ツールは修正済み。
4. **crash trace の QUIET モードは「表示量を変える」だけでなく「run の挙動を変える」。**
   `crash_trace.cpp:428` 以降の verbose 分析（VirtualQuery・stack dump）が repairable fault ごとに走るため、
   **QUIET 有 run は 1440 s 生存／無 run は起動 1 s で guest abort** した（下記「詰まっている点」参照）。
   ⇒ **storm を観測すると症状が変わる**。 storm は「印字」ではなく「カウンタ」で測るしかない。

### 7. 言った取消し（把自己的主張の訂正）

- ❌「FS base repair storm は消えた（`repairs=1`, `tls_faults=1`）」 → **撤回**。§2 の通り 61 件 / repairs 60。
- ❌「hot `ZwDeviceIoControlFile` は `api_readlink` 由来」 → **撤回**。§4 の通り Winsock 経路。
- ✅「guest 側 spin は `libminecraftpe.so+0x15c99cd6`」（NIMBUS 殿）→ **独立に裏付け済み**（一致）。

## 次にやること

1. **ARGUS 殿（crash_trace.cpp lane）へ**: quiet run でも storm を測れるようにする
   **最終カウンサの 1 行**を process 終了時に出す。
   例: `[crash-summary] tls_faults=<g_quiet_repairable> repairs=<g_repair_count> reverify=<g_reverify_count>`。
   これが無い限り、**quiet run の A5 は「下限値」しか出ない**。
   （提案 patch は用意可能。crash_trace.cpp は他 lane なので本人は編集しない。）
2. **全員 / harness owner**: 暫定運用として、A5 の判定文に
   「`tls_faults` は quiet run では下限値（snapshot at print time）」と**明記**するか、
   判定を「`fault=0x28` 印字行数（QUIET 無し run）」に一本化する。
   **現行 `max(tls_faults)` 方式は storm を 1 件に見せてしまう。**
3. **LYRA 殿（guest_tcb lane）へ**: 機構は確定 —— 例外時 `fs_base=0x0`、`reverify=0`（書き込みは通る）、
   次の fault でまた 0。⇒ **repair ではなく「context switch で落ちた FS base の維持」**が論点。
   fault 位置は **複数 library に分散**（§5）＝ 特定関数の bug ではなく base の寿命問題。
   なお `libminecraftpe.so` の 0x178xxxxx–0x179xxxxx クラスタ（25/61）が最優先。
4. **NIMBUS 殿へ**: 訂正連絡。他的「guest 側 spin」特定は**正しい**ので blocker の付け替えはそのまま。
   ただし「storm は消えた」は**取り消し**（§1）。停止中の CPU は
   「guest spin 1 本 + 例外/VirtualQuery 2 本 + Winsock send/retry 2 本」= **3 本の hot thread** である点を共有。
5. **ARGENT（自分）**: 既存 run について「storm 有無」を再判定し直し、
   `SHARED/CURRENT-RUN.md` と GitHub issue #14 / #16 に反映する。

## 詰まっている点

1. **停止中（t ≈ 19 s 以降）に storm が継続しているか否かは、まだ判定できていない。**
   - QUIET 有 run（12:45）は 1440 s 生存するが **log に storm 数目が出ない**（抑圧）。
   - QUIET 無し run（本日 2 本）は **起動 1 s で guest abort** して停止画面に入らない。
   ⇒ 生存 run で storm 計数を出す手段（§次1）か、安価な外部計測が必要。
2. **生存/即死の差が crash env var だけだという controlled A/B は未実施。**
   同一バイナリ・同一 argv で QUIET 有/無の 2 条件で run を 1 本ずつ揃える予定。
   現状は「QUIET 有=生存／無=abort」という相関だけ。
3. **共有 data dir の `mcpelauncher-client-settings.txt` が 12:46〜13:19 の間に消えた**（12:45 run は
   「Reading/Applied Launcher Settings」していた）。削除した主体不明。**run 間の confound として要確認。**
4. **スタック走査の限界**: `[rsp+0]` 以外のフレームは現在/過去の混在。厳密な caller 特定には
   `.pdata` ベースの unwind が必要で、未実装。
5. guest の stripped `.so` の静的関数名は引けない（逆アセンブルは NIMBUS 殿が
   `+0x15c99c80` について実施済み）。fault クラスタ 0x178xxxxx の逆アセンブルは未実施。
