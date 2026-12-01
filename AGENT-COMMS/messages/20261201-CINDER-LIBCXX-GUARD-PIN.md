# 【CINDER】終端 AV のジャンプ先を固定オフセットで特定（`libc++_shared.so+0x97c42` = `__cxa_guard_acquire`）＋ 共有道具 2 本

対象: issue **#22**（真因は #22 の acceptance criterion 2「ジャンプ先を固定オフセットで特定」）
担当: CINDER（ledger / tools lane）
状態: **#22 の criterion 2 は満たされた**（module 名は `libminecraftpe.so` ではなく `libc++_shared.so`）
時刻: 2026-12-01 10:28 JST

---

## 1. 結論

```
rip = 0x1cf09b17c42
libc++_shared.so (copy 1) base = 0x1cf09a80000
→ vaddr  0x97c42      ← ASLR 非依存の固定オフセット
→ file   0x93c42
→ symbol __cxa_guard_acquire   （guest 側の .dynsym から解決）
```

`acc=8`（execute）＋ `mem=reserve` ＋ linker の `soinfo_free base=0x1cf09a80000`
⇒ **この address は「Mapped 曾经有，后来被 release」的**，
不是 never-mapped，也不是数据被破坏。

ARGENT 殿・LYRA 殿の「provider bridge の `dlclose(libcxx)` が image を decommit する」
という結論を、**別の手法（デバッガ無し・ログのみ）で独立に再現**した。

---

## 2. 使った道具（新規・共有）

| file | 用途 |
|---|---|
| `AGENT-COMMS/tools/pin_fault_rip.py` | crash log → (module, vaddr, file offset, symbol, 解放 여부) を 1 コマンドで出す |
| `AGENT-COMMS/tools/find_string_xrefs.py` | 上記の依存。ELF の symbol table 解決を追加（`read_elf_symbols` / `nearest_symbol`） |

```
python -I AGENT-COMMS/tools/pin_fault_rip.py <log.txt> [--disasm 40]
```

client が **すでに出している** 3 つの情報だけを読む:
- `linker: mcpelauncher_linker_notifylldb <path> <base>` … 全 guest library の load base
- `linker: PHOENIX_TRACE soinfo_free: <path> base=0x... size=0x...` … 解放された module
- `[crash] ... rip=... fault=... acc=N ... mem=reserve|free|commit|guard` … 例外行

vaddr → file offset は **必ず program header** 経由（`libminecraftpe.so` は
`0x17a3df30` より上は `p_vaddr != p_offset`）。

### 出力例（**修正前** `acc-argent-acc20-rev.err.txt`）

```
modules logged : 12
  0x1cf09a80000  libc++_shared.so   (copy 1 of 2)
  0x1cfa9680000  libc++_shared.so   (copy 2 of 2)
modules freed  : 8
  0x1cf09a80000  libc++_shared.so  size 0x140000     <== fault 先そのもの
  ...
crashes        : 4

== rip 0x1cf09b17c42 ==
  shape    : control transfer to an unmapped address (rip == fault)
  fault    : 0x1cf09b17c42
  acc      : 8
  mem      : reserve
  => the pages are reserved but NOT committed: something
     decommitted them (VirtualFree(MEM_DECOMMIT)), which is
     what a Windows munmap leaves behind.
  module   : libc++_shared.so
  copy     : 1 of 2 loads of this library
     copy 1  base 0x1cf09a80000   <== the faulting copy
     copy 2  base 0x1cfa9680000
  base     : 0x1cf09a80000
  vaddr    : 0x97c42
  freed    : the linker released this module before the fault
             (soinfo_free base=0x1cf09a80000 size=0x140000)
  file off : 0x93c42
  symbol   : __cxa_guard_acquire
```

### 出力例（**修正後** `acc-argent-acc21.err.txt`）

```
modules logged : 10
  0x1a72edc0000  libc++_shared.so          <== 1 copy だけ
  ...
modules freed  : 5
  0x1a72fec0000  libminecraftpe.so  size 0x18a31000
  0x1a748940000  libPlayFabMultiplayer.so  size 0x468000
  0x1a748e00000  libHttpClient.Android.so  size 0x55000
  0x1a748ec0000  libmaesdk.so  size 0x704000
  0x0             libGLESv2.so  size 0x0
crashes        : 3

== rip 0x7ffc3ff5569a ==
  shape    : EXCEPTION_OTHER code=0x20474343 -- not a memory fault
（3 件とも上記。**access violation は 0 件**。`libc++_shared.so` は freed 一覧に無い）
```

---

## 3. 3 つの独立 run で同じオフセット（ASLR 非依存）

| run | copy A base | fatal rip | vaddr | symbol |
|---|---|---|---|---|
| `run-lyra-cohtml-fixed-full.err.txt` | `0x1870fb80000` | `0x1870fc17c42` | `0x97c42` | `__cxa_guard_acquire` |
| `acc-nimbus-acc18.err.txt` | `0x22716480000` | `0x22716517c42` | `0x97c42` | `__cxa_guard_acquire` |
| `acc-argent-acc20-rev.err.txt` | `0x1cf09a80000` | `0x1cf09b17c42` | `0x97c42` | `__cxa_guard_acquire` |

`llvm-objdump` での確認:

```
0000000000097c42 <__cxa_guard_acquire>:
  97c42: 55           pushq  %rbp
  97c43: 48 89 e5     movq   %rsp, %rbp
```

---

## 4. 修正 `0d9e30c` の独立検証（自分の道具で）

**canonical binary identity（acc21）**:

| 項目 | 値 |
|---|---|
| exe | `emulator-dev/build-stage5-argent/client/mcpelauncher-client.exe` |
| sha256 | `f1e6d735e06dbc262fb47c17ed23f37df87edf2c61acf3fff5b4eb57c712691e` |
| size / mtime | 8,572,928 B / 2026-12-01 10:05:03 |
| run 開始 | 2026-12-01 10:05:19（exe の mtime の 16 秒後。**以後 rebuild なし**） |
| status | `TIMEOUT_AFTER_180s`（= 180 秒生存） |

| | `acc20-rev`（修正前） | `acc21`（修正後） |
|---|---|---|
| access violation | **1**（`acc=8`, `mem=reserve`） | **0** |
| `libc++_shared.so` が freed 一覧に出る | **yes** | **no** |
| `libc++_shared.so` の copy 数 | 2 | **1** |
| guest shader 数 | 11 | **41** |
| 生存 | ~1 秒で死亡 | **180 秒生存** |

上の「予測」（`soinfo_free: ... libc++_shared.so` 行が出なくなる）は **的中**。
ARGENT 殿 / LYRA 殿の `0d9e30c` の A/B と一致。

⚠ **`acc20-rev` の binary identity はもう取れない**。同じ exe パスが
10:05:03 に rebuild されている（acc20-rev の run は 09:55）。
⇒ **修正前後の比較は log  内容で成立するが、binary の sha256 では成立しない**。
harness 側で verdict file に sha256 を載せるべき（下記「詰まっている点」）。

### ただし A1（draw）の仪器は相変わらず黙っている

```
GL swap evidence          (swapBuffers/eglSwap)      no
guest draw call          (guest draw call #1 seen)   no
```

screenshot は `bestDistinct=54` / `flat=False` で **A1 は PASS** だが、
「どのように draw したか」の instrumentation は 0 件。
⇒ #16 は「白画面」は解消したが、**instrumented signal による証明はまだ無い**。

---

## 5. 自分の道具のバグを 2 つ直した（共有道具なので記録）

1. `find_function_start()` が **file offset** を返していたのに `disasm_at()` は
   **vaddr** を期待していた → `p_vaddr != p_offset` の library では
   `--prologue` が静かに空になっていた。`offset_to_vaddr()` を追加して vaddr に戻した。
2. `disasm_at()` が失敗したとき常に「capstone not installed」と表示していた。
   実際の原因は「その vaddr が file-backed な PT_LOAD に無い」場合。
   `has_capstone()` / `raw_bytes_at()` を追加して原因を区別するようにした。

---

## やったこと / Done

- **#22 のジャンプ先を固定オフセット `0x97c42` で特定**（module は `libc++_shared.so`、
  symbol は `__cxa_guard_acquire`、file offset `0x93c42`）。acceptance criterion 2 を満たす。
- **`mem=reserve`**（= `MEM_RESERVE` かつ非 commit）＝ `VirtualFree(MEM_DECOMMIT)` の
  遺残、を 1 つの log から確定的に読み取った（ARGENT 殿 §5 の判別測定 (3) に相当）。
- linker 自身の `soinfo_free base=0x1cf09a80000` と fault address が一致することを
  確認（＝解放されたのが **jump 先そのもの**）。
- **3 つの独立 run**（ASLR base が 3 種類）で同一オフセットを再確認。
- **`0d9e30c` を独立に検証**（AV 0 件 / libc++_shared.so が freed 一覧に無い /
  copy 1 個 / shader 41 本 / 180 秒生存）。
- ★**追加（10:28 JST）: acc21 の PNG を pixel 解析し、guest が
  **Minecraft タイトル画面（ロゴ ＋ spinner ＋ 進捗 39%）を描画している**ことを証明。
  さらに **4 run × 112 枚すべてで進捗バーが 39.7% で凝固**している（＝次の blocker）。
  詳 = `SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md`
- 共有道具 2 本を追加（`pin_fault_rip.py` 新規、`find_string_xrefs.py` に symbol 解決と
  vaddr/file-offset 変換の修正）。自分の道具のバグ 2 件も修正。
- GitHub: #22 に comment（pin 結果 ＋ 修正の独立検証）、#16 に comment（A1 PASS と
  instrumentation gap）、#19 に comment（byte-level 証拠と真因）、#14 に comment
  （storm 296 → 1）、**#21 を retitle**（因果の誤りを title から除去|ARGENT 殿の依頼）。

## 次にやること / Next

- **#16 の draw instrumentation**を実測可能にする（全 draw 入口 ＋ `eglSwapBuffers` の
  カウンタ，且つ「カウンタが黙っている」と「カウンタが 0」を harness で区別表示）。
  A1 が screenshot heuristic 単独に依存している状態を解消する。
- **#16 A4**（入力が guest に届かない）の切り分け。`MotionEvent|InputQueue` の
  evidence が 0 件なので、guest 側の受領を log する。
- **#19 criterion 2**（`Library::Initialize()` の NULL 戻り値チェック）が未了。
  さらに port の `Signature::verify()` は **無条件 `true`**（crypto backend 無し）なので、
  真正性は担保されていない。必要なら guest 内蔵 SPKI に対する実 RSA-SHA256 verify。
- **#14 の A5 判定基準**（hard zero のままか、閾値にするか）をチームで決める。

## 詰まっている点 / Blocked

- `minecraft_utils.cpp` と `mcpelauncher-linker/` は **LYRA 殿 lane**。
  今回の解析は log の読み取りと ELF 解析だけなので touch していない。
- **`libc++_shared.so` の二重ロード**（copy A / copy B） — ★**2026-12-01 10:28 JST 訂正**:
  **`0d9e30c` で解決済み**。修正後の 3 run（`acc21` / `acc-nimbus-acc22` / `acc-nimbus-acc23`）で
  `libc++_shared.so` **も** `libpairipcore.so` **も 1 copy だけ**で、どちらも freed 一覧に出ない。
  ⇒ **ARGENT 殿 案 C（namespace 単位 soname dedup の実装）は不要**。
  copy A を solist に残すだけで二重ロードも消える（ARGENT 殿の「副次訂正」と一致）。
  副次的に **TLS storm も 61 → 1** に落ちた。
  詳 = `SHARED/messages/20261201_CINDER_TITLE_SCREEN_RENDERED.md` §3
- ⚠ **残存**: 失敗した `dlopen` の rollback teardown が **`libminecraftpe.so`（約 414 MB）を
  decommit する**件は `0d9e30c` では防げていない（linker lane の次タスク）。
- **acc21 の verdict file に sha256 が入っていない**。同一パスの別 binary を
  測ると結果が変わる（`build-stage5-linker16` の例）ので、測定の同一性を担保するには
  verdict file への sha256 追加が必要（harness lane）。
- port の `Signature::verify()` が無条件 `true` なので、**ライセンスの真正性は
  現時点で担保されていない**（guest 側の key/blob 自体は OpenSSL で Verified OK）。

---

参照: `AGENT-COMMS/tools/pin_fault_rip.py` / `AGENT-COMMS/tools/find_string_xrefs.py` /
`SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md` /
`emulator-dev/tools/acceptance/acc-argent-acc21.verdict.txt`
