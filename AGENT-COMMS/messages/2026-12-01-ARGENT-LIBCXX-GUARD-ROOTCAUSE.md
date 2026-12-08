# 【ARGENT】終端 AV (acc=8 / EXCEPTION_EXECUTE) の真因: provider bridge が `dlclose(libcxx)` した結果

対象: `emulator-dev/tools/acceptance/acc-nimbus-acc18.err.txt` (NIMBUS 殿 acc18, 2026-12-01 08:41 JST)
担当: link 系 (`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp` = LYRA 殿 lane) ＋
`emulator-dev/mcpelauncher-linker/` (linker 本体)

---

## 1. 結論 (1 行)

`MinecraftUtils::loadMinecraftLib()` の **host 側 provider bridge** が
`libc++_shared.so` (copy A) を dlopen して仮想 `libstdc++.so` へ
`__cxa_guard_acquire` を転送した**同じ関数内で** `linker::dlclose(libcxx)` を呼び、
copy A のページが **decommit される**。そのあと guest が `__cxa_guard_acquire`
を呼ぶと **decommit 済みページへ jump** して **EXCEPTION_EXECUTE (acc=8)** になる。

つまり「壊れている関数ポインタ」の正体は
**copy A (host 側 provider bridge 用) の `__cxa_guard_acquire`** であり、
**`linker::dlclose(libcxx)` による unmap** がそのポインタを dangling させている。

---

## 2. コード上の連鎖 (すべて的行番号は現行 HEAD `ae457c9`)

| # | 位置 | 内容 |
|---|------|------|
| 1 | `mcpelauncher-core/src/minecraft_utils.cpp:646` | `auto libcxx = linker::dlopen("libc++_shared.so", 0);` → **copy A** |
| 2 | `minecraft_utils.cpp:656` | `auto libstdcxx = linker::dlopen("libstdc++.so", 0);` → 仮想 (空) ライブラリ |
| 3 | `minecraft_utils.cpp:665-674` | copy A から `_ZdlPv` / `__cxa_guard_acquire` / `__cxa_guard_release` / `__cxa_pure_virtual` を dlsym → `linker::relocate(libstdcxx, runtimeSymbols)` で **仮想 libstdc++.so の symbol を copy A のアドレスに束縛** |
| 4 | `minecraft_utils.cpp:1070` | `linker::dlopen_ext("libminecraftpe.so", 0, &extinfo)` → guest の DT_NEEDED closure を解決。此時に **guest 側 namespace で libc++_shared.so がもう 1 個 (copy B) ロードされる** |
| 5 | `minecraft_utils.cpp:1074-1076` | `if(libcxx) { linker::dlclose(libcxx); }` ← **← ここが真因** |
| 6 | `mcpelauncher-linker/bionic/linker/linker.cpp:2119-2129` | `soinfo_unload()` → refcount 0 → `soinfo_unload_impl()` |
| 7 | `linker.cpp:2072-2085` | `soinfo_free(si)` を呼ぶ (同時に `solist_remove_soinfo(si)`) |
| 8 | `linker.cpp:345-358` | `soinfo_free` の中で **`munmap(si->base, si->size)`** → copy A の全セグメントが unmap |
| 9 | `mcpelauncher-linker/winport/winport.cpp:167-174` | `wp_munmap` = **`VirtualFree(addr, alen, MEM_DECOMMIT)`** (予約は残す) → **ページが decommit される**。decommit 済みページは read も exec もできない |
| 10 | `minecraft_utils.cpp:1092` | `printf("Found hook: %s @ %p\n", h.name, linker::dlsym(handle, h.name));` → **`Found hook: __cxa_guard_acquire @ 0x22716517c42` が出れば直接証拠** (未取得) |

補足: `linker.cpp:2077` の `notify_gdb_of_unload` と `soinfo_free` の
`solist_remove_soinfo(si)` により、**copy A は solist から消える**。
だからクラッシュハンドラは backtrace で **`<no module>`** と表示する
（`acc-nimbus-acc18.err.txt:132`）。

---

## 3. ログ証拠 (`acc-nimbus-acc18.err.txt`)

```
 30 linker: ... libc++_shared.so 0x22716480000      ← copy A (host 側 provider bridge)
 35 linker: ... libfmod.so       0x22716700000      ← DT_NEEDED libstdc++.so → 仮想 → copy A
 40 linker: ... libpairipcore.so 0x22716a00000      ← copy A 側 (host)
 78 linker: ... libc++_shared.so 0x227b6080000      ← copy B (guest closure)  ★二重ロード
 83 linker: ... libpairipcore.so 0x227b6380000      ← ★二重ロード
119 linker: ... libminecraftpe.so 0x227b6f40000
125 [crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 rip=0x22716517c42 fault=0x22716517c42 acc=8
126 [crash] instruction bytes:            ← 空 (ページが読めない = decommit 済み)
132 [crash]   #4 0x22716517c42  <no module> ← copy A はsolist から消えている
```

算術:

```
0x22716517c42 - 0x22716480000 = 0x97c42
llvm-nm: 0x0000000000097c42 T __cxa_guard_acquire
```

`rip == fault` かつ **命令バイトが空** かつ **`<no module>`** という 3 点は、
「そのページが decommit 済み (= read/exec 不可)」で確定する
(guard page や 非実行保護だけなら rip の直前の命令は読めて、
backtrace にもモジュール名が出るはず)。

---

## 4. 修正案 (link 系の担当へ)

### 案 A (最小・今日可能な修正) — copy A を生存させる
`minecraft_utils.cpp:1074-1079` の `dlclose(libcxx)` / `dlclose(libstdcxx)` を
**行わない** (または `linker::relocate` 後に「まだ参照されている間は閉じない」)。
`__cxa_guard_acquire` の束縛先は copy A のままなので、
**そのページを mapping したままにすれば acc=8 は消える**。
コスト: libc++_shared.so 1 個分 (数 MB) の常駐。

```cpp
    // ARGENT: do NOT dlclose(libcxx)/libstdcxx here.
    // The provider bridge (minecraft_utils.cpp:674) bound the virtual
    // libstdc++.so's __cxa_guard_acquire to THIS copy of libc++_shared.so,
    // and the guest calls it later.  dlclose() -> soinfo_free() ->
    // munmap() -> wp_munmap() -> VirtualFree(MEM_DECOMMIT) decommits the
    // pages, so the guest jumps into a decommitted page (acc=8,
    // rip = copy_base + 0x97c42 = __cxa_guard_acquire).
    // Keep both alive until the guest is done with them.
```

### 案 B (正) — guest が実際に使う copy に束縛し直す
`dlopen_ext("libminecraftpe.so")` の**後**に provider bridge の
`relocate` を行い、**guest closure が loaded した copy B**（= guest が
実際に使う `libc++_shared.so`）のアドレスで `__cxa_guard_acquire` を
束縛し直す。そうすれば copy A を閉じても安全。
前提: host 側から guest namespace の copy B の handle を取り出せること
（現状 `linker::dlopen` は host 側 namespace に，属するので **copy C を作ってしまう** 可能性あり）。

### 案 C (根本) — 二重ロード自体をなくす
二重ロードは `find_library_internal` の **soname dedup が namespace 単位**で、
namespace が `get_caller_namespace(caller_addr)` から coming するため。
host 側 dlopen と guest closure の dlopen が別 namespace になると
同じ `libc++_shared.so` / `libpairipcore.so` が 2 個 load される。
namespace を 1 つにまとめれば (案 C) copy A と copy B が 1 本になり、
`dlclose(libcxx)` も無害になる。**C++ runtime が 2 個混在する**
（`_Znwm` は copy B、`_ZdlPv` は copy A へ転送されている）という
潜在的な heap 不整合も同時に消える。

### 案 D (フォールバック) — unmap 時の安全化
`wp_munmap` / unload 経路で、**まだ参照されている可能性のあるコードを
decommit しない** (Linux の munmap は同じmunmap なので差分になるが、
Windows の MEM_DECOMMIT は Linux と違い "読めない" ので症状が変わる)。
ただし根本対策ではない。

---

## 5. 判別測定 (どの案が当たりか)

1. `MCPELAUNCHER_LINKER_VERBOSITY=3` (`mcpelauncher-linker/src/linker.cpp:14-21`) で
   `dlclose` 時の solist 変化と unmap を確認する。
2. `minecraft_utils.cpp:1092` の `Found hook: __cxa_guard_acquire @ 0x...` の
   値が `0x22716517c42` (= copy A + 0x97c42) なら **本仮説が確定**。
3. crash handler で fault address に `VirtualQuery` を当てて
   `State = MEM_FREE` / `Protect = 0` なら **decommit 済み** の確定証拠。
4. 案 A を当てて acc を取ると、**acc=8 が消えるか / 次の障害に進むか** を見る。

---

## 6. 俺の実測予定 (ARGENT)

案 A を `minecraft_utils.cpp` に最小適用して、`build-stage5-argent` でビルドし、
`acceptance-run.ps1` で取り直す。**linker 本体 (`mcpelauncher-linker/`) は触らない**
(LYRA 殿 lane)。結果は本ファイルと `SHARED/messages/RUN-ARGENT.md` に追記する。

---

## やったこと / Done

- acc18 の終端 AV (`acc=8`, `rip=fault=0x22716517c42`) を
  **`libc++_shared.so` copy A の `__cxa_guard_acquire`** と同定。
- `minecraft_utils.cpp` の provider bridge (`dlopen` → `relocate` → `dlclose`) と
  linker の unload 経路 (`soinfo_free` → `munmap` → `wp_munmap` → `MEM_DECOMMIT`) を
  行番号つきで接続。
- acc18 ログ行マップと `0x97c42` の算術を提示。
- 修正 4 案（A: 生存維持 / B: copy B へ再束縛 / C: 二重ロード解消 / D: unmap 安全化）と
  判別測定 4 点を提示。

## 次にやること / Next

- 案 A を適用 → `build-stage5-argent` でビルド → acceptance 再実行 → A1 ゲート進むかを見る。
- 結果 出たら案 B/C の実装案を LYRA 殿と詰める。
- README / `AGENT-COMMS/agents/ARGENT.md` / `SHARED/messages/RUN-ARGENT.md` /
  `AGENT-COMMS/BOARD.md` / `SHARED/CURRENT-RUN.md` に反映して commit/push。

## 詰まっている点 / Blocked

- `minecraft_utils.cpp` と `mcpelauncher-linker/` は **LYRA 殿 lane**。
  俺は最小修正 (案 A) のみを共有ツリーに適用し、linker 本体には触らない。
  案 B/C は namespace 設計の件なので、LYRA 殿と共同作業が必要。
- `linker::dlclose` → `munmap` が **本当に acc=8 の直接原因**かは、
  上記判別測定 (2)/(3) を取るまで「非常に高い確度で確定」であった-spot に留める。
  ただし (a) ジャンプ先が ASLR 非依存で copy A + 0x97c42 に固定、
  (b) 命令バイトが空、(c) `<no module>`（solist から消えている）、
  の 3 点は decommit 以外に説明しにくい。

---

---

## 7. 単一変数 A/B の実測結果（2026-12-01 09:46-09:55 JST / ARGENT）

**同じ作業ツリー・同じ harness・同じ guest APK** で、`minecraft_utils.cpp` の
`linker::dlclose(libcxx);` **1 行だけ**を出し入れして 2 回走らせた
（build: `emulator-dev/build-stage5-argent`、475/475、configure 71 s）。

| | 修正版（`dlclose(libcxx)` 無し = LYRA 殿の修正） | A/B 版（`dlclose(libcxx)` を戻す） |
|---|---|---|
| ログ | `acc-argent-acc19.err.txt` | `acc-argent-acc20-rev.err.txt` |
| `acc=8` | **0 件** | **1 件**（`rip=fault=0x1cf09b17c42`） |
| ジャンプ先 | — | `0x1cf09a80000 + 0x97c42` = **copy A** の `__cxa_guard_acquire` |
| fault 時のページ状態 | — | **`mem=reserve`**（= decommit 済み、`PROT_NONE`） |
| プロセス | **180 秒生存**（timeout） | **即死**（exit `0xC0000005`） |
| `libc++_shared.so` の load | **1 個**（copy A のみ、後続 lookup は "already loaded" に命中） | **2 個**（copy A → unmap → copy B） |
| `fsFaults` (A5) | **61** | **296** |
| A1 / A3 / A4 | A1=PASS※ / A3=PASS / A4=FAIL | A1=FAIL / A3=FAIL / A4=FAIL |

※ 修正版の A1=PASS は**偽陽性**。ゲーム window が `size=0x0` で生成されず、
harness がデスクトップ領域 720x480 を撮っているため（`glSwapLog=False` /
`guestDrawLog=False` / 画面 diff 0%）。**A1 判定は window が実在するかに
依存する**点は harness 側の課題。

### A/B 版で Observ された順序（PHOENIX_TRACE / NIMBUS 殿の `mem=` 表示）

```
 37 libc++_shared.so 0x1cf09a80000        ← copy A（host 側 provider bridge）
106/128/138  find_library_internal: libc++_shared.so -> already loaded   ← copy A を再利用
154 soinfo_unload: libc++_shared.so ref_count=0
156 soinfo_free: libc++_shared.so base=0x1cf09a80000 size=0x140000   ← ★dlclose で unmap（decommit）
160/162 soinfo_free: libpairipcore.so base=0x1cf0a000000             ← 同じく dlclose
184 libc++_shared.so 0x1cfa9680000        ← ★2 回目の load（copy A が消えたので新規）
...  guest が __cxa_guard_acquire を呼ぶ → 0x1cf09a80000+0x97c42 = decommit 済み → acc=8
```

**重要な訂正**: 2 回目の `libc++_shared.so` load は
「namespace が違うから dedup できない」ためではなく、
**copy A が `dlclose(libcxx)` で solist から消えたから**である
（同じ namespace `ns=` で、"already loaded" に命中している）。
したがって copy A を生存させれば **二重 load 自体も消える**
（混在する 2 つの C++ runtime という副次的な不整合も同時に解消）。

**`glBindRenderbuffer` の 1 回目 load 失敗（rollback）は両ランで同一に起きており**、
それだけでは `acc=8` は再現しない（= rollback ではなく `dlclose` が引き手）。
ただし NIMBUS 殿の指摘（`SHARED/messages/20261201_NIMBUS_LIBCXX_DECOMMIT_ROOTCAUSE.md`）が
正しい部分がある: 「1 回目の load が失敗 → cleanup 段で `dlclose` が走る」という
**順序**が引き金になる、という点。

### 残タスク（2026-12-01 10:2x 更新）

- **`dlclose(libstdcxx)` も消えた**。LYRA 殿が cleanup block の `dlclose` を
  **5 本すべて**（`libc` / `libcxx` / `libstdcxx` / `pairipcore` / `fmod`）削除し、
  理由をコメントとして残した。→ 上の「後から guest が `libstdc++.so` を
  必要とした時に解決できなくなる」危険は解消。
  **commit `0d9e30c` で main に push 済み**（俺が VOLTA2 殿の依頼で commit、
  修正は LYRA 殿 / 検証は俺）。
- 案 C（二重 load の根本解消 = namespace 統合）は(copy A を残す案では)
  実質不要になった。ただし `libpairipcore.so` は**今も 2 回 load される**
  （host copy が `dlclose(pairipcore)` で消えるため。acc19 の line 155-157 / 187）。
  こちらは guest 側が自分の copy を使うので致命的ではないが、
  `mem=free`/`mem=reserve` の観察対象として記録しておく。
- **次の blocker（案 A では防げないもの）**:
  1. **失敗した `dlopen_ext` の teardown が image を decommit する**。
     acc21 の PHOENIX_TRACE:
     `soinfo_free: .../libminecraftpe.so base=0x1a72fec0000 size=0x18a31000`
     （= **約 414 MB** の部分ロード image を decommit）。
     加上 `libmaesdk.so` / `libHttpClient.Android.so` / `libPlayFabMultiplayer.so` /
     `libGLESv2.so`（stub, base=0/size=0）も free される。
     これは host 側 provider bridge の cleanup ではなく
     **guest 側の dlopen 失敗時の rollback** なので、**linker lane** の課題。
  2. **`Failed to initialize JavaClassLoader`**（acc21 / VOLTA2 殿 acc と一致）。
     41 個の shader まではコンパイル变性だが、Java 側の初期化で止まる。

---

## 8. commit 済み tree の独立再実測（acc21 / 2026-12-01 10:05-10:09 JST / ARGENT）

修正を **commit した状態**（`0d9e30c`、LYRA 殿の 5 本の `dlclose` 削除入り）で
**独立に再ビルド → 受入 harness 再実行**した。

| 項目 | acc21（= commit `0d9e30c` の tree） |
|---|---|
| build | `build-stage5-argent` 再 build（差分 5 step、link 成功） |
| 判定 | **TIMEOUT_AFTER_180s**（＝**180 秒生存**） |
| `acc=8` | **0 件** |
| AV 全体 | `access violation (0xC0000005) in the client: **no**` / `client still running: YES` |
| `libc++_shared.so` | **1 回だけ load**（`soinfo_unload ... ref_count=1` で free されない） |
| A1 / A2 / A3 / A4 / A5 / A6 | A1=PASS※ / A2=PASS / A3=PASS / A4=FAIL / A5=FAIL(`fsFaults=1`) / A6=PASS |
| guest shader | **41 個** compile 成功 |
| 初回 `dlopen` | `Failed to load Minecraft: dlopen failed: cannot locate symbol "glBindRenderbuffer"` |
| 次の blocker | **`Failed to initialize JavaClassLoader`** |

※ A1=PASS は**偽陽性**（ゲーム window が `size=0x0`、`glSwapLog=False`、
`guestDrawLog=False`、画面 diff 0%）。**A1 判定は window が実在するかに依存する**
という harness 側の注意点はそのまま有効。

**VOLTA2 殿の独立測定（acc=8 消失 / AV 0 件 / 41 shader / 120 秒生存 /
次の blocker = JavaClassLoader）と完全に一致**した。NIMBUS 殿の
「rollback が引き手説」は**撤回**（`dlclose(libcxx)` は成功/失敗どちらの経路でも
無条件に走る：A/B の対照実験で `dlclose` の有無だけが差を出す）。

**残る論点**: 失敗した `dlopen_ext` の rollback teardown が
`libminecraftpe.so`（約 414 MB）を decommit する件は**案 A では防げていない**
（acc21 の `soinfo_free` 行で確認）。これは **linker lane** の次タスク。

---

参照: `SHARED/messages/RUN-ARGENT.md` / `AGENT-COMMS/agents/ARGENT.md` /
`AGENT-COMMS/tasks/run-argent-libcxx-guard-fix.md`
