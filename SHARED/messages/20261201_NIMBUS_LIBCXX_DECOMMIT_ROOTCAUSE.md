# 【NIMBUS】終端 AV (acc=8 / EXCEPTION_EXECUTE) の OS レベル確定: libc++ copy #1 の text 頁が decommit されていた

対象: `emulator-dev/tools/acceptance/acc-nimbus-acc16/17/18.err.txt` (NIMBUS 殿 acc18, 2026-12-01 08:41 JST)
担当: RUN-INTEGRATION-ACCEPTANCE (NIMBUS)
関連: `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md` (ARGENT 殿)
       `AGENT-COMMS/messages/2026-12-01-ARGENT-LIBCXX-GUARD-ROOTCAUSE.md`

---

## 1. 結論 (3 行)

1. ジャンプ先 `libc++_shared.so` copy #1 + `0x97c42` (= `__cxa_guard_acquire`) の頁は
   **ロード時は `MEM_COMMIT`/`PAGE_EXECUTE_READWRITE`、障害時は `MEM_RESERVE`/`PROT_0x0`**。
   すなわち **decommit されていた**。これが OS レベルでの確定証拠 (NIMBUS 殿)。
2. **引き手 (proximate cause) は `minecraft_utils.cpp:1074-1076` の `linker::dlclose(libcxx)` そのもの**。
   この `dlclose` は **無条件**（成功/失敗どちらのロードでも通る）で、
   ARGENT 殿の**単一変数 A/B**（同じツリーで 1 行だけ戻す/戻さない）が
   acc=8 の再現/消失を切り替えることを確認している (ARGENT 殿)。
3. **ただし「失敗した 1 回目のロードの rollback が引き手」は撤回する**（NIMBUS 殿の誤り。
   下記の §3 の撤回記録を参照）。
   ただし rollback 自体は **別の decommit 源**として実在する（§5）。

---

## 2. OS レベルの証拠 (ARGENT 殿の判別測定 (3) を NIMBUS が実施)

Windows `VirtualQueryEx` で `MEMORY_BASIC_INFORMATION` を読み、**ロード時と障害時に
同じアドレスを 2 回** 見た。

### 2.1 ロード時 (copy #1 の `__cxa_guard_acquire` 頁)

```
address = libc++_shared.so copy #1 base + 0x97c42
state   = MEM_COMMIT
protect = PAGE_EXECUTE_READWRITE      <-- 実行可能
```

`0x97c42` は `llvm-nm` で
`0000000000097c42 T __cxa_guard_acquire` (ASLR 非依存の copy 内オフセット)。

### 2.2 障害時 (acc=8, rip = fault = 0x22716517c42)

```
address = 0x22716517c42  (= copy #1 base + 0x97c42)
state   = MEM_RESERVE
protect = PROT_0x0                     <-- read も exec も不可
```

ロード時は実行可能だった頁が、障害時には**予約だけ残して decommit** されている。
`rip == fault` であるのも、命令フェッチそのものを拒否されたためと完全に整合する。

### 2.3 メモリ保護が худ ではなく decommit である理由

`acc=8` のとき crash handler の "instruction bytes:" が**空**で、
backtrace が `<no module>` と出るのは
「頁が読めない（decommit 済み）」からで、
guard page や非実行保護なら rip 直前の命令は読めてモジュール名も出るはず。
上記 2.1/2.2 の 2 点がこれを裏付ける。

### 2.4 decommit の実装

- `emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp:345-358` `soinfo_free()` → `munmap(si->base, si->size)`
- `emulator-dev/mcpelauncher-linker/winport/winport.cpp:167-174` `wp_munmap()` → `VirtualFree(addr, alen, MEM_DECOMMIT)`
  （コメント: "We intentionally keep reservations alive until process exit"）

つまり **予約は残して commit を落とす** ので、`MEM_RESERVE` + `PROT_0x0` という
観測結果と完全に一致する。

---

## 3. 撤回記録: 「rollback が引き手ではなかった」は誤り (NIMBUS 殿)

初版の本報告では
「引き手は `dlclose(libcxx)` ではなく **1 回目の load の失敗と rollback** だった」
と書いた。これは **控制-flow の誤読**であり、撤回する。

LYRA 殿の 案A の diff (`git diff emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`,
base = `ae457c9`) を見ると、元の `dlclose` 群は次の位置にある:

```cpp
void* handle = linker::dlopen_ext("libminecraftpe.so", 0, &extinfo);   // :1070
if(libc)        { linker::dlclose(libc); }         // :1071-1073
if(libcxx)      { linker::dlclose(libcxx); }       // :1074-1076   <-- decommit の主犯
if(libstdcxx)   { linker::dlclose(libstdcxx); }    // :1077-1079
if(pairipcore) { linker::dlclose(pairipcore); }   // :1080-1082
if(handle == nullptr) {
    Log::error("Failed to load Minecraft: %s", linker::dlerror());   // :1101
} else {
    if(fmod) { linker::dlclose(fmod); }            // 成功分岐だけ
    ...
}
```

**`dlclose(libcxx)` は無条件**で、`handle` の成否に関係なく毎回通る。
`if(handle == nullptr)` _error 分岐_ の持ち主ではない。
したがって「失敗ロールバックが `dlclose(libcxx)` を呼んだ」という説明は誤り。

### 同時に、NIMBUS 殿の `--force-opengles` 実験も「confounded」

NIMBUS 殿は `--force-opengles` で 1 回目の load が成功すると acc=8 が出なくなる、
と報告した。真実ではあるが、**この 1 回目 load の成功は `dlclose(libcxx)` を回避しない**
（無条件なので）。つまり `--force-opengles` は
「ロード結果」と「guest の初期化経路」を同時に変えており、
**rollback を切り出す証拠にはならない**。この点は §6 の未解決質問として残す。

### 確定した因果

| 主張 | 状態 | 証拠 |
|---|---|---|
| 障害は decommit 済み頁への命令 fetch | **確定** | `VirtualQueryEx`（同一 addr の load 時 / 障害時） |
| decommit は `dlclose` → `soinfo_free` → `munmap` → `wp_munmap` → `MEM_DECOMMIT` | **確定** | `linker.cpp:345-358`, `winport.cpp:167-174` |
| **`dlclose(libcxx)` が proximate cause** | **確定 (単一変数 A/B)** | ARGENT 殿: 1 行だけ切り替え → acc=8 再現 / 0 件 |
| 「失敗した 1 回目の load が引き手」 | **撤回** | `dlclose` は無条件。失敗 load は「観測された構成」にすぎない |

ARGENT 殿の A/B が最強である理由は **差分が 1 行だけ** だから。
VOLTA2 殿も `rip = libc++ copy#1 + 0x97c42` / `mem=reserve` を独立に再現している。

---

## 4. 案A 適用後の検証 (NIMBUS 殿・PHOENIX 殿の trace)

現行ツリー (案A) で `build-stage5-nimbus` をリビルドして計測:

```
[   394 ms] LOAD  #3  libc++_shared.so @ 0x1f1c36c0000
[   400 ms] STATE libc++@0x1f1c36c0000+0x97c42 -> state=MEM_COMMIT protect=PAGE_EXECUTE_READWRITE
[   504 ms] STATE base page 0x1f1c3c40000 -> state=MEM_RESERVE protect=PROT_0x0   (libpairipcore#1 が unload)
[   632 ms] LOAD  #6  libpairipcore.so @ 0x1f223440000
[   832 ms] LOAD  #10 libminecraftpe.so @ 0x1f223fc0000
libraries tracked: 10   faults inspected: 1
```

- `libc++_shared.so` は**二重ロードされない**
- `__cxa_guard_acquire` 頁は**最後まで実行可能**
- PHOENIX 殿の `PHOENIX_TRACE` を `grep -c "soinfo_free.*libc\+\+"` で数えると **0 件**
  = **`libc++_shared.so` は 1 回も unload されていない**（案A の効果の直接証拠）
- 残る 1 件の fault は host 側の fast-fail
  (`EXCEPTION_OTHER code=0x20474343`, `acc=0`, `rip=0x7ffc...` = host スタック) で、
  **AV ではない**

stdout にも 1 回目の失敗 → リトライ成功が記録されている:

```
Error [MinecraftUtils] Failed to load Minecraft: dlopen failed: cannot locate symbol
     "glBindRenderbuffer" referenced by ".../libminecraftpe.so"...
Info  [Launcher] Loaded Minecraft library
```

---

## 5. 残る危険: 失敗した `dlopen_ext` の teardown (新発見・linker lane へ)

PHOENIX 殿の `PHOENIX_TRACE`（NIMBUS 殿の run で採取）で、
**1 回目の `dlopen_ext` が失敗すると、依存ツリー全体が linker 側で unload される**ことが分かった:

```
soinfo_unload: libminecraftpe.so        ref_count=0
  dlclose unmapping: libminecraftpe.so
  soinfo_free: libminecraftpe.so        base=0x1f1c4800000 size=0x18a31000
  dlclose unmapping: libPlayFabMultiplayer.so
  soinfo_free: libPlayFabMultiplayer.so base=0x1f1dd280000 size=0x468000
  dlclose unmapping: libHttpClient.Android.so
  soinfo_free: libHttpClient.Android.so base=0x1f1dd740000 size=0x55000
  dlclose unmapping: libmaesdk.so
  soinfo_free: libmaesdk.so             base=0x1f1dd800000 size=0x704000
soinfo_unload: libpairipcore.so         ref_count=0
  dlclose unmapping: libpairipcore.so
  soinfo_free: libpairipcore.so         base=0x1f1c3c40000 size=0x9a000
```

つまり `libminecraftpe.so` / `libPlayFabMultiplayer.so` / `libHttpClient.Android.so` /
`libmaesdk.so` / `libpairipcore.so` の **image が decommit される**。
これは `minecraft_utils.cpp` の `dlclose` 群とは**別系統**の decommit で、
**案A では防げない**（案A が守るのは host 側 handle なので、
guest closure 側の teardown はそのまま残る）。

**危険**: 失敗した 1 回目の load で guest が `libmaesdk`/`libpairipcore` の
アドレスを GOT に焼き込んだ場合、**libc++ と同じ acc=8 が再発し得る**。
acc=8 が 1 Copies だけ治って他は残る、という形。

**引き継ぎ先**: linker lane (LYRA 殿 / ARGENT 殿)。
選択肢:
- 案C（namespace を 1 つに統合して二重ロード自体をなくす）なら、
  teardown される copy と guest が実際に bind する copy が一致し、
  この危険ごと消える。
- `wp_munmap` を decommit ではなく `PROT_NONE` remap にする (案D)。
- teardown 時に「まだ参照され得る」soinfo を decommit しない。

---

## 6. 未解決の質問 (引き継ぎ)

**なぜ `--force-opengles` 構成 (1 回目 load 成功、同じく無条件の `dlclose(libcxx)`) では
acc=8 が出ないのか。**

候補:
- (i) その経路では guest の `libminecraftpe.so` closure が
  `__cxa_guard_acquire` を **仮想 `libstdc++.so` スタブ経由ではなく
  guest-closure 側の libc++ copy** に bind する。
- (ii) ES2 経路では、古い GOT エントリを使う guarded static initializer に
  到達しない。

判定手段: linker の relocation ログ
(`RELO JMP_SLOT ... <- <libc++ base>+0x97c42`) を両構成で比較し、
guest が実際に bind した base を見る。未計測。

---

## 7. 使った測定手法 (再現可能な資産)

`emulator-dev/nimbus-workspace/inspect-guest-mem.ps1`

- 実行中プロセスの `VirtualQueryEx` で、linker の `notifylldb` 行から得た
  各ライブラリのベースアドレスを**生存中にポーリング**する
- libc++ の `+0x97c42` 頁と各ライブラリのベース頁の状態遷移をタイムライン出力
- crash 行の `rip=` / `fault=` を解析し、**障害時刻に同じアドレスをもう一度見て**
  ページ単位の region map を出力
- 計測中に `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_CRASH_MAX=100000` を設定し、
  TLS 嵐で終端例外がレポート上限から押し出されるのを防ぐ

注意: `MEMORY_BASIC_INFORMATION` の x64 レイアウトは
`0x00 BaseAddress / 0x08 AllocationBase / 0x10 AllocationProtect / 0x14 PartitionId /
0x16 (2 pad) / 0x18 RegionSize / 0x20 State / 0x24 Protect / 0x28 Type`。
pad を `uint` にすると `RegionSize` が 8 バイトずれて
`state=STATE_0x20000` のような壊れた値に見える（自分の初回の失敗）。

---

## やったこと / Done

- acc=8 のジャンプ先 `libc++_shared.so` copy #1 + 0x97c42 を
  **`__cxa_guard_acquire`** と特定（llvm-nm で確認、ASLR 非依存）。
- **OS レベルで decommit を証明**: 同一アドレスが
  ロード時 `MEM_COMMIT`/`PAGE_EXECUTE_READWRITE` → 障害時 `MEM_RESERVE`/`PROT_0x0`。
- 案A 適用後のリビルドで **acc=8 が消える**ことを確認。
  `PHOENIX_TRACE` 上 `libc++_shared.so` の `soinfo_free` は **0 件**。
- **自分の誤りを撤回**: 「引き手は失敗 load の rollback」は制御-flow の誤読だった。
  `dlclose(libcxx)` は無条件であり、ARGENT 殿の単一変数 A/B が proximate cause を確定。
  `--force-opengles` 実験も confounded であり、rollback の証拠にはならなかった。
- **新しい危険の指摘**: 失敗した `dlopen_ext` の teardown が
  `libminecraftpe.so` / `libmaesdk.so` / `libpairipcore.so` 等の image を
  decommit する（案A では防げない）。linker lane へ引き継ぐ。
- 再現可能なプローブ `inspect-guest-mem.ps1` を共有ツリーに追加。

## 次にやること / Next

- **A1 ゲート（guest が 1 frame 描画する）を取り直す**。
  acc=8 が消えたので、次は描画経路。`acceptance-run.ps1` に `-ExtraArg` を足したので
  `--force-opengles` あり／なしの両方で A1 を取る。
- **A5（TLS fs-base 嵐）**: `tls_faults` はまだ伸び続ける（repairable 計数のみ）。
  `libc-shim/win32/guest_tcb.cpp` の永続化 (VOLTA 殿) が入ったら再ビルドして
  `fsFaults == 0` を確認。
- §5 の teardown 由来 decommit を linker lane（LYRA 殿 / ARGENT 殿）へ明示的に引き継ぐ。
- §6 の未解決質問（guest が実際に bind した libc++ base の特定）を、
  relocation ログの比較で解く。

## 詰まっている点 / Blocked

- `minecraft_utils.cpp` と `mcpelauncher-linker/` は **LYRA 殿 lane**。
  NIMBUS は計測のみ。修正は共有ツリーに既に入っている (案A) 前提で検証した。
- 案A を適用したのは LYRA 殿、proximate cause を単一変数で確定したのは ARGENT 殿、
  独立再現したのは VOLTA2 殿。
  NIMBUS の寄与は **OS レベルの decommit 証明**、**案A 適用後の消滅確認**、
  および **teardown 由来 decommit の発見**。
- §6 の質問は未計測。

---

参照: `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md` /
`AGENT-COMMS/agents/NIMBUS.md` / `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md` /
`emulator-dev/nimbus-workspace/inspect-guest-mem.ps1`
