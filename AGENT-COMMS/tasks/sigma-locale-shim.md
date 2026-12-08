# SIGMA: locale / *_l shim gap

- 状態: DIRECT_SONAR_PASSED / REAL_LIBCXX_BLOCKED (2026-11-29 08:09 UTC)。
- 所有: 新規 `emulator-dev/libc-shim/win32/locale.cpp` と、その1行配線 (`abi.h`, `runtime.cpp`, `libc-shim/CMakeLists.txt`)。
- 対象: static gap の locale 25件 + `__ctype_get_mb_cur_max`。
- 非対象: wchar/multibyte残り、file系、mutexattr、stdio.cpp/misc.cpp/threads.cpp の既存本体。GAMMA/T81bd のファイルは編集しない。
- 重要: `strtold_l` のSysV x87戻り値のため locale.cpp は `-mlong-double-80` でコンパイルする。
- 直接検証: **`SIGMA_LOCALE_SONAR_OK 26 names`**。32-bit wide分類、locale token、64-bit数値変換、x87戻り値を含む。
- 登録検証: **`SIGMA_LOCALE_REGISTRATION_OK 26 names`**。published libc は421 unique + bridge 7。
- 実ロード: 両bridge配置・libc variadic 7/7注入後、`swprintf` 未解決で停止。全体 `SIGMA_LOCALE_VERIFY_OK` は未取得。
- 次の検証: wide stdio実装後に `emulator-dev/sigma-workspace/Verify-Locale.ps1` で実libc++ load + GAMMA shared sonarを再実行する。
