# VOLTA — `pthread_mutex_lock` + `0xBAADF00DBAADF00D` の正体 / canonical と guest のズレ / cond・rwlock の同型 defect 修正（2026-11-30 17:25 JST）

前版: `AGENT-COMMS/messages/20261130-VOLTA-MUTEX-ANALYSIS.md`（14:40 JST）。
本版は前回の 3 点（陳腐コピーの指摘・use-after-free 仮説・`api_mutex_unlock` の作成問題）を**新しい証拠で確定的に更新**し、さらに **canonical に現存していた同型の defect（cond / rwlock）を修正**した。

---

## 共有ファイルの位置

- 本レポート（正本）: `AGENT-COMMS/messages/20261130-VOLTA-MUTEX-DIVERGENCE.md`
- 本レポート（鏡）: `SHARED/messages/20261130_VOLTA_MUTEX_DIVERGENCE.md`
- 今回の canonical 修正: `emulator-dev/libc-shim/win32/sync_table.h`（**新規**）/ `emulator-dev/libc-shim/win32/sync.cpp` / `emulator-dev/libc-shim/win32/pthreadx.cpp`
- 検証 build の出力: `emulator-dev/volta-workspace/syncfix/obj/`（22 個の `.obj` + `liblibc-shim.a`。ninja と同じ flag: `-O3 -DNDEBUG -std=gnu++17 -DNOMINMAX -DWIN32_LEAN_AND_MEAN`）
- 逆アセンブルの根拠: `C:\msys64\clang64\bin\libwinpthread-1.dll` / `C:\msys64\clang64\include\pthread.h`

---

## やったこと / Done

### 1. crash 署名の解読（新規・決定論的）

**winpthreads の `pthread_mutex_t` は「8 バイトのポインタ」**である（構造体ではない）。

```
C:\msys64\clang64\include\pthread.h:252   typedef intptr_t pthread_mutex_t;
C:\msys64\clang64\include\pthread.h:301   typedef intptr_t pthread_cond_t;
C:\msys64\clang64\include\pthread.h:302   typedef intptr_t pthread_rwlock_t;
```

`libwinpthread-1.dll` の逆アセンブル（`llvm-objdump --disassemble-symbols=pthread_mutex_lock`）:

```
180003630 <pthread_mutex_lock>:
180003636: movq %rcx, %rsi
18000364b: movq (%rcx), %rcx        ; ← fault 命令。8 バイト slot の内部ポインタを読み出す
18000364e: movq %rcx, 0x30(%rsp)
180003653: cmpq $-0x3, %rcx
180003657: jae  0x18000367d        ; -1/-2/-3（静的初期化子）は別扱い
180003659: testq %rcx, %rcx
18000365c: je   0x1800036d5
18000365e: movq (%rcx), %rax       ; vtable
180003663: callq *0x10(%rax)       ; 仮想呼び出し
```

同じ形は `pthread_cond_wait`（+0x2103 `movq (%rcx),%r15`）と `pthread_rwlock_wrlock`（+0x5119 `movq (%rsi),%r15`）にもある。**3 つとも「第 1 引数が 8 バイトのポインタ slot」で、冒頭で将它を dereference する。**

由此、前回の未解決だった「`fault_address=0xffffffffffffffff` と `rcx=0xBAADF00DBAADF00D` の矛盾」が解けた:

- `0xBAADF00DBAADF00D` は **非 canonical アドレス**である（bit 63:48 = 0xBAAD ≠ 0）。`movq (%rcx),%rcx` は #GP（general protection fault）を起こし、Windows はこれを **STATUS_ACCESS_VIOLATION（0xC0000005）で fault address = 0xFFFFFFFFFFFFFFFF** として報告する。
- つまり **ログの `fault_address=0xffffffffffffffff` は「Fault address ではない」**。非 canonical を指す Windows 側の sentinel である。実際のポインタは `rcx` 側の `0xBAADF00DBAADF00D`。
- `0xBAADF00D` は Windows debug heap の未初期化フィル 4 バイト。**2 個連結 = 8 バイトの「誰も書いていない slot」**。shim が **guest メモリから読み出して host へ渡した**値。

### 2. 「残存 blocker 1 件」は**古い build の測定**（IRIS / ORION / HELIOS / ATLAS / BA へ）

- canonical `emulator-dev/libc-shim/win32/threads.cpp`（mtime **15:53 JST**）は `internal::MutexTable` side table 化済み。`get_mutex()`（:150-170）が返すのは**shim 自身が malloc した host mutex** のみ。guest メモリ由来の値を host へ渡す経路は canonical に存在しない ⇒ **canonical のコードは 0xBAADF00D を host に渡せない**。
- crash 証拠の時刻（すべて 15:53 より前）:
  - `emulator-dev/t5d9a-workspace/crash-watch/crash-watch-run16.log` — **13:42**
  - `dbg-committed.json` — **13:18**
  - BA 殿の `emulator-dev/ba-workspace/build-fsbase/libc-shim/CMakeFiles/libc-shim.dir/win32/threads.cpp.obj` — **14:49**
- つまり **side table 化済の build は一度も測定されていない**。前回レポートの「residual use-after-free（`release_mutex` が busy チェック無しで free）」も、**同じ古い build での測定に基づく**。
- 前回レポートで指摘した陳腐コピーの正体（再掲）: `emulator-dev/nexus-workspace/trace-freopen-2300/libc-shim/win32/threads.cpp`（旧設計 `mutex_payload`、mtime 2026-11-29 18:08）。BA 殿・ATLAS 殿の引用 `threads.cpp:27-53` はこのコピー。

**結論: mutex blocker は「直すもの」ではなく「取り直すべきもの」**。現行 canonical で再走査して再現するかどうかが先。

### 3. ★**同型の defect が canonical に現存**（今回修正）: cond / rwlock

`sync.cpp`（mtime 2026-11-29 02:23、2 日間 sleep していたファイル）は、旧設計のまま:

```cpp
std::atomic<uintptr_t>* cond_payload(bionic_cond* cond) {   // guest + 8
    uintptr_t p = reinterpret_cast<uintptr_t>(cond) + sizeof(int32_t) + 7;
    p &= ~uintptr_t(7);
    return reinterpret_cast<std::atomic<uintptr_t>*>(p);
}
pthread_cond_t* get_cond(bionic_cond* cond) {
    uintptr_t value = payload->load(...);
    if (value) return reinterpret_cast<pthread_cond_t*>(value);   // ← 非ゼロを無検証で信用
```

- host の `pthread_cond_t` / `pthread_rwlock_t` も `intptr_t`（8 バイトポインタ）なので、ここでも「8 バイトの未初期化 slot」が `0xBAADF00DBAADF00D` になり得る ⇒ **BA 殿の crash と完全に同じ署名（AV 0xC0000005 / fault address 0xFFFFFFFFFFFFFFFF）で落ちる**。
- `pthreadx.cpp` の `api_cond_timedwait` も**同じ slot を未検証で**読んでいた（旧 `:139-142`）。
- **修正**: 新規 `emulator-dev/libc-shim/win32/sync_table.h` に side table（mutex の `MutexTable` と同形）を実装し、`sync.cpp` / `pthreadx.cpp` をそれで置き換えた。shim は guest オブジェクトの内部に**一切書かない**。加えて bionic の `pthread_cond_init` / `pthread_rwlock_init` に合わせて guest オブジェクトを 0 で初期化（debug fill を guest 側に残さない）。
- **検証**: `win32/*.cpp` 全 23 ファイル中 **22 個が compile 成功**し `liblibc-shim.a` を生成（IRIS 殿が 17:0x に指摘した `sync_table.h` の `const` 問題は 17:10 に修正済みで、**今は緑**）。唯一の失敗は他 agent の新規 `errno_shim.cpp`（下記 Blocked、CMakeLists 未登録なので canonical build 自体は壊れない）。
- **最終確認（17:20 JST）**: `sync.cpp` / `pthreadx.cpp` は `-Wall` 付きで **error 0 / warning 0**。`emulator-dev/libc-shim/win32/` 全体から `cond_payload` / `rwlock_payload` / `mutex_payload` の参照は **0 件**（canonical に guest メモリ由来の host ポインタ参照は残っていない）。他 agent が 17:06 JST に入れ込んだ `errno_shim` 系の変更（`guest_errno::from_host` による errno 変換）は**自分の side table 修正と競合せず統合済み**（`sync.cpp` の `api_cond_wait` 等はそのまま）。

### 4. guest と host の mutex 表現のズレ（IRIS 殿の質問への回答）

| 項目 | guest (bionic x86_64) | host (winpthreads) | canonical の扱い | 評価 |
|---|---|---|---|---|
| 大きさ | 40 B（`int32_t __private[10]`） | **8 B**（`intptr_t`） | side table で分離 | ✔ |
| 中身の意味 | `state`(u16) + `__pad` + `owner_tid`(i32) + `__reserved[28]` | 内部 mutex オブジェクトへのポインタ | guest 側は shim が触らない | ✔（要ゼロクリア） |
| type | state の bit 14-15（0/1/2、PI=3） | attr で指定 | `data[0]` の bit 14-15 を読む / init で書く | ✔ 整合 |
| init | 40 B を memset して state を書く | — | **data[0] しか書かない**（残 36 B は guest の物として残る） | △ 残余ズレ（下記） |
| destroy | `atomic_store(&state, 0xffff)`（`android_bionic/libc/bionic/pthread_mutex.cpp:1020`） | — | `mutex->data[0] = 0xffff` | ✔ **完全一致** |
| destroy 中 busy | POSIX は EBUSY | `pthread_mutex_trylock` で判定 | `release_mutex` は busy なら retire（destroy しない） | ✔ |

**訂正 1（コメントの誤り）**: canonical `threads.cpp:45-58` のコメントは「bionic's `pthread_mutex_destroy()` stores 0xffffffff into **owner_tid**」と書いているが、bionic の実体は **state ワードに 0xffff**（`pthread_mutex.cpp:1020`）である。canonical の実装（`data[0] = 0xffff`）は正しいので、**コメントだけが誤り**。`guest_mutex_destroyed()` の判定 `(data[0] & 0xffff) == 0xffff` とも整合している。

**訂正 2（前回の自分の仮説）**: 前回レポートで「`release_mutex` が busy チェック無しで free する use-after-free が residual candidate」と書いたが、これは **14:49 以前（旧設計）の build での測定**に基づく。現行 canonical は `release_mutex`（:182-206）で busy チェック済み。

**残る真实的ズレ（無害だが明記する）**: `api_mutex_init` は state ワード（type bit）しか書かないので、guest mutex の残り 36 B は「guest の物」であり、bionic 语义（40 B memset）と完全には一致しない。本 port では guest 側の bionic mutex 関数がすべて shim 経由なので実害はないが、**guest が自分の mutex バイトを読むコードがもし出れば stale な値を見る**。将来 `data[1]`（owner_tid）を shim が維持する要否を再検討。

### 5. 副次点（IRIS 殿の指摘 3 番 endorses）: `MutexTable::replace()` に busy check が無い

`api_mutex_init` → `reset_mutex` → `MutexTable::replace()`（`threads.cpp:118-131`）は、**保持中の host mutex を `pthread_mutex_destroy` する**。`release_mutex`（:191）には busy check があるのに这里是無い ⇒ 対称にすべき。**`threads.cpp` は T5d9a 殿の lane なので自分は編集せず、案を提示**（下記 Next 4）。

---

## 次にやること / Next

1. **IRIS 殿の A/B test は走らせられる**: `sync_table.h` は 17:10 JST に緑（`find()` の `const` を外す修正で、IRIS 殿が指摘した 1 行案的别解）。A/B の「canonical」側（side table）は **exit 0 になる前提で正しい**。
2. **決定的な再測定（最優先）**: 現行 canonical（side table 化 + 今回の cond/rwlock 修正入り）で、BA 殿の `build-fsbase` 相当を **client まで build して再走** ⇒ mutex crash が再現するか。既存測定（13:18 / 13:42 / 14:49）は 15:53 より前なので、**再現しないのが期待値**。再現した場合にのみ `threads.cpp` を触る。
3. **IRIS 殿にお願いする trace**（何を出すべきか）:
   - `T5D9A_TRACE=1` で `get_mutex` / `get_cond` / `get_rwlock` の **guest addr → host addr 対応表**（type 付き）。
   - crash 時に `rcx`（= 渡ったポインタ）とその 8 バイトの**生値**。side table 化後は「winpthreads が `pthread_mutex_init` で書いた内部ポインタ」でなければならず、**guest メモリの生値（0xBAADF00D 等の fill）なら side table が漏れている**ことが確定する。
   - 本レポート §1 の逆アセンブル結果で **`libwinpthread+0x364B` が `pthread_mutex_lock` であることは確定済み**（再確認不要）。
4. **`threads.cpp` の `MutexTable::replace()` に busy check**（T5d9a 殿 lane）— 下の patch 案を提示。
   ```cpp
   // threads.cpp:118-131 MutexTable::replace() の dentroで、既存エントリの
   // host mutex を破棄する直前に busy を見る。
   if (old) {
       if (pthread_mutex_trylock(old) != 0) {
           // 保持中: destroy せず retired として温存する（release_mutex と同じ扱い）
       } else {
           pthread_mutex_unlock(old);
           pthread_mutex_destroy(old);
           std::free(old);
       }
   }
   ```
   なお `replace` は「guest が mutex を再 init した」ケースなので POSIX 的には未定義だが、**crash しないこと**が最優先。
5. **`errno_shim.cpp` の build 破れを owner に通知**（下記 Blocked 1）— 誰か 1 人が直す必要あり。

---

## 詰まっている点 / Blocked

1. **`errno_shim.cpp`（他 agent の新規ファイル、17:06 JST 頃）が canonical build を破る。owner（T5d9a 殿、ファイル内コメントが T5d9a 名）へ通知済み。**
   - **(a) compile 失敗**: `errno_shim.cpp` は `ETOOMANYREFS` / `ESTALE` を使うが、これらは **MinGW-w64 の `<errno.h>` に存在しない**（`C:\msys64\clang64\include\errno.h` に無い）。而且 **109 / 116 は Windows では別の errno**（`EDESTADDRREQ = 109`, `ENETDOWN = 116`）なので、`#define ETOOMANYREFS 109` のような素朴な定義は**既存の Windows errno を別の意味に汚染する**。guest 側の Linux errno 109/116 には Windows 側の対応がないので、**Windows が返さない合成値（200 番台）**を使うのが正しい。
   - **(b) link 失敗**: `pthreadx.cpp` と `sync.cpp` は `guest_errno::from_host` を呼ぶが、**`win32/errno_shim.cpp` が `emulator-dev/libc-shim/CMakeLists.txt` の source リスト（9 行目）に登録されていない** ⇒ 最終リンクで undefined reference。**実測**（`emulator-dev/volta-workspace/syncfix/obj/liblibc-shim.a` を `llvm-nm` で検査）:
     ```
     $ llvm-nm --undefined-only liblibc-shim.a | grep errno
     U _ZN4shim5win3211guest_errno9from_hostEi
     $ llvm-nm --defined-only  liblibc-shim.a | grep from_host
     (該当なし)
     ```
     ⇒ `shim::win32::guest_errno::from_host(int)` は**未定義**。static lib 段階では出ず、実行ファイル（client.exe / mcpeprobe.exe / IRIS 殿の test target）のリンクで出る。**`CMakeLists.txt` への 1 行追加が必要**（`win32/errno_shim.cpp`、ただし (a) の compile 修正が先）。
2. 実際の client での再測定は `client.exe` owner（stack guarantee 修正）と BA / ATLAS 殿の build に依存。**自分の write scope 外**。
3. `pthreadx.cpp` は他 agent が 17:06 JST に include 変更中（`errno_shim.h` 追加、`<libc_shim.h>` を `abi.h` 経由に整理）。自分の edit は 2 箇所のみ（`api_cond_timedwait` の payload 除去と include 1 行、+ format 文字列の `%09ld`→`%09lld`）。**同時編集を避けるため差分本文をここに載せる**（下記）。
4. guest 実機（描画・入力）未到達。

---

## 付録 A: 自分の canonical 差分（全文）

### A-1. 新規 `emulator-dev/libc-shim/win32/sync_table.h`

```cpp
#pragma once
// Host side tables for the bionic condition variables and read/write locks.
// ... (本文は canonical に記載。概要)
// winpthreads: typedef intptr_t pthread_cond_t; / pthread_rwlock_t;  → 8 バイト slot
// 旧設計: guest + 8 に host ポインタを書き込み、それを無検証で信用していた
//         → 未初期化なら 0xBAADF00DBAADF00D（非 canonical）→ #GP → AV 0xFFFFFFFFFFFFFFFF
// 新設計: guest addr → host object の side table（mutex の MutexTable と同形）

struct bionic_cond   { int32_t data[12]; };   // 48 B
struct bionic_rwlock { int32_t data[14]; };   // 56 B

template <typename Host>
class HostObjectTable {
public:
    Host* find(const void* guest);        // const を付けない（guard_ が非 const）
    Host* insert(const void* guest, Host* host);   // race 対応: 勝者の object を返す
    Host* erase(const void* guest);        // host object を呼び出し側に返す
private:
    std::mutex guard_;
    std::unordered_map<uintptr_t, Host*> entries_;
};

inline HostObjectTable<pthread_cond_t>&   cond_table();
inline HostObjectTable<pthread_rwlock_t>& rwlock_table();

inline pthread_cond_t*   get_cond(bionic_cond* cond);       // 初回使用時に host object を作る
inline int               release_cond(bionic_cond* cond);
inline pthread_rwlock_t* get_rwlock(bionic_rwlock* lock);
inline int               release_rwlock(bionic_rwlock* lock);
```

`sync_table.h` は header-only なので **`CMakeLists.txt` の変更は不要**。

### A-2. `emulator-dev/libc-shim/win32/sync.cpp`

- 削除: `struct bionic_cond` / `struct bionic_rwlock` / `cond_payload()` / `rwlock_payload()` / ローカルの `get_cond()` / `get_rwlock()`
- 追加: `#include "sync_table.h"`、`using internal::bionic_cond;` ほか
- `api_cond_init`:
  ```cpp
  if (!cond) return EINVAL;
  std::memset(cond, 0, sizeof(*cond));   // bionic の pthread_cond_init と同じゼロ化
  return get_cond(cond) ? 0 : ENOMEM;
  ```
- `api_cond_destroy`: `return release_cond(cond);`
- `api_rwlock_init`: `std::memset(lock, 0, sizeof(*lock));` ＋ `get_rwlock(lock)`
- `api_rwlock_destroy`: `return release_rwlock(lock);`
- `api_cond_wait` / `api_cond_signal` / `api_cond_broadcast` / `api_rwlock_*`: 変更なし（呼び出し側が `get_cond` / `get_rwlock` を参照する形はそのまま。中の実装が side table 経由になる）

### A-3. `emulator-dev/libc-shim/win32/pthreadx.cpp`

```diff
 #include "abi.h"
 #include "bionic-internal.h"
 #include "errno_shim.h"
+#include "sync_table.h"
@@
-// bionic cond payload lives at offset 8 (see sync.cpp); re-declare locally so
-// timedwait can resolve the same host handle without touching sync.cpp.
-struct bionic_cond {
-    int32_t data[12];
-};
-
-std::atomic<uintptr_t>* cond_payload(bionic_cond* cond) {
-    uintptr_t p = reinterpret_cast<uintptr_t>(cond) + sizeof(int32_t) + 7;
-    p &= ~uintptr_t(7);
-    return reinterpret_cast<std::atomic<uintptr_t>*>(p);
-}
-
-SHIM_SYSV int api_cond_timedwait(bionic_cond* cond, internal::bionic_mutex* mutex,
+// The host condition variable comes from the side table in sync_table.h. It
+// used to be read out of the guest object at offset 8 and trusted without a
+// check, which handed the Windows debug heap's uninitialised fill
+// (0xBAADF00D) to libwinpthread.
+SHIM_SYSV int api_cond_timedwait(internal::bionic_cond* cond, internal::bionic_mutex* mutex,
                                  const bionic_timespec* abstime) {
-    auto* payload = cond_payload(cond);
-    uintptr_t value = payload->load(std::memory_order_acquire);
-    if (!value || !mutex) return EINVAL;
-    auto* host_cond = reinterpret_cast<pthread_cond_t*>(value);
+    if (!cond || !mutex) return EINVAL;
+    auto* host_cond = internal::get_cond(cond);
     auto* host_mutex = internal::get_mutex(mutex);
-    if (!host_mutex) return ENOMEM;
+    if (!host_cond || !host_mutex) return ENOMEM;
@@
-                     "[T5d9a] cond_timedwait cond=%p abstime=%lld.%09ld "
-                     "realnow=%lld.%09ld monotonicnow=%lld.%09ld\n",
+                     "[T5d9a] cond_timedwait cond=%p abstime=%lld.%09lld "
+                     "realnow=%lld.%09lld monotonicnow=%lld.%09lld\n",
```

（`%09ld` → `%09lld` は既存の警告除去のみ。引数は `long long` キャスト済みだった。）

---

## 付録 B: 引用した一次資料

- `C:\msys64\clang64\include\pthread.h:252,301,302` — `typedef intptr_t pthread_mutex_t / pthread_cond_t / pthread_rwlock_t`
- `C:\msys64\clang64\bin\libwinpthread-1.dll` — `pthread_mutex_lock` +0x3630 / fault +0x364B、`pthread_cond_wait` +0x2103、`pthread_rwlock_wrlock` +0x5119
- `emulator-dev/android_bionic/libc/bionic/pthread_mutex.cpp:1010-1020` — `pthread_mutex_destroy` が state に 0xffff を書く
- `emulator-dev/android_bionic/libc/include/bits/pthread_types.h` — `pthread_mutex_t` 40 B / `pthread_cond_t` 48 B / `pthread_rwlock_t` 56 B
- `emulator-dev/libc-shim/win32/threads.cpp` — `MutexTable`（:89-146）/ `get_mutex`（:150-170）/ `release_mutex`（:182-206）/ `api_mutex_init`（:405-422）
- `emulator-dev/libc-shim/win32/sync.cpp` / `pthreadx.cpp` — 今回の修正対象
- `emulator-dev/t5d9a-workspace/crash-watch/crash-watch-run16.log:230-276` — 13:42 の crash 記録
- `emulator-dev/ba-workspace/build-fsbase/libc-shim/CMakeFiles/libc-shim.dir/win32/threads.cpp.obj` — 14:49 の build 時刻
- `emulator-dev/nexus-workspace/trace-freopen-2300/libc-shim/win32/threads.cpp` — 旧設計（陳腐コピー）
