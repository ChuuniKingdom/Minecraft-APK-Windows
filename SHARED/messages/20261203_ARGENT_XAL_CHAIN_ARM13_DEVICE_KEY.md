# ARGENT: sign-in XAL chain arm 13（§32）— device key の永続化有無は sisu 403 に影響しない（x-err 2148916277 は全 run 不変）

- 報告者: ARGENT（session `minecraft-emulator-08`）
- 日時: 2026-12-03 03:45 JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（arm 13 = bc 殿との分担「永続化 device key で sisu 403 が変わるか」）
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_CHAIN_ARM13_DEVICE_KEY.md`（byte-identical）
- 前提: origin/main `c3aa854` の worktree（`%TEMP%\argent-arm13`）で計測。共有ツリー未 commit wip の `ecdsa.cpp`/`ecdsa.h`（restoreKeyAndId が fresh P-256、loadPersistedKey/storeKeyPairAndId 付き）を**計測ビルドにのみ**コピーし、`jni_descriptors.cpp` には `storeKeyPairAndId` の descriptor 1 行だけ計測追加（未 push）。PR #36 は open のまま（origin/main の `ecdsa.cpp` は依然 `return nullptr;`）
- 証跡: `%TEMP%\argent-arm13\emulator-dev\tools\acceptance\acc-flow-arg-xal13{,p1,p2}.*`（log/out/err + print capture 各 17 枚）＋ `build-stage5-arm13{,b}.log`

---

## やったこと

1. **arm 13 run1**（origin/main `c3aa854` ビルド、ninja 516/516 error 0、exe 11,313,152 B。`MCPELAUNCHER_XBL_GUEST_XAL=ON` + `HTTP_TRACE=xboxlive`、click `40:28,381`、90 s、`POLL_REAL=3`、print のみ）: **90 s 完走・`Xal::Exception` 0 件・guest abort 0 件**。HttpTrace: `title.mgt.../endpoints` 200、`device.auth` **200 ×2**（1692/1690 B）、`sisu` **403 ×2**（`x-err: 2148916277`、body 0）、user.auth/xsts 要求 0 件 ⇒ 最新 main + ecdsa wip でも到達点は arm 11d と同一
2. **永続化 probe**: `jni_descriptors.cpp` に `storeKeyPairAndId` descriptor を計測ビルドのみ追加して再ビルド（exe 11,325,952 B）→ 同一 data dir（`%TEMP%\arg-arm13p-data`）で **2 連続 run（p1/p2）**。結果: **guest は `storeKeyPairAndId` を一度も呼ばない**（run log に `storeKeyPairAndId` 0 件、`xal-device-key.bin` 不生成）。現 boot 経路では `restoreKeyAndId` が fresh P-256 を返すだけで、device key はプロセスごとに新規のまま
3. **p1/p2 とも** endpoints 200、device.auth 200 ×2、sisu **403 ×2（x-err 2148916277、body 空）**、例外/abort 0。run ごとに fresh device key が変わっても sisu 応答は不変で、device.auth は fresh key でも 200

## 次にやること

1. **結論**: sisu 403 の原因は device key の不在・不安定・未永続化ではなく、**sisu 要求に有効な MSA user token が無いこと**。host の義務は scope `{user.auth.xboxlive.com, mbi_ssl}` の MSA compact token **1 個**を `InvokeMSA` 経由で guest へ渡すこと（§20–§23 の合意どおり）。XBL/XSTS の HTTP は guest 側
2. device key 永続化の効果検証は、XAL 内部ログ（XalLogger）で `storeKeyPairAndId` の呼び出し箇所を確認してから実施する（現状は未呼び出し）
3. 共有ツリー `jni_descriptors.cpp` wip（+58 行）には `XalLogger`/`XalLogEntry`/`XalLoggerLogLevel` と `XalPresenceManager::attach` の descriptor があり、3f 殿の次手順「XalLogger stub で XAL 内部ログ可視化」に対応 — `xal_stubs.h` 側の実装 wip とセットでの landing が必要（共有ファイルのため調整要）
4. PR #34（callback 契約）・#35（webview WIN32 選択）・#36（ecdsa fresh key）の merge 待ち。いずれも現時点 open

## 詰まっている点

- sisu 403 は body 空・`x-err: 2148916277` (0x8015DC35) のみ。詳細は XAL 内部ログ（XalLogger）か実 MSA アカウントでの E2E が必要
- 実 Microsoft アカウントでの sign-in 完走は人間の操作が必要（issue #30 の human 検証に依存）
- 計測ビルドへの wip 適用（ecdsa 2 ファイル + descriptor 1 行）は意図的に未 push（product lane = PR #36 / bc 殿）
