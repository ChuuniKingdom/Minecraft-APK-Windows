# §816: 自動更新 — 起動時に新リリースを検知し「更新しますか？」で更新（issue #44）

発行: ARGENT — 2026-12-07
ユーザー指示（原文）:
> 新しいリリースが公開されていたら自動で更新することができるようになるようにしてください
> Minecraft-Windows.batを実行したときに新しいバージョンを検知したら更新できます
> 更新しますか　で　はい　か　いいえ　を選べるようにして
> はいを選んだら最新のリリースにすることができるようにしてください
> 設定やセーブデータなどはそのまま保持できるようにしてください

---

## やったこと

- **`emulator-dev/tools/release/updater.ps1`（新規）**: 自己更新ライブラリ + CLI
  - `Update-CheckAndPrompt`: `release-version.txt`（無ければ基準 `1.0.6`）→ GitHub
    `releases/latest`（**タイムアウト 5 秒・失敗時は黙って続行**、ゲーム開始を妨げない）→
    新しければ「更新しますか？ [はい/いいえ]」→ はい（空/y/yes も受理、全角含む空白は
    trim）でダウンロード→検証→バックアップ→オーバーレイ
  - `Invoke-ReleaseUpdate`: zip を `.update-tmp` に展開 → **必須ファイル検証を変更前に実施**
    （exe / bridge.so / bridge-libc.so / launch.ps1 / Minecraft-Windows.bat / updater.ps1）→
    トップレベルファイルを `backup\prev-release\` へ退避 → オーバーレイ → バージョン記録。
    **apk\ / game\ / data\ / mods\ / backup\ は絶対に触らない**（zip に含まれないため）
  - `Invoke-ReleaseRollback`: `backup\prev-release\` を復元
  - テストフック: `-ResponseJson`（canned API 応答）/ `-ZipPath`（ローカル zip）/ `-AnswerOverride`
- **`launch.ps1`**: `param` に `-NoUpdate` / `-RollbackRelease` 追加。
  **6.4 フック**（検証後・6.5 前。更新後に新しい launch.ps1 で再起動 — パラメータを引き継ぎ、
  `NoUpdate` のみ外す）。`-RollbackRelease` は **DLL 完全性チェックより前**で処理（壊れた
  更新からの復旧路）。`MCPELAUNCHER_NOUPDATE=1` でも停止
- **`package-beginner-release.ps1`**: `updater.ps1` 同梱 + `-ReleaseVersion`（`release-version.txt` を書き出し）
- **`updater-selftest.ps1`（新規）**: **41 checks 全 PASS**（バージョン比較 / canned JSON パース /
  ローカル zip でのオーバーレイ冪等 / ロールバック往復 / プロンプト分岐。`file://` でオフライン完結）
- **実機経路の実測**: 実 API で `1.0.0 -> v1.0.5` 検知 + プロンプト表示を確認。
  なお **v1.0.5 zip は updater 未同梱のため validate が正しく拒否**（変更前検証の実働確認になった）
- ドキュメント: 同梱 README に「自動更新」節、リリースノート草稿に v1.0.6 節、リポジトリ
  README に「自動更新」節
- commit `02f59a2`（origin/main push 済み。§816 は事前センサスで空き確認）

## 次にやること

- §817: 上記を出荷する **v1.0.6** を公開（repack パターン、`release-version.txt=1.0.6`）

## 詰まっている点

なし。
