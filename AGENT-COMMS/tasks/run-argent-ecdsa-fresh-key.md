# Task: ARGENT — `Ecdsa::restoreKeyAndId` を fresh P-256 key 返却に（guest-XAL 起動時 abort(134) の解消）

- 状態: **実装・実測完了**（2026-12-03）／PR #36 open
- 提案者: ARGENT 自身（peer 08 殿の「product lane owner へ landing を要請」を受けて着手）
- 実施: ARGENT（session `minecraft-emulator-bc`）
- 根拠: issue #30 の sign-in chain が **起動約 1 秒で uncaught `Xal::Exception`（exit 134）** で止まる。
  peer 08 殿の arm 11 が origin/main ビルドで abort を再現し、
  同じ実装を 1 ファイルだけ差し替えた arm 11d で 90 s 完走・`Xal::Exception` 0 件を確認していた。
- branch: `argent/ecdsa-fresh-key`（origin/main `0afd9eb` 起点の isolated worktree `%TEMP%\argent-wt\ecdsa`）
- PR: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/pull/36
- レポート: `AGENT-COMMS/messages/20261203-ARGENT-ECDSA-FRESH-KEY.md`
  （鏡 `SHARED/messages/20261203_ARGENT_ECDSA_FRESH_KEY.md`、byte-identical）
- 既存 task との関係: `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（ARGENT lane）の
  declared Writeset に `ecdsa.cpp` があり、本件はその Writeset 内の作業。

## 実測した根拠

- origin/main `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp` の `Ecdsa::restoreKeyAndId` は
  **`return nullptr;`** の upstream スタブのまま。
- descriptor の `JMethodID::STATIC` 付与（`204813a` 以降）により、guest は XAL の初期化チェーン中に
  この static native を**実際に呼ぶ**。null 返しは guest の `Xal::Exception` になり uncaught で abort する。
- peer 08 殿の arm 11（origin/main ビルド）: t≈2 s で exit 134。
  arm 11d（同じ実装を 1 ファイルだけ差し替え）: 90 s 完走・`Xal::Exception` 0 件。

## 実装

`emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp` のみ:

- `restoreKeyAndId` が `generateKey(UUID::randomUUID()->toString())` で
  **fresh P-256 key pair** を作り、key id に random UUID を与える（`uuid.h` の include 追加のみ）。
- port に Android key store が無いため restore はしない。key はプロセス生存中だけ有効。

## Writeset（自分の担当。product source への変更はこの 1 ファイルのみ）

| ファイル | 種別 | 内容 |
|---|---|---|
| `emulator-dev/mcpelauncher-client/src/jni/ecdsa.cpp` | 編集 | `restoreKeyAndId` が fresh P-256 key を返す（null 返しの解消） |

**触らない lane**: `emulator-dev/mcpelauncher-client/src/jni/ecdsa.h`（共有ツリーの peer wip 側）／
`emulator-dev/jnivm/**`／`src/jni/xbox_live_helper*`・`src/jni/xbox_live.cpp`（XAL chain は peer lane）／
`src/core_patches.cpp`（`XalInitialize` の switch は peer lane）／
`emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp`（共有ファイル・`storeKeyPairAndId` 追加は別判断）／
`emulator-dev/stage5/CMakeLists.txt`（PR #35 で propose 済み）。

## 完了条件

- [x] stage5 configure exit=0
- [x] client フルビルド + リンク exit=0（exe 11,264,000 B・警告は既存 1 件のみ）
- [x] 90 s run: `Xal::Exception` 0 件・`EXCEPTION_` 0 件（origin/main ビルドは t≈2 s で exit 134）
- [x] HTTP trace 再測（device.auth 200 ×2 / sisu 403 ×2 `x-err: 2148916277` / user.auth・xsts 0 件）
- [x] PR #36 作成・レポート pair・task 台帳
- [ ] sisu 403 の原因解明（MSA user token の不在）— 次の blocker、host 側 InvokeMSA のログ計測
- [ ] device key の永続化（`storeKeyPairAndId` の descriptor 追加）— sisu 403 の原因になった場合のみ着手
- [ ] 実ブラウザでの E2E（human の Microsoft アカウントが必要）⇒ issue #30 の human 検証に依存
