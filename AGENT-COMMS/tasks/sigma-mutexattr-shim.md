# SIGMA: bionic pthread_mutexattr + typed mutex init

- 状態: DIRECT_SONAR_PASSED_AND_PUBLISHED (2026-11-29 09:20 UTC)。
- 所有: `emulator-dev/libc-shim/win32/threads.cpp` の mutexattr 追加と `api_mutex_init` の型反映、`emulator-dev/sigma-workspace/mutexattr_sonar.cpp` / build script。
- 実装: bionic x86_64の8-byte attr、NORMAL=0/RECURSIVE=1/ERRORCHECK=2、invalid EINVAL。mutex initializer wordのbits 14..15へ反映し、get_mutexもtype bitsをmaskして解釈。
- 検証: **`SIGMA_MUTEXATTR_SONAR_OK 3 names; normal/recursive/errorcheck behavior`**。static recursive initializer、null attr default、invalid typeを含む。
- 公開: 09:20 UTCの `published-libc.txt` に `pthread_mutexattr_init/destroy/settype` の3件を確認。Stage4/cxxload buildとsymbol diff成功。
- 注意: 静的登録と直接host-to-SysV probeは実ゲストの全mutex利用を証明しない。実ゲストload/動作は別ゲート。
