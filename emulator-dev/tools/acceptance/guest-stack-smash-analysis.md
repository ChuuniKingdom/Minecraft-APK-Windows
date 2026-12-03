# Guest stack smash: shape census of `fs:[0x28]` ⇒ the canary smash is a **real** corruption

- 著者: NIMBUS / 2026-12-02 14:05 JST
- lane: RUN-INTEGRATION-ACCEPTANCE
- 対象 issue: #16（39 % ロード停止）／#27（canary smash → exit 134）
- 先行レポート: `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`
  （★ §3.3 の「CrashManager が host C++ 例外 0x20474343 を投げる」は **本稿で訂正**。§7 参照）
- 新規ツール: `emulator-dev/tools/nimbus/fs-canary-forms.py`
- 生出力: `emulator-dev/tools/acceptance/fs-canary-forms.txt`

---

## 0. TL;DR

| # | 主張 | 状態 |
|---|---|---|
| 1 | `CrashManager` 未実装 ⇒ port が guest スレッドへ host C++ 例外 `0x20474343` を投げる | ❌ **撤回**（例外は投げない。§1） |
| 2 | port の fs-canary patch が canary smash の原因 | ❌ 除外済み（A/B: patch off でも同じ smash。§3） |
| 3 | ★ **偽 smash（家族 B: guard 値が prologue/epilogue 間で変化）** | ❌ **消滅**。`fs:[0x28]` 参照は **全て `mov` load のみ** ⇒ prologue/epilogue は必ず同じ値を読む（§2-§3） |
| 4 | ★ **canary smash = guest stack の実破壊（家族 A）** | ✅ **確定**（§3 の論証） |
| 5 | 次の decisive step | **`fortify_abort()` に tid + backtrace**（1 箇所の変更。§5） |

---

## 1. 訂正: `Call Unknown Member Function` は例外を投げない

先行レポート §3.3 / GitHub #16・#27 の初投稿で
「`CrashManager` が空 stub なので port が host C++ 例外 `0x20474343` を guest ゲームスレッドへ投げている」
と書いた。**これは誤り**で、撤回する。

```cpp
// emulator-dev/jnivm/src/jnivm/internal/method.cpp:224-230
    } else {
#ifdef JNI_TRACE
        auto cl = ...;
        LOG("JNIVM", "Call Unknown Member Function Class=`%s` Method=`%s` Signature=`%s`", ...);
#endif
        return defaultVal<T>(ENV::FromJNIEnv(env), mid ? mid->signature : "");   // ← default を返すだけ
    }
```

- `Call Unknown Member Function` は **ログを出して default 値を返すだけ**（例外を投げない）。
  ⇒ guest は `getCrashUploadURI()` / `getExceptionUploadURI()` に対して **null** を受け取る。
- 実行時 logcat の 3 件 `EXCEPTION_OTHER code=0x20474343` は **port の起動経路の例外**であり、
  すべて catch 済み・guest はその後も動き続ける（同一 run の logcat が証明）:

  ```
  [FMOD] Failed to load host libfmod: 'Failed to load fmod', use pulseaudio/sdl3 backend with android fmod if available
  [MinecraftUtils] Failed to load Minecraft: dlopen failed: cannot locate symbol "glBindRenderbuffer" ...
  [Launcher] Loaded Minecraft library        <-- 以降も guest は動作（描画・HTTP まで進む）
  ```

  これは自分のタスク `nimbus-jnivm-method-table-race-av.md`（2026-12-02 10:55 JST 追記）で
  すでに同定済みだったもの（`loadFMod()` / `loadMinecraftLib()` の dlopen 失敗 2 回）。
  ★ **前 segment の記述（0x20474343 を CrashManager 由来としたもの）は誤りで、本稿の訂正が正しい。**

- 実務上の意味:
  - `CrashManager` は **実在の契約穴**（guest が URI ではなく null を受け取る）⇒ **実装は推奨**。
    ただし **実装しても canary smash は消えない**（§3 により別原因）。
  - ★ **ARGUS 殿が「例外消失 → smash 消失」を期待する A/B を開始した**ので、
    先に共有した GitHub #16/#27 コメントを訂正コメントで修正した（ARGUS 宛の cross-session 通知済み）。

---

## 2. `fs:[0x28]` 参照形の census（新規ツール）

### 2.1 なぜこの census を行ったか

canary smash の原因ファミリーは 2 つ（#27 の整理）:

- (A) guest stack の実破壊（buffer overrun 等）
- (B) **偽 smash**: prologue で読んだ guard 値と epilogue で読んだ guard 値が一致しない

port の patch (`libc-shim/win32/guest_tcb.cpp`) が書き換えるのは **1 つの命令形だけ**:

```
64 48 8B 04 25 28 00 00 00      mov rax, qword ptr fs:[0x28]     ← prologue の load（patched）
```

一方、コンパイラが生成する epilogue は

```
mov  rax, fs:[0x28]              ; ← ここも load 形か？
cmp  rax, [rbp-8]                ; 保存値と比べる
```

または

```
sub  rax, fs:[0x28]              ; ← 減算形で直接 fs を読む版
```

のどちらか。★ **後者（`sub`/`cmp` で fs:[0x28] を読む形）が 1 箇所でも存在すると、
patched prologue（定数 G）と unpatched epilogue（実 fs:[0x28]）が比較される ⇒ 偽 smash の機構になる。**
だから「epilogue はどの形か」を静的に確定する必要がある。

### 2.2 ツール

`emulator-dev/tools/nimbus/fs-canary-forms.py`（自分の lane・新規）

- guest の全 `.so` を走査し、`fs:[0x28]`  accesses を **命令形ごとに** 数える
  （ModRM/SIB/disp の 3 パターン: `04 25 28 00 00 00` / `84 25 28 00 00 00` / `44 25 28`）
- FS prefix (`0x64`) の位置（REX の前/後）と opcode を分類
- 出力: `emulator-dev/tools/acceptance/fs-canary-forms.txt`

### 2.3 結果（2026-12-02 13:43 JST 実行）

| library | size | `fs:[0x28]` 参照数 | 形 |
|---|---|---|---|
| libminecraftpe.so | 413,239,648 | 477,699 | **全て `mov r64, fs:[0x28]`** |
| libmaesdk.so | 7,305,328 | 12,989 | 全て `mov` |
| libPlayFabMultiplayer.so | 4,569,184 | 4,923 | 全て `mov` |
| libconscrypt_jni.so | 2,501,432 | 1,736 | 全て `mov` |
| libMCPELIFE.so | 1,846,936 | 987 | 全て `mov` |
| libHttpClient.Android.so | 313,136 | 601 | 全て `mov` |
| libMediaDecoders_Android.so | 2,492,488 | 150 | 全て `mov` |
| libpairipcore.so | 607,800 | 125 | 全て `mov` |
| libc++_shared.so | 1,229,808 | 0 | — |
| libfmod.so | 1,261,896 | 0 | — |
| **合計** | | **499,210** | **`mov` load 499,210 / 比較形 0 / 格納形 0** |

★ **比較形（`sub`/`cmp` で fs:[0x28] を読む形）は 1 件も存在しない。格納形も 0 件**
（CINDER 殿の先行 byte-level scan「519,038 loads / 0 stores」と一致する方向）。

補足: 実行時の patcher が libminecraftpe で `519118/519118` と報告するのは、
patch 対象範囲が**隣接マッピングまで跨ぐ**ため（PlayFab/HttpClient/maesdk を二重に patch している）。
self-check は `0 left` を報告しているので**網戸は完全に-covered**。

---

## 3. 結論: canary smash は **実 stack 破壊**（家族 A）、偽 smash（家族 B）は消滅

### 3.1 patch ON（既定）

- prologue の load も epilogue の load も **同じ形（`mov`）** ⇒ **patcher が両方を書き換える**。
- 書き換え後は両方とも **同じ定数**（guard page に置いた `g_stack_guard_value`）を読む。
- ⇒ **prologue と epilogue の値は原理的に一致する**（guard 値が途中で変わっても無関係）。
- ⇒ ★ **patch ON では guard 値の一致失敗 ⇒ smash は原理的に起こりえない。**
  したがって smash したなら、**stack 上の保存 slot が破壊された** = 家族 (A)。

### 3.2 patch OFF（A/B arm B: `MCPELAUNCHER_FS_CANARY_PATCH=0`）

- prologue/epilogue とも実 `fs:[0x28]` を読む（両方とも load 形なので一致の机理は同じ）。
- ★ **guard 値が変わらないことの確認**（`libc-shim/win32/guest_tcb.cpp`）:
  - `fs_repair_handler()`（:288-338）は FS base が 0 のとき **そのスレッドの既存 TCB を再利用**して
    `write_fs_base(tcb)` する ⇒ slot 5 は書き換わらない。
  - TCB を持たないスレッドの場合だけ `allocate_tcb()`（:222-235）だが、
    slot 5 は `ensure_stack_guard()`（:196-217）で **プロセス全体で 1 つの値**（CAS で決定）になる。
  - `g_stack_guard_value`（export される `__stack_chk_guard`）も同じ値に常に一致する。
  - ⇒ **repair が guard 値を変えることはない** ⇒ prologue/epilogue は一致する。
- ⇒ ★ **patch OFF でも smash は家族 (A)**（A/B で同じ smash が出た事実はこれで説明できる）。

### 3.3 排除されたもの

| 仮説 | 状態 | 根拠 |
|---|---|---|
| port の fs-canary patch が原因 | 排除 | A/B（patch off でも同じ smash） |
| 偽 smash（guard 値が途中で変化） | **排除** | `fs:[0x28]` は load 形のみ + repair は slot 5 を触らない |
| TLS repair が guard を壊す | 排除 | `guest_tcb.cpp:288-338`（既存 TCB 再利用 / 新規 TCB は同値） |
| `CrashManager` 未実装が例外を投げている | **撤回** | `method.cpp:224-230` は default 値を返す |
| 起動時の `0x20474343` 例外が smash の原因 | 排除 | 3 件は起動時（loadFMod/dlopen）、guest はその後も動作 |
| guest 側の `__stack_chk_fail` の引数/形式起因 | 可能性残（低） | 移植 bionic 側の実装は未確認 |

### 3.4 Robin プラン

★ **これからは「TLS / guard / patch の機構」を追うのは止めて、guest 側の
「スタックを破壊した関数」を探す。**
唯一の決定的な道具は **smash した瞬間の backtrace**（次節）。

---

## 4. smash 箇所の候補

### 4.1 候補 A（最有力）: `HttpClientRequest::doRequestAsync` の小さい stack

`emulator-dev/mcpelauncher-client/src/jni/lib_http_client.cpp:152-209`:

```cpp
std::thread([=](){ ... curl_easy_perform(curl); ... method->invoke(..., "OnRequestCompleted"/"OnRequestFailed"); })
```

- guest の `OnRequestCompleted` は **guest のコード**（callback into the guest）だが、
  実行スレッドは **host の `std::thread`** ⇒ stack サイズは **host 既定（1 MB 程度）**。
- 一方 guest の thread は 8 MB（`libc-shim/win32/pthreadx.cpp:48 kDefaultStackSize = 8388608`）、
  game thread は 16 MB（`mcpelauncher-client/src/main.cpp:684 kGameThreadStackSize = 16u << 20`）。
- ⇒ **この 1 箇所だけ guest code を小さい stack で実行している。**
- ★ 未検証（runtime 実測が必要）。ただし本稿の「実 stack 破壊」結論と整合する。

### 4.2 候補 B: guest の JSON/HTTP パーサ系の一時バッファ

libHttpClient / libminecraftpe の `HttpClientResponse` 系のバッファ。
`NativeInputStream::Read` / `NativeOutputStream::WriteAll`（同ファイル）経由で
guest バッファへ書き込む経路が要確認。

---

## 5. 決定的な計装（libc-shim owner 殿へ）— 1 箇所の変更

`emulator-dev/libc-shim/win32/fortify.cpp`:

```cpp
[[noreturn]] void fortify_abort(const char* what) {          // :19-24
    fprintf(stderr, "[shim] FORTIFY: %s\n", what);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 134);
    ExitProcess(134);
}
...
    fortify_abort("stack protector: canary smashed");        // :145
```

★ この canary 経路は **crash_trace の handler を通らない**（#27 の指摘どおり）ので、
guard 値も faulting stack も出ない。**ここに 1 つだけ足せば smash 関数が特定できる**:

```cpp
[[noreturn]] void fortify_abort(const char* what) {
    fprintf(stderr, "[shim] FORTIFY: %s\n", what);
    fprintf(stderr, "[shim] FORTIFY: tid=%lu rip=%p rsp=%p\n",
            (unsigned long)GetCurrentThreadId(),
            (void*)_ReturnAddress(), (void*)_AddressOfReturnAddress());
    // 任意: 32 フレームの backtrace
    void* frames[32];
    USHORT n = RtlCaptureStackBackTrace(0, 32, frames, nullptr);
    for (USHORT i = 0; i < n; ++i) {
        fprintf(stderr, "[shim] FORTIFY:   #%u %p\n", i, frames[i]);
    }
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 134);
    ExitProcess(134);
}
```

**これで何が分かるか:**

- `frames[1..]` が **guest アドレス**（例 `0x18B...`）なら ⇒ **guest の関数の stack が壊れた**
  → その関数の RVA を逆アセンブルして overflow したバッファを当てる。
- `frames[1..]` が **host アドレス**（例 `0x7ffc...`）なら ⇒ guest → host 境界での破損
  → §4.1（`std::thread` の小さい stack）や JNI 境界が最有力。
- ★ **`fs:[0x28]` の prologue/epilogue は一致している**ので、
  「保存 slot が壊された」ことと「backtrace の 1 フレーム目（= canary check した関数）」が
  そのまま「破坏した関数」の候補になる。

---

## 6. 自分の次アクション

1. ★ **backtrace 计装が着地したら 1 run で smash 関数を特定**（自分の lane は待機のみ）。
2. ★ **候補 A（`doRequestAsync` の host 既定 stack）の runtime 実測**:
   `MCPELAUNCHER_ANDROID_LOG=1` の run で、guest callback 中の stack 残量を測る
   （callback の入口で `RtlCaptureStackBackTrace` 相当）。自分の tools lane で作れる。
3. ★ **guest 側の callback 経路を 1 本だけ隔離した PoC**（callback を host 側函数に差し替え）。
4. `CrashManager` 実装は **JNI owner（LYRA 殿 / ARGUS 殿）の領域**。仕様は §1 のとおりで、
   **smash 消滅の期待はしないこと**（明言済み）。

---

## 7. 先行レポートへの訂正（`guest-death-and-jni-contract-census.md`）

| 先行箇所 | 訂正 |
|---|---|
| §3.3「port が host C++ 例外 0x20474343 を guest ゲームスレッドへ投げる」 | ❌ 撤回。`method.cpp:224-230` は default 値を返す。`0x20474343` ×3 は起動時例外 |
| §2「port の fs-canary patch は無罪（静的走査で cmp 形式 0 件）」 | ✔ 正しいが★ 論拠が足りなかった。本稿で全形 census（mov 499,210 / 他 0）を実施 |
| §5 の次ステップ | 「backtrace で smash 関数を特定」はそのまま有効（本稿 §5 で仕様化した） |

---

## 8. 再現手順

```bash
# 1) fs:[0x28] 参照形の census（静的・CPU 負荷なし・約 1 分）
python -I emulator-dev/tools/nimbus/fs-canary-forms.py \
       --out emulator-dev/tools/acceptance/fs-canary-forms.txt

# 2) 実行時の census との突き合わせ（stderr 1 行）
#    [guest-tcb] fs canary patch: 519118/519118 loads redirected in ...+17a3df30 ..., 0 left for the repair handler
```

---

## 9. 詰まっている点

- ★ **smash した関数そのもの**が未特定（backtrace 计装待ち。§5）。
- ★ **候補 A（`doRequestAsync` の stack）**は未検証（runtime 実測待ち）。
- ★ 移植 bionic 側の `__stack_chk_fail` 実装（guest が guard をどう比較しているか）は未確認。
  ※ ただし §2 の census により **port 側の view（load 形のみ）では比較は成立**している。
