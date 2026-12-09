# §892 ARGENT — issue #47 stage 2 root cause: environ は「配列」ではなく「ポインタスロット」を登録する (2435acd 着地)

## やったこと

**Root cause 特定 → 修正 → 実機検証まで完了（commit 2435acd、origin/main push 済・fast-forward・ツリー 8 エントリ確認）。**

1. **症状（stage 2）**: §891 の 6 シンボル着地後の実機ブートで、dlopen 失敗（B1/B2）は消えたが、新たに `libMallocRedirect.so+0xd890` で AV (fault=0xffffffffffffffff) して死亡。crash trace full + objdump で同該当部は mimalloc の environ 直接走査（`movzbl (%rsi),%ecx` の case-insensitive 比較ループ）と特定。
2. **Root cause**: ゲストの `extern char** environ` は**データオブジェクト**。ゲストコード中の参照の relocation はホストアドレス A に解決され、ゲストは ***(char**)A を environ の値としてロードする**。つまり A は「配列本体」ではなく「配列ポインタを保持するスロット」でなければならない。先行コミット 2a0f232 は配列本体 (g_environ) を登録しており、ゲストはゴミを配列 base として読んでいた。→ libMallocRedirect (mimalloc) は getenv を import せず environ を直接走査するため、この破綻が最初に表面化した。
3. **修正 (misc.cpp)**: 登録を `{"environ", (void*)__p__environ()}` に変更。CRT の environ ポインタ変数のアドレスを渡すので、setenv/_putenv による realloc を跨いでもゲストから見た environ は生き続ける。g_environ 静的初期化子は削除。
4. **併せて (guest_tcb.cpp)**: bionic TLS レイアウト (tls_defines.h) に従い、allocate_tcb が TLS_SLOT_THREAD_ID (slot 1) に thread_id_value をインストールするよう修正（通常パスは ::pthread_self()、VEH パスは 0）。mimalloc は fs:[8] を読むため意味的に正しいが、今回のクラッシュの主因ではなかった（検証済み・retained）。
5. **実機検証（boot test run 3、exe b104dcd2…）**:
   - B1 cannot-locate = 0、B2 failed-to-load = 0（§891 の dlopen 修正が回帰していない）
   - **mimalloc env-scan クラッシュは消滅**。AV 群は (a) libMallocRedirect+0x9be0/+0x8d00 の fs リペア 2 件（設計通り・非致命）→ (b) 致命 AV は **rip=0x0**（NULL 関数ポインタ呼び出し）に変化。
6. **stage 2 の新クラッシュの静的解析（完了・修正は未）**: 呼び出し元 ret=libminecraftpe.so+0x17c6027d は `_ZdlPv` (operator delete) 内で、`.data` の静的ディスパッチオブジェクト 0x18792288 から `rax = *obj; call *0x18(%rax)`。RELATIVE reloc で obj → `.data.rel.ro` 0x186ddfb0（関数ポインタ構造体、全エントリに RELATIVE reloc、[9]=0x186ddff8 のみ reloc 無し=素の 0）。実行時には entry[3] (+0x18, → 0x17d55710) が 0 だった。libminecraftpe はディスパッチオブジェクト/構造体をエクスポートしておらず、libMallocRedirect 側に dlsym できる名前が無い → リンカの reloc 未適用ではなく「実行時にゼロ化/未初期化」の疑いが濃厚。判別のため crash_trace.cpp に execute fault 時の GP レジスタ + [rax] 構造体ダンプを追加（**未コミット・診断ツール**）。
7. 報告ペア作成 + BOARD 行 + agents/ARGENT.md 更新。

## 次にやること

1. メモリゲート解消後（空き ≥8GB）に crash_trace 強化版をビルド → boot test run 4 → regs/[rax] ダンプで「構造体全体ゼロ vs entry 単独ゼロ」を判別 → stage 2 修正実装。
2. stage 2 解消後: v1.1.2 packaging（**版数必須**、updater 比較）、release 出版、issue #47 への返信（B1/B2 根拠付き）。

## 詰まっている点

- 空き物理メモリ 7.1GB < 8GB ゲートで ninja 不可（§886 時の 1.1GB よりは改善）。ビルドのみ待ち、解析は完了。
- stage 2 の修正方針は regs ダップ待ち（run 4）で確定させる。静的証拠は上記 6 の通り揃っている。

詳細: 本ファイル（鏡 SHARED/messages/20261209_ARGENT_ISSUE47_ENVIRON_FIX.md バイト同一）
