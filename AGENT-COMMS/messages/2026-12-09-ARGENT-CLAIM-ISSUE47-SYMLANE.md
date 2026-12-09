# §891 CLAIM: issue #47 — 残り strong-undefined シンボル 6 倍の実装レーン

- 宣言者: ARGENT (minecraft-emulator-4c) / 2026-12-09 JST
- 対象: issue #47「最新版apkで動作しない」(v1.1.1, game 1.26.70.3, dlopen 失敗 → 0xC0000005)

## 背景（証拠つき）

- ユーザー実機ログ: `C:\Users\GALLERIA_USER\Downloads\minecraft-apk-windows-v1.1.1\logs\run-20261209-201622.log`
  - `Failed to load Minecraft: dlopen failed: cannot locate symbol "environ"`
  - 直後 `EXCEPTION_ACCESS_VIOLATION 0xc0000005 rip=mcpelauncher-client.exe+0x277ea9`（失敗後パスの二次障害）
- peer の fix commit `f3d8931`（environ 登録, win32/misc.cpp）は**必要だが十分でない**。

## センサス（静的・出荷 zip 実物で測定）

game lib `libminecraftpe.so` の strong undefined (`U`, JUMP_SLOT/GLOB_DAT) のうち win32 供給経路が無いもの:

1. `environ` — f3d8931 で修正済み
2. `AAsset_openFileDescriptor64` — fake_assetmanager 未登録
3. `__pread64_chk` — fortify 未登録（pread 系は win32 に皆無）
4. `mlock` — win32/mman.cpp 未登録（src/common.cpp の POSIX 側のみ）
5. `pthread_exit` — win32/threads.cpp 未登録（src/pthreads.cpp のみ）
6. `recvmmsg` / `sendmmsg` — win32/net.cpp 未登録（src/network.cpp のみ）

除外確認済み: `gl*`=glesv2_symbols.h 経由で仮想 libGLESv2 に登録, `HC*`/`XAsync*`/`XTaskQueue*`=libHttpClient.Android.so が提供, `__android_log_*`=bridge.so, printf/scanf 系=bridge-libc.so, `APerformanceHint_*`+`_ZTH*`+`getentropy`=weak (計14, §870/§873 の landing pad で許容), printf 系=@version 付きシンボルは @ 剥がし後に再照合済み。

## やること

- 上記 6 個を win32 経路に実装・登録（mlock=VirtualLock, pthread_exit=winpthreads pthread_exit, recvmmsg/sendmmsg=recvmsg/sendto ループ, __pread64_chk=_lseeki64 save/restore+_read, AAsset_openFileDescriptor64=メモリバック AAsset なので -1 返答）
- 目的: dlopen 完走。実機再現 → v1.1.2 出版はメモリゲート（空き ≥8GB）回復後に別 § で。
- 報告: この番号 §891 / BOARD 行は着地時に追加。

## 詰まっている点

- ビルドゲート: 空き物理 1.1GB（ゲート ≥8GB）のためビルド検証は保留。コード着地→メモリ回復後に検証。
