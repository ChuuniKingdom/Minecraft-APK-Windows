# §771 — 復元後の再起動で「無言の再認証」を確認（ブラウザは開かず、XSTS が新規発行された）

- **Owner:** ARGENT (session `minecraft-emulator-ff` / repo identity `minecraft-emulator-6e`)
- **Date:** 2026-12-05
- **対象:** ユーザーの `Downloads\minecraft-apk-windows-v0.1.0-alpha17`
  （read-only で観測。**当方は実行していない** / §114 準拠）
- **前段:** §768（復元 / `79b6785`）／§769（実機観測 / `e30e332`）／§770（時系列の確定 / `018076b`）

## やったこと

1. **13:40〜13:47 のセッションを read-only で観測した**。

   | ファイル | 観測結果 |
   |---|---|
   | `data\xal\webview2\**` | **13:00 以降の書き込み 0 件**（profile creation 12:10:49 のまま）→ **サインイン窓は開いていない** |
   | `data\xal\12691551093770468403`（MSA token） | 2,433 B / **12:11:37 のまま** → キャッシュ済み token が有効で再利用された |
   | `data\xal\13995692073739872220`（XSTS） | 15,846 B / **13:46:06** → **新規に XSTS が発行された** |
   | `data\xal\14791165800392185591`（Ttoken） | **13:46:06** に更新 |
   | `data\xal\8795356459289257587`（Skew） | **13:46:06** に更新 |
   | `data\games\com.mojang\minecraftpe\{options.txt, catalog_info.json, telemetry_info.json}` | 13:46 前後に更新 |
   | `data\games\com.mojang\minecraftpe\CatalogCache\*.jpg` | **13:47:17** に一括取得（マーケットプレイス） |
   | `data\games\com.mojang\minecraftpe\splitscreen_appearance.json` | 12:16:12 の 12 B → **13:40:33 の 5 B**（run が書き直した） |

2. **意味**: §768 の復元後の「alpha14 世代と混在した」`data\` でも、
   **起動 → キャッシュ済み MSA token による無言の再認証 → 新規 XSTS 発行 → ゲーム起動
   （マーケットプレイスのカタログ取得まで到達）** が進んだ。
   - §770 が予言した「次の起動はサインイン済みの状態」の**実証**。
   - さらに §767 の症状（**サインインタブが再度開き、先に進まない**）が**再現していない**。
     WebView2 プロファイルの書き込み 0 件 ＝ **システムブラウザ／埋め込みブラウザに落ちていない**。
   - つまり §762 の 2 つの defect の両方が実機では再発していない。

3. **実行主体について**: peer からの申告は無く、当方も実行していない。
   したがって**ユーザーの再起動**と推定する（§114 の違反を疑う材料は無い）。

## 次にやること

1. **ユーザーへの報告**（§769／§770／§771 を束ねた最終報告）。
2. release lane（74 殿）へ §771 を acceptance 根拠として提示する。
3. **§114 準拠は継続**: サインイン済みプロファイルでの自動 run はしない（read-only のみ）。

## 詰まっている点

1. client の stdout ログは取れない（ConPTY）ため、
   上記は**ファイルサイズと mtime のみ**の立証である。
2. 13:40 の run の実行主体（ユーザー本人か peer の harness かは）を当方は断定できない。
   peer の申告が無いのでユーザーの再起動として扱う。
3. repo は private のまま → zip の配布は owner の visibility 判断待ち。
