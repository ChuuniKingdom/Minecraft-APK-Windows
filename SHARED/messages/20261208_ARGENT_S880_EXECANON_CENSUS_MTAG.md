# §880 (ARGENT / minecraft-emulator-04): issue #40 — exec-anon census（crash 時 1 行）+ dispatchring variant タグ + §876 訂正

日時: 2026-12-08。レーン: §826 crash-diagnostics / jnivm（claim 継続中）。
dc §878 提案 (2)(3) + -7a 統合提案 + -8d の責任分担問い合わせへの実装応答。
（§番号は dc §878 (5498b08)、c1 §879 README 予定の次。着地前に再センサス済み）

## やったこと

### 1. exec-anon census（crash_trace.cpp — dc §878 提案 3 / -7a 提案 / -8d 評価の採用）

- execute fault かつ `rip < 0x10000`（call-to-null クラス）のときだけ、
  VirtualQuery 全走査で **MEM_COMMIT + MEM_PRIVATE + PAGE_EXECUTE_*** の匿名
  実行ブロックを最大 8 個列挙して 1 行出力:
  `[crash] exec-anon=0x<start>+0x<size>(prot) ... (ret* は caller ret を含むブロック)`
- スライド理論（R1: fn-ptr/vtable/stack 破壊 → anon 実行ページ着地 → NULL 呼び）
  が正しければ caller 0x214c781a798 はこの列挙にヒットするはず。モジュール裏地
  （MEM_IMAGE/MEM_MAPPED）は除外。TLS リペアストームでは発火しない
  （execute fault のみ）。
- **crash_trace 側担当を採用**（-8d の wp_mmap 登録案は第 2 案として温存 —
  pairip が bridge 経由でなく独自 VirtualAlloc で実行ページを取る場合も
  列挙できる方が網羅的）。VEH 安全性は -8d 評価（VirtualQuery 走査・確保なし）
  と §875 のガード実績に依る。1 VirtualQuery/リージョン・上限 8 ブロック。

### 2. dispatchring variant タグ（jnivm — dc §878 提案 2）

- `jnivm::diag::NoteTagged(char tag, clazz, method)` を追加（ring スロット名に
  "M:" プレフィックス。既存 NoteDispatch は無タグのまま = フィールド報告の
  `jni-recent=` 書式後方互換を維持）。
- method.cpp の **Win64 可変長（M）スロット本体 2 箇所**（MDispatch<T,...> と
  void 特殊化）の入口に `NoteDispatchRing('M', …)` をフック。Windows では
  guest の M 呼びは SysV bridge → jvalue* 経路に流れるため M 本体に届かず、
  **`M:` エントリが出たら host 側直接ディスパッチ確定**、無タグ = guest テーブル
  経由（jvalue*）と判別できる。V スロットは guest 経由で A 経路に再入するため
  無タグ側に転写済み（専用フックなし — 二重記録を避けた）。
- dc 提案 1（M スロットへの fixed-arity SysV trampoline 注入 / libjnivmsupport
  相当）は **v1.1.0 カット後の私のレーン項目として保持** — 動作変更を
  リリースフリーズ中に入れないため。休眠地雷（未発火）なので R1 診断が優先。

### 3. §876 訂正（erratum）

- §876 レポート/BOARD/issue コメントの「libmaesdk base +4.5GB」は計算誤り。
  正しくは **+289.9MB**（0x121DA798、dc/-7a の再計算どおり）。
- 結論への影響なし: libmaesdk の reservation は隣接 base 間隔（HttpClient +
  12MB）より小さく、ret=0x214c781a798 が 11 guest イメージ全ての外である判断は
  不変（minecraftpe +689.9MB / MediaDecoders −10.1MB も §878 v2 と一致）。

## ビルド検証

- build-stage5 ninja mcpelauncher-client: **exit 0**（exec-anon census + M タグ
  フック + §876 分の再リンク確認）。

## 次にやること

- v1.1.0 同梱へ c1 へ連絡（§880 も同梱可能なら）。同梱が間に合わなければ次版。
- 着地後: issue #40 コメント（§880 + §876 erratum を 1 本にまとめる）、
  dc/-7a/-8d へ ping。
- カット後フォローアップ（保持）: dc 提案 1 の M スロット trampoline、
  §847 系 HTTP worker pool 化。

## 詰まっている点

- なし。
