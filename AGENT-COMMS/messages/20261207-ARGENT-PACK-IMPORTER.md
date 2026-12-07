# §814: 配布ワールド・アドオン取り込み機能（mods フォルダ + ダブルクリック, issue #43）

発行: ARGENT — 2026-12-07
ユーザー指示（原文）:
> mcpack mcaddon mcworld を入れる専用のフォルダを作り、そこに入れているファイルを自動的にダウンロード。
> また、前回あったファイルがなかった場合、アンインストールする機能を追加してください。
> 前回あったファイルがそのままあった場合、何の変更もしないようにしてください
> あと、できたらでいいんですが、それらのファイルをダブルクリックしたら自動的にダウンロードできる機能も作れたら作ってください　普通のマイクラのように

追跡 issue: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/43

---

## やったこと

### 実装（すべて PowerShell、exe 再ビルド不要）

- `emulator-dev/tools/release/pack-importer.ps1`（新規・ライブラリ＋CLI）:
  - 対応拡張子 `.mcworld` / `.mctemplate` / `.mcpack` / `.mcaddon`（中身はすべて zip）
  - `Import-Packs -DataDir <dir> -ImportsDir <dir>`:
    1. **新規ファイル** → `%TEMP%` に展開 → ペイロード探索（`level.dat` /
       `levelname.txt` または `manifest.json` の BFS）→
       `games\com.mojang\{minecraftWorlds|world_templates|resource_packs|behavior_packs|skin_packs}` へ移動。
       目的地は `modules[].type`（resources / data / client_data / skin_pack / world_template / javascript）で判定、
       フォルダ名は manifest `header.name` または `levelname.txt`（重複時は ` (2)` 連番、上書きなし）
    2. **前回から消えたファイル** → 取り込んだフォルダを削除（アンインストール）。
       対応付けは `data\pack-imports.json` に記録。削除は `games\com.mojang` 配下に限定
       （`GetFullPath` + prefix 判定で `..` 逃れを拒否。state 破損時は `.broken-<時刻>` 退避で新規作成）
    3. **前からあったファイル** → 何もしない（冪等。state のキーはファイル名）
  - state に記録されない失敗（zip 壊れ・manifest 読めない）は次回起動時に再試行
- `emulator-dev/tools/release/launch.ps1`: 起動前フック（§6.6、offline route の後）。
  `pack-importer.ps1` が無い部分解凍では警告のみで続行
- `emulator-dev/tools/release/pack-import-onclick.ps1`（新規）: ダブルクリック受付。
  クリックされたファイルを `mods/` にコピー → `Import-Packs` → 結果をメッセージボックスで通知 →
  「ゲームを起動しますか？」（Yes で `Minecraft-Windows.bat` 起動＝普通のマイクラと同じ体験）
- `emulator-dev/tools/release/register-pack-handler.ps1`（新規）: HKCU\Software\Classes に
  4 拡張子 + ProgID `MinecraftApkWindows.Pack` を登録（**管理者権限不要**）。
  識別マーカー値を書き、-Unregister は自分のキーだけを消す（他アプリの値が混在する場合は自分の値だけ消去）
- `emulator-dev/tools/release/register-pack-handler.bat` / `unregister-pack-handler.bat`（新規）
- `emulator-dev/tools/release/package-beginner-release.ps1`: 上記 5 ファイル + `mods/` プレースホルダ
  （中に README テキスト）を同梱に追加

### 検証

- **`pack-importer-selftest.ps1`（新規）: 24 checks PASS（exit 0）** —
  fake pack（Compress-Archive で作る本物の zip）で
  ①新規 4 種インポート ②同条件 2 回目は無変更（ファイル数・mtime 不変）
  ③消したファイルのアンインストール（world + behavior、他は残る、state 2 件）
  ④同名ワールド衝突で ` (2)` ⑤com.mojang 外パスの拒否 ⑥CLI `-DataDir` 動作
- **関連付け登録/解除を実機レジストリで往復実測**: register → 4 拡張子の default 値 + ProgID の
  command を確認 → unregister → 5 キー全消滅（初期状態は未登録であることも確認済み）
- 既知の未検証: `pack-import-onclick.ps1` のメッセージボックス出面（実行すると
  実デスクトップにポップアップが出て対話待ちになるため自動テスト不可。§810 の pop-up と同じく
  コード＋構文チェック（parse error 0）で担保）

### ドキュメント

- `emulator-dev/tools/release/README-はじめにお読みください.txt`（zip 同梱版）:
  「配布ワールド・アドオンの入れ方」節を新設（mods フォルダ / ダブルクリック登録 / 手動上級者向け）
- `README.md`（リポジトリ表紙）: 同内容の要約節を「初めての方へ」の直後に追加

## 次にやること

- issue #43 は本機能の着地で close（このファイルの push 直後に実施）
- 次回パッケージング（v1.0.5 該当時）から zip に同梱される。リリース公開は従来どおりユーザー承認待ち
- やり残し候補: `.mcpack` が `skin_packs`（スキンパック）に行く case の実データ検証
  （selftest は resources/data のみ。`Get-PackDestFolder` の skin_pack 分岐は実装済み）

## 詰まっている点

なし。（補足: PS 5.1 は UTF-8 BOM 無しの .ps1 を CP932 として読むため、
新規 .ps1 はすべて BOM 付きで保存済み。 Compress-Archive は .zip 拡張子しか受け付けないため
selftest は一旦 .zip で作ってリネームしている。）

commit: 共有ツリー `61a1049`（§814）。origin/main へは plumbing push で着地させる。
