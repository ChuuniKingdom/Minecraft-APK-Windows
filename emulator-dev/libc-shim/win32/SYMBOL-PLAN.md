# libc-shim 拡張 記号計画 (GAMMA, 2026-11-28 21:50 UTC)

実測: `apks\minecraft-1.26.62.1-x86_64.apk` 内 `lib/x86_64/libminecraftpe.so` (413 MB, ELF64 x86-64)
- 未解決 (UND) ユニーク: **1030** / 既存 shim で解決: 65 / **不足: 965**

## 分類 (bucket-*.txt は gamma-workspace\ に保存済み)

| バケット | 数 | 供給元 | 担当 |
|---|---|---|---|
| C++ mangled (_Z) | 360 | APK の libc++_shared.so をリンカでロード | core (T81bd/ALPHA) |
| GLESv2 (gl*) | 82 | 仮想 libGLESv2 (GL翻訳層) | BETA 計画 |
| FMOD | 63 | APK の libfmod.so をロード | core |
| HC*/X*/PF* (PlayFab) | ~95 | APK の libHttpClient.Android.so + libPlayFabMultiplayer.so | core |
| **libc-shim で実装** | **~250** | win32 バックエンド | **GAMMA** |
| EGL | 16 | 仮想 libEGL | BETA 計画 |
| libandroid (AAsset等) | 29 | 仮想 libandroid | BETA 計画 |

## GAMMA 実装リスト (win32\ 追加)

**固定引数のみ (SHIM_SYSV 直実装)**
- libm ~55: acos/f…sincosf, cbrt, expm1, log1p, log2, nextafter, nan, hypot, round/lround/llround, trunc, ilogbf, fmaxf/fminf, frexp(f,l), ldexp(f,l), scalbn, modf(f) → CRT
- string 12: memchr, strcasecmp, strncasecmp, strcspn, strdup, strerror(_r), strlcpy, strncat, strnlen, strpbrk, strspn
- stdlib 26: abort→abort, exit/atexit, qsort, bsearch, atoi/atof/atol/atoll, ldiv/lldiv, malloc_usable_size(_msize), memalign/posix_memalign, rand/srand, setenv/unsetenv/getenv, strtod/f/l/ld/ll/ul/ull
- cstdio 34: FILE エンジン自作 (bionic FILE は非公開構造体 → fd ラップ自前実装)。fixed 引数分: fgets/fread/fwrite/fopen/fdopen/fclose/…/perror/rewind/setvbuf/remove/tmpfile/getcwd/fileno/feof/ferror/clearerr/ungetc/getc/fputc/fputs/puts/fflush/fseek(o)/ftell(o)
- time 10: clock, gmtime(_r), localtime(_r), mktime, strftime, strptime, tzset, usleep, difftime
- file-io 9: access, chdir, chmod, ftruncate, getpagesize, isatty, pipe, rename, rmdir
- dirent 3: opendir/closedir/readdir (FindFirstFile, bionic dirent d_ino/d_off/d_reclen/d_type/d_name)
- mman 5: mmap/munmap/mprotect/mremap/madvise → VirtualAlloc (リンカの wp_mmap と同一手法)
- sched 9: _exit, getrusage, prctl, sched_{get,set}affinity, sched_{get_priority_max,min}, sched_yield, setpriority
- signals 7: sigaction/sigemptyset/sigaddset/sigfillset/sigprocmask/signal/raise (記録+no-op)
- sysprop 1: __system_property_get (ro.build.version.sdk=30 等の固定値)
- libdl 5: dlopen/dlsym/dlclose/dlerror/dl_iterate_phdr → フックポインタ (core がリンカ実装へ差し替え)。既定 = LoadLibrary
- libc 雑多: arc4random_buf, getentropy, getauxval, gethostname, getrlimit, uname, utime, ioctl, syscall, pause, __assert2, __register_atfork, mallinfo, setlocale, getcwd, iswspace+wchar, _ctype_ (データ), stdout/stderr/stdin/__sF (データ), gai_strerror, __cmsg_nxthdr
- FORTIFY ~18: __memcpy_chk/__strcpy_chk/__read_chk/__vsnprintf_chk/__open_2/__FD_SET_chk…
- pthread 21: attr 群 (bionic attr レイアウト 40B), cond_timedwait, condattr, mutexattr, pthread_getattr_np/getschedparam/gettid_np/kill/setname_np/setschedparam/sigmask, sem_timedwait

**可変引数 → ゲストブリッジ ELF 必須 (clang は Windows 上 sysv_abi の va_start を拒否)**
- printf, fprintf, sprintf, snprintf, scanf/sscanf/fscanf, __android_log_print/vprint/assert
  → `bridge-libc.c` (Linux ターゲット cross) → shim の V 系 (fmt + SysVVaTag) を呼ぶ
- vfprintf/vprintf/vsnprintf は固定引数 (va_list=ポインタ) → SysVVaTag ウォーカ + printf エンジン直実装

## 検証
- `gamma-workspace\shimtest\` に stage3 超級の sonar ハーネス (ゲスト testlib.so + bridge)
- ゲストから新シンボル群を実呼び → 期待値照合 → SHIMSTAGE_SONAR_OK

## 補足
- versym 破損警告 (SHT_GNU_versym index missing) は llvm-readelf の表示上のもの。`@<corrupt>` 除去で実名取得済み
- DT_NEEDED は 12 本: libGLESv2/libPlayFabMultiplayer/libEGL/libfmod/liblog/libHttpClient.Android/libmaesdk/libdl/libandroid/libc++_shared/libm/libc
