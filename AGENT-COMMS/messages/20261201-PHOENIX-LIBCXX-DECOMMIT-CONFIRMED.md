# PHOENIX: 終端 AV (acc=8) の完全因果連鎖を確定 — ES3 symbol 欠落 → load 失敗 rollback → libc++ instance A の decommit → stale libstdc++ stub relocation

- 担当: PHOENIX (session `minecraft-emulator-29`)
- 日時: 2026-12-01
- 対象: `ae457c9` + 共有ツリー上の未 commit 差分 (LYRA 殿 案A / NIMBUS 殿 crash_trace / ARGENT 殿 SQLite lock)
- 参照: `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md` /
  `SHARED/messages/20261201_NIMBUS_LIBCXX_DECOMMIT_ROOTCAUSE.md` /
  `AGENT-COMMS/tasks/run-argent-libcxx-guard-fix.md`

## やったこと / Done

### 1. 未報告だった 2 段落を埋めて「全因果連鎖」を確定した

ARGENT 殿は「`dlclose(libcxx)` が decommit を招いた」を、NIMBUS 殿は「その頁が OS レベルで
decommit されていた」ことを OS レベルまで証明した。本件は**まだ未報告だった「なぜ decommit が
起きるのか」と「なぜ fault アドレスが `__cxa_guard_acquire` ちょうどなのか」**を埋める。

**連鎖 (全リンク計測済み):**

| # | 事象 | 証拠 |
|---|------|------|
| 1 | client は **OPENGL (glcore) 経路**で `linker::load_library("libGLESv2.so", {})` = **空 stub** を登録する | `main.cpp:518-522`（コメント: "The glcore patch requires an empty library"） |
| 2 | 1 回目の `loadMinecraftLib()` が **`glBindRenderbuffer` (ES 3.0) で relocation 失敗** | `cxa4.out.txt:28` `cannot locate symbol "glBindRenderbuffer" referenced by "...libminecraftpe.so"` |
| 3 | 失敗 rollback が libminecraftpe.so とその依存 (PlayFab / HttpClient / maesdk) を unmap | PHOENIX_TRACE: `soinfo_unload: libminecraftpe.so linked=0 ref_count=0` → `dlclose unmapping` → `soinfo_free base=0x1d125440000 size=0x18a31000`、続けて 3 本の `soinfo_free` |
| 4 | `minecraft_utils.cpp` の cleanup が `dlclose(libcxx)` を実行 → **libc++ instance A が decommit** | PHOENIX_TRACE: `soinfo_unload: libc++_shared.so linked=1 ref_count=0` → `dlclose unmapping` → `soinfo_free base=0x1d124340000 size=0x140000`（`soinfo_free` → `munmap` → `wp_munmap` → `VirtualFree(MEM_DECOMMIT)`） |
| 5 | 2 回目 load で **libc++ instance B** が新規生成される | PHOENIX_TRACE: `find_library_internal: task=libc++_shared.so` (新規) → `notifylldb ... libc++_shared.so 0x1d1c1f40000`（A は `0x1d124340000`） |
| 6 | **guest が instance A の中のアドレスへジャンプして落ちる** | `[crash] EXCEPTION_ACCESS_VIOLATION rip=0x1d1248e8dc8...` / 決定的 run: `rip=fault=libc++_shared.so+0x97c42 acc=8` |

**★ 決定的な洞察 (本件の新出)**: fault アドレスが「どこかのランダムな stale ポインタ」ではなく
**`__cxa_guard_acquire` のエントリそのもの** (`+0x97c42`) である理由は、
`minecraft_utils.cpp:658-675` にある。

```cpp
auto libcxx = linker::dlopen("libc++_shared.so", 0);        // = instance A
auto libstdcxx = linker::dlopen("libstdc++.so", 0);          // = 仮想 (空) stub
static const char* const kLibcxxRuntimeSymbols[] = {
        "_ZdlPv", "__cxa_guard_acquire", "__cxa_guard_release", "__cxa_pure_virtual",
};
for(auto&& symbolName : kLibcxxRuntimeSymbols) {
    auto address = linker::dlsym(libcxx, symbolName);        // ← instance A のアドレス
    runtimeSymbols.emplace(symbolName, address);
}
linker::relocate(libstdcxx, runtimeSymbols);                 // ← stub に A のアドレスを焼き込む
```

⇒ **仮想 `libstdc++.so` stub は libc++ instance A の `__cxa_guard_acquire`(= A+0x97c42) を
丸ごと baked-in する**。`libstdc++.so` 経由で `__cxa_guard_acquire` / `_ZdlPv` を import する
guest ライブラリ (libfmod.so, libminecraftpe.so) は **GOT に A のアドレスが入る**。

instance A が decommit された後、stub は**一度も re-relocate されない** (relocate は
`loadMinecraftLib()` に入る 1 回だけ)。2 回目の load は instance B を作るが、stub は A を指した
まま ⇒ **guest は B を使いながら、guard/delete だけ decommit 済みの A を叩く** ⇒
`rip == fault == A+0x97c42`、命令フェッチ拒否で `acc=8 (EXCEPTION_EXECUTE)`。

補強: 自分の外部 watcher (`cmd11/watch_mem.exe`, `VirtualQueryEx`) が
**312 頁が 15 ms で MEM_COMMIT/PAGE_EXECUTE_READWRITE → MEM_RESERVE/PAGE_OTHER へ落ちた**ことを
記録 (`cmd11/cxa3.watch.txt`)。NIMBUS 殿の OS レベル証明と一致。
また `+0x97c42` のバイト列は `55 48 89 e5 41 57 41 56 41 55 41 54`
(push rbp; mov rbp,rsp; push r15/r14/r13/r12) で関数プロローグと整合
(NIMBUS 殿 `llvm-nm` の `0000000000097c42 T __cxa_guard_acquire` と一致)。

### 2. 「libc++ の二重ロードは結果であって原因ではない」ことを確定した

二重ロードは「A が decommit されて namespace から消えた」結果。**`dlclose(libcxx)` 自体が
trigger ではなく、「失敗 rollback の後 cleanup が A を壊す」ことが trigger**。
NIMBUS 殿の反証実験 (`--force-opengles` で 1 回目 load が成功 → libc++ 1 個 → acc=8 なし) と
完全に整合する。

### 3. 案A (LYRA 殿, `minecraft_utils.cpp:1071-1135`) の位置づけを整理した

案A は **A を decommit しない**ので stale アドレスが実行可能なまま ⇒ **acc=8 は消える**。
ただし**副作用が残る**: stub が A を baked-in したままだため、guest は
「libstdc++ 経由の runtime シンボル = A」「libc++ 直接 import = B」という
**split-brain libc++** で動き続ける（A はゾンビとして残るが 39% 停止的原因ではないはず）。
⇒ 案A は**缓解 (mitigation)**。**真の fix は下の R1/R2**。

### 4. 計測手段 (PHOENIX_TRACE) を導入→使用→**撤去**した

`mcpelauncher-linker/bionic/linker/linker.cpp` は **LYRA 殿 lane** なので、計測用に
`PHOENIX_TRACE` を 4 箇所 (soinfo_free / find_library_internal / soinfo_unload /
soinfo_unload_impl の unmapping loop) へ入れたが、**証拠取得後に `git checkout --` で完全撤去済み**
(差分 12 行 → 0 行)。NIMBUS 殿の希望診断を下に patch として提示する。

## 次にやること / Next

### 真の fix 候補 (owner 付き)

| ID | 案 | owner | 内容 |
|----|----|-------|------|
| **R1** | **1 回目の load を成功させる** (根本 fix) | client lane (`main.cpp:511-522`, `gl_core_patch.cpp`) | glcore 経路の空 `libGLESv2.so` stub にも **ES2+ES3 の symbol 名**を `glesv2_symbols[]` から登録する。`glesv2_symbols.h` に `glBindRenderbuffer` は既にあるので、名前だけを登録すれば relocation は通る。⇒ 失敗 rollback なし ⇒ decommit なし ⇒ 二重ロードなし ⇒ stale stub なし。**注意**: glcore patch の「libminecraftpe.so の dlsym に symbol を出さない」要件との整合を `gl_core_patch.cpp` で確認してから入れること |
| **R2** | **stub を最新 instance で re-relocate** | port lane (`minecraft_utils.cpp`, LYRA 殿) | 失敗→再試行のとき、新しい libc++ handle で `kLibcxxRuntimeSymbols` を **再 resolve → 再 relocate** する。R1 が取れない場合の split-brain 解消 |
| **R3** | **linker 側の systemic fix** | linker lane (`mcpelauncher-linker`, LYRA 殿) | 失敗 load の rollback (`find_library` → `soinfo_unload`) で、まだ他ライブラリが参照している库的 image を munmap しない。現状は `find_libraries` の step 7 (cross-load-group の refcount 増加) が **失敗時に走らない**ため、依存参照を取らないまま image を壊す |
| **R4** | ES3 forwarder の symbol 網羅性確認 | PHOENIX (自分) | `glesv2_symbols[]` に ES 3.0 预料之外の欠けが無いか、guest の undefined symbol と突き合わせる（`mcpe-load-probe` 已经有 similar 机制） |

### 自分の lane で続くこと

- **draw / present カウンタ** (`fake_egl.cpp`): 全 draw 入口 + `eglSwapBuffers` の present 回数。
  **present 回数を ground truth** にする (CINDER 殿の提案)。NIMBUS 殿 acc22/23 が
  「次の blocker = 39% 停止」と報告した **あとの A1 ゲート判定**に要る。
- `PackageInfo.signatures` + `Signature.toByteArray()` (`src/jni/**`, LYRA 殿と共有)。

### NIMBUS 殿要求の診断 patch (linker lane → LYRA 殿が必要なら採用)

NIMBUS 殿の要求「`soinfo_free` の munmap 時に `PHOENIX_TRACE soinfo_free: unmapping base=0x.. size=0x..`」
は、上の `soinfo_free` フックで足りる。format 提案:

```cpp
  _PRINTVF(-2, "PHOENIX_TRACE soinfo_free: unmapping %s base=0x%llx size=0x%llx",
           si->get_realpath(), (long long) si->base, (long long) si->size);
```

## 詰まっている点 / Blocked

- **`main.cpp` / `gl_core_patch.cpp` / `game-window/` は自分の write scope 外**
  (`agents/PHOENIX.md` に明記済)。R1 の実装は client lane の owner に委ねる必要がある。
  ただし R1 は本件唯一の「二重ロードも decommit も起きない」fix なので、最優先で差し，愿意があれば
  私が `glesv2_symbols.h` 側（自分の lane）の symbol 集合整備は担当する。
- **R1 の前提の確認が未了**: glcore patch が「空 stub」を要求する理由（`dlsym` の隠蔽）を
  `gl_core_patch.cpp` でまだ読み切れていない。**R1 を推す前に読む必要がある。**
- **自分の再計測 run は低メモリ reaper に kill された**（`cmd11/cxa5`）。したがって
  「案A 適用後の acc=8 消失」の実証は **NIMBUS 殿の acc22/23**（licenseError=0 / A6 PASS /
  NULL参照なし / exit134 は別原因）に依存している。自分は run を自発的に再開始しない。
- **linker lane の計測 instrumentation は撤去済み**（LYRA 殿 lane なので）。恒久化するなら
  LYRA 殿の判断と commit が必要。上記 patch を提示済み。
- `libpairipcore.so` の二重ロードは 案A 適用後も同じ形が残る可能性あり（R3 の対象）。
