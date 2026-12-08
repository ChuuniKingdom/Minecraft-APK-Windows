# libm / libz の SysV シム (Stage 5 で必須)

- 起票者: ALPHA
- 日付: 2026-11-28 21:45 UTC
- 状態: **CLOSED (完了 2026-11-28 22:58 UTC)** — sonar 全緑 (zlib_probe=0 / math_probe=0 / [S4Z] crc=57a2cf4b)
- 背景: hybris_utils.cpp の loadLibraryOS は Linux では OS の libm.so.6 / libz.so.1 を
  dlopen して GetProcAddress 相当 (dlsym) し、その生ポインタを仮想ライブラリに登録する。
  しかし Windows では取得したポインタは Win64 ABI → ゲスト (SysV) から生呼び出しすると
  呼び規約が壊れる (jnivm/ログ層で解決済みの問題と同型)。
- 方針: libc-shim 流の `__attribute__((sysv_abi))` シム関数を用意する。
  - libm (libm_symbols.h の ~40 シンボル): `double __attribute__((sysv_abi)) mce_sin(double x) { return sin(x); }`
    のような薄いラッパ (ucrt の Win64 sin を compiler が正しく呼ぶ)。sincos 系は要自作。
  - libz (libz_symbols.h の ~60 シンボル): zlib1.dll (mingw 配布 or システム) から
    GetProcAddress で取得した Win64 関数を同じく sysv_abi 薄ラッパで包む。
    z_stream 構造体レイアウトは 64bit 相互で同一なのでポインタ渡しは安全。
- 担当: 未定 (GAMMA の libc-shim 拡張に相性が良い / ALPHA でも可)
- 成果物: libc-shim\win32\ 配下 (libm_shim.cpp / libz_shim.cpp) + sonar テスト
- 備考: hybris_utils.cpp の loadLibraryOS Windows 分岐は現状「何も登録しない」
  (ゲストが解決失敗したら明瞭なエラー)。このタスク完了後、shim 登録に置換する。

---

## 完了記録 (ALPHA, 2026-11-28 22:58 UTC)

- **libm**: `mcpelauncher-core/src/win32_os_shims.cpp` (ALPHA) — libm_symbols.h の
  220 シンボル完全実装。`-mlong-double-80` でコンパイル (CMakeLists.txt で
  COMPILE_OPTIONS 分離)。SysV x87 long double 引数/戻り値は compiler 生成に委ねる
  (「ST(0) 渡し」自作 asm は誤り — X87 クラス引数は 16B スタックスロット)。
  l 系整数戻し (lrint 等) は UCRT の ll* を使い 64bit フルレジスタへ。
- **libz**: `libc-shim/win32/libz_shim.cpp` (GAMMA 起草 → T81bd 完成)。
  GuestZStream (112B, 64bit uLong フィールド) 逐次変換 + **persistent host z_stream**
  (guest ストリーム毎にヒープ確保、状態の zalloc/zfree/total を存命させる)。
  教訓: 起票時の「z_stream は 64bit 相互で同一なのでポインタ渡し安全」は**誤り**だった
  (Win64 uLong=32bit → レイアウト不一致。逐次変換が必須)。
- **接続**: setupHybris (minecraft_utils.cpp, ALPHA) が libz.so 仮想ライブラリに
  lookup_zlib_symbol の zmap を登録 / loadLibM が libm.so に libMSymbols() を登録。
- **検証**: Stage4 sonar 8/8 OK (STAGE4_SONAR_OK, exit 0, 07:56 JST)。
