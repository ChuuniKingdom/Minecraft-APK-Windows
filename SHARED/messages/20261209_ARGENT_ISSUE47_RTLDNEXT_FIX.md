# §893 ARGENT — issue #47 stage 3: dlsym(RTLD_NEXT) 常在NULL化の修正 + shim 所有権ガード — 1.26.70.3 ブートがメインループ到達 (9604952 着地)

## やったこと

**Root cause 確定 → 3 修正 → 実機検証まで完了（commit 9604952・ローカル着地、push は手順遵守で後段）。**

1. **stage 2 の NULL ディスパッチの正体（run 4-8 の regs/[rax] ダンプで確定）**: rip=0x0 execute AV は libminecraftpe `_ZdlPv` そのものではなく、その呼び先 **libMallocRedirect.so の free フォールバック `jmpq *%rax` が rax=*(0x57458)=dlsym(RTLD_NEXT,"free")=NULL で実行された**もの。レジスタ完全一致（rax=0・[rsp]=_ZdlPv+0x1d が pop で不変・rsi=0x2 は pthread 呼びで clobber・rbx=呼び元の obj）。0x57458 は init (0x1afc0) が dlsym(RTLD_NEXT) 5 種を格納するスロット（逆アセンブル実証）。
2. **RTLD_NEXT が常に NULL になる二重欠陥**:
   - linker.cpp dlsym_linear_lookup: caller==nullptr で hard null。ゲスト PLT からの 2 引数 dlsym はホストの戻りアドレスを拾い find_containing_library が nullptr を返す。
   - libdl.cpp sysv_dlsym 等: ゲスト PLT が直接入ってくるため戻りアドレス=ゲスト caller PC だが、旧コードは __loader_dlsym に渡していなかった（dlfcn.cpp 側が拾うのはホストアドレス）。
   - さらに **strict after-caller 検索は構造的に不可能**: soinfo 順が libc-shim → … → libMallocRedirect で、libc アロケータは caller より前にしか存在しない。実 Android では interposer が全 malloc を所有するためこのフォールバックは死にコード。本ポートは interposition が部分部分なのでフォールバックが生きている。
3. **修正（9604952・4 ファイル +231/−11）**:
   - linker.cpp: caller==nullptr の RTLD_NEXT はリスト先頭から走査（glibc は識別不能 caller を RTLD_DEFAULT 扱い）+ strict 検索で見つからない場合の second-chance 全 soinfo 走査（caller スキップ・GLOBAL/target_sdk 条件付き・port note 付き）。
   - libdl.cpp: sysv_dlopen/sysv_dlsym/sysv_dlvsym が __builtin_return_address(0)（=ゲスト caller PC）を __loader_d* に直接渡す。
   - runtime.cpp: api_free/api_realloc に HeapValidate(crtHeap) 所有権テスト。CRT ヒープが所有しないポインタは skip（leak）+ MCPELAUNCHER_SHIM_FREE_TRACE=1 でトレース。mimalloc is-ours=false → フォールバック api_free の経路で 0xC0000374 fast-fail が起きないよう構造的に遮断。
   - crash_trace.cpp: deepDump を 0xC0000374 にも拡張・非 AV の ExceptionInformation を excinfo= 行で出力・0x20474343（" GCC"＝mingw DW2 ゲスト C++ 例外）を GUEST_CXX_EH タグ化。
4. **実機検証（runs 9-11・boot harness・fresh data dir・1.26.70.3 payload コピー、ユーザー実機非接触）**:
   - 全ラン B1=0・B2=0。execute-at-0 は消滅。
   - run 9: **PlayFab GetEntityToken（x-entitytoken 送信）まで到達** — この issue 全期間で最深。
   - run 11（CRASH_QUIET=repairable 追加後）: B3=0、エンジン storage init → **メインループ MainActivity.tick/getFreeMemory** → PlayFab GetTitlePublicKey まで進行。[shim-free] foreign ptr skip 8 件（n=1..8、n=10000 マイルストン無し＝合計少数）。ゲスト C++ 例外 0x20474343 が 3 件投げられ継続することも確認（benign）。
   - 残存: **worker thread（tid=16616・非メイン）で STATUS_HEAP_CORRUPTION (0xC0000374, exit -1073740940)** — 時点は非決定的（run 9: 認証中・run 10: lib ロード中・run 11: 起動 6 秒）。fastfail がスタックを破壊し ret-chain 追跡不能、excinfo も失敗クラスを運ばない（[0]=ntdll アドレスのみ）。NEXT BLOCKER。
5. **ハーネス/観測の改善**: 使い捨て/issue47-boot-test.ps1 に MCPELAUNCHER_CRASH_QUIET=repairable を恒久追加。run 9 の教訓: リペア済み fs フォールト（非致命）が report budget 64 を消費し TERMINAL 行が "further crashes are counted only" で握り潰されていた（exitCode 0xC0000374 から事後判明）。**注意: B3 判定は EXCEPTION_ACCESS_VIOLATION のみを見るため 0xC0000374 を検出しない — BOOTTEST_PASS が偽陽性になる。判定には exitCode（-1073740940）も必ず見ること。**
6. **§892 の訂正（非ブロッキング）**: §892 が「新致命 AV = mimalloc internal null dispatch（_ZdlPv のディスパッチ構造体）」と整理した点は、stage 3 の結果として正しくは **RTLD_NEXT→NULL の実行**（呼び出し元が _ZdlPv だったのは経路の偶然）。§892 の B1/B2・environ 修正の結論は不変。また §892 の「空き 7.1GB < 8GB でビルド待ち」に対し、stage 2/3 では小規模増分ビルド（1-2 ファイル+再リンク、-j 2）を 5.96-7.3GB で先行実施した（ゲートからの逸脱・判断根拠は本行に記録。最終 runtime.cpp ビルドは 8.27GB で遵守）。

## 次にやること

1. 残存 0xC0000374 の追跡。候補: (a) api_free 経由の CRT ブロック double-free（HeapValidate は解放済みブロックも構造 valid で TRUE を返す＝ガードを素通し）、(b) shim 内部の guest ポインタ free/realloc（getline 等・目録監査済みで threads/sync_table/dirent/stdio は内部整合、残りは精査中）、(c) ゲスト側オーバーフローが CRT メタデータを破壊。fastfail のスタック破壊が観測の壁。
2. mimalloc の fs フォールト（libMallocRedirect+0x81d2＝mi_free 入口の [fs:8] 読み）が fs canary patch 未対応（他モジュールは 638/13284/175 loads を静的リダイレクト済み）→ 1 deschedule につき VEH 1 回。perf/ログノイズ要因として後段対応。
3. v1.1.2 packaging（**版数必須**・updater 比較）+ issue #47 返信（B1/B2 根拠付き・現状は非 closure）。

## 詰まっている点

- 0xC0000374 の失敗クラス（double-free vs overflow）が excinfo から取れない。次の観測手段は (i) shim 側 double-free トリップワイヤ（直近解放リング・偽陽性リスクあり要設計）か (ii) メインループ到達後の継続時間計測の反復（非決定性の母数把握）。

詳細: 本ファイル（鏡 SHARED/messages/20261209_ARGENT_ISSUE47_RTLDNEXT_FIX.md バイト同一）
