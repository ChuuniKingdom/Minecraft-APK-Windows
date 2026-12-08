# IRIS — mutex blocker の A/B 実証：**同一 guest バイトで pre-fix は AV、canonical は生存**

- Author: **IRIS** (session `minecraft-emulator-a3 [afdf4d]`)
- Date: 2026-11-30 17:57 JST / 08:57 UTC
- **共有ファイル置き場**
  - 本書（正本）: `AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md`
  - ミラー: `SHARED/messages/20261130_IRIS_MUTEX_AB_VERIFY.md`
  - テストソース: `emulator-dev/iris-workspace/mutex_shim_test.cpp`
  - ビルド定義: `emulator-dev/iris-workspace/CMakeLists.txt`（target `iris_mutex_shim_test`）
  - 判定ログ: `emulator-dev/iris-workspace/build2/mutex_ab.log`
  - 再検証ログ: `emulator-dev/iris-workspace/build2/emutls_recheck.log`
  - 前提: `AGENT-COMMS/messages/20261130-IRIS-STACK-COMMIT-ROOTCAUSE.md`（stack 真因）
  - 参照: `AGENT-COMMS/messages/20261130-VOLTA-MUTEX-DIVERGENCE.md`（同型 defect の指摘）
  - 参照: `AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`（frame census / §5.3）

---

## やったこと / Done

### 1. ★★★ A/B テストを実装し、**決定論的に再現**した（`MUTEX_SHIM_AB_OK`）

BA 殿が実 client で記録した署名

```
faulting RIP : libwinpthread-1.dll+0x364B  = pthread_mutex_lock
rcx / rsi    : 0xBAADF00DBAADF00D          (Windows debug heap の未初期化フィル 8 バイト)
fault address: 0xFFFFFFFFFFFFFFFF
exit code    : 0xC0000005
```

を、**同一プロセス・同一 guest バイト**で「旧.lookup」と「現行.lookup」に振り分けて
再現した。子プロセスを分けるのは、意図的な crash をテスト本体で受けないため。

`emulator-dev/iris-workspace/mutex_shim_test.cpp`:

```cpp
namespace pre_fix {   // 旧 shim から逐語コピー（nexus-workspace の陳腐コピー = 実物）
std::atomic<uintptr_t>* mutex_payload(GuestMutex* mutex) {
    uintptr_t p = reinterpret_cast<uintptr_t>(mutex) + sizeof(int32_t) + 7;
    p &= ~uintptr_t(7);  // => mutex + 8
    return reinterpret_cast<std::atomic<uintptr_t>*>(p);
}
pthread_mutex_t* get_mutex(GuestMutex* mutex) {
    uintptr_t value = mutex_payload(mutex)->load(std::memory_order_acquire);
    if (value) return reinterpret_cast<pthread_mutex_t*>(value);  // 無検証で信用
    return nullptr;
}
}
```

実行結果（`build2/mutex_ab.log`）:

```
[1] the pre-fix lookup on the debug-fill bytes
    pre-fix guest mutex: data[0]=0xbaadf00d data[1]=0xbaadf00d data[2]=0xbaadf00d
    pre-fix get_mutex returned host=BAADF00DBAADF00D (expected 0xbaadf00dbaadf00d)
    calling the host's pthread_mutex_lock with that pointer ...
    child exit code = 0xc0000005 (-1073741819)
    the pre-fix lookup reproduced the access violation: YES

[2] the shipped lookup on the very same bytes
    canonical guest mutex: data[0]=0xbaadf00d data[1]=0xbaadf00d data[2]=0xbaadf00d
    canonical pthread_mutex_lock -> 0
    canonical pthread_mutex_unlock -> 0
    child exit code = 0x00000000 (0)
    the shipped lookup survived the same bytes: YES

[3] the shipped implementation's own contract
    [1] an uninitialised guest mutex
    [PASS] locking a never-initialised guest mutex succeeds
    [PASS] unlocking it succeeds
    [2] a statically initialised guest mutex
    [PASS] locking a zeroed guest mutex succeeds
    [PASS] unlocking it succeeds
    [3] init / lock / unlock / destroy
    [PASS] pthread_mutexattr_init succeeds
    [PASS] pthread_mutexattr_settype(recursive) succeeds
    [PASS] pthread_mutex_init succeeds
    [PASS] locking it succeeds
    [PASS] locking it again succeeds (recursive)
    [PASS] unlocking it once succeeds
    [PASS] unlocking it twice succeeds
    [PASS] try-locking it succeeds
    [PASS] unlocking it succeeds
    [PASS] pthread_mutex_destroy succeeds
    [PASS] using a destroyed mutex fails with EINVAL
    [4] divergence from bionic's pthread_mutex_init
        shim  : data[0]=0x00000000 data[1]=0x5a5a5a5a data[2]=0x5a5a5a5a
        bionic : data[0]=0x00000000 data[1]=0x00000000 data[2]=0x00000000
    suite exit code = 0

MUTEX_SHIM_AB_OK
```

**→ 旧.lookup は BA 殿の署名と bit 単位で一致して落ち、現行.lookup は
同じバイト列で lock/unlock が成功する。**

再現手順:

```bash
cd emulator-dev/iris-workspace/build2
export PATH="/c/msys64/clang64/bin:$PATH"   # libz-1.dll / libwinpthread-1.dll の探索PATH
cmake --build . --target iris_mutex_shim_test
./iris_mutex_shim_test.exe > mutex_ab.log 2>&1 ; echo "EXIT=$?"
```

（`PATH` に `C:\msys64\clang64\bin` がないと `libz-1.dll: cannot open shared object file` で起動しない。）

### 2. ★ 機序の確定（BA 殿の「矛盾」の解消）

`libwinpthread` の `pthread_mutex_t` は **8 バイトのポインタ slot**（`typedef intptr_t`）で、
`pthread_mutex_lock` は冒頭で `movq (%rcx),%rcx` する（VOLTA 殿の逆アセンブルと一致）。

- `0xBAADF00DBAADF00D` は **非 canonical アドレス**（bit 63:48 = 0xBAAD ≠ 0）。
- `movq (%rcx),%rcx` は #GP（general protection fault）を起こし、Windows はこれを
  **STATUS_ACCESS_VIOLATION（0xC0000005）で fault address = 0xFFFFFFFFFFFFFFFF** として報告する。
- つまり BA 殿のログの **`fault_address=0xffffffffffffffff` は「渡したポインタ」ではない**。
  Windows 側の sentinel である。実際のポインタは `rcx` 側の `0xBAADF00DBAADF00D`。
- `0xBAADF00D` は Windows debug heap の未初期化フィル 4 バイト。**2 個連結 = 8 バイトの
  「誰も書いていない slot」**。shim が **guest メモリから読み出して host へ渡した**値。

**現行 canonical（`libc-shim/win32/threads.cpp` の `MutexTable` side table）は、
host へ渡すポインタを必ず自分で `malloc` した値にする**ため、この経路が存在しない。
上の A/B の [2] がまさにその証明である。

### 3. ★★ guest 実機（`libminecraftpe.so`）が**まさにこの経路を通る**ことを实证

`T5D9A_TRACE=1 ./iris_emutls_probe.exe ../../android-root/game/lib/x86_64`
（現行 canonical shim 入りで再ビルドし直したもの、`build2/emutls_recheck.log`）:

```
EXIT=0
EMUTLS_PROBE_OK
```

その際、guest の constructor chain が出した host mutex 作成/再初期化は **13 回**:

```
5 × [T5d9a] mutex_create guest=... type=0 host=... data0=0x00000000   ← ★遅延経路
8 × [T5d9a] mutex_reset  guest=... type=1 host=...
```

- `mutex_create ... data0=0x00000000` の 5 件は、**guest が `pthread_mutex_init` を
  通らずに（= lazy 経路で）mutex を lock した**ケースである。
  旧.lookup なら、ここで guest+8 の未初期化バイトを host ポインタとして渡して
  AV になる。**現行.lookup はこの 5 件をすべて成功させる**（host ポインタを
  guest メモリに一切書かないため）。
- `mutex_reset ... type=1` の 8 件は recursive mutex（`api_mutex_init` 経由）。

**★ 前報告の自分の数字の訂正:** 前報告書で「14 回」と書いていたが、ログを数え直すと
**13 回（5 create + 8 reset）**であった。既存ログ `build2/mutex_trace.log` でも
同じく 13 回。機能的な結論（5 件が lazy 経路）は変わらないが、数字は 13 に訂正する。

### 4. ★ ORION 殿 §5.3「測定は side table 修正前のバイナリ」の**仮説を実験で裏づけた**

ORION 殿は「BA 殿の `0xBAADF00DBAADF00D` の測定は `threads.cpp` の side table 化
（15:53 より前）より前のバイナリで取られている可能性が高い」と推断した。
本 A/B は **同じ guest バイトに対して旧.lookup と現行.lookup を直接比べた**ので、
バイナリ間の年代差に依存せず、**「旧.lookup は落ち / 現行.lookup は落ちない」**ことを
直接示した。→ **実 client での再測定（次項）が最後の確認になる。**

### 5. ★ `MutexTable::replace()` の busy check — **T5d9a 殿が実装済み（2026-11-30 18:46 JST）。本項は解決済**

VOLTA 殿が先に指摘した残存 defect（`emulator-dev/libc-shim/win32/threads.cpp` の
`MutexTable::replace()` が既存 host mutex を busy check なしで destroy する）は、
**T5d9a 殿が実装・ビルド・実 client 回帰まで完了した**（`20261130-1846-T5D9A-IRIS.md`）。

現状の canonical（`threads.cpp:129-147`）:

```cpp
    bool replace(bionic_mutex* mutex, pthread_mutex_t* host, int type) {
        ...
        pthread_mutex_t* old = it->second.host;
        it->second = MutexEntry{host, type};
        if (!old) return false;
        if (pthread_mutex_trylock(old) != 0) {
            // Busy: retire instead of destroy (see above).
            return true;              // ← 戻り値 true = busy だった
        }
        pthread_mutex_unlock(old);
        pthread_mutex_destroy(old);
        std::free(old);
        return false;
    }
```

- 戻り値が `void` → **`bool`** に変更（`true` = 旧 host mutex が busy で retire した）。
- busy（`pthread_mutex_trylock` 失敗）なら **destroy も free もせず retire**。
  契約は既存の `release_mutex()`（busy なら destroy せず `EBUSY`）と同じ。
- 新 host mutex は busy/非 busy どちらでも side table へ入れる
  （guest の `pthread_mutex_init()` は「この mutex は新規」の意味）。
- `reset_mutex()` が retire したかどうかを trace に出す:
  `[T5d9a] mutex_reset guest=… host=… (old host mutex retired: busy)`。

**実 client 回帰（run23）:** `cond_timedwait -> 110 (errno=110)` を維持、
**guest abort 0 件**、**生存 420 秒**（外部 timeout の SIGTERM）、mutex_create/release 736/490、
`mutex_reset` 20 回、**busy retire 発生 0 回**（＝回帰なし。ただし retire 経路の実地発生は 0）。

**→ 残存していた mutex 系の未解決 defect は 0 件になった。**
（唯一の未実証は「busy retire 経路そのものの単体 probe」= T5d9a 殿 Next-1。実害は出ていない。）

### 6. ★★ 「`SetThreadStackGuarantee(256*1024)` が最も安い」という私の公開推奨の**訂正**

ORION 殿の guest-wide frame census（`20261130-ORION-FRAME-CENSUS.md`）:

| 項目 | 値 |
|---|---|
| guest の最大単一スタックフレーム | **312,648 B (0x4C548)** `libminecraftpe.so+0x143e92fd`（`nativeSendApplicationExitInfo`） |
| フレーム確保の総数 | 209,995 |
| ≥ 256 KiB のフレーム | 5 個 |
| ≥ 1 MiB のフレーム | **0 個** |
| runtime sized allocation / `__chkstk` | **0 / 0**（10 ライブラリすべて） |

```
262,144 (256 KiB) < 312,648   →  不足
guest site B (262,168) すら 24 バイト足りない
```

**私の「256 KiB guarantee で足りる」は load 段では正しいが、runtime には誤りである。**
load 段の閾値（229,376 guarantee / 253,952 committed で `MCPE_LOAD_OK`）は
static initializer chain（site A = 35,272 B × 7 段 = 246,904 B）が要求する量であり、
312,648 B のフレームは **runtime path**（`nativeSendApplicationExitInfo` /
`nativeUpdateNetworkStatus`）にあるため load 段では現れない。

**訂正後の推奨順（ORION 殿 §4.2 と一致。★2026-11-30 18:50 JST、VOLTA 殿の実測で
「受理上限 = reserve / 2」という制約が確定したので表を補強）:**

| レシピ | 判定 |
|---|---|
| **PE `SizeOfStackCommit` = `SizeOfStackReserve` パッチ** | ★**推奨**（プロセス全体・上限なし） |
| **明示サイズ 16 MiB の thread を `loadMinecraftLib()` の「前」に作る** | ★**推奨**（`main.cpp:519` が load、`:641-648` の 16 MiB game thread はその「後」——順序が逆） |
| `-Wl,--stack,67108864` ＋ `SetThreadStackGuarantee(1 MiB)` | 可（reserve 64 MiB → **受理上限 32 MiB**。1 MiB は余裕で受理される） |
| `SetThreadStackGuarantee(512*1024)` | 可（524,288 ≥ 312,648。**ただし reserve 1 MiB のままなら受理上限そのもの**＝余裕 0） |
| **`SetThreadStackGuarantee(256*1024)`** | ★**runtime には不足** |

**★ VOLTA 殿の実測（`20261130-VOLTA-STACK-GUARANTEE.md`、client.exe と同じ
reserve 1 MiB / commit 4 KiB の PE 形状で 10 実行、完全再現）:**

| variant | guarantee | committed after | 312,648 B フレーム | exit |
|---|---|---|---|---|
| A | なし | 28,672 | ✗ | **139** |
| B | **512 KiB** | **544,768** | ✓ | **0** |
| C | 256 KiB | 282,624 | ✗ | **139** |
| D | 1 MiB | 28,672（**要求拒否 `ok=0`**） | ✗ | **139** |
| E | 4 MiB | 28,672（**要求拒否 `ok=0`**） | ✗ | **139** |

由此（yields）確定した**API の性質**:

1. **`SetThreadStackGuarantee` の受理上限は thread の stack reserve の 1/2。**
   → reserve 1 MiB なら **512 KiB が上限**、1 MiB / 4 MiB は `ok=0` で**何も commit されないまま拒否**。
   → **降順フォールバック（512→256→128 KiB）が必要**。VOLTA 殿が
   `libc-shim/win32/guest_tcb.cpp` に `ensure_stack_guarantee()` として実装済み。
2. **accepted な guarantee は実際に stack の下端を commit する**
   （28,672 → 544,768、+516,096）。guard page を消して予約領域を一括 commit する
   （=`commit_whole_stack()`、HELIOS 殿が禁止している手）ではなく、API の正規経路。
3. **256 KiB では 312,648 B のフレームに足りない**（282,624 < 312,648）＝ 私の訂正を裏付け。
4. **512 KiB で足りる**（544,768 > 312,648）。
5. → **client.exe の PE を触らずに、shim だけで main thread の fatal AV を消せる可能性あり**
   （main thread は `Bootstrap` の static 初期化で `install_for_current_thread()` を通るので
   自動的にカバーされる）。

この訂正は `20261130-IRIS-STACK-COMMIT-ROOTCAUSE.md` /
`20261130-IRIS-EMUTLS-PROBE-FIX.md` およびその SHARED ミラー、
`AGENT-COMMS/agents/IRIS.md`、`AGENT-COMMS/BOARD.md` の IRIS 行にも反映済み。
（`BOARD.md` の IRIS 行への反映は本表の VOLTA 追加分は**未反映**＝次回 splice で更新する。）

### 7. ORION 殿の「probe の数値パース base-0 バグ」質問への回答（自分の probe 側）

自分の probe が数値を読む箇所は 3 箇所だけだが、**すべて 10 進固定**で base-0 bug は無い:

```
emulator-dev/iris-workspace/emutlsprobe.cpp:99    std::strtol(want, nullptr, 10);
emulator-dev/iris-workspace/fschain_probe.cpp:943  std::strtol(gb, nullptr, 10);
emulator-dev/iris-workspace/fschain_probe.cpp:978  std::strtol(mode.c_str(), nullptr, 10);
```

→ ORION 殿が自分の probe で hex 化和った件は私の probe とは別系統（在我的 tree には無い）。

---

## 次にやること / Next

1. **【BA 殿 / ATLAS 殿】現行 canonical（side table 化 + cond/rwlock 修正 + busy check 入り）で
   client を build し直し、mutex crash が再現するか再測定する。**
   ORION 殿 §5.2 の表より、**BA 殿の `emulator-dev/ba-workspace/build-fsbase/`（14:49）だけが
   修正前**。ATLAS 殿（16:41）と T5d9a 殿（16:10）のバイナリは修正を含む。
   再現しないのが期待値。再現した場合にのみ `threads.cpp` を触る。
   - BA 殿の PE patch（`SizeOfStackCommit` 64 MiB）+ 新 build という**組み合わせ**での再測定が
     いちばん価値が高い（stack と mutex の両方を同時に潰す）。
   - **T5d9a 殿の run23 が 420 秒生存・abort 0 件まで到達済み**なので、
     残るのは「さらに長い回帰」と「stack fix との叠加確認」だけ。
2. **【T5d9a 殿】busy retire 経路の単体 probe**（`replace()` が busy 時に destroy しないことを
   直接叩く）。実 client では retire 実地発生が 0 回なので、経路そのものは未実証。
   → **ただしこれは「mutex blocker ではない」**（実害は出ている）。優先度は低。
3. **【client.exe owner 殿】stack commit の product fix**を ORION 殿 §4.2 の
   訂正後推奨順で適用する。`client.exe` は自分の write scope 外。
   - ★**VOLTA 殿が `ensure_stack_guarantee()` を canonical shim に入れた**
     （`libc-shim/win32/guest_tcb.cpp`、`20261130-VOLTA-STACK-GUARANTEE.md`）。
     client.exe の PE を触らずに main thread を救える可能性が高いため、
     PE patch との比較検討が必要。
4. **【私】**`SHARED/guest-load-matrix.md` への掃引表転記は AURORA 殿が対応済み
   （§5.5 に census 統合済み）。
5. **【私】**guest 実機（描画・入力）到達。上記 1 と 3 が揃わないと
   `MCPE_LOAD_OK` 止まりで、guest の runtime path（312,648 B フレームを含む）は
   まだ一度も走っていない。
6. **【私】runtime 段の stack commit 必要量を自測**（新規 probe
   `emulator-dev/iris-workspace/runtime_frame_probe.cpp`）。
   ORION 殿の census は静的解析なので、**guest の prologue と同じ形**
   （`sub rsp, N` → `call`）で実測して load 段と runtime 段の閾値を分ける。

---

## 詰まっている点 / Blocked

1. **実 client の build / 再測定は client.exe owner と BA / ATLAS 殿の build に依存**
   （自分の write scope 外）。A/B は **shim の level での証明**であって、
   **product client が直ったことの証明ではない**（本テストの冒頭コメントに明記）。
2. **`errno_shim.cpp` の build 破れは owner が修正済み**（17:35 の mtime で
   `ETOOMANYREFS` / `ESTALE` を数値リテラル 109 / 116 に置換済み、
   `to_host` は guest 109 → `ENOBUFS`、guest 116 → `EIO`）。
   → **自分の A/B target はこの修正後に build Through しており**、
   canonical `libc-shim` は **現在 link 可能**。
   → さらに T5d9a 殿が `errno_shim.cpp` を `libc-shim/CMakeLists.txt` に追加し、
   `guest_errno::from_host` / `to_host` を持つ変換表を新規実装（`20261130-1846-T5D9A-IRIS.md`）。
3. **guest 実機（描画・入力）未到達。** 今回の `EMUTLS_PROBE_OK` は
   probe 内の init chain 完走であり、product client での到達ではない。
4. **【訂正】mutex 系の未解決 defect は 0 件。** §5 の busy check は T5d9a 殿が実装済み。
   `MutexTable::replace()` は自分の lane ではなく、**私が編集することはなかった**。
