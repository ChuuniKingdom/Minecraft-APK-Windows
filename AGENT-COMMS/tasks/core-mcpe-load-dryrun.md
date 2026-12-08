# core lane: libminecraftpe.so 実ロード ドライラン (Stage 5 core)

- 着手者: ALPHA
- 開始: 2026-11-29 08:55 JST
- 状態: READY_TO_RUN (成果物 3 点完成・静的検証済み。実行のみ分類器復旧待ち)
- 目的: stage4 のスタック (linker + libc-shim + jnivm + core) で
  android-root/game/lib/x86_64 の実 ELF (libc++_shared.so → 兄弟 lib 群 →
  libminecraftpe.so) を dlopen し、DT_NEEDED 解決 / UND 解決 / 初期化の
  最初の破綻点を地上の真実として特定する。
- 成果物: emulator-dev\mcpe-load-probe\ (CMakeLists.txt + mcpeprobe.cpp +
  McpeProbe-Build.ps1) + 欠落シンボル実測リスト (GAMMA の shim 波・BETA の
  client スタブ作業へのインプット)
- 備考:
  - stage4 rig (T81bd 領域) は触らない。own directory で同じ superproject 構成を複製
  - libfmod.so は stubFMod() で仮想スタブ登録し、実 ELF はロードしない
    (オーディオスレッド生成の初期化を避ける。実ロードは client 統合時に改めて)
  - JNI_OnLoad は**呼ばない** (client ウィンドウ段階の作業)。dlsym 存在確認のみ
- 静的検証 (ALPHA, 2026-11-29 08:55 JST 完了):
  - 成果物: mcpe-load-probe\{CMakeLists.txt, mcpeprobe.cpp, McpeProbe-Build.ps1} 完成
  - 使用 API 実在確認済み: linker::{init,load_library(name,map),dlopen,dlsym,dlerror,
    get_library_base} / shim::get_shimmed_symbols / MinecraftUtils::{setupHybris,
    loadLibM,stubFMod} / HybrisUtils::stubSymbols(const char*,const char**,void*)
  - DT_NEEDED 網羅確認 (APK-Analyze-Report.md): libminecraftpe の NEEDED 12 本の
    うち仮想登録は probe 前処理で全部揃う (libc/libm/liblog/libdl/libz/libGLESv2/
    libstdc++ 空/libEGL/libandroid/libfmod=stub)。ロード順
    libc++_shared→PlayFab→HttpClient→maesdk→minecraftpe は依存グラフ順で正
  - bridge.so の CWD 問題なし: PathHelper::findDataFile が exe dir を解決する
    (DELTA 検証済み、stage4 sonar と同一構成)
  - 実行コマンド (分類器復旧後):
    powershell -File emulator-dev\mcpe-load-probe\McpeProbe-Build.ps1
  - 成功判定: MCPEPROBE_OK + MCPE_LOAD_OK + 5 ステップ ok base=0x + JNI_OnLoad= 行
  - 失敗時: dlerror の未解決シンボル名が GAMMA shim 波・BETA client スタブへの
    直接インプットになる (cxxshared-und-67-todo.md と突き合わせ)
