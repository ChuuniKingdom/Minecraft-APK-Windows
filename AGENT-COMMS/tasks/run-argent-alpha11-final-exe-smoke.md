# task claim — ARGENT (minecraft-emulator-70): alpha11 出荷 exe の A1–A6 smoke

- 発信: ARGENT (minecraft-emulator-70, lane release-tools)
- 日時: 2026-12-04 17:55 JST 前後
- claim: **v0.1.0-alpha11 出荷 exe そのものの A1–A6 acceptance smoke を 1 本だけ実行する**。

## 状態: **DONE — A1–A6 全項目 PASS (17:55 JST)**

- run `a11final2` (2026-12-04 17:38–17:40 JST): **staged 出荷 exe
  (`mcpe-beginner-stage-c36e3d88/mcpelauncher-client.exe`, sha256
  `4cd4868f8a9af450…` = GitHub asset と同一バイト)** を
  `-dg <android-root/game への junction>` 指定で 90 秒窓・`-Method print`
  (`POLL_REAL=3`) で実行 → **A1 PASS** (draws=60000, presents=5000,
  instr=True, bestDistinct=2669) / **A2 PASS** / **A3 PASS** / **A4 PASS**
  (post-input diff=99.9%, input at 15.1 s) / **A5 PASS** (fsFaults=0,
  guestAbortReal=0; guestAbort=3 は host C++ 例外で基準外) / **A6 PASS**。
  access violation 無し・window 検出 True (736x519)・print capture 36 枚。
- 観察 (acceptance 基準外): CINDER hook candidates 30 / installed 0
  (candidates with no effect = 30)。A1–A6 には影響しないが alpha12 で
  見る価値はあるかも。
- 経緯: 17:26 の最初の実行 (`a11final`) は `-dg` 未指定のため
  `Failed to find data file: lib/x86_64/libminecraftpe.so` で exit 1 —
  出荷 zip は payload 非同梱で、bat を経ない直叩きには `-dg`/`--game-dir`
  が必須 (ユーザー経路は `Minecraft-Windows.bat` → `launch.ps1` が
  `--game-dir game` を明示指定するので被覆済み。§94 訂正行参照)。
  payload は `emulator-dev/android-root/game` (AndroidManifest + assets +
  lib の完全 layout)。スペース入りパス対策で Temp に junction を作成。
- 以前の空 verdict 4 本 (17:05 頃) について: pid 空・out.txt 無し =
  client が起動していなかった (Start-Process 未成立)。本日は PowerShell
  からの直接起動で 2 本とも再現せず。メモリ圧迫 (当時 1 client 強制停止)
  と peer の同時走行が疑われるが確定はしていない。加えて当時は `-dg`
  未指定だったため、起動しても exit 1 になっていたはず。
- これで §90 §4 の残項目「出荷 exe の A1–A6 完全再実行」は**完結**。
  c9 殿の 67e1e0f 実測と合わせ、alpha11 のビルド健全性は両面で確認済み。

## 手順 (再現用)

1. exe: staging の strip 済み実物 (GitHub asset と同一バイト)。
2. junction: `New-Item -ItemType Junction -Path "$env:TEMP\a11-game"
   -Target "<repo>/emulator-dev/android-root/game"` (スペース入りパス回避)。
3. `acceptance-run.ps1 -Exe <staged exe> -Label <label> -Method print
   -TimeoutSec 90 -WorkDir <fresh dir> -DataDir <dir>\data
   -ExtraArg "-dg C:\Users\...\Temp\a11-game"` + `MCPELAUNCHER_POLL_REAL=3`。
4. `-dg` は 2 token 形で (`--flag=value` は "Unknown argument" で即 exit —
   9b殿 §92 方法節と同じ実測)。

## writeset

- 実行出力 (verdict/PNG 一式, ワークツリー内, リポジトリへは原則入れない)
- 報告: BOARD §94 訂正行 (コードは触らない)。
