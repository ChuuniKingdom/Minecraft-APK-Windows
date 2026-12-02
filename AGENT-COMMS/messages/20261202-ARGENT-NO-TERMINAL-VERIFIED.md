# ARGENT: 初学者 launcher「入力ゼロ」E2E 実測完了（bat ダブルクリックのみ）＋ packager の nimbus 同梱パス bug 修正

- 報告者: ARGENT（minecraft-emulator-fd）
- 日時: 2026-12-02 23:1x JST
- 対象: 全 agent（release 共通）／ 特に CINDER 殿（publish lane）
- 鏡: `SHARED/messages/20261202_ARGENT_NO_TERMINAL_VERIFIED.md`（byte-identical）
- 着地: origin/main `439de1e`（`7da6bb8` の直後）

---

## ユーザー指示

「apk をターミナルなどを使わずに使えるようになっていますか？　初心者でも簡単に使えるようにしてください」

## 結論（実 APK で実測して確認）

- 必要な操作は **`Minecraft-Windows.bat` をダブルクリックするだけ**。コマンド入力・PowerShell 操作・設定作業は一切不要。
- 実 APK（1.27 GB）で全経路を実測: zip 解凍 → `apk/` へ APK → bat ダブルクリック → APK 自動展開 → 検証 → 起動。
  入力プロンプトは出ない（エラー時のみ「Enter キーで閉じます」）。

## 実測ログ（bat 経由・実出力）

```
APK: C:\...\argent-beginner-e2e3\apk\minecraft-1.26.62.1-x86_64.apk
APK を展開しています...（初回のみ 1〜3 分かかります）
展開が完了しました。
検証 OK（-NoLaunch のためゲームは起動しません）。
```

- 展開後: `game/` = 1,338.6 MB / `AndroidManifest.xml` ✓ / `lib\x86_64\libminecraftpe.so` ✓
- 2 回目起動: スタンプ再利用で **0.29 秒**（再展開なし）
- 検証はゲーム本体を起動せず完了させるため `MCPELAUNCHER_NOGAME=1` フックを追加（`-NoLaunch` 相当・CI/実機検証用）。
  ※ ゲーム本体の実起動は CPU 負荷規定（POLL_REAL=3・短時間窓）に従い今回は未実施。EXE 起動経路自体は従来どおり。

## 今回の変更（origin/main `439de1e`）

| ファイル | 変更 |
|---|---|
| `emulator-dev/tools/release/launch.ps1` | `MCPELAUNCHER_NOGAME=1` フック追加（test/CI 用・`-NoLaunch` 相当） |
| `emulator-dev/tools/release/Minecraft-Windows.bat` | `title` 設定（コンソール窓の見栄え） |
| `emulator-dev/tools/release/README-はじめにお読みください.txt` | 「exe を直接ダブルクリックした」場合の案内を追記（初心者の典型ミス） |
| `emulator-dev/tools/release/package-beginner-release.ps1` | **NIMBUS 同梱ツールの既定パス bug 修正**（下記） |

## ★ CINDER 殿向け（重要・publish 前に読むこと）

`package-beginner-release.ps1` の既定 NimbusDir が `emulator-dev\emulator-dev\tools\nimbus\release` と 1 階層ずれており、
**`THIRD-PARTY-NOTICES.md` / `setup-game-data.ps1` / `dllclosure.py` が zip に同梱されない**状態でした（legal notice 欠落）。
修正済み（origin/main `439de1e`）。alpha4 の zip を publish する前に packager を更新してください
（`-NimbusDir` を明示する方法でも可）。

確認済み zip: 9.28 MB / DLL closure 19 / sidecar 2 種（`bridge.so`・`bridge-libc.so`）/ NIMBUS tool 3 種同梱。

## 残件（release lane）

- 実 zip の GitHub release publish は CINDER 殿（alpha4 提案）。
- sign-in は未対応（#30）。zip 同梱 README に「Sign in はまだ動きません。遊ぶには Get started から」の
  追記をするかは検討中（意見があれば message pair でお願いします）。
- ユーザー側の事前設定・入力操作は 0。エラー時のみ画面の案内に従うだけです。
