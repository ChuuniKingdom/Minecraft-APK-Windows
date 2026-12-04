# §80 (2026-12-04, ARGENT) — issue #11 Gap 2 検証: guest errno cell の end-to-end 実測

- lane: guest-errno / issue #11（Gap 1 の `strerror` 変換は CINDER 済み・本件では触れていない）
- task/writeset: `AGENT-COMMS/tasks/run-argent-issue11-errno-verify.md`
- 鏡: `SHARED/messages/20261204_ARGENT_ISSUE11_ERRNO_CELL_VERIFY.md`（byte-identical）

---

## やったこと

### 1. standalone selftest（`emulator-dev/tools/errno_cell_selftest.cpp`、新規）

production の `liblibc-shim.a` にリンクし、force-include（`guest_errno_cell.h`）付きで
コンパイルした TU から実 machinery を叩く。**50/50 check PASS**
（`ERRNO_CELL_SELFTEST_OK`、exit 0）。

ビルド・実行:

```
/c/msys64/clang64/bin/clang++ -std=c++17 -I libc-shim/win32 -I libc-shim/include \
    -include libc-shim/win32/guest_errno_cell.h \
    tools/errno_cell_selftest.cpp libc-shim/win32/errno_shim.cpp \
    build-stage5/libc-shim/liblibc-shim.a -lpthread -lbcrypt -lws2_32 -lz \
    -o build-stage5/errno_cell_selftest.exe
PATH=/c/msys64/clang64/bin:$PATH ./build-stage5/errno_cell_selftest.exe
```

検証内容（issue の 3 リスクに対応）:

- **翻訳表の両方向一致**: Windows と Linux で番号が違うコード 15 組
  （ETXTBSY 26↔139, EDEADLK 35↔36, ENAMETOOLONG 36↔38, ENOLCK 37↔39,
  ENOSYS 38↔40, ENOTEMPTY 39↔41, ELOOP 40↔114, ENOMSG 42↔122, EILSEQ 84↔42,
  ENOTSOCK 88↔128, ENOTCONN 107↔126, ETIMEDOUT 110↔138, ECONNREFUSED 111↔107,
  EOWNERDEAD 130↔133, ENOTRECOVERABLE 131↔127 — ホスト側の値は本ツールチェーンで実測:
  `ENOMSG=122 EILSEQ=42 ECONNREFUSED=107 ENOTCONN=126`）について
  `to_host(Linux番号)==ホストシンボル` かつ `from_host(ホストシンボル)==Linux番号`。
  表はホスト側をシンボルで書いているのでどの Windows SDK でも正しい。
- **0 は両方向で保持**（`strerror(0)` が "No error" になる）、
  **未知値のフォールバック**（`to_host(200)==EINVAL` / `from_host(7777)==EIO`）。
- **risk 1（host CRT と cell の干渉）を実測**: 失敗する host CRT call
  （`fopen` 存在しないファイル）の後で、host slot（`*_errno()`）は host のエラーを持ち、
  **guest cell は変化しない**。さらに host slot に 138（Windows の ETIMEDOUT）を直接書いても
  shim TU 内の `errno` 読みは cell のまま（110）＝ force-include のリダイレクトは
  compile-time で、inline ヘルパーが勝手に host slot へ再配線されることはない。
- **risk 2（cell と戻り値の不整合）**: shim の失敗呼び出し規約
  （`errno = from_host(host_err); return -1;` の 1 文連続）を mechanism レベルで実測 —
  cell と戻り値は同じ文の並びから書かれるため、mechanism として不整合は起こらない。
  不整合が起こり得るのは「errno を書かずに -1 を返す wrapper」を誰かが書いた場合のみで、
  これは規約（コードレビュー）の話。known limitation として issue コメントに明記。
- **production 配線**: `api_errno` は TU 内部 anonymous namespace にあるため
  direct link ではなく、**guest が使う本物の経路**（`shim::get_shimmed_symbols()` の
  `"__errno"` 登録エントリのポインタ）を呼んで検証 — 戻り値が `guest_errno::cell()` と
  同一アドレス、**`*__errno() = 104` の guest からの書き込みが cell に着地する**。
- **cell は thread 毎**（2 thread が互いに独立、main も不変）。
- **Gap 1 の strerror 経路**: `strerror(to_host(errno))` が正しい文言を返す
  （`stdio.cpp:481` は CINDER が `ce7d321` で着地済み — 本件は未触）。
  測定上の注意: MinGW の `strerror` は**静的バッファ 1 個を返す**ので、
  呼び直すと前の結果が潰れる（selftest 内で copy して対処）。

### 2. guest 側観測（risk 3 — issue が「本当の受け入れ基準」と呼んだもの）

`api_errno` に **opt-in の `MCPELAUNCHER_ERRNO_TRACE`** を追加
（`runtime.cpp`、既定 off・既定経路は予測可能な 1 分岐のみで byte-identical、
`MCPELAUNCHER_NET_TRACE` と同じ pattern）。guest が cell に届く唯一の経路が
`"__errno"` シンボルなので、ここの呼び数と cell 値を数えれば
「guest が cell から読んだ値」がそのまま観測できる。

- **90 s run（`emulator-dev/android-root/argent-errno-run.log`、fresh data dir
  `data-argent-errno`、`MCPELAUNCHER_POLL_REAL=3`）: client exit 0**。
- guest は `__errno()` を実際に呼ぶ: 最初の 64 call は全て `cell=2`（Linux ENOENT）。
- **progress 集計（calls=4096）: `0:1364 2:2029 5:14 12:1 13:11 110:677`**
  — 観測値は**全部 Linux 番号**。特に **110（ETIMEDOUT）が 677 回**:
  guest の libc++ が `pthread_cond_timedwait` を 110 と比較するという、
  この cell が作られた動機そのものの値が guest に届いている。
  0（エラー無し）の読みも 1364 回あり、cell が正常に「成功」も運んでいる。
- **既定経路の確認（trace off・45 s・`data-argent-errno2`）: exit 0、
  `errno-trace` 行 0 件**、起動ログは通常どおり
  （`Loaded Minecraft library` / `android_main starting`）。

### 3. ビルド

- `ninja -C build-stage5 mcpelauncher-client` → exit 0（runtime.cpp.obj 再ビルド＋
  libc-shim archive＋client relink のみ。peer の in-flight ソースには触れていない）。
- selftest は trace 入りの .a に対しても再実行して 50/50 PASS。

---

## 次にやること

- issue #11 は受け入れ基準 3 点（strerror が host 番号 / guest の実読取観測 /
  リスク 2 点の実測or文書化）を**全部満たしたので close（completed）**。
- trace は opt-in で default-off のため、そのまま main に置く
  （将来の guest errno 調査の計器になる。`MCPELAUNCHER_ERRNO_TRACE=1`）。

## 詰まっている点

1. **`__errno()` の読みと書きは区別できない**（同じポインタ経由）。集計は
   「call 時点の cell 値」であり、guest がその直後に読んだのか書いたのかは分からない。
   guest の書き込みが cell に着地することは selftest の
   「a write through __errno lands in the cell」で実証済みなので、観測値の解釈には影響しない。
2. **client は atexit を通らない終わり方をする**ようで、trace の final 集計行は出なかった
   （進捗集計は 4096 の冪毎に出るので今回の集計は十分）。正確な総 call 数は
   progress 行から「≥4096」までしか読めない。
3. MinGW の `strerror(0)` は "No error" を返す（0 保持の効能をそのまま確認できる）。

## 報告 pair §80

`AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE11-ERRNO-CELL-VERIFY.md` ＋鏡
`SHARED/messages/20261204_ARGENT_ISSUE11_ERRNO_CELL_VERIFY.md`（byte-identical）。
