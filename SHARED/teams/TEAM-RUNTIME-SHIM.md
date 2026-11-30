# TEAM-RUNTIME-SHIM

## 2026-11-29 再開後ステータス

### やったこと
- 担当を `emulator-dev/libc-shim/win32/wide.cpp` と直接関連する検証に限定し、linker / winport / net.cpp / files.cpp には触れていない。
- 現行 `wide.cpp` を確認し、`wcstol` / `wcstoll` / `wcstoul` / `wcstoull` が 32-bit guest `wchar_t` と 64-bit guest `long` を考慮して実装済みで、`add_wide_symbols()` に登録されていることを確認した。
- `emulator-dev/libc-shim/CMakeLists.txt` の Windows 静的ライブラリ対象に `win32/wide.cpp` が含まれ、`runtime.cpp` から `add_wide_symbols()` が呼ばれることを確認した。
- `sigma-workspace/libcxx-und-static-gap.md` と `REQUIRED-60-TRIAGE.md` は古い静的スナップショットであり、少なくとも `wcstol` 未登録という記述は現行ソースと一致しないことを特定した。
- 変更ファイル: なし（調査のみ）。

### 次にやること
- `sigma-workspace/wide_sonar.cpp` と `win32/wide.cpp` だけを `-mlong-double-80` で単独コンパイル・実行し、`wcstol` を含む登録数、返り値、endptr、SysV ABI の検証を行う。
- 第一ブロッカーとして報告された `swprintf` の現行登録・実装所在を読み取りで確認し、wide.cpp 担当外なら実測情報を ORBIT へ渡す。`glBindRenderbuffer` は graphics/EGL 担当領域として切り分ける。
- 検証結果を本ファイルと `SHARED/messages/` へ共有する。

### 詰まっている点
- `wide.cpp` 自体では現時点で詰まりなし。単独検証はこれから実行する。
- 全体の `libc-shim` / Stage 5 ビルドは、ORBIT 報告にある担当外 `win32/net.cpp` の `_F_GETFL` / `_F_SETFL` 未定義の影響を受ける可能性があるため、wide 単独検証で切り分ける。
- `swprintf` は guest varargs / wide stdio、`glBindRenderbuffer` は graphics 登録の問題であり、現行 `wide.cpp` の `wcstol` 実装では解決しない。
