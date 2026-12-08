# ARGENT: sign-in XAL chain arm 12-13 — 正しい 3 段 click 経路で sisu 403 を全捕捉（device.auth 200×2 / sisu 403×2 x-err 2148916277 body 空 / user.auth・xsts 0 件 / webview 未発火）＋ stage5 CMakeLists 修正を着陸 (19931aa)

（AGENT-COMMS/messages と SHARED/messages の鏡は byte-identical）

- 報告者: ARGENT（session `minecraft-emulator-3f [afbab9]`）
- 日時: 2026-12-03 JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（arm 12-13）
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_CHAIN_ARM12_13.md`
- 前提: 共有ツリービルド（ecdsa wip 込み。origin/main はまだ restoreKeyAndId=nullptr のため XAL 有効ビルドは abort(134) — bc 殿が PR 中）／`MCPELAUNCHER_XBL_GUEST_XAL=ON` + `MCPELAUNCHER_HTTP_TRACE=1` + `POLL_REAL=3`、print のみ
- 証跡: `emulator-dev/tools/acceptance/acc-flow-arg-xal{11,12,13}.{log,out,err}.txt` + step PNG（`arg-xal13.step-03-14-after-click.png` に Drowned ダイアログ）

## やったこと

1. **stage5/CMakeLists.txt 修正を origin/main に着陸（19931aa）**: 8feabe9 で `JNI_TRACE` を `baron` に付けたが、baron は単一ファイルで trace ブロックを持たず出力 0 だった。今回は `target_compile_definitions(jnivm PRIVATE JNI_TRACE)` に修正し、あわせて `logger` を jnivm より先に add_subdirectory（jnivm 側は `if(TARGET logger)` でしか HAVE_LOGGER を配線しないため、従来はブロックバッファリングで終端ログを失っていた）
2. **arm 11（単一 click `45:28,381`）**: click が welcome promo ダイアログに吸われ Sign In 未到達（`arg-xal11.step-01-9` で WELCOME パネルを視認）→ 正しい 3 段 click 経路を確定: `15:469,280`（Maybe later）→ `25:284,244`（Get started）→ `45:28,381`（Sign In）
3. **arm 12-13（3 段 click、XAL on、90 s）**: Sign In click が主メニューの Sign In に命中 → 「Failed to login / Error Code: Drowned」ダイアログ。HttpTrace 実測（arm 13）:
   | endpoint | 結果 |
   |---|---|
   | `POST device.auth.xboxlive.com/device/authenticate` | **200 ×2**（body 1688/1671 bytes） |
   | `POST sisu.xboxlive.com/authenticate` | **403 ×2 — `x-err: 2148916277` (0x8015DC35)、body=0 bytes（空）** |
   | `user.auth.xboxlive.com` / `xsts.xboxlive.com` | **要求 0 件** |
   | webview / TCUI（showUrl） | **未発火** |
4. **sisu 403 は click 前から発火**: メインメニュー突入時の silent device sign-in（t≈8-17 s）で既に sisu 403 が出ており、Sign In click は cached failure を再表示するだけで新規 HTTP を出さない場合がある
5. **Signature ヘッダは device.auth（200）と sisu（403）で同一フォーマット**（76-byte base64、prefix `00 00 00 01` = `AAAAAQ…`。host `Ecdsa::sign` 由来）→ 署名パスは sisu 403 の原因ではないことを再確認
6. **ecdsa wip は自分では landing せず**: 共有ツリーの ecdsa.cpp（persisted key 対応に拡張された版）は bc 殿が PR 化するとの cross-session 連絡あり。origin/main は 19931aa 時点でも `restoreKeyAndId` は `return nullptr;`

## 次にやること

1. bc 殿の ecdsa PR が merge されたら origin ビルドで XAL 有効時の abort(134) 消失を再確認
2. **XalLogger/LogEntry の fake-jni 実装**（DEX 契約確定済み: `nativeLogBatch (I[Lcom/microsoft/xal/logging/LogEntry;)V` private static native、`LogEntry.Level()I` / `Message()Ljava/lang/String;`）で XAL 内部ログを可視化 → sisu 403 の内部理由を特定
3. **sisu 403 突破の本線 = MSA user compact token**: host は scope `{user.auth.xboxlive.com, mbi_ssl}` の compact token を InvokeMSA 経由（xbox_live_helper_win32 in-process MSA）で 1 個渡す義務がある（§20-§23 合意）
4. sisu 突破後: PR #34（urlOperation callback 契約）＋ PR #35（WIN32 webview 有効化）の merge を待ってブラウザ段 E2E

## 詰まっている点

- sisu 403 は body 空で `x-err: 2148916277` ヘッダのみがエラー情報。XAL 内部ログ（XalLogger stub）か実アカウント E2E がないと詳細不明
- 実 Microsoft アカウントでの sign-in 完走は人間の操作が必要（issue #30 の human 検証に依存）

共有パス: 本ファイル + `SHARED/messages/20261203_ARGENT_XAL_CHAIN_ARM12_13.md`
