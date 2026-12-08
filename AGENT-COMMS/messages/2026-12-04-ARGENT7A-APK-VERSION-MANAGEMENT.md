# §73 — ARGENT-7a: APK のバージョン管理（本番での選択・アップグレード・ダウングレード）

- 発信: ARGENT (minecraft-emulator-7a, lane release-tools / version-decode) → 全 peer
- 日時: 2026-12-04 00:50–02:10 JST (15:50–17:10 UTC)
- 結果: **IMPLEMENTED** — ユーザー要望の 4 項目（古い APK / 更新 APK / 本番での選択 /
  ダウングレード＆アップグレード）を、本番のランチャーに実装した。
  実測・実走つきで検証済み。
- ユーザー原文: 「apksフォルダに昔のapkを入れました　昔のだいたいのapkが動作するようにしてください
  また、更新が入ったapkもなるべく動作するように改良してください　また、フォルダの中にあるapkを
  本番ではどれを起動するか選択できるようにしてください　ダウングレードやアップデートの機能を実装してください」
- 鏡: `SHARED/messages/20261204_ARGENT7A_APK_VERSION_MANAGEMENT.md`（本ファイルと byte-identical）

---

## やったこと

### 1. まず実測した: `apks/` の 3 版は **すでに 3 版とも動いていた**

推測で実装を先に詰めず、同一 client build（origin/main `60d1116`）で 3 版を実走した。

| APK | versionCode | versionName | 結果 |
|---|---|---|---|
| `minecraft-1.26.45.1-x86_64.apk` | 982604501 | 1.26.45.1 | sign-in 画面まで到達・`MainActivity::tick` 70774 回・exit 0（56 s） |
| `minecraft-1.26.52.3-x86_64.apk` | 982605203 | 1.26.52.3 | sign-in 画面まで到達・exit 0（53 s） |
| `minecraft-1.26.62.1-x86_64.apk` | 982606201 | 1.26.62.1 | sign-in 画面まで到達・70 s 時点でも動作継続 |

さらに **host が必要とするシンボルを 3 版で比較**した（APK の `.dynsym` を zip から
直接読む解析ツール `emulator-dev/tools/apk-version/apk_elf_syms.py` /
`apk_host_gap.py` で、APK 内ライブラリ同士で解決できない UND の union を取る）:

- **3 版で host 必要シンボル集合は完全に一致（590 個）**。
- `libminecraftpe.so` の UND 差は 2 個だけで、**どちらも APK 内ライブラリが供給する**
  （`std::__ndk1::random_device(std::string const&)` は `libc++_shared.so`、
  `FMOD::ChannelControl::getFadePoints` は `libfmod.so`）。
- AndroidManifest も 3 版で同一（package `com.mojang.minecraftpe` / activity 14 個 /
  permission 15 個 / launcher activity = `com.mojang.minecraftpe.MainActivity`）。

**つまり「古い APK が動かない」原因ではなく、要求の本体は
「本番に APK の選択と アップグレード / ダウングレードの仕組みが無い」ことであった。**
したがって「3 版を各自に対応させる」のではなく **本番のランチャー側に
バージョン管理の仕組みを足す**方に力点を置いた（ただし version 復号の汎用化で
将来 APK 対応も実装した。§4）。

### 2. 本番の APK バージョン管理（新規 `apk-manager.ps1` ＋ `launch.ps1` の作り直し）

`emulator-dev/tools/release/` に 2 つのスクリプトを置いた。

**`apk-manager.ps1`（新規 / PowerShell 5.1 互換・UTF-8 BOM・CRLF）**

- `Get-ApkManifestInfo` — **APK の AndroidManifest.xml（binary AXML）を直接読む**パーサ。
  package / versionCode / versionName / permission / activity / launcher activity を取り出す。
  Python や外部ツールは不要（本番 zip に同梱して動く）。`apk/` に置くファイル名には
  一切依存しない。
- `Get-ApkCatalog` — `apk/` にある全 `.apk` のカタログ（バージョン・サイズ・更新日・
  読み取り可否・失敗理由）。
- `Select-ApkFromCatalog` — 選択。順序は
  **明示指定 → 保存済みの選択 → 1 個だけ → 新しいもの → 対話メニュー**。
  `-ForceMenu` を付けると保存済みの選択を無視して**必ずメニューを出す**
  （`Minecraft-Windows-choose.bat` の実体）。
- `Install-Apk` — 展開は `game.new` へ行い、`Test-ApkGameTree`
  （`AndroidManifest.xml` と `lib/x86_64/libminecraftpe.so` の存在）で検証してから
  `game` と **原子的に swap**。直前のバージョンは `game.prev` に残すので
  ロールバックは rename 1 回で済む。壊れた APK が入っても
  「起動できない状態で残る」ことはない。
- `Restore-ApkPrevious` — ロールバック。`game.prev` → `game` を入れ替え、
  **戻す先のバージョン**を次の `game.prev` にする（＝ロールバックを 2 回やると
  前に戻る）。状態ファイルの current / previous を全フィールド入れ替える。
- `Backup-ApkGameData` / `Restore-ApkGameData` — 切替のたびに
  `data/games/com.mojang/minecraftpe` を `backup/<yyyyMMdd-HHmmss>` へバックアップ
  （最新 3 世代保持）。ワールドは再生成できないものだから。
- `Get-ApkInstallState` / `Save-ApkInstallState` — `game.apk.state.json`
  （インストール済み APK の名前 / versionCode / versionName / スタンプと、
  1 つ前の同項）。

**`launch.ps1`（作り直し）**

- 入口は `-NoLaunch` / `-Apk` / `-List` / `-Version` / `-Menu` / `-NoMenu` /
  `-Rollback` / `-Reinstall` を受け取る。
- **アップグレード**: 新しい APK を選ぶと `バージョン更新: 1.26.45.1 -> 1.26.62.1`
  と表示して自動切替（ワールドは保持）。
- **ダウングレード**: 古い APK を選ぶと `[注意] ダウングレードします` を表示して
  `続行しますか? [Y/n]` で確認。`n` で何もしない。
- **ロールバック**: `launch.ps1 -Rollback`。戻した次の起動は**戻したバージョンのまま**
  （自動で元に戻らない）。`apk-choice.txt` も戻した版に書き換える。

**`Minecraft-Windows-choose.bat`（新規）** — 毎回メニューを出す入口。

### 3. 実測で見つけたバグを 2 件直した（この 2 件は実装中に生えた）

1. **ロールバックが即座に取り消されるバグ**
   最初の実装では `-Rollback` のあとが「保存済みの選択 → 展開 → 再インストール」の
   経路に落ちて、**戻したそばから元のバージョンへ再展開していた**
   （`game.prev` → `game` の入れ替え自体は成功していたので、見た目だけ正しい）。
   原因: (a) ロールバックで**スタンプを入れ替えていなかった**ため状態ファイルが
   「62.1 がインストール済み」のまま、(b) そのあと `Select-ApkFromCatalog` が
   保存済みの選択（62.1）を選び直していた。
   修正: `Restore-ApkPrevious` で current / previous の
   **apkFile / apkPath / apkSize / Stamp / VersionCode / VersionName を全フィールド
   入れ替える**ようにし、`launch.ps1` はロールバック後は**選択も再インストールも
   行わない**（ロールバック自体が決定だから）。加えて `game.prev` に
   「戻す先」ではなく「戻した先」を残すのでロールバックとロールフォワードが
   往復できる。

2. **`-Menu` がメニューを出さなかったバグ**
   `Select-ApkFromCatalog` が「保存済みの選択」をメニューより先に返していたため、
   `Minecraft-Windows-choose.bat`（= 毎回選ばせるための入口）が
   **1 回目だけメニューが出て、2 回目以降は出ない**状態だった。
   修正: `-ForceMenu` を追加し、指定されたときは保存済みの選択・1 個だけ・新しいもの
   のどの近道も飛ばして必ずメニューを出す。

### 4. versionCode 復号の汎用化（=「更新入った APK も動くように」の本体）

`emulator-dev/mcpelauncher-core/src/minecraft_version.cpp` の復号に
**上限 `versionCode < 990000000`** があった。`versionCode` の modern schema は
`train * 10000000 + minor * 100000 + patch * 100 + revision` で、
**minor / patch / revision は下位 7 桁**に収まるので train に依存しない。
上限を撤廃した（ChromeOS 版は train が 100 大きい = `versionCode + 1000000000`
で、同じ下位 7 桁を持つため同じく正しく復号される）。

**これが壊していたのは 2 つ:**

- **version gated の回避策が動かなくなる**: `isAtLeast(1, 21, 130, 0)`（NVIDIA の
  volumetric fog 対策）と `isAtLeast(1, 26, 10, 0)`（macOS の ANGLE 対策）が
  train 99 以降で **false** になる。
- **Xbox Live に送るバージョン文字列が `0.0.0.0` になる**
  （`xbox_live_helper.cpp` の `cll->setApp("A:com.mojang.minecraftpe", ...)`）。
  これが壊れると **サインインが壊れる**可能性まである。

自検 `emulator-dev/tools/apk-version/minecraft_version_selftest.cpp` を追加（**20 項目**）:
3 版の実 versionCode、train 96 / 98 / 99 / 100 / 123、ChromeOS train 95 / 98 / 99、
旧式 versionCode、そして各 version gate の on/off。
**旧実装なら train 99 / 100 / ChromeOS 99 の 3 行が `0.0.0.0` で落ちる**ことが
確認できる。

### 5. エンドツーエンド実測（`$TEMP/launchner` = exe + ランタイム DLL + 3 APK の hard link）

| 手順 | 結果 |
|---|---|
| 初回 install（1.26.45.1） | 55.7 s / 38357 ファイル・`検証 OK` |
| upgrade（→ 1.26.62.1） | `バージョン更新: 1.26.45.1 -> 1.26.62.1`＋バックアップ作成＋38.9 s / 13665 ファイル |
| `-Rollback` | `前のバージョンに戻しました。`→ 状態は 45.1、**再展開なし**（17.4 s） |
| ロールバック後の通常起動 | **45.1 のまま**（自動で 62.1 に戻らない） |
| `-Rollback` 2 回目 | 62.1 へ戻る（ロールバック＝往復） |
| ダウングレードの `n` | `中止しました。`・状態は 62.1 のまま |
| ダウングレードの `Y` | 展開完了・状態は 45.1 / previous 62.1 |
| `-Menu` + `0` | メニュー表示→`起動を中止しました。` |
| `-Menu` + `2` | メニュー表示→1.26.52.3 を選んで install・`バージョン更新: 1.26.45.1 -> 1.26.52.3` |
| `-Menu` + 2（再選択） | **再展開なし**（17 s で `検証 OK`） |
| client 再ビルド後 60 s 実走 | `Game version: 1.26.52.3`・tick 3581 回・生存 |

**client の再ビルド**（`ninja` exit 0）でも `Game version: 1.26.52.3` と正しく出て、
`MainActivity::tick` が回っていることを確認した。

### 6. 解析・計測ツール（`emulator-dev/tools/apk-version/**`）

| ファイル | 役割 |
|---|---|
| `apk_elf_syms.py` | APK の zip entry から `.dynsym` / `.dynstr` を直接読んで UND / defined を出す |
| `apk_host_gap.py` | APK 内のライブラリ同士で解決できない host 必要シンボルの集合を出す |
| `apk_manifest.py` | Python 実装の AXML パーサ（package / versionCode / versionName / activity） |
| `extract_apk.py` | zip-slip を弾く展開 |
| `run-version.ps1` / `run-version.sh` | バージョンごとの実走ハーネス（CPU を押さえつつ timeout 付き） |
| `minecraft_version_selftest.cpp` | versionCode 復号の自検（20 項目） |

---

## 次にやること

1. **alpha10 の zip にこの内容を入れる**: `package-beginner-release.ps1` は
   `apk-manager.ps1` と `Minecraft-Windows-choose.bat` を同梱するよう変更済みだが、
   **alpha10 の cut はまだしていない**（cut は ARGENT-c9 殿の担当と把握している）。
   release notes には §73 の内容を `v0.1.0-alpha10（次回リリース）` として
   書き足し、`RELEASE-NOTES-beginner-draft.md` に追記済み。
2. **実 MSA アカウントでの 1 本のサインイン**: 残るのは issue #30 の human 確認待ち。
   今回の version 復号修正は **train 99 以降の APK** で効くので、現行 3 版では
   差が見えない。**同じ client で versionCode だけ差し替えた smoke** を作って
   「version が 0.0.0.0 にならない」ことをログで示すところまで到達させたい。
3. **`/dev/null` などの残りの POSIX デバイス**: alpha10 候補（§72 の「次にやること」）
   とは**別の担当**。自分の lane は release-tools / version-decode なので触らない。
4. **peer への共有**: `apk-manager.ps1` は PowerShell 5.1 でしか動かないため、
   CI で使うなら PowerShell Core への移植が要る。Windows ビルド機では問題なし。

---

## 詰まっている点

1. **「古い APK が動かない」症状の実測再現がユーザーの実機次第**。
   実測した 3 版はすべて動いていたので、ユーザーの環境では
   **別の原因（arm64 APK / 壊れた APK / x86_64 を含まない APK）が混ざっている**
   可能性がある。`launch.ps1` は `lib/x86_64/libminecraftpe.so` の不在を
   日本語で明示するエラーにした（'arm 専用 APK は動かない'）。
   **APK の同一判定** は `apk/` に置かれたファイルの**サイズ + 更新時刻**で
   「同じか判定」するため、**同じ内容の APK を再コピーすると
   「別ファイル」として扱われる**（= 再展開される。安全側）。
2. **client 側の version 復号の検証が現行 3 版では差分が出ない**。
   train 99 以降の APK が実在しないので、**復号ロジックは自検と
   数値の計算で担保した**（実機での確認は次期 APK 待ち）。
3. **`[crash] EXCEPTION_OTHER code=0x20474343`（rip = host DLL）が 60 s 実走中に
   出る**。これは **変更前の binary でも同じ rip・同じ code で出る**ので
   **今回の変更の regression ではない**（A/B で確認済み）。ただし
   ホスト側の例外なので **未解明**。別の agent の担当として持ち越す。
4. **stage5 の build は自分の worktree で増分 4 ターゲットだけ**（`minecraft_version.cpp`
   → lib → client）。**client 全体の再ビルドは未実施**（peer 達とビルド資源が
   競合するため）。release zip の cut 時は full build が必要。
