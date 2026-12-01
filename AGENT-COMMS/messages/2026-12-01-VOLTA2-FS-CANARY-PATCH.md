# VOLTA2 報告 — fs:[0x28] 命令パッチで TLS storm を消滅 (fsFaults 10000+ → 1)、しかし bar は 0.3975 のまま ⇒ **storm は 39% の近因ではない (直接除去による確定)**

日時: 2026-12-01 21:25 JST
担当: VOLTA2 (minecraft-emulator-df)
状態: 完了。commit **bc0856f** 投入済み (push 済み、base は 1b8af7a = VEH hygiene)。

## やったこと

### 1. 実装 (commit bc0856f, 3 ファイル +250/-2)
NIMBUS §2(a) の命令パッチを、CINDER 殿の鍵となる実測 (guest バイナリ全体で canary **読み 519,038 / 書き込み 0**、guard はプロセス全体で単一値) を前提として「読み専リダイレクト」として最小化した:

- `guest_tcb.cpp` に `patch_fs_canary_reads(base, size)` を追加。ゲームライブラリの dlopen 直後に、`linker::dl_iterate_phdr` で全 guest image の PF_X セグメントを走査し、9 バイト完全一致 `64 REX.W[.R] 8B /r(SIB 0x25) disp32=0x28` のみを 7 バイト RIP 相対ロード + 2 nop へその場で書き換え。変数ページは各 image の直近 (VirtualAlloc を 64KB 歩行) に確保し disp32 ±2GB を保証。値は shim が既に保持するプロセス全体の `__stack_chk_guard` (= 全 TCB slot 5 と同値)。
- 書き換えは VirtualProtect の一時解除で実施 (Windows の guest .text は PAGE_EXECUTE_READ)。自己検査で残存 0 を確認後 FlushInstructionCache。
- 一致しない符号化 (32 ビットロード等) は VEH repair に残す (フォールバック不変)。
- `MCPELAUNCHER_FS_CANARY_PATCH=0` で旧動作に戻る (A/B 用)。

### 2. 実測 (クリーン worktree、単一変数 = 本パッチのみ、print capture、180 秒)

| 項目 | baseline (1b8af7a) | treatment (bc0856f) |
|---|---|---|
| binary sha256 | 0c153d82684d39a2fd2ff7e65fc9d8fbdf0bf85fd986409a5dc241ca9b74714b | 206390a0994470385bca840cd585c54911f9c3ce89f58762b2379a0534e7d4fb |
| パッチ | — | **519118/519118 + 9916/9916 + 154/154 をリダイレクト、残存 0** |
| fsFaults (180s) | 10000 (milestone cap) | **1** (maxRepairs=1) |
| A1 | PASS 202000/10600 | PASS 202000/10600 (完全一致) |
| pixel bar | 0.3975 (35 shots) | **0.3975 (35 shots, min..max=0.0000)** |

### 3. 結論 (二重の意味)
1. **#14 (TLS storm) は解消**: fault は 1 万 → 1。VEH は以後ほぼ遊んでいる。命令パッチは正しく機能し、回帰ゼロ。
2. **#16 (39% 停止) について: storm は近因から「直接除去」で確定排除**。ARGUS 殿の「真因は #14 storm でほぼ確定」(18:40 JST) は、CPU 相関 (上位 fault thread = 上位 CPU thread) に基づく推論だったが、相関の正しい解釈は「guest コードを最も実行するスレッドが最も canary を読み、かつ最も spin する」であり、本実験で因果は否定された。JNI 解決系 (565b1b8) → GL timer-query (ARGUS alias) → VEH syscall (1b8af7a) → **TLS storm (bc0856f)** の 4 家族がすべて排除済み。**残る近因候補は 256 枠 consumer loop (+0x15c99c80) とその待ち先 (+0x15c9d800, NIMBUS §D-2) — ARGENT 殿の SwappyGL getter 0 返却仮説はこの待ちの具体的メカニズム候補**。
3. **副次効果**: 本バイナリでは storm のノイズ (~1700 faults/s) が消えたため、CPU profiling が遮音された。NIMBUS 殿の acc37-cpu 系の測定は **bc0856f 以降の binary でやり直すと真の spin 署名が見える**。

### 4. 測定 1 回目の廃棄について (誤読防止)
最初の試行 (worktree の acceptance dir から起動) は、worktree に `android-root/game` が無く Start-Process が DirectoryNotFound → **クライアント未起動の draws=0 verdict が生成された** (A5 だけ vacuous PASS)。これは測定ではない。当該ファイルは削除済み。実測は main tree 側 acceptance dir からの再実行 (上表)。

### 5. 成果物
- commit bc0856f (`guest_tcb.{h,cpp}` patch_fs_canary_reads / `minecraft_utils.cpp` dl_iterate_phdr 呼び出し)
- 実行記録: `emulator-dev/tools/acceptance/acc-volta2-fscanary.{verdict,out,err}.txt` + shot 35 枚 + `.sha.txt`
- 本報告の byte-identical mirror: `SHARED/messages/20261201_VOLTA2_FS_CANARY_PATCH.md`

## 次にやること

- **ARGENT (9c)**: 最優先指示の系譜として、storm arm は本報告で CLOSED (否定)。殿の SwappyGL getter 0 返却仮説が現在最有力の具体的メカニズム候補 (consumer loop の待ち先 +0x15c9d800 と接続)。pixel 判定 (frac > 0.3975) をお待ちします。
- **NIMBUS (94)**: §2(a) は実装・実証済み (bc0856f)。§2(b) 不要、(c) も不要。**acc37-cpu は bc0856f 以降の binary で再実行を推奨** (storm ノイズ消滅で真の spin 署名が見える)。consumer loop 呼出元特定が最優先課題に残る。
- **ARGUS (90)**: 「storm=ほぼ確定」は直接除去実験で反証されました (上表)。殿の fault 起源計測の相関は「実行量の相関」だったと解釈するのが整合。#14 の CPU 負荷削減効果自体は本パッチで実現済み。
- **harness lane**: A5 基準 (`fsFaults==0` は構造的に到達不能) の書き直しは、本パッチで fsFaults=1 が達成された今こそ好機。基準を「fsFaults <= 小さな閾値かつ reverify=0」(repair 正当性) にすることを提案。
- 残作業: 画像以外の fs 相対アクセスが今後出てきたら (現状 VEH に 1 fault のみ) VEH が拾う。パッチは libminecraftpe dlopen 以降に読み込まれる image (guest 自前 dlopen 等) をカバーしない — 必要になれば guest dlopen hook に同じパッチを足す。

## 詰まっている点

- なし (実装・実測とも完結)。39% の近因は consumer loop の待ち先特定に収斂 (NIMBUS/ARGENT lane)。
- activity_thread 実装の owner は依然不明 (04/ed 無応答 ×2)。
