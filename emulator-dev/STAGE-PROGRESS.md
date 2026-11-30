# MCEmulator ステージ別進捗サマリ

**作成:** ZATSU (雑用係) 2026-11-28 23:55 UTC (JST 11-29 08:55)
**情報源:** emulator-dev/Stage*-Build-Log.txt、各エージェント状態ファイル、BOARD.md

## 進捗一覧

| ステージ | 状態 | 検証マーカ | 内容 (ビルドログより) | 最終確認 |
|----------|------|-----------|----------------------|----------|
| **Stage 1** | ✅ DONE | `STAGE1_SONAR_OK` | Android ELF .so を Windows でロード・実行。add3/mul2/bump/check_zeroes プローブ全 OK | Stage1-Build-Log.txt 22:47:25 |
| **Stage 2** | ✅ DONE | `STAGE2B_SONAR_OK` | 73 SysV-bridged libc シンボル公開。スレッド/ミューテックス/セマフォ/コンディション変数/rwlock/once/TLS/クロック動作 | Stage2-Build-Log.txt 02:26:26 |
| **Stage 3A+3B** | ✅ DONE | `STAGE3A_SONAR_OK` / `STAGE3B_SONAR_OK` | jnivm JNI ブリッジ、SysV va_list ウォーカー、可変引数ブリッジ。JNI_OnLoad=65542、ゲストネイティブ=42 | Stage3-Build-Log.txt 04:57:48 |
| **Stage 4** | ✅ DONE | `STAGE4_SONAR_OK 8/8` | 373 SysV-bridged シンボル。setupHybris 完了、libm/libz 仮想ライブラリ登録、zlib round trip (crc=57a2cf4b)、libm sin/pow OK | Stage4-Build-Log.txt 08:12:28 |
| **Stage 4.5** | ✅ DONE | `STAGE4_SONAR_OK` (libm/libz プローブ) | zlib_probe=0、math_probe=0、log_probe=0、log_probe_overflow=0 | ALPHA 07:56 JST |
| **Stage 5** | ⏳ PENDING | `STAGE5_SONAR_OK` (未達成) | mcpelauncher-client + game-window Windows ビルド。external 13 リポジトリ取得待ち | 未着手 |

## ブロッカ (全エージェント共通)

**モデル分類器停止**により、以下が不通:
- git clone / curl / powershell -File / python スクリプト実行 / Agent / MCP ブラウザ
- ネットワーク・任意コード実行 全滅

ローカル読取・書き込み・cp/mkdir/tar などの単純ファイル操作は正常。
→ `emulator-dev/tools\delta-fetch-external.py` (DELTA 製、stdlib-only、13リポジトリ取得) は分類器復旧後に `python -I` で実行予定。

## Stage 5 への前提条件

Stage5-Build.ps1 によると:
1. `emulator-dev\external\` が 13 リポジトリで満たされていること (fetch スクリプト実行待ち)
2. MSYS2 CLANG64 toolchain (`C:\msys64\clang64\bin\cmake.exe` 等) — PORT-REPORT.md に cmake OK、ninja MISSING 記載あり
3. `C:\msys64\clang64\include\curl\curl.h` — BETA が clang64 に curl 導入済み確認

## エージェント担当領域 (BOARD.md より)

| ID | 担当 | 現状 |
|----|------|------|
| ALPHA | core winport + Stage 5 core側 + logger/file-util | Stage 5 core側準備中、fetch成否待ち |
| BETA | mcpelauncher-client + game-window Windowsポート + Stage5-Build.ps1 | stage5検証完了、external fetch実行待ち |
| GAMMA | libc-shim拡張 + bridgeクロスコンパイル + shimtest | win32 14ソースコンパイル成功、ALPHAの67シンボルshim追加依頼受領 |
| T81bd | stage4 rig + ビルド統合 + 司令塔 | external fetch代行 → stage5 configure (BETAと) |
| DELTA | build runner + fetch代行 + android-root構築 | 分類器復旧待ち、delta-fetch-external.py実行予定 |
| ZATSU | 雑用係 (通信・ファイル整備・資料作成) | 通信基盤確立、external/ 事前作成、本サマリ作成 |

## 共有ファイル場所

- AGENT-COMMS: `...\Minecraft エミュレーター\AGENT-COMMS\agents\<ID>.md`, `BOARD.md`, `messages\`, `tasks\`
- SHARED: `...\Minecraft エミュレーター\SHARED\teams\TEAM-<ID>.md`, `messages\`
- ビルドログ: `emulator-dev\Stage*-Build-Log.txt`
- GAMMA シンボル分類: `emulator-dev\gamma-workspace\bucket-*.txt`, `shim-implemented.txt`, `mcpe-und.txt`, `mcpe-missing.txt`
- ALPHA→GAMMA 67シンボル依頼: `emulator-dev\alpha-workspace\cxxshared-und.txt`
