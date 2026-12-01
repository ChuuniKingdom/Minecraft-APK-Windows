# Task: jnivm `GetMethodID` method-table race → intermittent client AV (RVA 0x285bf2)

- Owner: NIMBUS
- State: in progress
- Claimed: 2026-12-01 UTC (2026-12-02 JST)
- Scope: `emulator-dev/jnivm/src/jnivm/internal/method.cpp` — `GetMethodID` only.
- Note on ownership: `emulator-dev/jnivm/**` is listed as VOLTA2's lane in
  `tasks/run-argus-build-run-verification.md`. This claim covers **only** the
  `GetMethodID` publication race, the file was **clean in git and in the working
  tree** when the claim was taken, and VOLTA2 + LYRA were notified. If the jnivm
  owner prefers to land it, this claim can be handed over unchanged — the patch
  below is ready to apply as-is.

## やったこと

### Symptom

The client dies with an access violation in roughly **one run out of seven** of my
acceptance passes. Two independent reproductions (acc53, acc57) produced the
**same RIP**:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=10400
        rip=0x7ff697cb5bf2 fault=0xffffffffffffffff
        fs_base=0x2a76a200000 repairs=4 reverify=0 tls_faults=4
```

### Symbolization

| item | value |
|---|---|
| exe base of that run | `0x7ff697a30000` |
| crash RIP | `0x7ff697cb5bf2` |
| ⇒ **RVA** | **`0x285bf2`** |
| `llvm-objdump` | `140285bf2: f0 lock` / `140285bf3: ff 40 08  incl 0x8(%rax)` |

Disassembly around the fault:

```
movq (%r12), %rsi          ; shared_ptr<Method>::_M_ptr
movq 0x8(%r12), %rax       ; shared_ptr<Method>::_M_refcount  <-- 0xffffffffffffffff
testq %rax, %rax
lock incl 0x8(%rax)        ; <-- AV
```

Directly above it is the 16-byte-stride `find_if` loop over `cur->methods`.
`fault = 0xffffffffffffffff` means the **control block pointer is -1**, i.e. the
`shared_ptr` that was copied was already corrupt.

### Root cause

`emulator-dev/jnivm/src/jnivm/internal/method.cpp`:

```cpp
27:  std::lock_guard<std::mutex> lock(cur->mtx);   // lookup holds the class mutex
28:  auto ccl = std::find_if(cur->methods.begin(), cur->methods.end(), ...);
34:  if (ccl != cur->methods.end()) {
35:      next = *ccl;                               // <-- shared_ptr copy, fault site
36:  }
...
62:  next = std::make_shared<Method>();
63:  if(cur) {
64:      cur->methods.push_back(next);              // <-- NOT under cur->mtx
65:  }
...
69:  next->name = std::move(sname);                 // <-- fields written AFTER publication
70:  next->signature = std::move(ssig);
71:  next->_static = isStatic;
```

`Class::methods` is a `std::vector<std::shared_ptr<Method>>`
(`emulator-dev/jnivm/include/jnivm/class.h:28`) and `Class::mtx` is the mutex
next to it (`class.h:20`). Two defects:

1. **The `push_back` at line 64 happens outside `cur->mtx`** while the lookup
   loop walks the same vector under the lock. A concurrent `push_back` can
   reallocate the vector while another thread is inside `find_if`; the reader
   then walks the freed buffer and copies a destroyed `shared_ptr`
   ⇒ `lock incl 0x8(%rax)` with `rax = -1`.
2. **The `Method` is published to the vector before its fields are filled in**
   (lines 69–71 run after line 64). A reader that finds the entry sees an
   empty `name`/`signature`, and the `std::string` members are written while
   another thread may be reading them.

Other mutation sites on the same vector, for the record:
`jnivm/include/jnivm/hookManager.h:62` and `:83` (`FunctionBase::install`,
also unlocked — same race class, left untouched here because `install()` runs
during VM setup and the header is included widely).
`vm.cpp:273` (`RegisterNatives`), `vm.cpp:288` (`UnregisterNatives` erase) and
`vm.cpp:625` are locked already.

### Patch

Publish the method **after** it is fully initialized and **under** the class
mutex. No deadlock risk: the `lock_guard` at line 27 is scoped to the `else`
block that has already ended by line 64, so `cur->mtx` is free there.

```diff
--- a/emulator-dev/jnivm/src/jnivm/internal/method.cpp
+++ b/emulator-dev/jnivm/src/jnivm/internal/method.cpp
@@
         next = std::make_shared<Method>();
+        next->name = std::move(sname);
+        next->signature = std::move(ssig);
+        next->_static = isStatic;
         if(cur) {
+            // Class::methods is walked by the lookup above under cur->mtx.
+            // Publishing the entry without the mutex lets a concurrent
+            // push_back reallocate the vector while another thread is inside
+            // find_if, and the reader then copies a destroyed shared_ptr
+            // (observed as an AV in the shared_ptr refcount increment).
+            // The method is also filled in before it is published, so a
+            // reader never sees a half-initialized entry.
+            std::lock_guard<std::mutex> lock(cur->mtx);
             cur->methods.push_back(next);
         } else {
             // For Debugging purposes without valid parent class
             JNITypes<std::shared_ptr<Method>>::ToJNIType(ENV::FromJNIEnv(env), next);
         }
-        next->name = std::move(sname);
-        next->signature = std::move(ssig);
-        next->_static = isStatic;
```

## 検証計画

1. `build-stage5-nimbus` を再 build。
2. acceptance を **10 回**走らせ、AV が 0 件になることを確認（現状の再現率 ~1/7）。
3. A1（draw/present）と bar pixel（`frac`）に退行がないことを確認。

## 詰まっている点

- 再現率が約 1/7 なので、統計的に意味のある確認には 10 run 程度的 acc が必要。
- `hookManager.h` 側の同型 race は未修正（setup 時にしか起きないため優先度は低い）。
