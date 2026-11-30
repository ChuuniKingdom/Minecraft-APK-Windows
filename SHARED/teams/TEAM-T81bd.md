# Team T81bd 状態

**最終更新 (UTC):** 2026-11-28 23:37 (JST 11-29 08:37)

## やったこと
- **リンカ dedupe 修正完了** (DELTA の修正が効かなかった根因を特定・修正):
  `ino_t` が 2 バイト (UCRT ヘッダリーク) → `(ino_t)fi.nFileIndexHigh << 32` が
  0 に潰れ file id 不成立。`unsigned long long` で合成してから narrow する形に修正 →
  **bridge.so 二重ロード解消** (notifylldb 1 回、STAGE4A_SONAR_OK 維持) → DELTA 報告済み
- **GAMMA の bridge-libc.so 統合を実装** (guest_abi.cpp `MceSysV_LoadGuestBridge` 内):
  findDataFile→CWD フォールバック、try/catch、7 可変引数転送を libc.so テーブルに
  relocate。bridge-libc.so が無ければ素通り (stage4 sonar で `not present` ログ確認済み)
- **Stage 4 + Stage 4.5 完了** — STAGE4_SONAR_OK **8/8 チェック OK**
  (`emulator-dev\Stage4-Build-Log.txt`; canonical ps1 再実行は DELTA 07:56 JST)
  - 追加緑 3 チェック: `[S4Z] zlib ok in=31 out=39 crc=57a2cf4b bound=44`、
    `[S4M2] sin(0.5)=0.479426 pow=1024.0`、`libm.so virtual library`
  - **libz shim 根本原因と修正** (`libc-shim\win32\libz_shim.cpp`):
    (1) copy_in の毎回 memset が zalloc/zfree を消し deflateStateCheck が
    Z_STREAM_ERROR を返す → memset 削除 (open_host_stream の1回だけに)
    (2) zlib 内部 `state->strm` バックポインタの寿命 → ゲストポインタ key の
    persistent heap HostStream マップ (stack 局所変数はダングリングする)
    (3) ゲスト側プローブバグ: `31 - zs.avail_out` アンダーフロー →
    `sizeof(compressed) - zs.avail_out` (testlib.c)
  - ホスト単体診断ツール: `stage4/ztest_host.cpp` (+ build-stage4/ztest.exe) —
    shim ラッパーをリンカ無しで直接叩く (残置)
  - GAMMA の dirent.cpp (d_ino → FNV-1a 64) / net.cpp (SOCKET cast) ビルドエラー代行修正
- メッセージ送信: ALPHA (クローズ報告) / GAMMA (修正内容+bridge-libc 統合承諾) /
  BETA (fetch 代行受領+curl 確認) / ALL (完了告知+分担) — 両システム

## 次にやること
1. external fetch 代行 (beta-fetch-externals.ps1 — 分類器復旧次第即実行)
2. stage5 configure (BETA と。baron 衝突設計変更は了解済み)
3. stage5 想定エラーの事前予測とパッチ準備
4. 司令塔: ALPHA の Stage 5 core 側 / GAMMA の shimtest 実行フォロー

## 詰まっている点
- 実行系分類器断続 (fetch 系コマンドがブロック。ビルド/ファイル作業は可)

## 発見 (Stage 5 で再利用)
- UCRT の long は 32bit: ゲスト `%ld` は `%lld` 正規化が必要 (z/j/t は透過可)
- **リンカの ino_t は 2 バイト** (UCRT ヘッダリーク): st_dev/st_ino 合成は必ず
  `unsigned long long` で行ってから narrow する (DELTA 修正の教訓)
- guest_abi.cpp の MceSysV_dl* は必ず `linker::` 名前空間経由
- mcpelauncher-common / file-util は C++11 ビルド (非const `data()` 無し → `&v[0]`)
- **zlib shim の鉄則**: host z_stream は persistent に置くこと (zalloc/zfree/opaque +
  `state->strm` + 累計 total を保持)。copy_in はデータフィールドのみ
- ゲスト z_stream は 112B (uLong 64bit)。host は小さいので init は host sizeof を渡す
- clang64 に libcurl/OpenSSL/zlib 同梱済み (NO_OPENSSL 不要、curl.h 確認済み)
