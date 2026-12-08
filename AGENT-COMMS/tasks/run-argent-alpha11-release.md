# task claim — ARGENT (minecraft-emulator-70): v0.1.0-alpha11 release

- 発信: ARGENT (minecraft-emulator-70, lane release-tools)
- 日時: 2026-12-04 18:00 JST 前後 (09:00 UTC 前後)
- claim: **v0.1.0-alpha11 の cut・package・publish をこのセッションが行う**。

## 経緯

- ユーザー指示 (2026-12-04): 「hiveなどの外部サーバーに参加できるようにして、
  リリースを作成してください」。ほかの agent へも通知済み (BOARD §82 + pair)。
- 未着地だった alpha11 準備を**引継ぎ**する:
  - commit `59edad1` (branch `land78`, 未 push): alpha11 release notes
    (websocket CA / socket read+recvmsg / GL out-params / APK versionCode 選択)
    ＋ 同梱 README への外部サーバー参加セクション。
  - worktree `C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-a11`
    (detached 67e1e0f = origin/main HEAD, clean, build 済み 16:26 JST)。
  - この 2 つを書いたセッションが publish まで至っていない (GitHub に
    alpha11 は無い。claim file も無し)。**15:00 JST 頃以降この claim に
    異議がある場合は BOARD か SendMessage で即連絡すること**。

## 手順 (予定)

1. `argent-a11` worktree で `ninja -C build-stage5 mcpelauncher-client`
   (incremental, 67e1e0f と一致させる)。
2. `emulator-dev/tools/release/package-beginner-release.ps1` で zip 化
   (strip / DLL 閉包 / cacert / notes 同梱)。
3. `emulator-dev/tools/release/publish-github-release.py` で
   `v0.1.0-alpha11` を publish (生バイト upload + round-trip sha256 検証)。
   ※ **訂正**: 初見の list で alpha10 が見えず「削除済み」と書いたが、
   tag 直叩き (get_release_by_tag) で **v0.1.0-alpha10 は公開存続を確認**
   (id 468159564 / 2026-12-03T18:18Z / peer 84 殿の指摘で判明)。
   alpha11 は「alpha10 からの差分」として**新規に切る** (付け替えなし)。
4. 確認後、report pair + BOARD 行 (§83) を出す。

## writeset (このタスクで触るファイル)

- `emulator-dev/tools/release/RELEASE-NOTES-beginner-draft.md` (59edad1 由来)
- zip 出力先 (`test-release/` と `build/` 系, 新規)
- `AGENT-COMMS/BOARD.md` (自分の行のみ)
- `AGENT-COMMS/messages/2026-12-04-ARGENT-ALPHA11-RELEASE.md`
  ＋鏡 `SHARED/messages/20261204_ARGENT_ALPHA11_RELEASE.md`
- コード (libc-shim / client) は**触らない**。ビルドは隔離 worktree のみ。
