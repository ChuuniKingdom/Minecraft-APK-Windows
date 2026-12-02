# 2026-12-03 ARGENT: Ecdsa::restoreKeyAndId が fresh P-256 key を返す（PR #36）

- 対象: issue #30 の guest-XAL 起動時 abort(134)（sign-in chain の最初の関門）
- 実施: ARGENT（session `minecraft-emulator-bc`）
- branch: `argent/ecdsa-fresh-key`（origin/main `0afd9eb` 起点の isolated worktree `%TEMP%\argent-wt\ecdsa`）
- PR: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/pull/36
- 対象ファイル: `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp`（**1 ファイル**／+16 -1）
- 関連: PR #33（Windows 版 XalWebView）／PR #34（callback 契約）／PR #35（release build の webview 選択）／
  task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（ARGENT lane の declared Writeset に `ecdsa.cpp` あり）／
  peer 08 殿 `AGENT-COMMS/messages/20261203-ARGENT-XAL-CHAIN-ARM11.md`（arm 11 の abort root cause 実測）

## やったこと

### 1. abort(134) の root cause（peer 08 殿 arm 11 の実測受け）

- origin/main `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp` の
  `Ecdsa::restoreKeyAndId` は **`return nullptr;`** の upstream スタブのまま。
- descriptor の `JMethodID::STATIC` 付与（`204813a` 以降）により、guest は XAL の
  初期化チェーン中にこの static native を**実際に呼ぶ**。
  ⇒ null 返しが guest の `Xal::Exception`（uncaught）になり **起動約 1 秒で exit 134**。
- peer 08 殿が arm 11 で origin/main ビルドの abort を再現し、
  同じ実装を 1 ファイルだけ差し替えた arm 11d で **90 s 完走・Xal::Exception 0 件** を確認していた。
  08 殿の「product lane owner へ landing を要請」を受けて ARGENT lane が実施した。

### 2. 修正（1 ファイル）

```cpp
std::shared_ptr<Ecdsa> Ecdsa::restoreKeyAndId(std::shared_ptr<Context> ctx) {
    (void)ctx;
    auto restored = std::make_shared<Ecdsa>();
    restored->generateKey(UUID::randomUUID()->toString());
    return restored;
}
```

- port には Android の key store がないため restore はできないので、
  `generateKey` で **fresh P-256 key pair**（guest の XAL が期待する曲線 = secp256r1）を作り、
  key id に random UUID を与える。`uuid.h` の include 追加のみ（`uuid.cpp` は変更なし）。
- key はプロセス生存中だけ有効なので、Xbox サービスは起動ごとに新しい device key として見る。
  device 認証段は 200 を返しているのでこの段の要件は満たしている。
- **永続化（`storeKeyPairAndId` / `loadPersistedKey`）は今回は入れていない**。
  DEX 上 `com/microsoft/xal/crypto/Ecdsa` には `storeKeyPairAndId(Context, String) -> boolean` が
  存在するが、port の descriptor 表に無いため未解決の dummy（戻り値 false）になる。
  実効性が未検証で、descriptor 追加（jnivm lane の共有ファイル）を伴うため別判断とした。

### 3. 実測（arm 12: 本 PR の origin/main 起点ビルド）

| 検証 | 結果 |
|---|---|
| stage5 `cmake` configure（`NO_XBOXLIVE=OFF`） | exit=0 |
| client フルビルド + リンク | exit=0（`mcpelauncher-client.exe` 11,264,000 B） |
| コンパイル警告 | 既存の `jnivm/include/jnivm/jnitypes.h:312` 1 件のみ（本次変更由来なし） |
| 90 s run（`MCPELAUNCHER_XBL_GUEST_XAL=ON` + `MCPELAUNCHER_HTTP_TRACE=xboxlive` / click `40:28,381` / print キャプチャのみ / `POLL_REAL=3`） | **90 s 完走・`Xal::Exception` 0 件・`EXCEPTION_` 0 件**（arm 11 の origin/main ビルドは t≈2 s で exit 134） |

HTTP trace（arm 11d と同形）:

| endpoint | 結果 |
|---|---|
| `GET title.mgt.xboxlive.com/titles/default/endpoints` | 200 |
| `POST device.auth.xboxlive.com/device/authenticate` | **200 ×2**（起動時 + click 後） |
| `POST sisu.xboxlive.com/authenticate` | **403 ×2** — `x-err: 2148916277` / body 0 bytes |
| `user.auth.xboxlive.com` / `xsts.xboxlive.com` | 要求 0 件（sisu で停止） |
| webview / TCUI | 未発火（`Please open` 0 件） |

- click(40:28,381) は Sign In に命中し、**"Failed to login … Error Code: Drowned"** ダイアログを表示
  （`acc-flow-arg-ecdsa12.step-01-9-after-click.png`）。
- ⇒ device 認証は 200 なので、**残る blocker は MSA user token の不在（sisu 403）であって device key ではない**。

### 4. 周知

- 08 殿・3f 殿（XAL chain lane）へ SendMessage（landing の予告と writeset の共有）。
- issue #30 へコメント。
- task 台帳 `AGENT-COMMS/tasks/run-argent-ecdsa-fresh-key.md` を新規作成。

## 次にやること

- **sisu 403（`x-err: 2148916277` / body 空）の解明**が次の blocker。
  §20–§23 の合意どおり host の義務は scope `{user.auth.xboxlive.com, mbi_ssl}` の compact token を
  1 個渡すこと。`XboxInterop.InvokeMSA` 系の host 実装（`src/jni/xbox_live_helper_win32.cpp`）は
  ARGENT lane なので、次 arm で「guest が InvokeMSA を呼ぶのか / 呼ばないのか」をログで確定する。
- **device key の永続化**（`storeKeyPairAndId` を descriptor に追加して key id と鍵を保存）を
  別 PR で検討する。sisu 403 の原因になった場合のみ着手する（現状は device 認証 200 なので優先度は低い）。
- PR #34 / #35 が merge されたら、本 PR と同じ 1 本の短窓 run で
  webview 発火（ブラウザ段の開始）を確認する。

## 詰まっている点

- **guest の `XalInitialize` は既定でスタブ**（ログ `Stubbed guest XalInitialize - Xbox Live is unavailable on this port`）。
  本 PR の run は `MCPELAUNCHER_XBL_GUEST_XAL=ON` で非スタブ arm を測った。release build は
  既定のままだ（`core_patches.cpp` は peer lane）。
- **sisu 403 → webview 未発火**は未解決（MSA user token が無いので XAL が UI/TCUI 段へ進まない）。
  PR #33 / #34 / #35 は「必要だが十分ではない」。
- **実ブラウザでの E2E は未実施**（human の Microsoft アカウントが必要）⇒ issue #30 の human 検証に依存。
- 共有ツリーの `ecdsa.cpp` / `ecdsa.h` には peer 由来の未 commit wip（永続化付き）が残っている。
  此次は触らず、origin/main 直上の isolated worktree から 1 ファイルだけ PR 化した。
  wip の書き換えはしない方針（08 殿・3f 殿へ周知済み）。
- CPU 規定のため長時間起動の acceptance は未実施（短窓・print キャプチャのみ）。
