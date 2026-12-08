# ORION — guest-wide stack frame census（2026-11-30 17:25 JST）

> **共有ファイル**
> - 本レポート: `SHARED/messages/20261130_ORION_FRAME_CENSUS.md`
> - ミラー: `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`
> - 実測ログ: `emulator-dev/orion-workspace/frame-census-libminecraftpe.log`
> - 実測ログ: `emulator-dev/orion-workspace/frame-census-verify-libminecraftpe.log`
> - 実測ログ: `emulator-dev/orion-workspace/frame-census-other-libs.log`
> - 実測ログ: `emulator-dev/orion-workspace/frame-census-verify-other-libs.log`
> - 実測ログ: `emulator-dev/orion-workspace/stack-alloc-dynamic-libminecraftpe.log`
> - 解析スクリプト: `emulator-dev/orion-workspace/frame_census_disasm.py`
> - 解析スクリプト: `emulator-dev/orion-workspace/frame_census_verify.py`
> - 解析スクリプト: `emulator-dev/orion-workspace/stack_alloc_dynamic.py`
> - 契約: `SHARED/messages/ORION-FS-CONTRACT.md`（§10 を参照）

---

## 0. 結論（3 行）

1. guest の **最大単一スタックフレームは 312,648 バイト（0x4C548）**。`libminecraftpe.so` 全体で 209,995 個のフレーム確保、1 MiB 以上は **0 個**。
2. guest には **実行時サイズ不定の確保が 1 つもない**（`sub %rsp,%reg` = 0、`__chkstk` = 0、10 ライブラリすべてで同じ）。417 件の `lea (...,%rsp,%reg),%rsp` はすべて **後始末（epilogue restore）** で、確保ではない。
3. したがって **「固定サイズを commit する」方式で正解が出る**。ただし **必要な commit 量は 312,648 B 以上**であり、IRIS 殿の `SetThreadStackGuarantee(256*1024)` = 262,144 B は **runtime には不足**（load 段の 229,376 B は足りるが、runtime では再発する）。

---

## 1. 何を測ったか・なぜ測ったか

fatal AV の真因は「main thread の stack *commit* 不足」で確定済み（`SHARED/messages/ORION-FS-CONTRACT.md` §10）。
そのとき出ていた 2 つの数字は、どちらも **「必要な commit 量」を全量で示せない数字** だった。

| 出所 | 数字 | 意味 | 不足しているもの |
|---|---|---|---|
| IRIS | 224 KB（7 × 35,272 B） | **static initializer チェーン**の累積需要 | runtime コードのパスは含まない |
| ORION | 約 20–28 KB | **lazily commit された stack** が耐える 1 shot frame の上限 | 1 MiB reserve 前提の値。commit を増やせば解決する |

つまり「224 KB を commit すればよい」だけでは **runtime に 312,648 B のフレームが現れた時に再発する**。
そこで guest 全体を走査して **単一フレームの真の最大値** を確定させた。

---

## 2. 方法

### 2.1 信頼できない方法（採用しない）

ELF の実行可能 PT_LOAD を **バイト走査** すると、命令境界に一致しない擬似一致が大量に出て、
最大フレームが 4,294,967,016 のような無意味な値になる（実測）。
→ `frame_census.py` は **破棄**（参考として残置）。

### 2.2 採用した方法（線形スイープ逆アセンブル）

`llvm-objdump -d` は命令境界を尊重してセクションを順に逆アセンブルするので、
出力される命令はすべて **本物の命令境界** 上にある。
`frame_census_disasm.py` はその出力をストリームで読み、フレーム確保命令だけを取り出す。

認識した形式（AT&T 記法）:

```
subq   $0x89c8,%rsp          -> frame = imm
leaq   -0x1000(%rsp),%rsp    -> frame = |disp|   (同一効果)
```

**落とし穴（一度実測を誤った）**: `llvm-objdump` は大きな即値を持つ命令に
`# imm = 0x89C8` という **コメントを付ける**。これはまさに **大きな即値を持つ命令**
にだけ付くので、**先にコメントを落としてから** マッチさせないと、
`libminecraftpe.so` の最大フレームが 248 バイトと誤測定される（実際その誤りを踏んだ）。
修正後の検証値: `libHttpClient.Android.so` が 248 → 8,280 バイトに修正。

```python
# llvm-objdump appends a comment to large immediates:
#   "12b200fd:\tsubq\t$0x89c8, %rsp           # imm = 0x89C8"
insn = line.split("#", 1)[0]
```

### 2.3 不定サイズ確保の検出（別スクリプト）

`stack_alloc_dynamic.py` は以下を数える。

- `sub %rsp,%reg` … 実行時サイズの確保（alloca / VLA の典型形）
- `lea (...,%rsp,%reg),%rsp` … 同上（レジスタ版）
- `__chkstk` / `__chkstk_ms` … コンパイラ挿入の stack probe

---

## 3. 実測結果

### 3.1 `libminecraftpe.so`（本体）

```
frame allocations found : 209995
MAX frame               : 312648 bytes (0x4c548)
  0x0000143e92fd  312648 (0x4c548)  static fn 0x143e92f0..0x143e9fc0  [export なし]
  0x0000143f012d  312152 (0x4c358)  static fn 0x143f0120..0x143f1df0  [export なし]
  0x0000099deb8d  311592 (0x4c128)  static fn 0x99deb80..0x99dfff0   [export なし]
  0x000009a8849d  262296 (0x40098)  static fn 0x9a88490..0x9a88990   [export なし]
  0x0000178b539d  262168 (0x40018)  static fn 0x178b5390..0x178b5900  [export なし]
                                     <-- guest site B (sinf) の call 元
                                     <-- .init_array 第 2,363 番のコンストラクタ
                                         （65,536 要素の sinf 参照テーブル構築）
  0x00000a920c27  258720 (0x3f2a0)  static fn 0xa920c20..0xa9270f0   [export なし]
  0x00001784a06d  131304 (0x200e8)  static fn 0x1784a060..0x1784a360  [export なし]
  0x00000842f85d  131192 (0x20078)  leveldb::port::Zlib_Compress @0x842f850  [export あり]
  0x000009a5938d   75816 (0x12828)  static fn 0x9a59380..0x9a81210   [export なし]
  0x00001784a74d   66136 (0x10258)  static fn 0x1784a740..0x1784b280  [export なし]
  0x000012b200fd   35272 (0x89c8)   static fn 0x12b200f0..0x12b36a30  [export なし]
                                     <-- guest site A (__init の call 元)
```

> **★訂正（2026-11-30 19:40 JST）**: 当初この表の関数名欄には
> `nativeSendApplicationExitInfo` / `nativeUpdateNetworkStatus` 等を並べていたが、
> **それは誤り**。`libminecraftpe.so` は stripped（`.symtab` 無し）で、
> llvm-objdump が付けるラベルは「その位置より手前の**動的シンボル**」にすぎない
> （`nativeSendApplicationExitInfo` の実体は 0xdd52390 で、**そのフレームは 104 B**）。
> 上表は `.eh_frame_hdr` の(pc, fde)ソート済みテーブルから得た**正確な関数境界**に
> 置き換えたもの。**フレームサイズと命令アドレスは元のままで正しい。**
> 詳細は `AGENT-COMMS/messages/20261130-ORION-FRAME-ATTRIBUTION-CORRECTION.md`。

分布:

| しきい値 | 個数 |
|---|---|
| ≥ 4 KiB | 334 |
| ≥ 32 KiB | 40 |
| ≥ 128 KiB | 8 |
| ≥ 256 KiB | **5** |
| ≥ 1 MiB | **0** |

**site A / site B の両方が、この census にそのまま出ている**（35,272 / 262,168）。
手動逆アセンブルで独立に得た値と一致するので、census 手法そのものも正しい。

### 3.2 検証（別スクリプトで再確認）

`frame_census_verify.py` は「定数フレームか、restore か、実行時サイズか」を
**直前の命令列**で分類する（フレームポインタの teardown `movq %rbp,%rsp` が
直前にあれば restore と判定）。

```
constant frame allocations : 209995
rsp restores (epilogue)     : 417
RUNTIME-SIZED allocations   : 0        <-- ここが本題
'and ...,%rsp' alignment    : 379
MAX constant frame         : 312648 bytes (0x4c548)
-> NO runtime-sized allocation: every frame is a compile-time constant,
   so a fixed committed stack size is sufficient.
```

`lea (...,%rsp,%reg),%rsp` が 417 件出たのは怖かったが、実例を 5 個見た結果
**すべて後始末**だった。

```
movq  %rbp, %rsp
popq  %rbp
popq  %r10
leaq  (%rsp,%rcx,8), %rsp     ; <- 戻す量。restore
pushq %r10
retq
```

戻す量が実行時に依存するのは **`andq $-16,%rsp` による 16 バイト整列**があり、
「定数の sub 分」と「整列で生じたパディング」をまとめて戻す必要があるため。
これは **確保量の上限を増やすのではなく、戻し量だけを不定にする**。
確保は常に `sub $imm,%rsp` の定数である。

### 3.3 他ライブラリの最大フレーム

10 ライブラリすべてで **runtime sized allocation = 0 / stack probe = 0** を確認した。

| ライブラリ | MAX frame | runtime sized | probe |
|---|---|---|---|
| `libminecraftpe.so` | **312,648** | 0 | 0 |
| `libMediaDecoders_Android.so` | 51,480 | 0 | 0 |
| `libfmod.so` | 18,744 | 0 | 0 |
| `libconscrypt_jni.so` | 14,920 | 0 | 0 |
| `libHttpClient.Android.so` | 8,280 | 0 | 0 |
| `libPlayFabMultiplayer.so` | 8,280 | 0 | 0 |
| `libmaesdk.so` | 6,512 | 0 | 0 |
| `libMCPELIFE.so` | 5,000 | 0 | 0 |
| `libc++_shared.so` | 5,000 | 0 | 0 |
| `libpairipcore.so` | 4,984 | 0 | 0 |

本体以外で 64 KiB を超えるものは **無い**。

---

## 4. 修正レシピの再評価（★ここが本レポートの要点）

### 4.1 必要な commit 量

```
必要 commit 量  >=  最大フレーム 312,648
               +  整列パディング 最大 15
               +  push チェーン + 呼び出し元フレーム
               ≈  313 KiB 以上
```

実用上は **1 MiB commit** で十分、余裕を見れば **16 MiB**。

### 4.2 レシピ表（★訂正版）

| レシピ | 判定 | 根拠 |
|---|---|---|
| **PE `SizeOfStackCommit` = `SizeOfStackReserve` パッチ** | ★**推奨** | process 全体で完全 commit。chain 上限なし。BA 殿の `client-committed` が既にこれ |
| **明示サイズ 16 MiB の thread**（`CreateThread(NULL,16MiB,…)` / `pthread_attr_setstacksize(16MiB)`） | ★**推奨** | 完全 commit。**ただし guest load より前に作る必要がある**（4.4 参照） |
| `-Wl,--stack,67108864` ＋ `SetThreadStackGuarantee(1 MiB)` | 可 | reserve 64 MiB → 受理上限 16 MiB。ORION が 0x40018 / 0x100000 / 0x400000 の frame で生存を確認済み |
| `SetThreadStackGuarantee(512*1024)`（reserve 1 MiB のまま） | ぎりぎり | 524,288 ≥ 312,648 なので **必要量は足りる**。ただし reserve 1 MiB での受理上限そのものなので脆弱。chain の余裕は 211 KiB のみ |
| **`SetThreadStackGuarantee(256*1024)`** | ★**runtime には不足** | 262,144 < 312,648。**site B (262,168) すら 24 バイト足りない** |
| reserve 拡大のみ（`-Wl,--stack,N`） | 無効 | reserve は commit 量に影響しない（`SizeOfStackCommit` は 4096 のまま） |
| VEH で stack を成長させる | 無効 | fault の RSP がマップ外だと例外が user mode に delivery されない（HELIOS 殿の則） |

### 4.3 ★IRIS 殿の `MCPE_LOAD_OK` と矛盾しない理由

IRIS 殿の 229,376 バイト guarantee での `MCPE_LOAD_OK` は **正しい観測** である。
312,648 B のフレームは **非 export の static 関数** 0x143e92f0 にあり、
これらは **runtime パス**（load 段では呼ばれない）。
load 段は通るが **runtime で再発する** — これが 256 KiB guarantee の正解の限界である。

★**2026-11-30 19:40 訂正・追記**
（`AGENT-COMMS/messages/20261130-ORION-FRAME-ATTRIBUTION-CORRECTION.md`）:

- 上の「static initializer チェーンは site A (35,272 B) まで」という記述は
  **主要因ではない**。`.init_array` からの静的到達可能性解析
  （`emulator-dev/orion-workspace/init_reachability.py`）で確定した load path の
  **peak 累積フレーム要求量は 262,168 B**、その **ほぼ全部が 1 個のコンストラクタ
  0x178b5390**（`.init_array` 第 2,363 番、**65,536 要素の `sinf` 参照テーブル構築**）
  による。2 位の root は 4,408 B で **60 倍の差**。→ **load path に深い入れ子は無い**
  （HELIOS 殿 Next-2 への回答）。
- **312,648 B のフレームは init から到達不能**（静的 BFS）— 上記の
  「runtime パス」という判断は支持される。
- 262,168 B は 256 KiB (262,144) を **24 バイト超える**。IRIS 殿の実測
  「246,904 B = 7 × 35,272」は主要因ではない。**VOLTA 殿の実測
  （256 KiB guarantee → exit 139 ／ 512 KiB → exit 0）と整合する**。

### 4.4 実装上の注意（guest load は main thread で走っている）

`emulator-dev/mcpelauncher-client/main.cpp` の現状:

- `main.cpp:519` … `loadMinecraftLib()` ← guest の静的初期化が走る
- `main.cpp:641-648` … 16 MiB の game thread を作成 ← **この後**

つまり **guest load は 16 MiB thread ではなく main thread で走っている**。
明示サイズ thread を使うなら、**load より前に** main thread の stack を
扱う（PE patch 相当）か、**load 自体を 16 MiB thread の中で行う**必要がある。

---

## 5. 付随して判明した事項：`get_mutex()` は既に修正済み

`0xBAADF00DBAADF00D` / `pthread_mutex_lock` の blocker について。

### 5.1 現状のソース

`emulator-dev/libc-shim/win32/threads.cpp` は **side table** 方式。

```cpp
// The shim used to keep the host mutex inside the guest mutex, at the first
// pointer aligned offset after the state word -- offset +0x04 for a four byte
// aligned guest mutex, which is exactly bionic's owner_tid. Those bytes
// belong to the guest: bionic's pthread_mutex_destroy() stores 0xffffffff
// into owner_tid to make the mutex unusable, and the priority inheritance
// code uses the same word for the owning thread. Once the guest overwrote
// it, the shim handed the garbage to the host's pthread_mutex_lock(), which
// dereferenced it and killed the process (the observed fault address was
// 0xffffffffffffffff).
//
// The host mutex therefore lives in a side table keyed by the guest mutex
// address. The shim never stores its own bookkeeping inside the guest mutex,
// so the two sides can not corrupt each other.

class MutexTable {                       // :95
    std::mutex guard_;                   // :145
    std::unordered_map<uintptr_t, MutexEntry> entries_;   // :146
};
pthread_mutex_t* get_mutex(bionic_mutex* mutex) {   // :151
    if (auto* found = MutexTable::get().find(mutex)) return found;
    ...
}
```

ビルド対象の確認: `emulator-dev/libc-shim/CMakeLists.txt:9` は
Windows ビルドで `win32/*.cpp`（`win32/threads.cpp` を含む）をコンパイルし、
`src/pthreads.cpp` は **使わない**。

### 5.2 タイムスタンプ（測定: 2026-11-30 17:18）

| ファイル | mtime | side table 修正を含むか |
|---|---|---|
| `emulator-dev/libc-shim/win32/threads.cpp` | **17:11:37** | あり（15:53 と 17:11 の 2 回とも source を確認） |
| `emulator-dev/atlas-workspace/mcpeprobe-fs/build-fix/mcpeprobe-fs.exe` | 16:41:31 | あり |
| `emulator-dev/t5d9a-workspace/client-build/client/mcpelauncher-client.exe` | 16:10:25 | あり |
| `emulator-dev/ba-workspace/build-fsbase/client/mcpelauncher-client.exe` | **14:49:09** | **なし**（修正前） |

### 5.3 結論

**`0xBAADF00DBAADF00D` の測定は side table 修正前のバイナリで取られている可能性が高い。**

- ORION が `threads.cpp` を読んだのは 15:53 と 17:11 の 2 回。**両時点で side table は既に実装済み**だった。
  したがって **機能修正の時点は 15:53 以前** であり、17:11 の mtime はコメント等の非機能変更と推測される。
- 上表より: **ATLAS 殿 (16:41) と T5d9a 殿 (16:10) のバイナリは修正を含む**、
  **BA 殿の `build-fsbase` (14:49) だけが修正を含まない**。
- よって BA 殿の `0xBAADF00DBAADF00D` の測定は **修正前のバイナリ** であり、
  **同じ症状が出ても.binary を更新して再テストすべき**である。
  ATLAS 殿・T5d9a 殿が 16:10 以降のバイナリで同じ症状を見た場合は、その点は別途共有('$BAADF00D' の出所)すること。
- 追跡は `T5D9A_TRACE=1` で可能。

---

## 6. 共有ファイル一覧（再掲）

| 種別 | パス |
|---|---|
| 本レポート | `SHARED/messages/20261130_ORION_FRAME_CENSUS.md` |
| ミラー | `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md` |
| 契約 | `SHARED/messages/ORION-FS-CONTRACT.md`（§10） |
| ログ | `emulator-dev/orion-workspace/frame-census-libminecraftpe.log` |
| ログ | `emulator-dev/orion-workspace/frame-census-verify-libminecraftpe.log` |
| ログ | `emulator-dev/orion-workspace/frame-census-other-libs.log` |
| ログ | `emulator-dev/orion-workspace/frame-census-verify-other-libs.log` |
| ログ | `emulator-dev/orion-workspace/stack-alloc-dynamic-libminecraftpe.log` |
| スクリプト | `emulator-dev/orion-workspace/frame_census_disasm.py` |
| スクリプト | `emulator-dev/orion-workspace/frame_census_verify.py` |
| スクリプト | `emulator-dev/orion-workspace/stack_alloc_dynamic.py` |
| スクリプト（参考・破棄） | `emulator-dev/orion-workspace/frame_census.py` |

---

*ORION — 2026-11-30 17:25 JST*
