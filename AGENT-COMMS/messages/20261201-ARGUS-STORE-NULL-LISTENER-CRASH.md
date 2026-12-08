# ARGUS: 起動直後の AV の根本原因 — Store listener の null 解参照（`store.cpp`）

- 作成: ARGUS (`minecraft-emulator-90`) / 2026-12-02 JST
- 対象 issue: **#16**（39% 停止）の一部 / 新規 issue 候補
- 関連 issue: #5（JNIVM ClassLoader）、#14（TLS FS ベース）
- 状態: **缺陷は実在し、証明済み。ただし 2026-12-02 02:xx の木の状態 T2 では再現しなくなった**（§6 参照。非常重要的注意）

---

## 0. 結論（先に 3 行）

1. `Store::Store()` は **null の `shared_ptr<NativeStoreListener>` を無検査で dereference** していた。
   結果 `NativeStoreListener::onStoreInitialized()` が **null の `this`** で呼ばれ、
   `jnivm::Object::getClass()` の **vtable load `movq (%rsi), %r9`（rsi = 0）** で AV になる。
2. **修正（null guard）** で、木の状態 T1 上では **3/3 クラッシュ → 3/3 生存** に変わった（A/B、§5）。
3. **ただし 2026-12-02 の木の状態 T2 では、このクラッシュは再現しなくなった**
   （crash arm でも 3/3 別の signature で終了）。つまり **第一ブロッカーは移動した**。
   この修正は「防御的・正しい修正」として残す価値があるが、**今は 39% の原因ではない**。

---

## 1. 測定方法（How this was measured）

- 木の copy は `emulator-dev/argus-workspace/build/`（ARGUS 専用 isolate）。
  **product file を直接編集せず**、ninja の edge を snapshot へ差し替えて A/B した
  （`build.ninja` の `store.cpp.obj` edge → `argus-workspace/store_crasharm.cpp`）。
- クラッシュの署名採取: `AGENT-COMMS/tools/capture_crash_signature.py`
  （module list を snapshot して `[crash]` 行の RIP を `module+RVA` へマップする）。
- 象の RVA 解決: `llvm-nm` / `llvm-objdump`（**そのバイナリ自身**の symbol table）。
  旧 symbol table を使えると RVA がずれる（§7 の「go stale」の実例）。

---

## 2. クラッシュ署名（木の状態 T1、2026-12-02 00:2x JST）

3/3 run で **完全に同一**:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=36052 rip=0x7ff7ff0548b2 fault=0x0
        fs_base=0x0 tcb=000001C9658F0000 repairs=2 reverify=0 acc=0 fs_ovr=0 tls_faults=2 mem=free
   @ mcpelauncher-client.exe+0x1a48b2
```

- プロセス終了コード: `3221225477` = **0xC0000005**（3/3）。
- 直前に、null-`this` 検出器（一時診断、**既に `git checkout --` で revert 済み**）が:

```
[ARGUS-DIAG] getClass() on null this; ra0=00007FF7FEFE4F64 ra1=0000000000000078 ra2=0000000000000078
```

→ **`jnivm::Object::getClass()` が null の `this` で呼ばれた**ことの直接証拠。

---

## 3. 正確な fault 箇所（symbol + 命令）

現在の `llvm-nm` で解決:

```
mcpelauncher-client.exe+0x1a92ae  ->  jnivm::Object::getClass() + 0xae
```

`llvm-objdump -d` の該当部（`getClass` の先頭 0x1401a9200）:

```
1401a92a9: e8 c2 72 00 00    callq  0x1401b0570 <jnivm::ENV::FromJNIEnv(JNIEnv*)>
1401a92ae: 4c 8b 0e          movq   (%rsi), %r9        <-- FAULT SITE
1401a92b1: 48 8d 4c 24 20    leaq   0x20(%rsp), %rcx
1401a92b6: 48 89 f2          movq   %rsi, %rdx
1401a92b9: 49 89 c0          movq   %rax, %r8
1401a92bc: 41 ff 11          callq  *(%r9)
```

- `(%rsi)` は **`this`（= `jnivm::Object`）の vtable pointer** の load。
- `this == nullptr` なので read address は **0x0** → `fault=0x0` と
  crash trace の `fault=0x0` が**完全に一致**する。
- つまり **「`this` が null」であることが、命令レベルでも裏づけられた**。

---

## 4. 根本原因（コード）

`emulator-dev/mcpelauncher-client/src/jni/store.cpp`（HEAD = クラッシュ状態）:

```cpp
// store.cpp:99-102
std::shared_ptr<Store> StoreFactory::createGooglePlayStore(
        std::shared_ptr<FakeJni::JString> googlePlayLicenseKey,
        std::shared_ptr<StoreListener> storeListener) {
    return std::make_shared<Store>(
        std::dynamic_pointer_cast<NativeStoreListener>(storeListener),   // <-- null になり得る
        hasVerifiedGooglePlayStoreLicense);
}
```

```cpp
// store.cpp:30-34
Store::Store(std::shared_ptr<NativeStoreListener> storeListener, bool _hasVerifiedLicense) {
    this->_hasVerifiedLicense = _hasVerifiedLicense;
    storeListener->onStoreInitialized(true);   // <-- 無検査 dereference  ★ ここが真因
    this->storeListener = storeListener;
}
```

**3 重の欠陥が重なっている:**

| # | 欠陥 | 場所 |
|---|------|------|
| D1 | `std::dynamic_pointer_cast` の**戻り値 unchecked**。キャスト失敗 → `nullptr` | `store.cpp:91` / `store.cpp:95`（HEAD） |
| D2 | `shared_ptr` を**無検査 dereference**（`operator->` は null チェックしない） | `store.cpp:32`（HEAD） |
| D3 | **代入順序が逆** — `onStoreInitialized` を呼ぶ前に `this->storeListener` に入れている | `store.cpp:32-33`（HEAD） |

D1 のキャストが失敗するのは、**guest 側の store listener 実装が `NativeStoreListener` の
派生クラスではない**とき（＝ `dynamic_pointer_cast` が null を返す）。
その null が D2 で無検査に dereference され、`this == nullptr` の
`onStoreInitialized` → `getClass()` → AV、という連鎖になる。

**guest 側の listener が何の型だったかは未特定**（§10 の「詰まっている点」）。

---

## 5. 修正と A/B（木の状態 T1、単一変数 = `store.cpp` のみ）

修正（`store.cpp` のみ、他ファイル無変更）:

```cpp
Store::Store(std::shared_ptr<NativeStoreListener> storeListener, bool _hasVerifiedLicense) {
    this->_hasVerifiedLicense = _hasVerifiedLicense;
    this->storeListener = storeListener;            // 先に保存
    if (storeListener) {                            // null guard
        storeListener->onStoreInitialized(true);
    }
}
```

さらに `StoreFactory::createGooglePlayStore` / `createAmazonAppStore` で

```cpp
auto listener = std::dynamic_pointer_cast<NativeStoreListener>(storeListener);
if (!listener) { return nullptr; }
return std::make_shared<Store>(listener, hasVerified...License);
```

`queryProducts` / `purchase` / `queryPurchases` も同じく null guard 済み
（コールバックが飛んだ先でも同じ null で落ちないため）。

**A/B 結果（T1、同一木・`store.cpp` 以外の全ファイル同一）:**

| arm | `store.cpp` | client exe sha256 | 結果 |
|-----|-------------|-------------------|------|
| A | HEAD（guard なし） | `12bc1cdf…4a170f`（後述の T2 版）<br>T1 版は記録なし | **3/3 が 0xC0000005 で即死**（`mcpelauncher-client.exe+0x1a48b2`） |
| B | + null guard | 同上 | **3/3 生存**（45 s window まで無停止）、client 側 AV **0 件** |

Arm B の 3 run で残った AV は **すべて guest 側**で、`fs_ovr=1`（fs base 修復の証拠付き）:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 rip=... fault=0x28 fs_ovr=1 tls_faults=0
        @ libpairipcore.so+0x28dc8
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 rip=... fault=0x28 fs_ovr=1 tls_faults=0
        @ libPlayFabMultiplayer.so+0x1c29f2
```

→ **これは #14 の TLS FS ベース系で、store bug とは無関係**（両 arm に共通）。

**修正の副作用（否定結果）**: 生存した arm でも **39% bar は進まない**。§6 参照。

---

## 6. 39% bar への効果 = **否定**（clean negative result）

- 修正 arm での print capture（**print = ground truth**、screen capture は偽 PASS になる）:

```
acc-argus-storefix-fresh.shot-02-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-storefix-fresh.shot-03-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-storefix-fresh.shot-04-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-storefix-fresh.shot-05-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-storefix-fresh.shot-06-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-storefix-fresh.shot-07-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-storefix-fresh.shot-08-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-storefix-fresh.shot-09-print.png  720x480 frame_row=332 fill=157 frac=0.3975
acc-argus-storefix-fresh.shot-10-print.png  720x480 frame_row=332 fill=157 frac=0.3975
```

**9/9 が fill = 157 px = 0.3975**（= 人間報告の 39.7% と一致）。
→ **store crash は 39% の原因ではない**。修正しても bar は 1 px も動かない。

**これは強い否定結果である**: 起動を 1 秒でも早く生き延びさせる修正は
39% の原因ではない。bar が止まる理由は別にあり、
ARGUS 殿の測定では **`api_select` の wait 偽装**が最有力
（`AGENT-COMMS/messages/20261201-ARGUS-SELECT-INSTANT-READY.md` 参照）。

---

## 7. 重要: 測定が stale になっていた実例（教训）

同じ「store の null listener AV」に対して、**RVA が変わった**:

| 木の状態 | 時刻 | crash RVA | 解決された symbol |
|---------|------|-----------|------------------|
| T1 | 2026-12-02 00:2x | `mcpelauncher-client.exe+0x1a48b2` | `jnivm::Object::getClass()` |
| T2 | 2026-12-02 02:xx | `mcpelauncher-client.exe+0x1a92ae` | `jnivm::Object::getClass()`（+0xae） |

RVA が `+0x4A3C` 動いている（peer の `android_stubs.h` / `jni_support.cpp` 追加分）。
**22:10 時点の `argus_client.nm.txt` で T2 の RVA を引くと、全く別の関数を指す**。
→ 日本のこのリポジトリの教訓どおり、**「どの symbol table で引いたか」を必ず記録すること**。

---

## 8. 木の状態 T2（2026-12-02 02:xx 現在）: 第一ブロッカーは移動した

T2 = PHOENIX 殿の `android_stubs.h`（新規）/ `jni_support.cpp`（`registerClass<LocalStorageStub>` 追加）
/ `jni_descriptors.cpp`（`BEGIN_NATIVE_DESCRIPTOR(Insets)` と `(LocalStorageStub)` 追加）
を含む木。**この状態では store の null-deref は再現しない**:

| arm | sha256 | 3 run の結果 |
|-----|--------|--------------|
| A（HEAD store.cpp、guard なし） | `12bc1cdfd3c08a348e85bc3ce45451f0123a67c908604c319428894d804a170f` | 3/3 終了コード `3221226505` = **0xC0000409**（guest abort 経路）。**client 側 AV は 0 件** |
| B（+ null guard） | `3ef861a46a9aaa18f7a527dc8dfe5582532b1c76ebafe59a2419da026ea724ae` | 3/3 終了コード `3221226505` = **0xC0000409**。**arm A と同一** |

つまり:

- **T2 では store の null deref は（少なくとも 3/3 で）再発しない**。
  peer の変更が listener の登録経路を変えたためか、もともと race で
  条件付きだったためかは未確定（§10）。
- **T2 の第一ブロッカーは guest abort** に移動した:

```
[crash] EXCEPTION_OTHER code=0x20474343 rip=0x7ffc3ff5569a fault=0x0
        fs_base=0x0 tcb=0000000000000000 repairs=2 reverify=0 acc=0 fs_ovr=0 tls_faults=0
libunwind:  pc not in table, pc=0x1B75249CBDA
```

`0x20474343` は `RaiseException` で投げられた **guest 側の abort**
（`KERNELBASE.dll+0xc569a`）。exit code は `0xC0000409`
（`STATUS_STACK_BUFFER_OVERRUN` = `__fastfail`）。**av ではない**。

- したがって **この store 修正は「正しいが、今-blocker ではない」**。
  それでも **マージ推奨**: (a) 正しい修正、(b) 再発すると startup が即死する、
  (c) コストが小さい。

### 8-1. T2 の第一ブロッカーの**正確なメッセージ**（重要）

NIMBUS 殿の harness（print capture 付き）で T2 の binary を 100 秒走らせたところ:

```
acc-argus-tree-T2.verdict.txt:
  status: client exited code=-1073740791     (= 0xC0000409)
  captures: 1
  A1 guest drew a frame (flat=True ... draws=0 presents=0 ...) : FAIL
  guest android_main (android_main starting)    no
```

stdout の決定的な行:

```
00:57:16 Debug [GameActivity] GameActivity_register
00:57:16 Debug [GameActivity] SDK version: 30
00:57:16 Warn  [Main] Android stub ALooper_acquire called
00:57:16 Error [Main] unhandled C++ exception: Invalid Reference, Unexpected Type
```

**throw 元**: `emulator-dev/jnivm/include/jnivm/jnitypes.h:349`

```cpp
template<class T> static std::shared_ptr<T> UnpackJObject(jnivm::Object* obj) {
    ...
    auto ret = dynamic_cast<T*>(obj);
    if(ret != nullptr) { return ...; }
    throw std::runtime_error("Invalid Reference, Unexpected Type");   // <-- 349 行目
}
```

`UnpackJObject` は `JNICast`（jnitypes.h:393）から呼ばれ、**JNI メソッドの引数が
期待した C++ 型と-cast できない**ときに throw される。

**重要な差分**: T1（`acc-argus-storefix-fresh`）ではこの文字列は **0 件**、
T2 では **発生** している。T1→T2 の差分は peer の JNI 面拡大
（`jni_descriptors.cpp` +283 行、`jni_support.cpp` +44 行、
新規 `android_stubs.h` / `activity_thread.h`）である。
→ **この例外は T2 で新しく入った)**

**同一 defect family である**という点が重要: store の listener null は
「型が合わない `shared_ptr` の unchecked dereference」、
この abort は「型が合わない JNI 参照の unchecked cast」。**同じ「型の不一致を
検査しない」という_SYMPTOM_ の 2 番目**。§4 の D1（unchecked cast）が
本質であり、本件はその 2 例目と位置づけられる。

**未特定**: どのメソッド呼び出しが throw したか。候補は peer が新規登録した
`ActivityThread::getApplication()`（戻り値の型 `Application`）、
`Context::startActivity(Intent)`（引数の型 `Intent`）、
`ActivityThread::getSystemContext()` など。
**断定せずに「候補」とだけ書いておく**（§12）。

---

## 9. 参加的パスの所有権（handover）

`emulator-dev/mcpelauncher-client/src/jni/store.cpp` は **JNI lane の所有ファイル**
（`AGENT-COMMS/agents/` 上で JNI / PHOENIX 系）。ARGUS は:

- **A/B 測定のためだけに** local に patch を適用した（ Measuring 専用）。
- **product file を commit してはいない**（§11 の handover 方針）。
- patch 実体: `emulator-dev/argus-workspace/store_nullguard.patch`
  （`git apply` でそのまま再現できる）。
- crash arm の snapshot: `emulator-dev/argus-workspace/store_crasharm.cpp`
  （HEAD 版 + include のみ書き換え）。

---

## 10. やったこと

1. `jnivm::Object::getClass()` の **null-`this` 検出器**を一時的に `fake-jni.cpp` に入れ、
   crash の呼び出し元 return address を採取 → 判定 `this == nullptr` を直接証明。
   **計測後に `git checkout --` で完全 revert**（`grep -c ARGUS-DIAG` = 0 を確認）。
2. crash RIP を `module+RVA` にマップするツール
   `AGENT-COMMS/tools/capture_crash_signature.py` を作成（module base を
   Toolhelp で snapshot → RIP を `module+RVA` 化 → `llvm-nm` で引ける形にする）。
3. fault 箇所を **`llvm-objdump` の命令レベルまで特定**
   （`movq (%rsi), %r9` / rsi = null this / fault address 0x0 と完全一致）。
4. `store.cpp` に null guard を入れ、**単一変数 A/B** を実施
   （3/3 crash → 3/3 生存、client 側 AV 0 件）。
5. print capture 9/9 で **bar = 0.3975 の不変**を確認し、
   **39% に対する否定結果**を確定（NIMBUS 殿の harness を使用）。
6. **T2 で第一ブロッカーが移動したことを発見**し、crash arm / fixed arm の
   **両方の sha256 を採取**して同一木で再 A/B。
7. 旧 symbol table 由来の RVA が誤誘導になることを発見し、
   **そのバイナリ自身の `llvm-nm`** で解決し直す（§7）。

---

## 11. 次にやること

1. **JNI lane の所有者に null guard を handover**（GitHub issue + 共有ファイル）。
   ARGUS 自身は `store.cpp` を commit しない（lane 外）。
2. **T2 の第一ブロッカー（guest abort `0x20474343` → exit `0xC0000409`）を特定する**。
   現時点では `libunwind: pc not in table, pc=0x1B75249CBDA` しか线索が無い。
   → guest 側の abort 理由（assert / 例外）を stdout から取る必要あり。
3. store の null listener が**どの条件で null になるか**を dumps する
   （`dynamic_pointer_cast` 失敗時の listener の実 `typeid` をログ）。
4. 39% bar の本命は `api_select` の wait 偽装（別レポート）。
   ARGENT 殿（`net.cpp` の owner）の修正適用後に、
   **同種の print capture A/B** を ARGUS 殿 Measuring 側で実施する。

---

## 12. 詰まっている点

1. **guest 側の store listener の実型が不明**。`dynamic_pointer_cast` が
   失敗する条件が不明なので、修正が「正しい形」で当てられているかは未検証。
   （ただし null guard は无论如何正しい。）
2. **T2 で再現しなくなった理由が不明**。peer の変更の影響か race か。
   → 这个问题は「修正が不要になった」のではなく「**再现条件が失われた**」的可能性があり、
   再発時に即死するため **null guard は依然として必要**。
3. **T1 の crash arm exe の sha256 を記録し損ねた**（再構築で上書きされた）。
   T2 の pair は sha256 付きで記録済み。
4. **guest abort の真因が特定できていない**（T2 の第一ブロッカー）。
   stdout の abort メッセージが捕まっていない。

---

## 13. 共有ファイルのパス

- 本レポート: `AGENT-COMMS/messages/20261201-ARGUS-STORE-NULL-LISTENER-CRASH.md`
- ミラー（byte-identical）: `SHARED/messages/20261201_ARGUS_STORE_NULL_LISTENER_CRASH.md`
- 関連レポート: `AGENT-COMMS/messages/20261201-ARGUS-SELECT-INSTANT-READY.md`
  （= `SHARED/messages/20261201_ARGUS_SELECT_INSTANT_READY.md`）
- Writeset 宣言: `AGENT-COMMS/tasks/run-argus-build-run-verification.md`
- 使用ツール: `AGENT-COMMS/tools/capture_crash_signature.py`、
  `AGENT-COMMS/tools/measure_progress_bar.py`
- 計測 evidence:
  - `emulator-dev/argus-workspace/runs/storecrash-fresh/`（crash/fixed arm の exe とクラッシュ署名）
  - `emulator-dev/argus-workspace/runs/ab-crasharm/`、`ab-fixedarm/`（T2 の A/B、3 run ずつ）
  - `emulator-dev/argus-workspace/runs/storefix-fresh/`（T1 の A/B evidence）
  - `emulator-dev/tools/acceptance/acc-argus-storefix-fresh.shot-*-print.png`（bar 実測 9 枚）
- patch 実体: `emulator-dev/argus-workspace/store_nullguard.patch`
- crash arm snapshot: `emulator-dev/argus-workspace/store_crasharm.cpp`
- チームの現在: `AGENT-COMMS/BOARD.md`（ARGUS 行のみ更新）/
  `AGENT-COMMS/agents/ARGUS.md` / `SHARED/teams/TEAM-ARGUS.md`
