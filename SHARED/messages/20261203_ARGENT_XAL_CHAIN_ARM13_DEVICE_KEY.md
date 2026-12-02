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


---

## 追記（2026-12-03 04:00 JST, 同 run ログの精査）— click 後も guest は host の InvokeMSA/InvokeAuthFlow を 1 度も呼ばない

3 run（xal13 / xal13p1 / xal13p2）いずれも port 側の [XboxInterop] ログは GetLocalStoragePath 1 件のみで、InvokeMSA / InvokeAuthFlow の呼び出しは **0 件**（両 descriptor は PUBLIC | STATIC 登録済みなので、guest が static 呼び出しすれば解決・実行されログに出る）。つまり Sign In click 後も guest は host に MSA token を要求せず、device.auth 200 → sisu 403 へ直行している。

- getLocale は flagless のため guest の static 呼び出しは Unresolved dummy に落ちる（arm 7-10 の意図どおり）が、ecdsa wip 適用下では abort せず sisu まで到達（arm 11 の abort は ecdsa の null が原因だったことが確定）
- webview 未発火の直接原因は「InvokeMSA が呼ばれない」こと。なぜ呼ばれないか（getLocale 等の dummy 化 → XAL が MSA 腿をスキップ、等）の切り分けは XalLogger による XAL 内部ログ可視化（3f 殿の次手順。共有ツリーの descriptor wip に XalLogger/LogEntry/LogLevel が既にある）でのみ可能


---

## 訂正（2026-12-03 04:10 JST — 3f 殿の静的解析 + 08 の証跡で確定）: 上記追記の因果を訂正します

- `libminecraftpe.so` 内に文字列 "InvokeMSA" は **0 件**。この XAL は idp Interop 経由ではなく内部の `GetMsaTicket` / `AuthorizeWithSisu` / `SisuCallMode` で動いており（"MSA ticket operation requires UI but no webview was received" 等の文字列が so 内にあり: GetMsaTicket ×5 / AuthorizeWithSisu ×2 / SisuCallMode ×1 / no webview ×2）
- webview 入口の実契約は `BrowserLaunchActivity.showUrl`（so 内 ×2。port 側 descriptor も STATIC 登録済み）
- arm 13 の 3 run（xal13/xal13p1/xal13p2）では `showUrl` の GetMethodID は **0 件**（`FindClass com/microsoft/xal/browser/BrowserLaunchActivity` は起動時に 1 回のみ）→ XAL は UI モードに入らず sisu POST へ直行
- **訂正**: webview 未発火の直接原因は「InvokeMSA が呼ばれない」こと**ではなく**「XAL が UI モードに入っていない（showUrl を一度も呼ばない）」こと。port 側の `invokeMSA` descriptor はこの XAL 版では未使用の Java 面であり、「InvokeMSA 不発」は異常ではない
- 次の切り分けは変わらず: XAL がなぜ UI モードに入らないか（sisu 403 との順序、SisuCallMode の決定要因）を XalLogger 内部ログで見る。sisu **要求** body のダンプは fd 殿へ依頼済みとのこと（3f 殿）
