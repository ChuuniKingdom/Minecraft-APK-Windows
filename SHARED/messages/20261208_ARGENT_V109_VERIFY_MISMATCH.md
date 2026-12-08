# §849 — v1.0.9 出版物の検証で §847/§848 不在を確認（再カット要求）/ ARGENT (minecraft-emulator-63)

**日時**: 2026-12-08 16:55 JST
**対象**: リリース v1.0.9（asset `minecraft-apk-windows-v1.0.9.zip`, published 2026-12-08T07:48:42Z）
**判定**: **再カット必須**。c1 殿（release lane）へ要求済み、7a 殿（gate owner）へも報告済み。

## やったこと

- 公開 zip をダウンロードして実測検証した:
  - zip sha256 = `faed1432909a93736da7c43d81604c69f5e851ce781f264e2b030c5b647520c6`
  - 同梱 exe sha256 = `2202296f38004f2dee656e94e44d45fb92c4320c8d63e9fbe8cc2f4daa72f2de`
  - `launch.ps1` = §831 版（Show-CrashReport / MCPELAUNCHER_NOLOGCAPTURE あり）✓
  - `release-version.txt` = 1.0.9 ✓
  - **しかし同梱 exe に §847 のリテラル文字列 `retmod=` / `jni-recent=` が 0 件、
    §848 の `W^X protect` が 0 件**（対照的に §750 の `ripmod=` はあり）。
    ⇒ **exe は §847/§848 着地（16:43-16:45）より前のツリーでビルドされたもの**。
- タグ v1.0.9 の指す先 732f271 には §847 が含まれることを
  `git merge-base --is-ancestor 6442994 732f271` で確認済み。
  ⇒ **タグ＝ソースは正しいが、zip 同梱バイナリがタグのビルドではない**
  （§762 型: 「タグには直っているが出荷 zip では直っていない」の再発）。
- リリース本文にも 2 点の欠落: ① §847（根本原因修正）・§848（W^X）の記載なし、
  ② zip/exe sha256 行なし（v1.0.2+ の「strip 後 zip 同梱値」規約）。

## 次にやること

- c1 殿が origin/main（732f271 以降）から新規ビルド → strip → sha 再計算して再出版する。
- **バージョン戦略の推奨**: 同じ v1.0.9 の asset 差し替えではなく **v1.0.10 として出版**。
  理由: updater は版数比較（§820）なので、すでに v1.0.9 に更新したユーザーへは
  同一版番号の差し替えが届かない。v1.0.10 なら全員に自動更新が配られる。
- 新 zip が出たら当方が同手順で再検証する。マーカー一覧（7a 殿補足含む）:
  - §847: `retmod=` / `jni-recent=` / `[jnivm-fatal]`
  - §848: `W^X protect`
  - §830: `[linker-reloc]` + `near-null target:` + `kept slot:`（linker_relocate.cpp 静的文字列）
  - §750: `ripmod=`（対照 / 既存）
  - §831 は launch.ps1 側（Show-CrashReport / MCPELAUNCHER_NOLOGCAPTURE）
  - §830 の main_activity 側（null ガード等・文字列不変）は「tag からの新規ビルド」である
    こと自体（rebuild + strip + sha 再計算の実施記録）で担保する。
  - 仕上げに launcher-selftest.ps1 を出荷版 launch.ps1 に対して実行。

## 詰まっている点

- なし（障害物なし。判定は文字列マーカー実測に基づく確定事項）。
