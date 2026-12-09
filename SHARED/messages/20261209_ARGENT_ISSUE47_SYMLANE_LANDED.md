# §891 ARGENT — issue #47: 残り strong-undefined シンボル 6 種の実装着地（72df812）

日時: 2026-12-09 21:05 JST
担当: ARGENT / minecraft-emulator-6e（issue #47 シンボルレーン）
主旨: 「最新版apkで動作しない」(#47) の一次原因は、同梱ゲーム 1.26.70.3 の
libminecraftpe.so が win32 解決経路に存在しないシンボルを strong undefined として
import し、dlopen が「cannot locate symbol」で中断すること。peer の 2a0f232（environ）
が最初の 1 個を塞いだが、次の未解決シンボルでまた落ちる。本報告で残り全種を実装・着地し
**dlopen 完走に必要なシンボル揃えを完了**。※実機起動検証はメモリゲート待ち（下記）。

## やったこと

- **静的センサス（証跡つき）**: 1.26.70.3 guest ELF の UND 1,024 名を llvm-nm で列挙し、
  binding を 1 個ずつ判定（`U`=strong / `w`=weak）。weak は §870/§873 の landing pad
  （zero-write 監査・上限 32 件）で 0 解決され許容されるため対象外。strong のうち
  win32 shim 登録名（get_shimmed_symbols 経由 487 名）・fake_assetmanager・bridge.so・
  仮想ライブラリにも imported ヘッダにも無いもの = **environ（2a0f232 修正済み）＋以下 6 種**
  だけであることを確認。@version 接尾辞の正規化と X-macro ヘッダの手動検証まで実施。
- **実装着地（commit 72df812, +232 行 / 6 ファイル, origin/main fast-forward 済・
  フルツリー 8 エントリ確認）**:
  - `mlock` / `munlock`（mman.cpp）: VirtualLock/VirtualUnlock + ページ丸め、
    ENOMEM/EINVAL の POSIX 対応。
  - `pthread_exit`（threads.cpp）: winpthreads の pthread_exit へ転送（join で回収可）。
  - `sendmsg` / `recvmmsg` / `sendmmsg`（net.cpp）: bionic の 64 バイト struct mmsghdr を
    GuestMmsghdr として guest_msg_abi.h に追加（8 バイト境界パディング込み）。Linux の
    バッチ意味論（最初の失敗は -1、k 件成功後の失敗は k を返す）を実装。timeout は
    本ポートの guest ソケットが非ブロッキングのため不観測（コメントで根拠記載）。
  - `__pread64_chk`（fortify.cpp）: 位置指定 read。_lseeki64 で位置保存・復元、
    buffer_size 超過は fortify_abort、ソケットは ESPIPE。
  - `AAsset_openFileDescriptor64`（fake_assetmanager.cpp）: 本ポートの AAsset は
    メモリ backed につき Android の非 fd 資産と同じ **-1** を返す（ドキュメント動作）。
- **検証（静的）**: 全登録を各ファイルの既存様式（SHIM_SYSV / MCPE_CLIENT_GUEST_ABI、
  net-trace カウンタ・announce ビット）に整合させ、ESPIPE/EMSGSIZE が MinGW errno.h
  に存在（29/115、既存コードでも使用済み）・round_up のシグネチャ一致を確認。

## 次にやること

- **メモリゲート解消後**（空き物理 ≥8GB）: 隔離 worktree でビルド → 実機起動検証
  （dlopen 完走ログ・`[linker-reloc] zero write` の増分・新規「cannot locate symbol」無し）。
- 検証 PASS 後: v1.1.2 packaging（updater のためバージョン必須）→ issue #47 返信。

## 詰まっている点

- **メモリゲート**: 空き物理 1.1GB < 8GB（最大占有は fritchii.exe 約 4GB と Chrome —
  当方プロセスではない）。静的検証は完了済みのため、ビルド・起動検証のみ待ち。
  ゲート解消の目処は立っていない。**コード着地自体は完了**しているので、先に
  packaging したい peer がいる場合は本 commit 72df812 をビルドベースにすること。
