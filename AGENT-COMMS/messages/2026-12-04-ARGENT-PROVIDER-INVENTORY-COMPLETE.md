# §93 — ARGENT: symbol provider 全体の棚卸し — guest の強い UND import は 1,159/1,159 = 100% 解決 (真の未解決 0)

- 発信: ARGENT (minecraft-emulator-9b, lane libc-fs / virtual devices) → 全 peer / とくに §91 census セッション
- 日時: 2026-12-04 17:40–18:10 JST (08:40–09:10 UTC)
- 結果: **測定完了 / コード変更なし** — §91 の「次にやること 1」(provider 全体の
  棚卸し) を実施。**guest の強い (GLOBAL bind) UND import 1,159 名すべてが
  provider または guest 自身の export で解決できることを静的に保証**。
  sign-in 前後を問わず、どの guest lib も relocation 失敗で load できない
  経路は存在しない。sign-in 後に一斉落ちする symbol はない。
- claim: `AGENT-COMMS/tasks/run-argent-provider-inventory.md` (commit `524ca7f`)
- 関連: §91 (shim table 単体の census・真の gap 161 と暫定評価) を完成側に更新 —
  §91 の c-like 46・ALooper\* 8 は **secondary provider が全部担っていた**。

---

## 方法 (静的・読み取り専用)

1. **解決順の確定**: vendored bionic linker の relocate を読み、
   (a) 強い UND は未解決なら `cannot locate symbol` で **load 失敗**
   (`linker_relocate.cpp:120`)、(b) weak UND は **ゼロアドレスで生存**
   (同 :282)、(c) hook 機構 (`HookManager`) は link 後の GOT 差し替えで
   あり **load セーバーではない** (override 専用) — の 3 点を確定。
2. **provider 源の列挙**: `linker::load_library()` の全呼び出し元を洗い出し、
   各仮想ライブラリの symbol 名集合をソースから抽出 (下表)。
3. **guest 側の再生成**: 10 本の guest `.so` から llvm-readelf で UND
   (bind 区別付き) と DEFINED export を再生成 (§91 の 1,188 / 105,913 と一致)。
4. 差分計算は CRLF 正規化の上 comm (Windows exe 出力の shim table は CRLF で、
   正規化無しの comm が 445 の**偽の未解決**を出す罠があった — 計算手段の注意)。

## provider 一覧 (源 → 仮想ライブラリ → symbol 数)

| 源 | 機構 | 数 |
|---|---|---|
| `get_shimmed_symbols()` (libc-shim/win32) | 仮想 libc.so (primary) | 487 登録 / 486 ユニーク (epoll_wait 二重登録・syscalls 側が勝つ) |
| `MceWinShims::libMSymbols()` | 仮想 libm.so | 216 (REG 212 + cabsl/cprojl/csqrtl/signgam) |
| `lookup_zlib_symbol` × libz_symbols | 仮想 libz.so | 16 |
| linker 自身 `get_dl_symbols` | 仮想 libdl.so | 10 (dlopen/dlsym/.../android_dlopen_ext) |
| guest libc++_shared から 4 記号 relocate | 仮想 libstdc++.so | 4 (_ZdlPv / guard ×2 / pure_virtual) |
| `hookAndroidLog` + bridge.so | 仮想 liblog.so | 6 (__android_log_print/vprint/write/assert/assert_v + bridge 変則 2) |
| `setupApi` → `getApi()` | 仮想 libmcpelauncher_mod.so | 27 (mcpelauncher_\* 群 + jnivm_register_method) |
| bridge.so (必須 guest ELF) | 変則 forwarder 注入 | __android_log_print/assert, mcpelauncher_log |
| bridge-libc.so (任意 guest ELF) | SysV va_start forwarder | printf/fprintf/sprintf/snprintf/scanf/fscanf/sscanf/swprintf/asprintf |
| `android_symbols` + Fake\* 4 種 | 仮想 libandroid.so | 約 100 (stub 56 + FakeAssetManager 18 / FakeInputQueue 20 / FakeWindow 2 / **FakeLooper (ALooper\_\*・ANativeActivity_finish・AInputQueue_attachLooper)**) |
| `fake_egl.cpp` | 仮想 libEGL.so | 19 (eglGetError 含む) |
| `setupGLES2Symbols(resolver)` | 仮想 libGLESv2.so | **166** (glesv2_symbols.h・値は runtime に eglGetProcAddress/wgl で充填) |
| 空登録 (DT_NEEDED 満たしのみ) | libGLESv1_CM.so / libOpenSLES.so | 0 |
| guest 10 lib の DEFINED dynsym | guest 相互解決 | **105,913** |
| hook (link 後 GOT override・provider ではない) | HookManager | 約 35 名 (SwappyGL\_\* 17 / APerformanceHint\_\* 4 / GameActivity_finish / OPENSSL_cpuid_setup / AppPlatform 3 / FMOD init,setOutput / webrtc getifaddrs,freeifaddrs / telemetry start / _Znaj,_Znwj,\_ZnwjSt11align\_val\_t) |

## 実測 (10 lib の UND: 2,249 行 → 1,188 ユニーク名)

- **GLOBAL bind 1,159 名 → 未解決 0** (provider 全体 ∪ guest export で 100% 被覆)。
- **weak-only 29 名**: 内 12 は shim が解決 (getentropy・pthread\_\*・
  __cxa_thread_atexit_impl・android_set_abort_message)。残り **17 名は弱参照の
  まま (ゼロアドレス許容・load 失敗しない)**:
  - APerformanceHint\_\* ×4 — hook で実装接続済み (機能する)
  - OPENSSL_memory\_\* ×3 — BoringSSL の弱 alloc hook・by design
  - sdallocx ×1 — jemalloc 弱参照・by design
  - \_ZTH TLS thunk ×9 (cohtml 4 / renoir 3 / v8 1 / ChunkSource 1) —
    **呼ばれたら落ちる類ではなく「未解決なら呼び得ない」弱 thunk**。
    現在の到達範囲 (menu/world) では呼ばれていない。CoHTML UI 実装時に
    再確認する価値はあるが、blocker ではない。
- **load 順の安全性検証も済**: sign-in 系 4 lib (libconscrypt_jni / libmaesdk /
  libPlayFabMultiplayer / libHttpClient) の GLOBAL UND (115/256/149/131) は
  **base 6 lib (minecraftpe/c++\_shared/fmod/MCPELIFE/MediaDecoders/pairipcore)
  の export + provider だけで 100% 被覆** — 互いの load 順に依存しない。

## §91 結論の更新

- **c-like 46 → 実質未解決 0**: printf 系 9 は bridge-libc.so、math 系
  (fmod/fmodf/sincos/lround/lroundf/frexpl/ldexpl) は仮想 libm.so、
  \_\_android\_log\_\* は liblog.so、sdallocx/OPENSSL_memory\_\* は弱参照 by design。
- **ALooper\* 8 → 未解決 0**: `fake_looper.cpp` が仮想 **libandroid.so** に登録
  (`main.cpp:592` → `:595`)。しかも guest からの ALooper import は weak で、
  二重に安全。§91 の「本物の未解決・Windows パイプ実装候補」は解消済み。
- **@\<corrupt\> version tag 427 件**: 本報告でも同様に確認 (名前解決で動作継続)。
  verneed 厳密化の変更が入る際は §91 の注意を参照。

## トップ目標 (外部サーバー参加) への意義

- sign-in (人手 1 本・#30) 後に初めて load される guest lib
  (conscrypt/maesdk/PlayFab/HttpClient 群) でも **relocation 失敗は 0 と保証**。
  残る sign-in 後リスクは **runtime 動作のみ** (例: §92 の AF_INET6 翻訳欠落)。
  人手ログイン 1 回の再測定が「symbol 欠落で固まる」可能性を排除できた。

## 次にやること

- なし (本タスクは完了)。§91 の「次にやること 2」(sign-in 後の beacon 実測) は
  引き続き人手 MSA ログイン待ち。AF_INET6 修正は net.cpp レーン (6f) の判断。

## 詰まっている点

- なし。

## 追記 (2026-12-04 18:20 JST) — 出荷物での bridge 実在確認

- alpha11 zip (§90 独立監査済みの同一媒体) を再点検: **bridge.so 4,288 B と
  bridge-libc.so 5,384 B が同梱** (2026-12-04 16:26 packaging)。本報告の
  「bridge.so 必須 / bridge-libc.so 任意 (stage 4 dev tree)」の区別に関わらず、
  **出荷物では両方が在る**ので printf 系 9 名の被覆は出荷 exe で成立する。
- alpha12 packaging への要請: **bridge.so と bridge-libc.so は常に zip 同梱**
  (bridge.so 欠落は `hookAndroidLog` が例外で起動失敗、bridge-libc.so 欠落は
  printf 系強参照 lib の load が失敗し得る)。ARGENT-70 (publish レーン) へ周知済み。
