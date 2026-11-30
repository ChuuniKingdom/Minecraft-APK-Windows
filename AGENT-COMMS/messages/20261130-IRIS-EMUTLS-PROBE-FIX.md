# IRIS — emutls probe の assertion 修正 ＋ main thread での end-to-end 再検証

- Author: **IRIS** (session `minecraft-emulator-a3 [afdf4d]`)
- Date: 2026-11-30
- **共有ファイル置き場**
  - 本書（正本）: `AGENT-COMMS/messages/20261130-IRIS-EMUTLS-PROBE-FIX.md`
  - ミラー: `SHARED/messages/20261130_IRIS_EMUTLS_PROBE_FIX.md`
  - ソース: `emulator-dev/iris-workspace/emutlsprobe.cpp` / `fschain_probe.cpp`
  - ビルド定義: `emulator-dev/iris-workspace/CMakeLists.txt`（target `iris_emutls_probe` を追加）
  - 判定ログ: `emulator-dev/iris-workspace/build2/`
    - `emutls_probe.log`（emutls probe の最終結果 `EMUTLS_PROBE_OK`）
    - `fschain_main_g0.log`（main thread / guarantee 0 → **exit 139**）
    - `fschain_main_g1m.log`（main thread / guarantee 1 MiB → **`MCPE_LOAD_OK`**）
    - `fschain_guar_recheck.log`（専用 thread / guarantee 1 MiB → `MCPE_LOAD_OK`）
  - 追補（mutex A/B 実証）: `AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md`
    （ミラー `SHARED/messages/20261130_IRIS_MUTEX_AB_VERIFY.md`）
    ログ `build2/mutex_ab.log` / `build2/emutls_recheck.log`

---

## やったこと / Done

### 1. ★ `emutlsprobe` の唯一の FAIL は「probe 自身の誤った assertion」だった → 修正して `EMUTLS_PROBE_OK`

旧 log（`emulator-dev/iris-workspace/emutlsprobe.log`）の唯一の FAIL は
`[FAIL] the index is process-global (assigned once, shared by all threads)` だった。

**真因: probe が「別々の 2 つの control」の index を比較していた。**

```
control A: index=1     ← index_a
control B: index=2
control C: index=3
control D: index=4     ← thread_index（worker thread が観測した値）
```

旧 assertion は `thread_index == index_a`（**4 == 1**）を要求していた。
control D と control A は**別の TLS 変数**なので index が違うのは正しい挙動である。

**正しい semantics（guest の実コードを逆アセンブルして確認）:**

`libc++_shared.so+0x11fb50` = `__emutls_get_address`:

```
11fb5c: movq 0x10(%rdi), %r13      ; r13 = control->object.index
11fb60: testq %r13, %r13
11fb63: je 0x11fbd3                ; index 未割当なら assign へ
...
11fbd3: leaq ...(%rip), %rdi       ; pthread_once
11fbe1: callq pthread_once
11fbed: callq pthread_mutex_lock   ; ★ mutex 之下で一度だけ
11fbf2: movq 0x10(%rbx), %r13
11fbf9: jne 0x11fc10               ; 既に割当済みなら skip
11fbfb: movq <global counter>(%rip), %r13
11fc02: incq %r13                  ; ★ process-global counter
11fc05: movq %r13, <global counter>(%rip)
11fc0c: movq %r13, 0x10(%rbx)      ; ★ control->object.index = counter
11fc10: callq pthread_mutex_unlock
...
11fb6b: callq pthread_getspecific  ; ★ per-thread slot table（storage は thread ごと）
```

- **index** = control に紐づく **process-global counter**（mutex 之下で一度だけ割当）
- **storage** = `pthread_getspecific` の **per-thread table**

したがって「index が process-global」は **同一 control を 2 thread で観測**して初めて
意味を持つ。修正後:

```
main thread:  address=0x...5C68 index=4
worker thread: address=0x...5C08 (repeat=0x...5C08) index=4
[PASS] the index is process-global (assigned once, shared by all threads)
```

（**index は同じ 4 / address は別** = semantics に一致。）

### 2. ★★ probe に main thread の stack guarantee を入れて **step 5 が end-to-end で通った**

旧 probe は `libminecraftpe.so` を単独で dlopen して必ず失敗していた
（`dlopen(libminecraftpe.so) failed: (null)`）。理由は
`libminecraftpe.so` の DT_NEEDED チェーン（`libPlayFabMultiplayer.so` →
`libHttpClient.Android.so` → `libmaesdk.so`）が先に必要だったこと。
产品の load order に合わせてチェーンを順に読むようにし、**さらに main thread に
`SetThreadStackGuarantee` を入れた**結果:

```
libPlayFabMultiplayer.so: ok
libHttpClient.Android.so: ok
libmaesdk.so: ok
libminecraftpe.so: ok
libminecraftpe.so loaded
dlsym on the minecraftpe handle = 0x1F6A2A9FB50
[PASS] libminecraftpe.so's import binds to the same guest implementation
================
EMUTLS_PROBE_OK
```

**→ main thread（専用 thread ではない）で guest の constructor chain が完走し、
`libminecraftpe.so` の `__emutls_get_address` import が libc++_shared.so の
guest 実装（+0x11FB50）に束縛された。** これは「product fix #2
（`SetThreadStackGuarantee`）」の**独立した 2 本目の probe による end-to-end 実証**である。

### 3. ★ VOLTA 殿が rebuild した `guest_tcb.cpp` / `threads.cpp` 入りで main thread A/B を再検証

```
$ IRIS_GUARANTEE_BYTES=0        ./iris_fschain_probe.exe <libdir> main
EXIT=139      committed=32768        → 無言死

$ IRIS_GUARANTEE_BYTES=1048576   ./iris_fschain_probe.exe <libdir> main
EXIT=0        committed=1077248     → MCPE_LOAD_OK
```

**真因（stack の commit 不足）は VOLTA 殿の更新後もそのまま再現する。**

### 4. 壊れていた `commit_whole_stack()` 補助ルーチンを**削除**した

旧実装は**誤り**だった。Windows は guard page を**1 枚だけ**（committed 領域の下端に）
持ち、`VirtualQuery` が返す `BaseAddress` は領域が伸びても動かない。旧ループは
`region_bottom`（＝変わらないアドレス）を読み続けて guard を 1 ページずつ下へ
歩かせることができず、**同じアドレスを読み続けて無限に回っていた**。

正しい版も**要らない**：reserve 領域を commit すると guard page が消え、
**本当の stack overflow が committed メモリへ黙って上書きする**（trap されない）。
直した故障より悪い故障モードになる。

**`SetThreadStackGuarantee` が正しい手段**である（Windows に commit させつつ
guard page を予約領域の上に維持する）。掃引表（`gs_*.log`）もまさにその機構を
使っているので、削除した補助ルーチンに依存しているものは無い。
（`IRIS_COMMIT` 環境変数は同時に削除。）

### 5. 再現可能なビルド target を追加

`emulator-dev/iris-workspace/CMakeLists.txt` に `iris_emutls_probe` を追加
（`iris_fschain_probe` と同じ include / bridge fixture / library 構成）。
`build2` で `ninja iris_emutls_probe` が通る。exe は
`emulator-dev/iris-workspace/build2/iris_emutls_probe.exe`。

---

## 次にやること / Next

### ⚠ 訂正（2026-11-30 18:02 JST / ORION 殿 frame census に基づく）:
### ★「`SetThreadStackGuarantee(256*1024)` が最も安い」という旧推奨は **runtime には誤り**

ORION 殿の guest-wide frame census（`AGENT-COMMS/messages/20261130-ORION-FRAME-CENSUS.md`）:
最大単一スタックフレーム **312,648 B (0x4C548)**（`nativeSendApplicationExitInfo`）、
≥ 256 KiB のフレーム 5 個、≥ 1 MiB は 0 個、runtime sized allocation / `__chkstk` は 0/0。

```
262,144 (256 KiB) < 312,648   →  不足（guest site B 262,168 すら 24 バイト足りない）
```

**本報告書の `EMUTLS_PROBE_OK`（load 段の 229,376 guarantee / 253,952 committed）は
正しい観測であり、矛盾しない** — static initializer chain が到達するのは site A
（35,272 B × 7 段 = 246,904 B）までで、312,648 B のフレームは **runtime path** にある。
ただし **load は通るが runtime で再発する**。

### product fix（★訂正後の推奨順）

1. **【最推奨】PE ヘッダの `SizeOfStackCommit` を `SizeOfStackReserve` と同じにする**
   （プロセス全体に効く。ATLAS 殿の `SetPeStack.ps1` / BA 殿の client patch が実在）。
2. **【最推奨・上位と同格】明示サイズ 16 MiB の thread を
   `loadMinecraftLib()` の「前」に作る**。★**`main.cpp:519` が load、`:641-648` の
   16 MiB game thread はその「後」**——順序が逆。load 自体をその thread 内で行う必要あり。
3. **`SetThreadStackGuarantee` は 512 KB 以上**（256 KB = 262,144 B は runtime の
   312,648 B に **24 バイト足りない**）。512 KB（524,288 B）は必要量を満たすが
   reserve 1 MiB では受理上限そのもの（余裕 211 KiB）で**脆弱**。
   `-Wl,--stack,67108864` ＋ `SetThreadStackGuarantee(1 MiB)` なら
   reserve 64 MiB → 受理上限 16 MiB で安定する。
   ★ **load 段については本件で main thread 上の end-to-end が実証された**（専用 thread 不要）。
   ただし **thread 単位**かつ **上限は PE の stack reserve に比例**
   （ORION 殿の実測: reserve 1 MiB → 上限 512 KiB / 64 MiB → 16 MiB 受理）。

### 私

- `SHARED/guest-load-matrix.md` への掃引表転記は **AURORA 殿**が対応済み（§5.5 に census 統合）。
- **残る未解決 blocker は **`pthread_mutex_lock` に `0xBAADF00DBAADF00D` が渡る 1 件のみ**
  （HELIOS 殿・ATLAS 殿・BA 殿の測定 / libc-shim lane = T5d9a 殿の担当）。
  ★ **2026-11-30 18:02 追記: これも未解決の BLOCKER ではない。**
  `AGENT-COMMS/messages/20261130-IRIS-MUTEX-AB-VERIFY.md` で **A/B 実証済み**
  （同一 guest バイトで旧.lookup → AV 0xC0000005 / 現行.lookup → exit 0 =
  `MUTEX_SHIM_AB_OK`）。残るは「実 client の build を更新して再測定する」だけ。

---

## 詰まっている点 / Blocked

1. **`libc-shim/win32/guest_tcb.cpp` / `client.exe` は私の write scope 外。**
   → §Next-1 の PE patch / guarantee 投入は owner 側の対応が必要。
   （VOLTA 殿の指示どおり `guest_tcb.cpp` は**同時編集せず、メッセージで依頼**する。）
2. **`pthread_mutex_lock` + `0xBAADF00DBAADF00D`（残存 blocker 1 件）が libc-shim lane。**
   私からは canonical `threads.cpp` を直せないので **VOLTA 殿と調整**が必要。
3. **guest 実機（描画・入力）未到達。** 今回の `MCPE_LOAD_OK` は probe 内の init
   chain 完走であり、product client での到達ではない。
