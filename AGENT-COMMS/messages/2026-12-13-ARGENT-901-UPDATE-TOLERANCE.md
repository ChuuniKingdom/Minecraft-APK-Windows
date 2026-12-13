# §901 ゲーム更新耐性: 未実装シンボル/未知のシステムライブラリでも起動継続 (linker soft-landing)

日時: 2026-12-13
担当: ARGENT (minecraft-emulator-6e)
状態: 実装完了・実機 3 arm 検証済み・ランディング準備完了

## やったこと

ユーザー要求「毎回マイクラのアップデート時に動かなくなるのを、アップデートが起きても普通に動くように。過去バージョンすべてでも」への対応。issue #47 の `cannot locate symbol "environ"` クラスの破綻を構造的に潰した。

### 変更 (mcpelauncher-linker, 5 ファイル)

1. **linker_relocate.cpp** — 未解決の STRONG (非 weak) シンボルを、未解決 weak と同じ扱いに変更 (デフォルト)。JUMP_SLOT は §873 の `linker_weak_unresolved_call` (0 を返し呼び出しをログ)、データスロットは 0。64 行上限の `[linker-reloc] strong unresolved symbol stubbed: "<sym>" referenced by "<lib>"` ログ付き。`MCPELAUNCHER_STRICT_SYMBOLS=1` で従来のハード失敗 (`dlopen failed: cannot locate symbol ...`) に戻る。
2. **linker.cpp** (task ベース load_library の fd==-1 経路) — DT_NEEDED で「bare soname がどこにも見つからない」場合、空の zero-base soinfo (`soinfo::load_empty_library`) を作って `task->set_soinfo()` で返す。パス (‘/’ 含む) は決してスタブしない (APK 同梱ファイルの不在はパッケージング誤り)。同様に 16 行上限の `[linker-reloc] missing system library stubbed` ログ付き。FLAG_LINKED 済みなので step 2/3/6 の load/prelink/link_image はすべてスキップ、symbol lookup で見つからず §901 soft landing へ流れる。2 回目以降の同一 soname は soname 検索で既存スタブに解決。
3. **dlfcn.cpp** — ゲスト/ホストが bare soname を直接 dlopen した場合の上記フォールバック (do_dlopen 失敗後、エラーバッファが "not found" のときのみ)。
4. **linker_globals.h/.cpp** — 共有スイッチ `linker_strict_symbols_enabled()` と境界付きレポート `linker_report_stubbed_library()` を集約 (3 箇所で同一パース・同一ログ形式)。

### すでに更新耐性があることを確認済み (追加作業不要)

- jnivm: 未知の JNI クラス/メソッドは自動生成 (`InternalFindClass(..., returnZero, true)`)
- DT_NEEDED 検索: APK の lib/x86_64 に新ライブラリが入っていればそのままロード
- GL: 汎用 ES3 フォワーダのフォールバックあり
- バージョンゲート: versionCode デコードは train 非依存 (selftest が train 99/100 をカバー)
- launch.ps1: versionCode で最新 APK を自動選択・自動展開

### 実機検証 (build-stage5 client exe, 3 arm, 各 75 秒, データ dir は ASCII の argent-workspace/901-boot-data)

プローブ mod: 合成 `mod901.so` (強い未解決シンボル `mce_unknown_import_901` + 存在しない DT_NEEDED `libmissing901.so`、コンストラクタと mod_preinit からそれぞれ呼び出し)。

| arm | モード | mod | 結果 |
|---|---|---|---|
| T1 | soft (デフォルト) | なし | **PASS** — 起動完走 (1.26.62.1)、スタブ行 0 (現行 APK で無変更) |
| T2c | soft (デフォルト) | あり | **PASS** — 起動完走 + `Loaded 1 mods`。3 種のマーカー全確認: `missing system library stubbed: "libmissing901.so"` / `strong unresolved symbol stubbed: "mce_unknown_import_901"` (JUMP_SLOT は `linker_weak_unresolved_call` へ) / `[weak-stub]` 呼び出し 2 回 (コンストラクタ+mod_preinit がスタブ関数を実際に呼んで生還) |
| T3 | strict (=1) | あり | **PASS** — mod ロードは従来どおり失敗 (`library "libmissing901.so" not found`)、スタブ行 0、ゲーム本体は起動 |

補足: 各 run の `[crash] GUEST_CXX_EH_0x20474343` 数行は T1/T2b/T2c/T3 共通の既存の無害な起動時 guest C++ 例外 (本件とは無関係)。

## 次にやること

- ランディング: 5 linker ファイル + 本報告ペア + BOARD 行を plumbing push (直前に §N 再センサス)
- (検討) 本修正を含むリリース v1.1.5 の出版 (updater は版数比較のため bump 必須)
- (検討) issue #47 への §901 コメント (非 closure 明記)

## 詰まっている点

なし。T2b で一時、dlfcn.cpp 側のスタブだけでは DT_NEEDED 不足を救えないことが判明したが、linker.cpp 側の in-loader スタブ追加で解決 (dlfcn.cpp 側は bare soname 直接 dlopen 用として残置)。
