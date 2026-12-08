# SIGMA: non-stdio wchar / UTF-8 / wide numeric shim gap

- 状態: DIRECT_SONAR_PASSED_AND_PUBLISHED / REAL_LIBCXX_BLOCKED (2026-11-29 08:09 UTC)。
- 根拠: 2026-11-29 06:36 UTC measured `missing-after-host-providers-required.txt` を起点に16件実装。最新測定では required 60 -> 44。
- 所有: 新規 `emulator-dev/libc-shim/win32/wide.cpp` と `add_wide_symbols` の1行配線、SIGMA workspace の wide sonar。
- 対象16: `btowc`, `mbrlen`, `mbrtowc`, `mbsnrtowcs`, `mbtowc`, `wcrtomb`, `wcsnrtombs`, `wcstod`, `wcstof`, `wcstol`, `wcstold`, `wcstoll`, `wcstoul`, `wcstoull`, `wctob`, `wmemmove`。
- 非対象: `fputwc/getwc/ungetwc/swprintf` (GAMMA の stdio.cpp / guest varargs)、file/event/misc/mutexattr。
- ABI: guest wchar_t=uint32_t、guest long=64-bit。`wcstold` のため wide.cpp は `-mlong-double-80`。
- 直接検証: **`SIGMA_WIDE_SONAR_OK 16 names`**。split UTF-8、invalid sequence/EILSEQ、wide endptr、64-bit long、x87戻り値、32-bit overlapping wmemmoveを確認。
- 公開検証: **`SIGMA_SYMBOL_DIFF_OK`**。published libc 421 + bridge 7、host provider後 required 44 / weak-only 13 / all 57。
- 実ロード: 次の blocker は `swprintf`。wide stdio実装後に実libc++ load + shared sonarを再実行し、未達の `SIGMA_LOCALE_VERIFY_OK` を確認する。
