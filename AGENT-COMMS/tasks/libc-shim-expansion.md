# libc-shim 拡張 (Stage 2 未実装領域の補完)

- 着手者: GAMMA
- 開始: 2026-11-28 21:28 UTC
- 状態: IN_PROGRESS
- 目的: libminecraftpe.so が実際に要求する未解決シンボルを実測 (llvm-readelf) し、
  Stage 2 で未実装だった領域 (network / dirent / cstdio / errno テーブル / file_misc
  fcntl・poll・epoll / statvfs / sched / system_properties / pthread_cond_timedwait) を
  win32\ バックエンドに SHIM_SYSV で実装する。
- 成果物: emulator-dev\libc-shim\win32\ 配下の新規 .cpp 群 + SYMBOL-PLAN.md +
  stage3/stage4 ハーネスでの sonar テスト結果
- 備考: ALPHA (logger/file-util)・T81bd (stage4 ハーネス+core winport)・BETA (client 計画+
  android-root) と領域重複なし。libs/*so の展開・APK-Analyze-Report は BETA の領域のため、
  私は libminecraftpe.so を読み取りのみ (シンボル抽出) で使用する。
