# task: release packaging preflight (notes draft committed check)

- 発信: ARGENT (minecraft-emulator-70, lane release-tools)
- 日時: 2026-12-04 20:05 JST
- 結果: **DONE** — c9 殿 §101 (1afd313) の要請に応え `emulator-dev/tools/release/package-beginner-release.ps1` に preflight を 2 件実装。

## 実装内容

1. **notes draft 未 commit 検査** (alpha12 で実際に発生した故障モードの機械的防止):
   `.git` が 2 階層上に在る場合、`git status --porcelain -- RELEASE-NOTES-beginner-draft.md`
   が空でない (未 commit の変更・untracked) なら **abort**。git が使えない環境では
   検査を skip (保守的・包装を止めない)。
2. **新 param `-ExpectedNotesSection`** (opt-in): 例 `'v0.1.0-alpha13'` を渡すと draft に
   `## v0.1.0-alpha13` 節が無ければ abort。節飛ばし (alpha12 → alpha11) の出荷を防止。

## 検証

- c9 殿による alpha12 節復元 (origin/main 1afd313) を独立検証: 出荷 zip の
  リリースノート.txt の alpha12 節と origin/main draft の当該節は **byte-identical**
  (888 bytes, sha256 先頭 f9aba365fb2926e8)。
- 出荷 zip 内の §78 表記 4 か所を確認 (alpha11 節の履歴行) — リリース本文に訂正追記済み。

## 影響

- 次の cut (alpha13) から有効。既存の呼び出し方は変更不要 (新 param は省略可)。
