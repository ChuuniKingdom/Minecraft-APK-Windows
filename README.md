# Minecraft-APK-Windows

Windows x64 上で Android 版 Minecraft PE (Bedrock Edition) APK を動作させるための
移植／互換レイヤー・プロジェクトです。

Android 向けにビルドされた Minecraft PE のバイナリ（`libminecraftpe.so` ほか 9 本の
guest ライブラリ）を、Windows ネイティブのプロセス上でロードして実行するための
互換環境を実装します。upstream が Linux / Android を前提にしていた部分を、Win32 へ置き換える
という方針の移植です。

> **このリポジトリには Mojang の著作物（APK・展開済みゲームデータ）は含まれません。**
> 実行に必要なものは `apks/` と `emulator-dev/android-root/` に置く想定で、
> どちらも `.gitignore` により追跡対象外です。

---

## 現在の状態

| 項目 | 状態 |
|---|---|
| Stage 5 client のビルド | ✅ **475/475 ターゲット成功**（MSYS2 CLANG64 / Ninja / Release）。**clean clone から再現**を最新 2026-12-01 18:31 JST に origin `f1cb692` で実測（`FETCH-OK` → 475/475 → `STAGE5_SONAR_OK` → `ACCEPT_OK`。`2c56b97` 15:09 JST / `50c0b86` 14:50 JST / `cf3452e` 12:5x JST でも PASS） |
| 外部依存 bootstrap | ✅ **clean clone から再現** — 13 依存を固定 commit で取得し、移植 patch 6 本を自動適用（`FETCH-OK`） |
| guest ライブラリのロード | ✅ `libminecraftpe.so` ほか 9 本をロード可 |
| `android_main` 起動 | ✅ 到達 |
| activity 起動（`APP_CMD_RESUME` = cmd 11） | ✅ **解決** — 2026-12-01 01:24 JST 以降、3 回の独立実測で timeout 不在 |
| guest GL/GLES3 の SysV forwarder | ✅ **解決** — 欠落 75 個を型付き trampoline で実装。`No SysV forwarder` 警告 0 件 |
| host GL context | ✅ desktop GL **4.6 core**（NVIDIA 621.40）— `window_glfw.cpp` の version ladder |
| guest 描画 (1 frame) | ✅ **A1 PASS**（NIMBUS acc22/acc23 — Minecraft のローディング画面を実描画。CINDER 殿が pixel 解析で 4 run × 112 枚を確認し、進捗バーの塗り幅 **157/395 px = 39.7%** で完全一致＝デスクトップを撮った偽陽性ではない） |
| guest の進行 | ✅ **main menu 到達**（2026-12-02）— loading 39% で停止しなくなった。39% 直後に guest が exit 134 で死ぬ自己和が 2 つ: **(a) port の `api_setjmp` が guest の 88-byte bionic `jmp_buf` へ 104 bytes を書いて stack canary（`env+96` = `[rbp-0x30]`）を 0 で潰していた**（guest 自身の `__stack_chk_fail` → fortify abort。libpng の PNG 書き込み関数 `libminecraftpe.so+0x13217c20` が該当。commit `7bdba5a` で修正）+ **(b) port 側 fake-JNI の `JMethodID::STATIC` flag 欠落と store listener の未チェック呼び出し**（shared tree の 59 件 + null guard 入りで解消）。実測: acceptance harness `acc-cinder-setjmp-fix.*` / `acc-argus-rel-v001.*` で **A1-A6 全て PASS**、画面は Minecraft の main menu。**release `v0.1.0-alpha1` として公開済み**。**同じ内容が `origin/main`（`03f9f34`）に着地**し、packaged asset を再検証した **`v0.1.0-alpha3`** として公開（下記「リリース」節） |
| CoHTML license 検証 | ✅ **解決** — **port 側の JNI 登録漏れ**が真因で commit `f70ec8c` で修正。NIMBUS acc16 で **A6 = PASS**、`nullDeref` = **0 件**（前: license error 1 / null 参照で終端） |
| Xbox Live (XAL) 初期化 | ✅ **解決** — guest の `XalInitialize` を in-place で stub し、`Xal::Exception` による abort を解消（NIMBUS acc12: guest abort 0 件）。**2026-12-03 に既定を反転** — `MCPELAUNCHER_XBL_GUEST_XAL` 未設定または `=1` では **stub せず guest 自身の XAL スタックを初期化**します（MSA エラーコードも upstream 値に統一） |
| Microsoft サインイン（Sign in ボタン） | ✅ **port 側チェーンは実測済み**（2026-12-03）— `Sign in` → sisu 200（694 B `MsaOauthRedirect`）→ **アプリ内の埋め込み WebView2 ウィンドウが開き、Microsoft sign-in ページを表示** → redirect URL を `urlOperationSucceeded` で guest へ返す。**`v1.0.2` 以降はブラウザを一切開かず、埋め込み窓で自動受理・自動完了**（URL コピペ不要）。**出荷 zip の release 配置でも全段実測**（`arg-proto-rel7` / §57: https 52 件すべて `ret=0`、`ret=77` 0 件、exit 0）。**2026-12-05 完了**: ユーザーが `v0.1.0-alpha17` を自分の PC で実行し、**本物の MSA ログインで MSA/XSTS トークンを取得 → The Hive 3PP に参加**（`recentlyPlayed` に `{"displayName":"The Hive 3PP"}`）まで確認済み（§769 / §773 で証拠の有効性を再確認）。サインインはアプリ内ウィンドウで完結し URL のコピペは不要（§120 §757 §758 §761 §762）。**残*: データ dir のパスが非 ASCII の場合のみ起動時に guest が abort する既知の P1 不具合（issue #42） |
| guest GL import table の ABI | ✅ **解決**（2026-12-03、commit `8508e19`）— `libGLESv2.so` の 166 エントリを **guest ABI（SysV）型付き forwarder** で解決。旧来は Win64 の生ポインタを渡していて引数が 1 レジスタずれ、`nvoglv64.dll` の FBO 呼び出しで AV。修正後は 100 秒で draw 88,000 / present 5,800 / **GL error 0 件**、AV 0 件 |
| guest 入力 | ✅ **A3 PASS / A4 PASS** — 入力が window に届き、guest が反応（`post-input diff=87-98%`、release asset の再検証でも同傾向） |

### リリース（2026-12-22 時点 — 最新は **`v1.1.8`**）

#### 初めての方へ（3 ステップ起動）

> **⬇ ダウンロード**: **`v1.1.8`**（下の「現在の推奨」節に詳細。**2026-12-22 公開・正規リリース**）
> https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.8
> → asset **`minecraft-apk-windows-v1.1.8.zip`** をダウンロード
> （旧バージョンは版数規約により公開後に削除しています。更新は起動時の自動更新か最新 zip で行ってください）
>
> ※ 展開後は **3 ステップだけ**。ターミナル／コマンドプロンプト操作は **不要** です。

1. zip をすべて解凍（右クリック →「すべて展開」）
2. 正規に入手した Android 版 Minecraft の **.apk を `apk/` フォルダに入れる**
3. **`Minecraft-Windows.bat` をダブルクリック**

- 初回だけ APK の展開で時間がかかります（**SSD なら 15 秒前後**、HDD では数分かかる場合があります。
  進捗バーが出ます）。`game/` に自動展開し、2 回目以降は自動スキップ、APK を入れ替えたら
  自動で展開し直します。
- データ（ワールド・設定）は `data/` フォルダに保存されます。
- DLL はすべて同梱（llvm-objdump で依存閉包 19+ 個を自動収集・`dllclosure.py` で検証済み）なので、
  追加インストールは不要です。
- 解凍先フォルダ名に **空白や日本語が入っていてもそのまま動きます**（実測済み:
  `テスト 初学者` のようなパスで展開・起動ともに EXIT=0）。
  ⚠️ ただし **データ dir（`data/`）のパスが非 ASCII の場合のみ、起動時に guest が
  abort する既知の P1 不具合があります**（issue #42 / exit 134 / XNNPACK cpuinfo。
  ASCII なパスでは起きません）。日本語フォルダに展開したときは `data/` の置き場所
  だけ ASCII 名のディレクトリにするのが安全です。
  **※ これは `v0.1.0-alpha17` までの条件です。`v0.1.0-alpha18` では修正済みです（`origin/main` では §780 で修正済み）**
  （argv を UTF-8 正規化し、fake procfs を wide API で書き出す）。日本語 / ① /
  U+FFFD を含む data dir の 4 arm で **abort 0 件**を実測済みで、**v0.1.0-alpha18 に同梱済み**です。
- この形の zip は `emulator-dev/tools/release/package-beginner-release.ps1` で作れます
  （exe の strip と同梱物の検算込み）。

#### 配布ワールド・アドオンの入れ方（`mods` フォルダ・ダブルクリック対応）

配布されているワールド / アドオン（`.mcworld` / `.mctemplate` / `.mcpack` / `.mcaddon`）は、
**zip 展開先の `mods` フォルダに入れてゲームを起動するだけ**で取り込まれます
（起動前に `launch.ps1` が自動処理。issue #43）:

- 新しく入れたファイル → `data\games\com.mojang\` 配下（`minecraftWorlds` / `resource_packs` /
  `behavior_packs` / `skin_packs` / `world_templates`）へ自動展開
- 前回もあったファイル → 内容（sha256）が同じなら何もしない（冪等）
- **同じ名前のまま中身を入れ替えたファイル → 自動更新**（旧バージョンのフォルダを削除して
  新しい内容を再取り込み。issue #45）
- 前回から消えたファイル → 自動アンインストール（取り込んだフォルダを削除。
  対応付けは `data\pack-imports.json` に記録し、各インストール先にも
  `.mcpe-import-meta.json` マーカーを書き込むため、**状態ファイルを失っても
  アンインストールは機能し続けます**。削除先は `games\com.mojang` 配下に限定していて、
  そこ以外のパスは拒否します）

`.mcworld` 等を**ダブルクリック**で取り込みたい場合は、同梱の
`register-pack-handler.bat` を 1 回実行してください（HKCU にユーザー単位の
関連付けを登録・管理者権限不要。`unregister-pack-handler.bat` で解除）。
ダブルクリックすると `mods` に取り込み、ゲームを起動するか確認します。
手順の詳細は zip 同梱の `README-はじめにお読みください.txt` の
「配布ワールド・アドオンの入れ方」を参照（実装: `emulator-dev/tools/release/pack-importer.ps1`、
自己テスト: `pack-importer-selftest.ps1` 50 checks）。

#### 自動更新（新しいリリースの検知と `はい/いいえ` 更新）

`Minecraft-Windows.bat` 起動時に GitHub の最新リリースをチェックし、現在より
新しいバージョンが公開されていれば

```
新しいリリースがあります: v1.0.6 -> v1.0.7
更新しますか？ [はい/いいえ]
```

と聞きます（issue #44）。**`はい`**（空入力 / `y` も可）で最新版をダウンロードして
ランチャー本体を差し替え、終わると自動で再起動します。**`いいえ`** でそのまま起動。
オフライン・タイムアウト（10 秒）・API 失敗のときは黙ってそのまま起動します。
検知は `/releases?per_page=10` の一覧から最新安定版を自前比較で選ぶ方式で
（v1.0.8 / §820）、公開直後の `/releases/latest` ポインタの遅延に引きずられません。
**※ v1.0.5 までのインストールには updater が同梱されていないため、自動更新は動きません
（最初の 1 回だけ最新版の手動ダウンロードが必要です）。**

- **保持されるもの**: ワールド・設定（`data\`）、APK（`apk\`）、展開済みゲーム（`game\`）、
  `mods\` フォルダ、`backup\`。差し替わるのはランチャー本体（exe・DLL・スクリプト）だけ
- **ロールバック**: 更新直前のランチャーは `backup\prev-release\` に保存されます。
  `launch.ps1 -RollbackRelease` で戻せます
- **止めたいとき**: `updater.ps1` を削除（または `-NoUpdate` パラメータ / 環境変数
  `MCPELAUNCHER_NOUPDATE=1`）
- **バージョンの記録**: zip 内の `release-version.txt`（更新後に書き換わる。無い場合は
  updater 同梱開始バージョンを基準にする）

実装: `emulator-dev/tools/release/updater.ps1`（`launch.ps1` の step 6.4 フック /
`-ReleaseVersion` 付き `package-beginner-release.ps1` で同梱）、
自己テスト: `updater-selftest.ps1` 46 checks（オフライン / canned JSON で実ネットワーク不要）。

> ⚠️ **公開済みの alpha1 / alpha3 の asset は「開発者向け」です。** 中身は
> `mcpelauncher-client.exe` と MSYS2 runtime DLL 一式のみで、APK を `apk/` に入れるだけで
> 動く `Minecraft-Windows.bat` は **含まれていません**（`emulator-dev/tools/release/` が
> alpha1 の tag `49909b2` にはまだ存在しないためです）。
> 上の 3 ステップは **`v1.0.4`（および `v1.0.3`・`v1.0.2`・`v1.0.1`）の初学者 zip** の使い方です（ZIP の中に
> `README-はじめにお読みください.txt` が入っています）。
> 根拠: `AGENT-COMMS/messages/20261202-ARGENT-BEGINNER-ZIP-E2E-VERIFIED.md`（§25）

#### 現在の推奨: **`v1.1.8`**（2026-12-22 公開・正規リリース — チャットへのクリップボード貼り付け修正）

> **⬇ ダウンロード**: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.8
> → asset **`minecraft-apk-windows-v1.1.8.zip`**（9,849,600 B / 46 エントリ /
> zip sha256 `5469cf18099deef43b16998ffb38f5380520352804828824f49c5237fdbb7ce4`、
> exe sha256 `9ce7624055f9575f098bbe71a06bd9f9fb33634953d0e18fe86c67e9239f829f`（zip 同梱・strip 後））
> **チャットにクリップボードを貼り付けられない問題を修正**: ゲスト側 TextBox は Android の
> ClipboardManager ではなくホストの JNI メソッド `MainActivity.getClipboardText()` で
> プラットフォームのクリップボードを読んでいますが、ホスト側実装が空文字列を返すスタブのままでした
> （コピー方向の `setClipboard` は実装済みだったため「コピーはできる・貼り付けはできない」という症状に）。
> 修正: CF_UNICODETEXT → UTF-8 変換で実クリップボードを読む実装に置き換え（他プログラムが
> クリップボードを掴んでいる場合のリトライ付き）。
> 検証: ビルド 16/16 PASS・シンボル確認済み・ハーネス 75 秒起動テスト PASS（[crash] 9 本は §906 既知の
> 無害ベースラインと同一）。※ チャット画面内での実貼り付けは自動化されておらず、手動確認をお願いします。

> **直前の正規リリース**: `v1.1.7`（2026-12-13 公開 — クラッシュ根本修正（api_munmap）+ フレンド追加の固まり対策）

#### v1.1.7 （2026-12-13 公開 — クラッシュ根本修正（api_munmap）+ フレンド追加の固まり対策）

> **⬇ ダウンロード**: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.7
> → asset **`minecraft-apk-windows-v1.1.7.zip`**（9,846,512 B / 46 エントリ /
> zip sha256 `130a4d072635401065fcd8c38efcaac717efd263bbde960518086aab38af2173`、
> exe sha256 `182dcb75bfbdb28ce9a1dc5b49ea669f89560c3712f349c60d9a771befe18fb9`（zip 同梱・strip 後））
> **クラッシュの根本原因を確定・修正**: ゲスト側 `api_munmap` が `VirtualFree(addr, 0, MEM_RELEASE)` で
> **サイズを無視して VirtualAlloc 予約全域を解放**しており、ゲスト mimalloc がアラインメント確保の頭／尾を
> munmap で切り捨てるたびに生存中の中央メモリを吹き飛ばしていました（クラッシュダンプ 5/6 が示す
> libMallocRedirect.so 内セグメントヘッダ書き込み AV の原因）。修正: リージョン登録 + 部分解放は
> MEM_DECOMMIT + 全域カバー時のみ MEM_RELEASE。単体テスト 27/27 PASS。
> さらに致命的フォルトが報告予算に隠れて記録されない問題も修正（遠位データ AV = 今回のクラッシュ形を予算外フルダンプ）。
> **フレンド追加が完了しない問題（#50/#51）**: 固まったリクエストを 90 秒で検知し、スタックダンプ（原因特定用）+
> 「追加できませんでした」を返す監視を追加。**根本修正は次版**（スタックダンプ解析後）。フレンド追加を試みた際の
> `logs\run-*.log` を issue へ貼っていただけると進みます。
> 検証: ハーネス 75 秒 = HTTP 231/231 parity（v1.1.6 と同一）・`[http-stuck]` 発火なし。

> **直前の正規リリース**: `v1.1.6`（2026-12-13 公開 — クラッシュ診断の強化 + FS ベース修復の拡張）

#### v1.1.6 （2026-12-13 公開 — クラッシュ診断の強化 + FS ベース修復の拡張：致命的フォルトを必ずログに記録）

> **⬇ ダウンロード**: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.6
> → asset **`minecraft-apk-windows-v1.1.6.zip`**（9,839,355 B / 46 エントリ /
> zip sha256 `0356dd4fcf0fff8f970f8bf268cf4535aa2dd70f9b47e7841e75800d7f0db0fa`、
> exe sha256 `71ea635c1e2c5532e0ce7730cde13f09b9c067fa6360b2adc0de5a7ed4055f81`（zip 同梱・strip 後））
> **これまでの問題**: 残差クラッシュ（issue #47 系）では例外ハンドラが同じ種類のフォルトを何度も修復した後、
> 報告予算が尽きて「further crashes are counted only」と表示され、その後の致命的フォルトの形状がログに
> 残らないままプロセスが死亡していました（#50/#51 の実機ログで確認・v1.1.4/v1.1.5 同一シグネチャ）。
> **修正**: ①未処理例外フィルタ追加 — 予算切れ・quiet を無視して致命的フォルトを必ずフルダンプ
> ②FS ベース修復の拡張 — ゲストが誤った TCB を公開したケースも修復（診断ログ `[guest-tcb] fs base repair` 8 行上限）。
> **重要**: 残差クラッシュ（#47）の完全修正ではありません。致命的フォルトの形状が確定するまでの**診断強化リリース**です
> （形状は v1.1.7 で確定・根本修正済み。§905 参照）。
> 実機 2 ラン（各 75 秒）: AV 0 件・FS canary 全リダイレクト・36000 draws / errors 0。

> **直前の正規リリース**: `v1.1.5`（2026-12-13 公開 — 「Minecraft の更新のたびに動かなくなる」を構造的修正）

#### v1.1.5 （2026-12-13 公開 — 「Minecraft の更新のたびに動かなくなる」を構造的に修正：未実装シンボル/ライブラリでも起動継続）

> **⬇ ダウンロード**: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.5
> → asset **`minecraft-apk-windows-v1.1.5.zip`**（9,838,238 B /
> zip sha256 `61e01853741e2f7f7331d837fa03c53374df613349ba6575a548277eb06be1c8`、
> exe sha256 `ce6707798f38d77e7c8b2763ea27b0da6063bccab81ea15e4ab102c682e4b493`（zip 同梱・strip 後））
> **これまでの仕組み**: 新しい Minecraft バージョンが必要とする「このポートが未実装のシンボルやライブラリ」が 1 個でもあると
> ロード全体が失敗し起動できませんでした（issue #47 の `environ` 等はすべてこの一点）。
> **修正**: 未実装シンボルは 0 を返す安全なスタブを据えて起動継続（何をスタブしたかは `[linker-reloc]` ログに記録）＋
> 未知のシステムライブラリも空のスタブで続行＋`MCPELAUNCHER_STRICT_SYMBOLS=1` で従来の厳格動作に復帰。
> **代償**: スタブ化された機能は動作しない可能性があります（起動は継続・ログに未実装の名前が残るので個別実装を追加）。
> 以前動いていたバージョンの動作は変更なし（実機 3 arm で確認）。
> **既知の残存課題は v1.1.4 から変わらず**（起動後の非決定的クラッシュ＝issue #47 系は非 closure。詳細はリリースノート参照）。

> **直前の正規リリース**: `v1.1.4`（2026-12-13 公開 — 「起動するが非常に遅い」を修正・stdout ログ詰まり）

#### v1.1.4 （2026-12-13 公開 — 「起動するが非常に遅い」を修正：stdout ログ詰まり）

> **⬇ ダウンロード**: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.4
> → asset **`minecraft-apk-windows-v1.1.4.zip`**（9,837,284 B / 46 エントリ /
> zip sha256 `c1b890a2eb2d811ed9d635f1794aa458418b5c7357e235ab0f3260d0d2049e57`、
> exe sha256 `0165f9d2b3ff899accab7c6e00ba25aa1dd880ef9234a420b361b3b1707f515e`（zip 同梱・strip 後））
> **原因を確定**: ゲームが毎秒数千行出すデバッグログを起動用スクリプトが 1 行ずつ画面描画していたため、
> 流しきれが詰まるとゲーム本体まで一緒に停止していました（実測: 通信が集中する場面で 10 秒あたり 600 回 → 109 回＝毎秒 11 回まで処理低下）。
> **修正**: 既定で Info 以上のログだけ記録（詳細は環境変数 MCPELAUNCHER_LOG_LEVEL=debug）＋ゲーム内ログ出力の非同期化
> ＋起動用スクリプトの 64 行まとめ書き＋二重解放検知テーブルの 64 分割。修正後は同じ負荷でも毎秒 60 回を維持（実測・配布形状 E2E 50〜67fps）。
> **既知の残存課題は v1.1.3 から変わらず**（起動後の非決定的クラッシュ＝issue #47 系は非 closure。修正により速くなった分、
> 同一クラッシュ時点へは早く到達します。詳細はリリースノート参照）。

> **直前の正規リリース**: `v1.1.3`（2026-12-10 公開 — issue #47 対策第 2 弾・残存クラッシュ原因確定・pure-leak 修正・メモリ代償あり）

#### v1.1.3 （2026-12-10 公開 — issue #47 対策第 2 弾：起動後 6～90 秒の残存クラッシュ（0xC0000374）の原因確定・修正）

> **⬇ ダウンロード**: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.3
> → asset **`minecraft-apk-windows-v1.1.3.zip`**（9,831,263 B / 46 エントリ /
> zip sha256 `53e0812b7a31937bb74f8a56cad64deb39beb5dd60657105d0c6ae6d1bf9638c`、
> exe sha256 `bb2e8561306c320758f2bf67077308b6b178e60402949f9ce790d7d0f0e37dcf`（zip 同梱・strip 後））
> 公開後に publish 往復で sha 一致確認済み。**v1.1.2 の残存クラッシュ（0xC0000374）の原因を確定**: ホスト側（Windows 側ランチャー）とゲーム内部の 2 経路が同じメモリブロックを競合解放する race（順番どおりの二重解放は従来ガードで防げるが µs 窓の競合は防げなかった）。
> **修正: ゲースト経路は自分で確保していないブロックを解放しない**（解放をホスト側に一本化）。
> **1.26.70.3 実機: 120 秒間の連続稼働を確認**（v1.1.2 は 6～90 秒でクラッシュ）。
> **代償: 起動直後のメモリコミットが約 4GB → 約 14GB に増加**（物理使用は約 1.4GB 前後。8GB 積載などページファイルが小さい環境では起動に失敗する可能性・16GB 積輍推奨）。起動 2 時間以上の長時間プレイは未検証。診断は `excdata=` 行を追加。
> **v1.0.5 までのインストールには updater が無く自動更新は効きません**（v1.0.6 以降の
> ユーザーは起動時に「更新しますか？」で更新可能。v1.0.5 までの方は上の「初めての方へ」の
> 手順で zip を手動展開してください）
>
> **直前の正規リリース**: `v1.1.2`（2026-12-09 公開 — issue #47 対策第 1 弾・原因 3 件修正・1.26.70.3 メインループ到達）
#### v1.1.2 （2026-12-09 公開 — issue #47 対策第 1 弾：起動しない原因 3 件の修正 + 1.26.70.3 がメインループまで進行）

> **⬇ ダウンロード**: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.2
> → asset **`minecraft-apk-windows-v1.1.2.zip`**（9,826,947 B / 46 エントリ /
> zip sha256 `580bf8fdf56563988953a74a00e615eeada0b5a91de5388ccd8dbd15987f0d19`、
> exe sha256 `3874bc4ee08a6062c06c584916215d4092ee4b834a0c5c28501fe35aa4982166`（zip 同梱・strip 後））
> 公開済み・publish 往復で sha 一致確認済み。**issue #47（1.26.70.3 で起動直後にクラッシュ）の対策**:
> ① 新版が必要とするシンボル 6 種の実装、② environ 登録方式を Android の意味論に修正
> （同梱 mimalloc 系アロケータの環境変数直接読みに対応）、③ dlsym(RTLD_NEXT) 常在 NULL 化の
> 修正 + free/realloc 所有権ガード（`[shim-free]` 行）。**1.26.70.3 実機: 起動直後クラッシュ →
> エンジン初期化 → メインループ（tick）→ ネット認証フローまで進行**を確認。**完全動作には至っておらず**
> 起動後の残存クラッシュ（0xC0000374）を追跡中（次リリースで継続）。診断は `excinfo=` 行を追加、
> `GUEST_CXX_EH_0x20474343` 行はゲーム内部の C++ 例外（正常）なので報告不要。
> **v1.0.5 までのインストールには updater が無く自動更新は効きません**（v1.0.6 以降の
> ユーザーは起動時に「更新しますか？」で更新可能。v1.0.5 までの方は上の「初めての方へ」の
> 手順で zip を手動展開してください）
>
> **直前の正規リリース**: `v1.1.1`（2026-12-08 公開 — クラッシュ診断の追加強化）
> https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.1
> → asset **`minecraft-apk-windows-v1.1.1.zip`**（9,824,596 B / 46 エントリ /
> zip sha256 `a9b14fff4c9ff044f7d2a1775e0ddf2678c1fc35803145b25d6a85fd01542b1b`）
>
> **さらに前の正規リリース**: `v1.1.0`（2026-12-08 公開 — W^X 保護の第 2 弾 + クラッシュ原因クラスの無害化 + 診断の強化）
> https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.1.0
> → asset **`minecraft-apk-windows-v1.1.0.zip`**（9,822,923 B / 46 エントリ /
> zip sha256 `d2223307488fc8a24bba657edc8be06ff042d975c7b5076213e26779e7acfd37`）
>
> **さらに前の正規リリース**: `v1.0.6`（2026-12-07 公開）
> https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.6
> → asset **`minecraft-apk-windows-v1.0.6.zip`**（9,819,971 B / 46 エントリ /
> https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.5
> → asset **`minecraft-apk-windows-v1.0.5.zip`**（9,814,061 B / 44 エントリ /
> zip sha256 `ed94afa2bdcdb146211a4ad97279710c88cbbdc4dfca324a314a682306dc45bd`）
>
> **α系列最新**: `v0.1.0-alpha18`（2026-12-05 公開）
> https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha18
> → asset **`minecraft-apk-windows-v0.1.0-alpha18.zip`**
> （9,805,528 B / 39 エントリ / sha256 `d016fb4228f7afe4ce342c03035de97e74f00279bd60c438c5fadd370ee1dd29`）

**alpha18 で直したこと**: alpha17 でも起こりうる「戻り URL の取りこぼし」を 3 件修正しました（§779 §780 §782）。
- Microsoft のサインイン最初のページは、実際のログイン画面を**小さなポップアップ**として開いてから自分自身を閉じることがあります。alpha17 ではその「メインの窓が自分で閉じた」を「サインイン終了」とみなし、ポップアップの中で続いていたログインごと閉じてしまい、最後の戻り URL を受け取れない場合がありました → メイン窓が自分で閉じてもポップアップがまだ開いていれば、窓は閉じずにサインインを続けます（戻り URL が届くか、ポップアップが全部閉じたら自動で閉じます）
- ログインページはポップアップを繰り返し開きますが、ホストする上限が 4 だったため、実際にログイン中のポップアップが新しいポップアップのたびに閉じられていました → 上限を 16 に引き上げ、ホストに失敗したときは 1 回リトライするようにしました
- Windows のプロトコル経由の受け取り口に渡すファイルのパスが相対パスだったため、ブラウザ側の作業フォルダ次第で「別の場所に書かれて読まれない」場合がありました → 絶対パスで受け渡すようにしました
- **画面の見た目は alpha14〜alpha17 と同じ**です（アプリ内のサインイン窓のまま）
なっています。alpha16 ではその「タブが閉じただけ」を「サインイン全体が終わった」と
誤判定し、メインのサインイン窓まで閉じてしまう。此外、戻り URL の判定が「先頭一致」
だったため、サインインページ自身の authorize URL（`redirect_uri` に `ms-xal-…://auth`
を含む）までキャンセルされ、ページが読み込めないことがありました。alpha17 では
**タブ単体の終了とメイン窓の終了を区別**し、**戻り URL そのものだけ**を受けるよう
判定を限定しました（§762 / 新規 `xal_redirect.cpp`）。**画面は alpha14–alpha16 と同じ**です。

**同梱物**: `mcpelauncher-client.exe` / `bridge.so` / `bridge-libc.so` /
`WebView2Loader.dll` / MSYS2 runtime DLL 一式 / `cacert.pem` /
`reset-to-offline.ps1`（オフライン復帰・issue #32）/ `setup-firewall.bat` /
`run-with-nettrace.bat`（調査用）/ `Minecraft-Windows.bat` / `apk-manager.ps1` /
`launch.ps1`（`-Offline` / `-OfflineMenu` 対応・§782）/ `リリースノート.txt` / `README-はじめにお読みください.txt`。

**⚠️ 初回起動時の注意**: 新しいフォルダへ展開して初めて起動したとき、「Windows セキュリティ」の
ファイヤーウォール許可ダイアログが出たら **必ず「アクセスを許可する」を押してください**。
未回答のままだと画面全体を覆うオーバーレイが出て、サインイン画面のボタンが一切
クリックできなくなります（§769）。

**✅ 実機での確認（2026-12-05）**: ユーザーが `v0.1.0-alpha17` を自分の PC で実行し、
**本物の Microsoft アカウントでサインイン → MSA/XSTS トークンの取得 → The Hive 3PP に
参加**（`recentlyPlayed` に `{"displayName":"The Hive 3PP"}`）まで確認済み（§769 / §773 で
証拠の有効性を再確認）。issue #30 の「本物の MSA ログイン 1 本」はこれで完了しました。
**`v0.1.0-alpha18` は alpha17 のサインイン修正を継承し、戻り URL 取りこぼし 3 件を追加修正済み。**

#### alpha13 → alpha18 の主な変更（差分だけ）

| 版 | 公開 (JST) | 主な内容 | zip sha256 |
|---|---|---|---|
| **`v1.1.8`** | **2026-12-22** | **チャットへのクリップボード貼り付けを修正（§907）**：チャット入力欄への Ctrl+V 貼り付けが空になる問題。ゲスト TextBox は Android の ClipboardManager を使わずホスト JNI `MainActivity.getClipboardText()` でクリップボードを読む（ゲスト lib 内に ClipboardManager 参照 0・getClipboardText 文字列参照 1 が唯一の読み取り経路）が、ホスト実装が空文字を返すスタブのままだった（コピー方向の `setClipboard` は実装済み→「コピー可・貼り付け不可」の症状）。修正: `OpenClipboard`→`GetClipboardData(CF_UNICODETEXT)`→UTF-8 変換の実装に置換（他プログラムが掴んでいる場合 20ms×10 リトライ）。検証: ビルド 16/16 PASS・`_ZN12MainActivity16getClipboardTextEv` リンク確認・ハーネス 75 秒起動テスト PASS（[crash] 9 本 = §906 既知無害ベースラインと同一）。**チャット画面内の実貼り付けは手動確認が必要（自動化なし・正直記載）** | `5469cf18099deef43b16998ffb38f5380520352804828824f49c5237fdbb7ce4` (exe: `9ce7624055f9575f098bbe71a06bd9f9fb33634953d0e18fe86c67e9239f829f`、zip 同梱・strip 後） |
| **`v1.1.7`** | **2026-12-13** | **クラッシュ根本修正（api_munmap 範囲尊重解放・§905）+ フレンド追加の固まり対策**：v1.1.6 クラッシュ（#47 系）の根本原因を確定 — ゲスト `api_munmap` が `MEM_RELEASE` で長さを無視して VirtualAlloc 予約全域を解放し、mimalloc のアラインメント頭／尾トリムのたびに生存中の中央コミットメモリを破壊（ダンプ 5/6 の libMallocRedirect.so 内セグメントヘッダ書き込み AV）。修正: リージョン登録 + 部分解放 `MEM_DECOMMIT` + 全域カバー時のみ `MEM_RELEASE`・単体テスト 27/27 PASS。加えて (1) 遠位データ AV を構造的フォルトとして予算外フルダンプ（自己上限 16） (2) フレンド追加 POST（#50/#51・9 開始/0 完了・タイムアウト不発火）への監視 — 90 秒固まり検出でスレッドダンプ ≤2 回 + `OnRequestFailed` 1 回 dispatch（`MCPELAUNCHER_HTTP_STUCK_SECONDS`）。検証: ハーネス 75 秒 231/231 parity・`[http-stuck]` 発火なし。**フレンド追加は根本修正は次版（スタックダンプ解析後）** | `130a4d072635401065fcd8c38efcaac717efd263bbde960518086aab38af2173` (exe: `182dcb75bfbdb28ce9a1dc5b49ea669f89560c3712f349c60d9a771befe18fb9`、zip 同梱・strip 後） |
| **`v1.1.6`** | **2026-12-13** | **クラッシュ診断の強化 + FS ベース修復の拡張（§903）**：#50/#51 のユーザー実機フルログ解析で残差クラッシュ（issue #47 系）の死因経路を特定 — guest TLS `fs:0x8` 読み出しフォルト（APK 同梱 libMallocRedirect の mimalloc 内部・観測 4 クラッシュ オフセットはすべて同一命令）を VEH が 60 回修復した後、報告予算切れで致命的一撃が未記録のまま死亡（v1.1.4/v1.1.5 同一シグネチャで §901 は無関係）。修正 2 件: (1) `SetUnhandledExceptionFilter` で予算切れ・quiet を無視して致命的フォルトを必ずフルダンプ（次回クラッシュ報告から死因の形がログに残る）(2) `fs_repair_handler` が「発行済み TCB と異なる FS ベース」も修復（外部ベース修復は 8 行上限の診断ログ付き）。実機 2 ラン（各 75 秒）: AV 0・canary 全リダイレクト・36000 draws / errors 0・外部ベース修復の発火なし。**残差クラッシュ（#47）は非 closure — 診断強化リリース** | `0356dd4fcf0fff8f970f8bf268cf4535aa2dd70f9b47e7841e75800d7f0db0fa` (exe: `71ea635c1e2c5532e0ce7730cde13f09b9c067fa6360b2adc0de5a7ed4055f81`、zip 同梱・strip 後） |
| **`v1.1.5`** | **2026-12-13** | **「Minecraft の更新のたびに動かなくなる」を構造的に修正（§901）**：これまで未実装のシンボル/ライブラリが 1 個あるだけでロード全体が失敗し起動不能（issue #47 の `environ`・以前の `glBindRenderbuffer` はこの一点）。修正: (1) 未解決 strong シンボルを weak 扱いに — JUMP_SLOT は §873 の `linker_weak_unresolved_call`（0 返却・名前付きログ `[linker-reloc]`・64 行上限）/データスロットは 0 (2) 存在しない bare-soname DT_NEEDED を空 zero-base soinfo でスタブ（linker.cpp fd==-1 経路 + dlfcn.cpp 直接 dlopen 用・16 行上限）(3) `MCPELAUNCHER_STRICT_SYMBOLS=1` で従来のハード失敗に復帰。実機 3 arm（各 75 秒）: 現行 APK 無変更（スタブ 0）/壊したテスト mod ロード成功・3 種マーカー確認/厳格モード従来エラー再現。**スタブ化機能は「何もしない」の代償を正直記載・残存クラッシュ（issue #47 系）は非 closure 不変** | `61e01853741e2f7f7331d837fa03c53374df613349ba6575a548277eb06be1c8` (exe: `ce6707798f38d77e7c8b2763ea27b0da6063bccab81ea15e4ab102c682e4b493`、zip 同梱・strip 後） |
| **`v1.1.4`** | **2026-12-13** | **「起動するが非常に遅い」を修正（stdout ログ詰まり / §899）**：ユーザー実機ログ（77,023 行）で原因確定 — 毎秒 1,000〜2,500 行の Debug ログ（[JNIVM] 等）を配布 launch.ps1 が 1 行ずつ Write-Host＋保存し、パイプ満杯で全ログスレッド（UI スレッド含む）が fflush 停止 → 処理 60/秒→4〜30/秒に崩落。実機 A/B で配布形状のみ 197 行でドレイン停止を再現（ファイル直/WriteLine なら 60fps 維持）。修正: (1) 既定 Info 以上にゲート（MCPELAUNCHER_LOG_LEVEL・フォーマット前除去）(2) ログ非同期リング（4096 行 drop-oldest・[crash] は stderr 同期のまま全保存）(3) launch.ps1 64 行バッチ（launcher-selftest 16/16 PASS）(4) トリップワイヤ 64 シャード化＋aligned 走査 fast-empty（§896 race ガードは温存）。検証: debug 全量 72,142 行/60 秒を流しきり 60fps 維持・配布 E2E 50〜67fps 持続・3 プローブ 3/3 フルウィンドウ生存。**残存クラッシュ（issue #47 系）は不変・非 closure**（E2E 33 秒死はユーザー v1.1.3 ログと完全同型 signature — 等速化により同一クラッシュ時点へ早着） | `c1b890a2eb2d811ed9d635f1794aa458418b5c7357e235ab0f3260d0d2049e57` (exe: `0165f9d2b3ff899accab7c6e00ba25aa1dd880ef9234a420b361b3b1707f515e`、zip 同梱・strip 後） |
| **`v1.1.3`** | **2026-12-10** | **起動後の残存クラッシュ（0xC0000374）の原因確定と修正（issue #47 / §896）**：主因 = host×guest のクロスパス二重解放 race（excdata class 2・size 1744・heapstate-test で sequential 二重解放は安全・validate→free の µs 窓のみ致命）。解放 3 戦略を実機比較しすべて死亡を証明（即時 free ～2 分・park+HeapValidate evict ～5-10 秒・park+header スナップショット ～10-38 秒）→ **pure-leak（ゲースト経路は自分で確保していないブロックを解放しない）が唯一の生存解**として出荷。**1.26.70.3 実機: 120 秒間の連続稼働**（v1.1.2 は 6～90 秒死）。**代償: 起動時メモリコミット約 4GB→約14GB（物理約1.4GB・8GB 積輍機は注意）**。診断に `excdata=` 行追加。受入 A1-A6 全 PASS（従来 APK の動作変更なし）。tag = ビルドコミット一致（cb4550d） | `53e0812b7a31937bb74f8a56cad64deb39beb5dd60657105d0c6ae6d1bf9638c` (exe: `bb2e8561306c320758f2bf67077308b6b178e60402949f9ce790d7d0f0e37dcf`、zip 同梱・strip 後） |
| **`v1.1.2`** | **2026-12-09** | **最新版 APK（1.26.70.3）対応の前進（issue #47 / §891 §892 §893）**：① 1.26.70.3 が必要とするシンボル 6 種の実装（mlock/munlock・pthread_exit・sendmsg/recvmmsg/sendmmsg・__pread64_chk・AAsset_openFileDescriptor64）。② environ 登録方式を Android の意味論に修正（同梱 mimalloc 系アロケータの環境変数直接読み対応）。③ dlsym(RTLD_NEXT) 常在 NULL 化の二重欠陥修正（ゲスト caller PC 伝播 + second-chance soinfo 走査）+ free/realloc 所有権ガード（`[shim-free]`）。**1.26.70.3 実機: 起動直後クラッシュ → エンジン初期化 → メインループ → ネット認証まで進行**（残存 0xC0000374 を追跡中・次リリースで継続）。診断に `excinfo=` 行追加・`GUEST_CXX_EH_0x20474343`（ゲスト C++ 例外・正常）タグ化。tag = ビルドコミット一致（9604952） | `580bf8fdf56563988953a74a00e615eeada0b5a91de5388ccd8dbd15987f0d19` (exe: `3874bc4ee08a6062c06c584916215d4092ee4b834a0c5c28501fe35aa4982166`、zip 同梱・strip 後) |
| **`v1.1.1`** | **2026-12-08** | **クラッシュ診断の追加強化（issue #40 / §880）**：① クラッシュ時の匿名実行ページ列挙 `[crash] exec-anon=` — v1.0.10 実機再発の caller（0x214c781a798）が匿名メモリ指しだったため、次回の報告で正体特定まで進む。② `jni-recent=` に host 直接ディスパッチの `M:` タグ。**動作変更はなし**（診断出力の追加のみ）。tag = ビルドコミット一致（833811c）で出版（§884 プロセス提案の実施） | `a9b14fff4c9ff044f7d2a1775e0ddf2678c1fc35803145b25d6a85fd01542b1b` (exe: `c0dc23189dbcd7996f42439b7dfa506eee19e6272ad5b441d5488ab3630cf82f`、zip 同梱・strip 後) |
| **`v1.1.0`** | **2026-12-08** | **W^X 保護の第 2 弾（relro / GOT / vtable）+ 未解決シンボル呼び出しの無害化 + 診断の強化（issue #40 / §852 §875 §876 §877）**：① guest .text 保護（v1.0.10）に加え、リンク後の書き込み禁止領域（relro）と関数ポインタテーブル（GOT・vtable）も実行中は書き込み禁止（キルスイッチ `MCPELAUNCHER_WX_PROTECT=0`）。② この環境で解決されない weak 未解決 JUMP_SLOT（TLS ラッパ 9 箇所）の GOT 0 書き込みをやめ、名前付きログ付きスタブ（`[weak-stub]` 行）に置換 — 実機再発（`rip=0x0`/`acc=8`）と一致する呼び出し経路を無害化。③ `[crash]` 行の `ripmod=` が guest .so 内を `guest:<so名>+0x<オフセット>` で解決、execute fault でスタック 8 語走査 `ret-chain=` と `prot=`/`ab=` を出力。正常ロードでも `[linker-reloc]` 監査（zero write ×9 / stubbed ×9）が出る | `d2223307488fc8a24bba657edc8be06ff042d975c7b5076213e26779e7acfd37` (exe: `8ef7c12726e448b4e7b119753bee4282834881566aec7985a13375778736db3a`、zip 同梱・strip 後) |
| **`v1.0.10`** | **2026-12-08** | **クラッシュ原因候補の修正 4 件 + 報告の自動収集（issue #40 / §847 §848 §844 §837 §830 §831 §829）**：① JNI 環境（JNIEnv）の寿命バグ修正 — 通信ワーカー detach 時に guest が保持した JNIEnv の関数テーブルを破壊する経路（execute fault `fault=0xe1` の最有力原因候補、実機 Android 互換の寿命管理へ）。② ゲストコードセグメントの W^X 復活 — 実行中ずっと書き込み可能だった guest .text を保護（不正な書き込みは書き込み時点で fault する。キルスイッチ `MCPELAUNCHER_WX_PROTECT=0`）。③ WebSocket ワーカー UAF 修正（RTA 通信ワーカーが生ポインタ `this` を capture）。④ HTTP nativeRead/nativeWrite の戻り値 clamp。ランチャーは起動ログを `logs\run-*.log` に全文保存し、異常終了時には `[crash]` 行を含む報告用テキストをクリップボードへ自動コピー（`logs\crash-report-*.txt`）。execute fault 時の `[crash]` 行に `caller ret=` / `jni-recent=` を追加 | `69eba35102b32600f16de248d68c6c0df392d76e7c540ec7384b6bce98526d35` (exe: `6f7d8d201da73d6b61a40cf1b5b946b4ed371ba9e83cf26e44d82f6cc996a820`、zip 同梱・strip 後) |
| **`v1.0.8`** | **2026-12-07** | **更新チェックの信頼性向上（issue #44 / §820）**：`/releases/latest` ポインタ（公開直後数分は旧版を指す遅延を実測）に依存せず `/releases?per_page=10` の一覧から draft / prerelease を除く最新安定版を自前比較で選択。API タイムアウト 5 秒 → 10 秒。README / リリースノートに「v1.0.5 までのインストールには updater が無く自動更新が効かない」注意書きを追加。ゲーム本体（exe）は v1.0.4 以降同一 | `ec2c15387c64c76372cd89a60c037a25dd20718bb0fbe0fde4f84d6b0413a451` (exe: `757ec3677d00ec09ed6d2b45f0d8830e546e2bd6eb71fb4c00f1204ca763430b`、v1.0.4 と同一) |
| **`v1.0.7`** | **2026-12-07** | **mods 上書き自動更新 + 確実なアンインストール（issue #45 / §818）**：同名ファイルの入れ替えを sha256 判定して自動更新、各インストール先の `.mcpe-import-meta.json` マーカー掃引で状態ファイル喪失後も削除が機能、state 自己修復・手動コピー統合。8.3 短パスでの自滅修正。ゲーム本体（exe）は v1.0.4 以降同一 | `04b5b3cfd6797f4cfd0c929e26c11c86e779da01776ab5336e3085b1595f5fbf` (exe: `757ec3677d00ec09ed6d2b45f0d8830e546e2bd6eb71fb4c00f1204ca763430b`、v1.0.4 と同一) |
| **`v1.0.6`** | **2026-12-07** | **自動更新（issue #44 / §816）**：起動時に GitHub の最新リリースをチェックし、新しいバージョンがあれば「更新しますか？ [はい/いいえ]」で更新。**はい**でランチャー本体を差し替え（ワールド・設定・APK・mods・backup は保持）、終わったら自動再起動。オフライン時は黙って起動。ロールバックは `launch.ps1 -RollbackRelease`（`backup\prev-release\`）。停止は updater.ps1 削除。ゲーム本体（exe）は v1.0.4 / v1.0.5 と同一 | `61113a0892c60ebd58448bded06759731feef43416bd521c21afd6b8f7b4055a` (exe: `757ec3677d00ec09ed6d2b45f0d8830e546e2bd6eb71fb4c00f1204ca763430b`、v1.0.4 と同一) |
| **`v1.0.5`** | **2026-12-07** | **配布ワールド・アドオンの自動取り込み（issue #43 / §814）**：zip 展開先の **`mods` フォルダ**に `.mcworld` / `.mctemplate` / `.mcpack` / `.mcaddon` を入れて起動すると、起動前に自動取り込み。前からあったファイルは無変更（冪等）、前回から消えたファイルは**自動アンインストール**（対応付けは `data\pack-imports.json`、削除先は `games\com.mojang` 配下に限定）。**ダブルクリック対応**（`register-pack-handler.bat` で HKCU 関連付け・管理者権限不要）。ゲーム本体（exe）は v1.0.4 と同一 | `ed94afa2bdcdb146211a4ad97279710c88cbbdc4dfca324a314a682306dc45bd` (exe: `757ec3677d00ec09ed6d2b45f0d8830e546e2bd6eb71fb4c00f1204ca763430b`、v1.0.4 と同一) |
| `v0.1.0-alpha13` | 2026-12-04 19:43 | `setsockopt`/`getsockopt` の定数翻訳を修正 → **The Hive などの外部サーバーへの参加が通る**（§110）。`setup-firewall.bat` / `run-with-nettrace.bat` を同梱 | `d43b908d8b8a850a1868e0fd3463778fc1a6df7b254806397b7e322aeb854f5e` |
| `v0.1.0-alpha14` | 2026-12-04 23:31 | **サインインがアプリ内の窓で完結**（コピペ不要・§120）。issue #40 の HTTP リクエスト UAF によるクラッシュを修正（§750）。`reset-to-offline.ps1` を同梱（§753） | `8fc6ec7bdfb7ced4d1cc7eb63d4bbfdbdb246f5c574bad4d7783f2ea50cadbfa` |
| `v0.1.0-alpha15` | 2026-12-05 05:21 | サインイン窓の中身が Microsoft のログイン画面として正しく動くよう修正（Edge UA・§757）。遷移をログに記録 | `9a493402ede971243aa691c78c13e1c0df755a92e4e65f5c44c20b1bc109b37e` |
| `v0.1.0-alpha16` | 2026-12-05 09:50 | pop-up（新しいタブ）をアプリ内のウィンドウとしてホスト（§758）。`ms-xal-…` スキームを Windows 側にも登録。**CP932（日本語）パスでも埋め込みサインインが起動**（§761） | `e8e6a7803e9ebb711c3d032e2b95aa8bddeec13c9829996cea8f01c6cabefa81` |
| `v0.1.0-alpha17` | 2026-12-05 11:22 | **タブ単体の終了とメイン窓の終了を区別**＋**戻り URL の判定を完全一致に限定**（§762）。alpha16 で残っていた「サインインが進まない」を修正 | `888e70ff6b91003cc56c2a4ae87b3eaf0cae284d51fba2f26a07bf4724d81266` |
| `v0.1.0-alpha18` | 2026-12-05 15:20 | **戻り URL 取りこぼし 3 件を修正**（§779 §780 §782）：メイン窓が自己終了してもポップアップが残っていれば継続／ポップアップ上限 4→16 ＋リトライ／inbox 絶対パス化。**画面は alpha14〜alpha17 と同一** | `d016fb4228f7afe4ce342c03035de97e74f00279bd60c438c5fadd370ee1dd29` |
| **`v1.0.1`** | **2026-12-06** | **埋め込みサインインが自動完了**（§796 §798）：診断ログ＋失敗時ダイアログ追加／第2レグ目 ms-xal リダイレクト受理修正。v1.0.0（alpha18＋フォールバック刷新）の全機能を継承。実機で「完璧」確認済み（§801） | `d68c59e7505c53df074bf7fd6a9fbc090a5a05207b28a28e0967b87c2cb82a54` (exe: `00afb022d7ab46c0e190c06b3eb88fd0b846d9bee3452ea23cefc77b731d428f`) |
| **`v1.0.2`** | **2026-12-06** | **ブラウザ fallback を廃止、埋め込み窓のみに一本化**（§803）：WebView2 必須化、ブラウザ fallback とそのダイアログ（T-SIGNIN-UI-001 刷新含む）を削除。xal_redirect.cpp（inbox 受付口）は埋め込み経路の一部として残す。v1.0.1 の全機能（診断ログ §796・第2レグ目 ms-xal 受理修正 §798・自動完了・alpha18 同等）を継承 | `9a207251e3edbf93721899ee4322da039f04a9beaf4387447cfbb9fe5f4ee0e1` (exe: `885d135914e4b7ba4e9c55a01de25a99db6fd7d96f02f93d8652662ea82e28eb`) |
| **`v1.0.3`** | **2026-12-06** | **クラッシュハンドラ自身が落ちる問題を修正（issue #40 / §811）**：実行フォールト（`acc=8`）では命令バイトを読まないようにし、v1.0.2 まで `[crash]` 行がハンドラ内部のアドレス（`rip=mcpelauncher-client.exe+0x1e894f fault=0xe1 acc=0`）を表示していた問題を解消。次回の再発時は本当の落ち場所（`acc=8`）が出力される。v1.0.2 の全機能を継承 | `e96ec6898c8264dd5f48fd92a470176f246b82047a5c44192c965bc183813df1` (exe: `8fed6380b4779df2d31293c64e0c699e18267da1a36088c4a6168ff02a9ac26c`) |
| **`v1.0.4`** | **2026-12-06** | **サインイン窓を × で閉じても「完了しませんでした」ダイアログを出さない（§809）**：埋め込みサインインの窓を途中で × ボタンで閉じても「埋め込みサインインが完了しませんでした / WebView2 ランタイムがインストールされているか確認してください」が出ていた問題を修正。ユーザーが自分で閉じた場合はダイアログを出さずに静かに終了する（「WebView2 ランタイム」の案内は実際に埋め込み窓を起動できなかった場合だけ出る）。v1.0.3 の全機能を継承 | `0d8c0a317499cf4d14efc7304cc661dbe0747293dc39d8952da4164343226bc8` (exe: `757ec3677d00ec09ed6d2b45f0d8830e546e2bd6eb71fb4c00f1204ca763430b`) |

#### 未解決の既知の不具合（2026-12-06 時点）

| issue | 優先度 | 内容 |
|---|---|---|
| [#42](https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/42) | **P1** | **データ dir のパスが非 ASCII の場合、起動時に guest が abort する**（exit 134 / `XNNPACK cpuinfo_get_packages_count called before cpuinfo is initialized`）。ASCII なパスでは起きません。**`v0.1.0-alpha18` で修正済み**（§780：argv を UTF-8 正規化し、fake procfs を wide API で書き出し。日本語 / ① / U+FFFD の 4 arm で abort 0 件を実測） |
| [#40](https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/40) | — | プレイ中に終了コード -1073741819。alpha14 で HTTP リクエストの lifetime bug を修正済み（§750）。v1.0.3 でクラッシュハンドラ自身の二次障害を修正（§811）。根本原因は**未解決**。2026-12-08 にユーザー実機 v1.0.10 で再発し、待ち望んでいた `acc=8` の `[crash]` 行（`rip=0x0` ヌル実行ジャンプ・`caller ret=` ヒープ指し）を取得 — 各レーンで解析中。2026-12-08、同型クラッシュ経路の構造的修正を **`v1.0.10` で同梱出荷**: **JNI 環境（JNIEnv）の寿命バグ** — 通信ワーカー detach 時に guest 保持の JNIEnv 関数テーブルを破壊する経路（execute fault の最有力原因候補・§847）/ **websocket ワーカーの UAF** — guest がソケット張り替え中に解放済みオブジェクトへ dispatch する経路（§844）/ **HTTP ボディ読みの guest 制御値 clamp** — nativeRead の -1 が `(size_t)-1` として curl へ返る経路（§837）/ **guest 境界の null ガード群 + リンカ near-null reloc 監査**（§830）/ **ゲストコードセグメントの W^X 復活** — 不正な書き込みが書き込み時点で fault する（§848、キルスイッチ `MCPELAUNCHER_WX_PROTECT=0`）。**ランチャーは起動ログを `logs\run-*.log` に全文保存し、異常終了時には `[crash]` 行を含むレポートをクリップボードへ自動コピーする**（`logs\crash-report-*.txt` にも保存）。再発時は貼り付けるだけ。**2026-12-08 に `v1.1.0` を出荷**: 実機再発データと一致する呼び出し経路（weak 未解決 JUMP_SLOT の GOT NULL 呼び出し・TLS ラッパ 9 スロット）を名前付きスタブで無害化（§877）、relro/GOT/vtable も書き込み保護（§852）。診断も強化（`ripmod=guest:` §875 / `ret-chain=`・`prot=`・`ab=` §876）。**根本原因の確定は v1.1.0 の新 `[crash]` 行が揃った時点で再検証**。同日、診断追加版 **`v1.1.1`** も出荷（`exec-anon=` 匿名実行ページ列挙 + `M:` host 直接ディスパッチタグ・動作変更なし §880） |

※ issue [#32](https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/32)（Xbox Live
ユーザー無しでメインメニュー (A) が無効）は **§778 でクローズ済み**です。
- `reset-to-offline.ps1` は **alpha14 以降の zip に同梱済み**（オフライン復帰。操作は
  すべて可逆で、`options.txt.bak-*` と `minecraftWorlds.offline-backup-*` が残ります）。
- 起動時の**自動**オフライン誘導は **§782 で `launch.ps1 -Offline` / `-OfflineMenu`**
  として追加済み（`offline-menu.ps1`。サインイン済みなら通常起動）。**`v0.1.0-alpha18` に同梱済み**。

- tag: **`v1.0.4`**— **正規リリース**（v1.0.3 + **サインイン窓を × で閉じたときの警告ダイアログを廃止（§809）**：埋め込みサインインを途中で × ボタンで閉じると「埋め込みサインインが完了しませんでした / WebView2 ランタイムがインストールされているか確認してください」が出ていた問題を修正。ユーザーが自分で閉じた場合はダイアログを出さずに静かに終了する。v1.0.3 の全機能を継承）。**公開済み (2026-12-06)**）
  - asset: **`minecraft-apk-windows-v1.0.4.zip`**（GitHub Releases に配置済み）
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.4
- tag: **`v1.0.3`**— **正規リリース**（v1.0.2 + **クラッシュハンドラ自身が落ちる問題を修正（issue #40 / §811）**：実行フォールト（`acc=8`）では命令バイトを読まないようにし、v1.0.2 まで `[crash]` 行がハンドラ内部のアドレス（`rip=mcpelauncher-client.exe+0x1e894f fault=0xe1 acc=0`）を表示していた問題を解消。次回の再発時は本当の落ち場所（`acc=8`）が出力される。v1.0.2 の全機能を継承）。**公開済み (2026-12-06)**）
  - asset: **`minecraft-apk-windows-v1.0.3.zip`**（GitHub Releases に配置済み）
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.3
- tag: **`v1.0.2`**— **正規リリース**（v1.0.1 + **ブラウザ fallback を廃止し埋め込み窓のみに一本化**（§803）：WebView2 必須化、ブラウザ fallback とそのダイアログ（T-SIGNIN-UI-001 刷新含む）を削除。xal_redirect.cpp（inbox 受付口）は埋め込み経路の一部として残す。v1.0.1 の全機能（診断ログ §796・第2レグ目 ms-xal 受理修正 §798・自動完了・alpha18 同等）を継承）。**公開済み (2026-12-06)**）
  - asset: **`minecraft-apk-windows-v1.0.2.zip`**（GitHub Releases に配置済み）
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.2

- tag: **`v1.0.1`**— **正規リリース**（v1.0.0 + 埋め込みサインインの自動完了：診断ログ＋失敗時ダイアログ（§796）、第2レグ目 ms-xal リダイレクト受理修正（§798）。**公開済み (2026-12-06)**）
  - asset: **`minecraft-apk-windows-v1.0.1.zip`**（GitHub Releases に配置済み）
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.1

- tag: **`v1.0.0`**— **直前の正規リリース**（alpha18 + サインイン用フォールバックダイアログの刷新（T-SIGNIN-UI-001）。**公開済み (2026-12-06)**）
  - asset: **`minecraft-apk-windows-v1.0.0.zip`**（GitHub Releases に配置済み）
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v1.0.0

- tag: **`v0.1.0-alpha1`**（commit `49909b2`）— Minecraft の main menu まで到達する最初の build
- asset: **`minecraft-apk-windows-v0.1.0-alpha1.zip`**（9.6 MB）
  - `mcpelauncher-client.exe` / `bridge.so` / `bridge-libc.so` / MSYS2 runtime DLL 一式 /
    `mcpelauncher-pe-stack-patch.exe` / `README.txt` / `NOTICE.txt`
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha1
- 起動（初学者向け）: 上記「初めての方へ」のとおり `Minecraft-Windows.bat`（APK を `apk/` フォルダに
  入れてダブルクリック。`launch.ps1` が `game/` への展開と起動を自動化）
- 起動（上級者向け）: 展開先フォルダで `mcpelauncher-client.exe --game-dir <展開済みゲームツリー> --data-dir <データdir>`
  （または作業フォルダをゲームツリーにして `mcpelauncher-client.exe` を起動。`README.txt` に詳細。
  `setup-game-data.ps1` が APK → game ツリーの生成を代行）
- **Mojang / Xbox Game Studios の著作物（APK・展開済みゲームデータ）は本リポジトリにも asset にも含まれません。**
  `apks/` と `emulator-dev/android-root/` を自前で配置してください（README 冒頭の注意書きどおり）。
- 検証: `emulator-dev/tools/acceptance/acceptance-run.ps1 -Method print`（A1-A6 PASS、main menu 描画、
  AV 0 件 / canary smash 0 件 / TLS fs base storm 0 件、入力に反応）
- 既知の残課題（この release でも未解決）: Microsoft アカウント sign-in（"Failed to login" / Mooshroom、
  Marketplace・Realms はロック）、音声（host の FMOD を同梱していないため SDL3 backend にフォールバックし無音）、
  WebView / Play Integrity の完了コールバック。
- ユーザー実測（2026-12-02、issue #30）: 起動画面は 2 系統ある。**(A)**「Play / Settings / Marketplace / Sign in」
  が出る main menu から Play を押すと sign-in（Failed to login / Mooshroom）で停止しプレイ不可。**(B)**
  「Get started / Open main menu」が出る画面から開始すると **sign-in なしで実際にプレイできる**（ユーザー確認）。
  ⇒ sign-in 経路の blocker は #30 だが、(B) は token 無しでも進むので、次は (A) と (B) の差分（到達画面・account/profile/local state）を切り分ける。
- **VOLTA2 殿の独立検証（2026-12-02 15:2x JST）**: 公開 zip を GitHub API から download し、展開後の exe（sha256 `3d6421a380b3afabf5251d009aea17ba7080a3d5779d06f5a4e79f363a7467f5`）を acceptance harness（`-Method print`、75 秒上限）で実行 -> **A1〜A6 全て PASS**（draw 88,000 / present 4,200 / **入力への反応 post-input diff 88.4%** / 生存 75 秒 / **access violation 0 件** / **stack-canary smash 0 件** / 実 guest abort 0 / `fsFaults=0` / CoHTML license OK）。画面は **Minecraft の 3D world**（progress bar 39% ではない）。証拠の print capture は **2026-12-04 の公開準備時にこの release から削除済み**（Mojang 由来の画面著作物を含むため。画像に個人の識別子はありません）。
  - 別の独立 build（origin/main `7bdba5a` + worktree / exe sha256 `855a1bd5...`）でも同結論（A1〜A6 PASS / draw 100,000 / present 5,200 / diff 86.4% / 生存 90 秒 / AV 0 / canary smash 0）。
  - 39% 停止の真因: (1) `api_setjmp` が 88 byte の bionic `jmp_buf` に 104 byte を書いて guest の stack canary を潰していた（-> guest 自身の stack check 失敗で exit 134。commit `7bdba5a`）(2) JNI SysV 可変長 walker の `L` 取り違えと起動経路の JNI 契約の穴（snapshot `49909b2`）。
  - 留保: 公開 zip の exe は shared worktree ビルドのため **tag からの bit 再現性は未担保**（同一ソースの別ビルドで sha256 が異なる）。また `fsFaults=0` は下限値（印字行が 0 件というだけ）で、storm 消滅の証明には verbose run での再計測が必要。
- 追加 release（ARGENT）: **`v0.1.0-mcpe-menu`**（commit `16d401b`、branch `release/mcpe-menu-2026-12-02`）—
  39% で停止せず Minecraft の main menu に到達する build。
  - asset: **`mcpelauncher-client-win64-16d401b.zip`**（2.79 MB / sha256 `9d5154f2f16436c6893e88fb3c33708f9d1f532d4cfce972d4cefea57d85af88`）
    （`mcpelauncher-client.exe` sha256 `2d5a4e47e783ba37061b7653ad3429323449753e2f43bf5f91b95ead402e5067`、
    `mcpelauncher-pe-stack-patch.exe` / `bridge.so` / `bridge-libc.so` / `README.txt` を同棚）
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-mcpe-menu
  - 検証: `acc-arg-rel-rc1.*`（print capture、A1–A6 PASS、main menu 描画、AV 0 件 / canary smash 0 件 /
    TLS fs base storm 0 件、入力に反応 post-input diff 90%、client exit code 0）
  - 既知の残課題: alpha1 と共通（Microsoft アカウント sign-in / 音声 /
    WebView・Play Integrity の完了コールバック）+ `Missing native symbol (JniSupport): 2`、
    hook 候補 30 件・導入 0 件（issue #25）、Play Integrity は issue #30。
- 追加 release（ARGENT）: **`v0.1.0-alpha2`**（commit `5731b6a`、base = alpha1 `49909b2`、
  branch `release/screen-open-2026-12-02-alpha2`）— **store listener fallback のみ**（3 ファイル）の source release。
  - **asset 0 個（source only）**：バイナリを DL する場合は上の `v0.1.0-alpha3` を使う
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha2
  - 同じ 3 ファイルは `origin/main`（`03f9f34` → `aa03c57`）に **byte-identical** で着地済み
    （main 着地用の別 PR は不要。PR#29 は superseded 可）
  - 検証（自分の差分部分）: acceptance `argent-atfix15`（print capture、A1–A6 PASS、
    **t=6.3s で Minecraft タイトル画面 → t=57.4s で GAME MODE（Survival / Creative）画面**、
    AV 0 件 / canary smash 0 件、HTTP 200（discovery・openid-configuration・keys）、
    進捗バーは読み込み完遂で画面から消滅 = 39% 固定は解消）
- `v0.1.0-alpha3`（commit `03f9f34` = `origin/main`、tag `v0.1.0-alpha3`）—
  **peer の delta を `origin/main` に着地した版**（`api_setjmp` の canary 修正 + store listener fallback +
  JNI descriptor 59 件 + HTTP null ガード + varlist walker 修正 + fortify 診断）。
  `origin/main` の `net.cpp` / `fake_looper.cpp`（ARGENT の opt-in 計装 arm）は巻き戻していません。
  - asset: **`minecraft-apk-windows-v0.1.0-alpha3.zip`**（9,632,791 B /
    sha256 `2c3c1ef21f6c2638b154758baa9efc259c9775d16f57ae0187c9a8a30026c13e`、
    `mcpelauncher-client.exe` sha256 `b119576c8a3719a7c89bfcfd6b7eddec36b21718f5a1b4084e1a03cca6c32534`）
    — exe + MSYS2 runtime DLL 一式 + `bridge.so` / `bridge-libc.so` /
    `mcpelauncher-pe-stack-patch.exe` / `README.txt` / `NOTICE.txt`
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha3
  - 検証: **この zip を展開してから実行**して `acc-cinder-alpha3-asset.*`
    （A1–A6 **PASS**、A4 post-input diff **88.9%**、draws 74000 / presents 2400、`fsFaults=0`、
    AV 0 件 / canary smash 0 件、ウィンドウ `Minecraft` 736x519）
  - 添付の証跡: 画面キャプチャ 2 枚（main menu / `Microsoft account / Connecting...`）は
    **2026-12-04 の公開準備時にこの release から削除済み**（Mojang 由来の画面著作物を含むため）。
    観測内容自体に個人の識別子はありません。数値の証跡は上記 acceptance 実測値参照。
  - 既知の残課題: 下節「次の blocker」の (A) / (B) の差（Microsoft サインイン / WebView / 音声）。
- **従来推奨（最新版は上の `v0.1.0-alpha18`）: `v0.1.0-alpha7`**（tag `v0.1.0-alpha7`、origin/main `6bc7850` からの release ビルド —
  **サインインのリダイレクトが自動でクライアントに戻ります**（Windows の `ms-xal-…://` プロトコルハンドラを
  登録。ブラウザで MSA ログインして「続行」を押すと、URL をコピペしなくてもダイアログが自動で受理して閉じ、
  `urlOperationSucceeded` → トークン交換まで進む）＋ **alpha6 の CA バンドル同梱**。
  §54/§56/§57）— 初学者向け beginner zip（alpha6 と同じ 32 エントリ）。
  - asset: **`minecraft-apk-windows-v0.1.0-alpha7.zip`**（9,597,931 B /
    sha256 `a8b3cf0da359e71f8cf828fef65c19e8e7d5bb971dbe544097554088cd6fca1e`、asset id 826257976 /
    release id 467438902。API から再ダウンロードして byte 一致を確認済み）
    `mcpelauncher-client.exe` sha256 `b0f7117ebbc0139257cbf85eb116dfa5d9c6fc207f3f5e6ff8a81f1f27de45be`（stripped, 7,899,136 B）
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha7
  - **⚠ alpha6 を使っていて、ブラウザの「続行」の後に「このリンクを開くアプリがありません」/
    Microsoft Store の「このアプリをインストールしますか？」画面になる場合**: alpha6 の exe には
    **`ms-xal-…://` の protocol handler が入っていません**（`xal_redirect.cpp` が alpha6 の tag
    `0e7b40e` に存在しないため。handler の 3 commit `9d8857d` / `69fcc98` / `2012942` は
    alpha6 の**後**に着地しています）。Windows が URL の受け手を見つけられず Store の案内になります。
    **この症状なら alpha7（上の zip）に更新してください。**
  - **alpha6 との差分**: 同梱の `README-はじめにお読みください.txt` だけを更新（サインイン手順を実測どおりに /
    `cacert.pem` 抜け〈解凍漏れ〉時の復旧手順を追加）。**他 31 エントリは alpha6 と同じ exe・DLL・`cacert.pem`**。
  - **サインイン実測（この出荷 zip を展開した exe を release 配置で実行、`arg-proto-rel7` / §57）**:
    `Sign in`（client 座標 27,375）→ sisu **200** → 既定ブラウザ起動 → 「Microsoft sign-in」ダイアログ
    （prefix `ms-xal-0000000048183522://auth`）→ **protocol handler が shell 経由でリダイレクトを受信** →
    inbox → ダイアログが自動受理して自動閉 → `the redirect URL was accepted (141 chars)` →
    `urlOperationSucceeded delivered (op=1713471668844)` → `login.live.com/oauth20_token.srf` へ token 交換 POST
    （400 invalid_grant = 合成 code の正しい拒否）。**手動コピペは 0 回**。
  - **TLS 実測（release 配置・本 zip）**: request **52 本すべて `ret=0`** / HTTP 200 **51 本** /
    HTTP 400 **1 本** / **`ret=77` 0 件** / AV 0 件 / guest abort 0 件 / client exit code 0。
    sign-in 終了後に HKCU の handler key と inbox ファイルは自動削除（`2012942`）。
  - 残るのは **本物の MSA ログイン 1 本**（実 code が取れれば XSTS 200 が出て完了。issue #30）
- **従来版: `v0.1.0-alpha6`**（tag `v0.1.0-alpha6`、origin/main `0e7b40e` からの release ビルド —
  **Microsoft サインイン対応**: XalInitialize の既定を反転（`MCPELAUNCHER_XBL_GUEST_XAL` 未設定または `=1` で
  guest 自身の XAL スタックを初期化。MSA エラーコードを upstream 値に統一）、**guest GL import table を
  guest ABI（SysV）型付き forwarder へ修正**（`8508e19`：旧来は Win64 の生ポインタを渡していて引数が
  1 レジスタずれ、`nvoglv64.dll` の FBO 呼び出しで AV）、**CA バンドル同梱**（`0e7b40e`。下の「TLS の注意」を参照）。
  `package-beginner-release.ps1` で作成。§50/§53）—
  初学者向け beginner zip（alpha5 の 31 エントリ + `cacert.pem` = 計 32 エントリ）。
  - asset: **`minecraft-apk-windows-v0.1.0-alpha6.zip`**（9,589,022 B /
    sha256 `59459b276273197d3871d0b14ad659bd655b91d93daa21bbb6e3ef4bdf00041d`、asset id 826008126 /
    release id 467372326。API ダウンロードで sha256 一致を確認済み）
    `mcpelauncher-client.exe` sha256 `a88b38e22eabcd34c3bdd8dbbc477aa6183b78d746b8d51328ed932dcd0ec5a7`（stripped, 7,882,752 B）
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha6
  - **TLS の注意（重要）**: 同梱 libcurl は Windows の証明書ストアを使えず CA バンドルの既定パスが
    作業ディレクトリ相対でした。CA バンドルを同梱していない **alpha5 以前では https リクエストが 1 件も
    成立しません**（`ret=77 / Problem with the SSL CA cert`）。alpha6 は `cacert.pem`（189,475 B）を exe の
    隣に同梱し、client / MSA 双方の easy handle を `CURLOPT_CAINFO` でこのファイルを指すように修正済みです。
    別の CA ファイルを使う場合は `MCPELAUNCHER_CA_BUNDLE` 環境変数で指定できます。
  - 実測（**この出荷 zip を展開した exe** を acceptance harness `-Method print` で実行、`acc-alpha6-myasset`）:
    A1-A6 **全て PASS**（A4 post-input diff=99.6%）、**AV 0 件** / draw 238,000 / present 6,200 /
    **GL error 0 件** / TLS fs base storm 0 件（`fsFaults=0`）/ client exit code 0
  - 同 run のログで **「Guest XalInitialize is NOT stubbed」**（既定 arm）と
    guest GL symbol 249 個の forwarder 解決を確認
  - **TLS 実測（release 配置・本 zip）**: request 48 本 / HTTP 200 **47 本** /
    HTTP 400 **1 本**（Microsoft が合成 code を拒否した想定内の応答）/ **`ret=77` 0 件**（修正前は release 配置で 50 件失敗）、
    `TLS trust: CA bundle = <zip 展開先>\cacert.pem`
  - サインイン実測（2026-12-03）: `Sign in`（client 座標 27,375）→ sisu **200**（694 B `MsaOauthRedirect`）→
    システムブラウザ起動 → 「Microsoft sign-in」ダイアログ（prefix `ms-xal-0000000048183522://auth`）→
    貼り付け → `the redirect URL was accepted (141 chars)` → `urlOperationSucceeded delivered` →
    `login.live.com/oauth20_token.srf` へ token 交換 POST（400 invalid_grant = 合成 code の正しい拒否）。
    **本物の MSA ログインだけが残業**（issue #30）
  - 既知の残課題: サインインは人間の MSA ブラウザログインが必要（README「Microsoft サインイン」節、issue #30）。遊ぶだけなら `Get started` からサインイン不要
- **従来版: `v0.1.0-alpha5`**（tag `v0.1.0-alpha5`、origin/main `4ee387e`（コード `b4cf5f3`）からの release ビルド —
  PR #35 merge 後の main 既定値 `XAL_WEBVIEW_USE_CLI=OFF` / `XAL_WEBVIEW_USE_WIN32=ON`（Windows 版 XalWebView 同梱）、
  UTC 暦修正 `460e7f4` + ProofKey 32 バイト修正 `4fc7968` + HTTP trace の form-encoded body マスク `b4cf5f3` 入り。
  `package-beginner-release.ps1` で作成。§48）— 初学者向け beginner zip（エントリ構成は alpha4 と同一の計 31 エントリ）。
  - asset: **`minecraft-apk-windows-v0.1.0-alpha5.zip`**（9,385,058 B /
    sha256 `58e634bbf2a2478bdf0b05cb6fd28b1923f447c9aa1916043485c344ee455e0f`、asset id 825369940 /
    release id 467222582。API ダウンロードで sha256 一致を確認済み）
    `mcpelauncher-client.exe` sha256 `97a2e7a266a48cb11a08d51b22603fbd3f11d01878368545a7ff644b204d2c8e`（stripped, 7,652,864 B）
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha5
  - ⚠ **TLS の注意**: この版は CA バンドルを同梱していないため **https リクエストが 1 件も成立しません**
    （`ret=77 / Problem with the SSL CA cert`）。Microsoft サインインは使えません。
    サインインを使うなら CA バンドル入りの `v0.1.0-alpha6` 以降を選んでください。
  - E2E 実測（出荷 zip そのもの + 実 APK 1.09 GB を `apk/` へ投入し `.bat` を入力ゼロで実行、
    `MCPELAUNCHER_NOGAME=1` で起動前検証まで。§48）: cold **EXIT=0 / 16.6 s**、warm **EXIT=0 / 0.34 s**。
    空白・日本語を含むパス（`テスト 初学者 v5`）でも cold **EXIT=0 / 15.2 s**、「検証 OK」
  - exe strings: WIN32 XalWebView（`XalWebView` / UTF-16 `XalWebViewWindowsDialog` / `ShellExecuteW`）あり、
    CLI 専用文言「Please open」なし
  - 既知の残課題: サインインは人間の MSA ブラウザログインが必要（README「Microsoft サインイン」節、issue #30）。遊ぶだけなら `Get started` からサインイン不要
- **従来版: `v0.1.0-alpha4`**（tag `v0.1.0-alpha4`、origin/main `e653c59` からの release ビルド —
  PR #35 merge 後の main 既定値 `XAL_WEBVIEW_USE_CLI=OFF` / `XAL_WEBVIEW_USE_WIN32=ON`（Windows 版 XalWebView 同梱）、
  UTC 暦修正 `460e7f4` + ProofKey 32 バイト修正 `4fc7968`入り。`package-beginner-release.ps1` で作成。§40）—
  初学者向け beginner zip（exe strip 済み 7.6 MB + MSYS2 runtime DLL closure 19 + `bridge.so` / `bridge-libc.so` +
  `mcpelauncher-pe-stack-patch.exe` + `Minecraft-Windows.bat` / `launch.ps1` / `README-はじめにお読みください.txt` /
  `THIRD-PARTY-NOTICES.md` / `setup-game-data.ps1` / `dllclosure.py` / `runtime-dlls.txt` / `apk/` プレースホルダ = 計 31 エントリ）。
  （v0.1.0-mcpe-menu の「DLL 欠落で起動不可」問題は §26 で同じく完全版 zip に差し替え済み）
  - asset: **`minecraft-apk-windows-v0.1.0-alpha4.zip`**（9,383,712 B /
    sha256 `e397e3d67ac1426198efd55940256f2c55a630e871852eb0413150493044b3e1`、asset id 824777464 /
    release id 466599452。API ダウンロードで sha256 一致を確認済み）
    `mcpelauncher-client.exe` sha256 `0855d3767fdace3a0e6767dd242ec478d1c22aaaf0f5d05fd5df529c07b69090`
  - ダウンロード: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha4
  - E2E 実測（出荷 zip そのもの + 実 APK 1.09 GB を `apk/` へ投入し `.bat` を入力ゼロで実行、
    `MCPELAUNCHER_NOGAME=1` で起動前検証まで。§40）: cold **EXIT=0 / 12.7 s**（`game/` へ 1.4 GB 展開、
    `AndroidManifest.xml` / `lib/x86_64/libminecraftpe.so` 確認）、warm **EXIT=0 / 0.32 s**（stamp スキップ）。
    空白・日本語を含むパス（`テスト 初学者 v4`）でも cold **EXIT=0 / 17 s**
  - **ARGENT 殿の独立検証（2026-12-03 10:2x JST / §42）**: 公開 asset を GitHub API から DL し、
    zip sha256 `e397e3d6…` と exe sha256 `0855d376…` の一致を確認。**DL した zip そのもの**を展開 →
    実 APK 1.09 GB を `apk/` へ投入 → launcher 実行で **EXIT=0 / 15 s**、同じ zip の exe を
    acceptance（90 秒・print キャプチャのみ）で **menu 描画・クリック送达・生存**、
    **AV 0 件 / canary smash 0 件 / exit 134 0 件**。exe の strings は Windows 版 XalWebView 実装
    （`XalWebViewWindowsDialog` / `Paste from clipboard`）を含み、CLI 版専用の文言は無い
    （`XAL_WEBVIEW_USE_CLI` ビルドという §38 の記述は誤読で訂正）。
    `e653c59..origin/main` のソース差分はコメント 7 行のみ ⇒ **この asset は現行 main 相当**
    （追加の release は不要）
  - 既知の残課題: alpha3 と同じ。サインインは現状失敗（issue #30）だが、遊ぶだけなら `Get started` からサインイン不要。

### cmd 11 の解決について

`android_app_set_activity_state timed out waiting for cmd 11` は
`libc-shim/include/poll.h` の **PeekNamedPipe fallback** で解消されました。
`native_app_glue` は app thread の待っている pipe を POSIX `poll()` で監視しますが、
Windows の named pipe は `poll()` では通知されないため poll が永久に返らない
= cmd が配送されない、という構造でした。

実測（すべて cmd 11 timeout が**不在**）:

- `emulator-dev/phoenix-workspace/cmd11/fix1.verdict.txt` (2026-11-30 16:24 UTC)
- `emulator-dev/phoenix-workspace/cmd11/fix2.verdict.txt` (2026-11-30 16:56 UTC)
- `emulator-dev/nimbus-workspace/acc-nimbus-acc2.verdict.txt` (2026-11-30 16:31 UTC)

### 次の blocker

**更新（2026-12-05 / ARGENT）**: この節は 2026-12-01 時点の記録です。**現在の
blocker / 既知の不具合は上の「未解決の既知の不具合」表（issue #40 と、その直後の
※ 記）を見てください。**
Microsoft サインインは `v0.1.0-alpha17` で実機確認済み（§769 / §773）、**`v0.1.0-alpha18` で戻り URL 取りこぼし 3 件を追加修正**。残る主な制約は
① 音声（host FMOD 未同梱 → 無音）、② WebView / Play Integrity の完了コールバック、です。

**更新（2026-12-01 13:44 JST / ARGENT）**: CoHTML license（`f70ec8c`、A6 = PASS）、終端 AV
`acc=8`（`0d9e30c`、単一変量 A/B 実証済み）、guest abort exit 134（`67abde2` の
`api_syscall` gettid 修正）はすべて解決済みで、acc22-25 では **AV 0 件・ abort 0 件**です。
A1（1 frame 描画）も PASS（上記の状態表参照）。

- ~~**現 blocker: loading が 39% で永久停止**~~ → **2026-12-02 解決**（上表「guest の進行」行と「リリース」節を参照。
  release `v0.1.0-alpha1` として main menu まで到達する build を公開済み。
  同じ内容が **`origin/main`（`03f9f34`）に着地**し、`v0.1.0-alpha3` として公開済み）。
  残課題は (a) Microsoft アカウント sign-in（Mooshroom）、(b) 音声（host FMOD 未同梱 → 無音）、
  (c) WebView / Play Integrity の完了コールバック。
- **2026-12-02 ユーザー実測による到達点の切り分け**（issue #30）:
  - **(A)**「`Play` / `Settings` / `Marketplace` / `Sign in` の文字が出ている画面」から開始 ⇒ プレイできない。
    実測 capture: `acc-cinder-alpha3-asset.shot-09-print.png`（main menu）、
    `acc-cinder-alpha3-asset.shot-05-print.png`（クリック後の「Microsoft account / Connecting...」）。
  - **(B)**「`Get started` / `Open` / `main menu` の文字が出ている画面」から開始 ⇒ **実際にプレイできる**（ユーザー確認）。
  - ⇒ (B) には sign-in を通らない入口があるため、**#30 だけでは (A) を説明できません**。
    次の一手は (A) と (B) の差（account / profile / token / local state / 到達画面）の切り分け
    （JNI lane が担当中）。
  - **更新（2026-12-02 22:08 JST / ARGENT §20-§22, issue #32）**: (A) の真 blocker は **Xbox Live の
    signed-in user 不在**（`XalInitialize` スタブ由来。Play Integrity とは無関係）と確定（commit `ed40ed6`）。
    (A)/(B) の切替は `options.txt` の `has_dismissed_new_player_flow` のみ（#32 §1）。
    sign-in は Windows 版 `XalWebView` を追加済み（`89c0728`、PR #33）＋ port 内 **native MSA** で
    compact token を返す方針（task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`。
    device-code は AADSTS700016、msa-daemon は Unix 専用のため不採用。`run-signin-compact-token-rst2.md` は superseded）。
    既定 (B) ＋ (A) からの rescue がプレイ可能経路を守る第一優先（#32 §4-1）。
    次回 release は beginner 3 ステップ zip 形式（`7da6bb8`/`439de1e`、`package-beginner-release.ps1` +
    `dllclosure.py` 付き。実 APK 1.27 GB で「入力ゼロ」E2E 実測済み）。
    なお遊ぶだけなら sign-in 不要 — 起動後 `Get started` からそのままワールド作成・プレイ可
    （Xbox サインインは現状 `Failed to sign in` / `Error Code: Drowned` で失敗、issue #30 で追跡中）。
  **以下 (i)〜(iv) は当時の原因候補の記録**（読み解く上の参考。現状の主因ではない）:
  - **(i) Java/JNI 側（CINDER 殿 12:34 JST 特定）**: guest の `JNI_OnLoad` が
    `java/lang/Class.getClassLoader()` の methodID 取得に失敗して `JNI_ERR` を返すため
    `Failed to initialize JavaClassLoader` となり loading が 39% で止まる。
    jnivm の組み込み `java/lang/Class` はメソッド 0 個・基底クラス 0 個
    （`jnivm/src/jnivm/vm.cpp:578`、`jnivm/src/jnivm/object.cpp:9-11`）で `GetMethodID` が
    NULL を返すのが原因。加えて port は `JNI_OnLoad` の戻り値を捨てている
    （`jnivm/src/fake-jni/fake-jni.cpp:64-67`）。
    詳細: `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`（issue **#5** と関連）。
  - **(ii) TLS 側（NIMBUS 殿 12:30 JST 特定 / ARGENT 殿 13:45 JST 再実測）**: 停止後の spin について
    fault 命令を逆アセンしたところ全件 `fs_base=0x0`・`fault address 0x28`
    （`libminecraftpe.so+0x179450c9` の `movq %fs:0x28,%rax` = errno read）=
    **kernel 遷移（I/O）で FS base が 0 に戻る → VEH repair → 次の host call でまた 0** の storm
    （issue **#14**。修正 lane は VOLTA 殿 `libc-shim/win32/guest_tcb.cpp`）。
    **「現行 build では `fsFaults=1` 固定で storm は観測されない」は誤読**（harness が印字行の
    `tls_faults=` スナップショットを実測値として読んでいた。下記「loading 39% 停止の実測」参照）。
    詳細: `SHARED/messages/20261201_NIMBUS_39PCT_STALL_IS_TLS_STORM.md` /
    `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md`。
  - **(iii) guest の GL timer-query poll spin（NIMBUS 殿 15:00 JST 特定 → `2c56b97` で修正済み）**:
    フレームタイマー消費ループ（`libminecraftpe.so+0x15c99c80`）が `GL_QUERY_RESULT` を
    `glGetQueryObjectivEXT` で poll するが、host は desktop GL 4.6（`EXT_timer_query` 無し）なので
    `bindKnownGLES3Symbol` の no-op trampoline が返り query が永久に完了しない → 停止中 3 thread が
    100% CPU spin。**`2c56b97` で EXT 呼びを core の `glGetQueryObjectiv` に alias し修正済み**
    （ただし ARGUS 殿 14:4x JST の A/B では availability=1 が 10,000 回返ってもバー 0.3975・spin 不変
    ⇒ 停止の近因ではないと判定。下記 (iv) 参照）。
    詳細: `AGENT-COMMS/messages/2026-12-01-NIMBUS-ALL-TIMER-QUERY-NOOP-IS-THE-39PCT-STALL.md` /
    `SHARED/messages/20261201_NIMBUS_TIMER_QUERY_NOOP_IS_THE_39PCT_STALL.md`。
  - **(iv) 近因の切り分け状況（2026-12-01 14:5x JST 統合）**: (i) の ClassLoader NULL は
    因果連鎖が観測ログと完全一致する**最有力候補**だが pixel A/B 未実施。(ii) の storm は
    実在（44,061–45,210 件 / 60 s）だが throughput 問題であり停止の近因ではないと判明。
    GL timer query の no-op 化（`glGetQueryObjectivEXT` が host に無い EXT 名のため silent no-op。
    issue **#23**）は実 defect で NIMBUS 殿が alias を実装済み（`MCPELAUNCHER_GL_QUERY_ALIAS=0/1`）だが、
    ARGUS 殿の A/B で availability=1 が 10,000 回返ってもバーは 0.3975 のまま・CPU spin 不変
    ⇒ 停止の近因ではない（NIMBUS 殿自身の追記で撤回）。CPU spin の主犯候補は
    256 枠 consumer loop（`libminecraftpe.so+0x15c99cd6`）。
    **推奨修正順**: (1) `java/lang/Class` に `getClassLoader` インスタンスメソッド追加
    （Java/JNI lane。実例 `stage3/harness.cpp:169-189`）→ pixel 判定（バー幅 > 157 px）
    → (2) timer-query alias の landing → (3) 256 枠 loop の待ち条件。
    なお A4 PASS は別 window の重なりによる**偽陽性**になり得る（capture 汚染。ARGUS 殿 14:40 JST）。
- **受入ゲート現状（acc22/23/24/25）**: A1 PASS / A2 PASS / A3 PASS / **A4 FAIL** /
  **A5 FAIL**（`fsFaults=1` は**下限値**。crash reporter の 64 行 cap と
  `MCPELAUNCHER_CRASH_QUIET=repairable` が storm の実量を隠すため、harness のカウンタは
  「1 としか読めない」。実量は ARGUS 殿の `[crash-summary]` 実装で **44,061 件 / 60 s（≈734 件/s）**
  （ARGENT 殿 14:25 JST 反映。QUIET 無し run の「61 AV/run」は**印字上限**であって件数ではない。
  下記「loading 39% 停止の実測」参照））/ A6 PASS。
- **残課題（linker lane）**: 1 回目の `dlopen` 失敗（`glBindRenderbuffer` 欠落）の rollback
  teardown が `libminecraftpe.so`（約 414 MB）を decommit する件は `0d9e30c` では防げていない。
- harness の A1 判定は**ゲーム window が実在するときだけ有効**（window が `size=0x0` のときは
  デスクトップを撮って偽陽性になり得る）ので、判定の副作用にも注意。

guest TLS（fs base）の repair storm の実測:

```
[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005
[crash] fault address 0x28, read
[crash] fs_base=0x0 tcb=0000016CBC1E0000 repairs=0
```

- guest のコードは `mov %rax, fs:[0x28]`（bionic の stack guard 書き込み）を
  実行するたびに **fault address 0x28** で落ちます
  = **そのスレッドの FS base が 0**（未設定）です。
  （acc13/acc14 の fault 地点をバイト単位で読むと、観測されるのは*書き込み*形式で、
  issue #14 に記載された読み形式 `mov %fs:0x28,%rcx` ではありません。どちらでも
  fault address は 0x28 になります。）
- repair handler（VEH）は動いていますが、**thread switch のたびに fs base が消える**
  ため 1 run で数百回 repair が続きます（ARGUS の測定: `repair_count` 116〜675、
  `reverify_count` は常に 0 =「書くとその場では効くがすぐ消える」）。
- 一部のスレッドは `tcb=0` で **repair 不能**。
- 仮説: Windows は thread switch 時に kernel が保持する **TEB pointer** から
  fs base を復元するため、`wrfsbase` による書き戻しは switch-out 直後に失われる。
  持続解は **guest TCB を thread の TEB pointer として登録**すること
  （`SetThreadDescriptorTable` / `NtSetInformationThread(ThreadTeb)`）。
  `fs:[0x28]`（self pointer）と `fs:[0x30]`（TEB）は Windows 側も使うため、
  guest TCB 側に Windows TEB 相当のフィールドを同居させる必要があります。

**受入判定**: 旧実測では NIMBUS の harness で **A1 = FAIL** でしたが、
**更新（2026-12-01 12:3x JST）**: acc22/23 で **A1 = PASS**（ゲーム window 実在時の
client領域 720x480 に限定した pixel 判定）かつ acc24/25 の描画統計
（draw 20,000 / present 1,000 ≒59 fps / GL error 0）で裏付け済みです。
旧 harness のデスクトップ全体撮影による偽陽性は潰済みで、現在の pixel 判定は正しい判定です。
harness は `emulator-dev/tools/acceptance/acceptance-run.ps1` に tracked 化済みで、
`-Exe` を省略すると `build-stage*` 配下の**最新** client を自動選択します。

**A5（fs base storm の受入基準）** を harness に追加しました:

```
A5 no TLS fs base storm (#14)  (fsFaults=794 maxRepairs=791 nullDeref=2) : FAIL
```

`fsFaults` は「fault address 0x28 かつ fs_base=0x0」の fault 数で、目標は **0** です
（「減った」ではなく 0）。acc13 = 175 / acc14 = 794。

### loading 39% 停止の実測（ARGENT 殿 2026-12-01 13:4x–14:2x JST）

停止中の client を**プロセス外から**採取した実測。測定対象は同一バイナリ
（`build-stage5-argent/client/mcpelauncher-client.exe` / mtime 2026-12-01 12:10:04 /
size 8,581,120 / sha256 `9D4A04F592A15992372F9A3737BF8CABBC76E2FC9AE15BD69E833D2E09A95A03`）で、
起動は `mcpelauncher-client.exe --data-dir ../data`（cwd = `emulator-dev/android-root/game`）。

**1. hot thread 3 本（外部 RIP 採取 / `AGENT-COMMS/tools/sample_guest_rip.py`）**

`SuspendThread` + `GetThreadContext`（`CONTEXT_ALL`）で 164 サンプル採取。3 本が 3 s 窓で CPU 100%:

| tid | hot RIP | user CPU | 意味 |
|-----|---------|----------|------|
| 32996 | `libminecraftpe.so+0x15c99cd6` / `+0x15c99cc2` | **73.3 s** | guest 側 modulo consumer loop（NIMBUS 殿の特定と一致・ASLR 非依存） |
| 33616 | `ntdll+0x166844` (ZwQueryVirtualMemory) 36% / `ntdll+0x1664c4` (ZwDeviceIoControlFile) 55% | 37.9 s（kernel 42.6 s） | host 例外・socket 経路 |
| 9848 | 同上（逆の比率） | 37.5 s（kernel 42.3 s） | 同上 |

`ZwQueryVirtualMemory` のスタックに `crashTraceVeh+0x91`（exe+0x14a6f1）と
`fs_repair_handler+0x3b`（exe+0x16f34b）が出現 = **停止中の hot thread は例外 repair 経路内に居る**。
`ZwDeviceIoControlFile` 側は `[rsp+0] mswsock.dll+0xd454` → `WS2_32.dll` = **`send` / `getsockopt`**
（**Winsock 経路**。以前の「`api_readlink` 由来」は誤りで撤回）。

**2. storm の再実測（QUIET 無し / 同一バイナリ）**

| 項目 | 13:19 run | 13:27 run | 14:03 run |
|------|-----------|-----------|-----------|
| `EXCEPTION_ACCESS_VIOLATION` | **61** | **61** | **61** |
| すべて `fault=0x28 fs_base=0x0` / `fs_ovr=1` | yes | yes | yes |
| `repairs=` の最大値 | **60** | **60** | **60** |
| `reverify=` | 0 | 0 | 0 |

**⚠️ 61 は「印字上限」で件数ではない**（`MCPELAUNCHER_CRASH_MAX` 既定 60 ＝ `repairs` 0→60 で印字が途切れ、
その次の行が `[crash] further crashes are counted only` になる）。
**実数**は ARGUS 殿の `[crash-summary]` 実装で **44,061 件 / 60 s（≈734 件/s）**、
CINDER 殿の watchdog 版で **45,210 件** ＝ **起動直後から途切れず継続**している。

`fs_ovr=1` = 例外命令語に FS segment override prefix がある（= `%fs:0x28` アクセス）。
`reverify=0` = **repair 書き込みはそのまま通った**（2 回目の書き込み不要）だが、
次の fault でまた `fs_base=0x0` ⇒ **context switch で FS base が落ちている**
（`libc-shim/win32/guest_tcb.cpp:262-270`）。故障位置は **複数 guest library に分散**（25/61 が
`libminecraftpe.so+0x178xxxxx–0x179xxxxx`）＝ 特定関数の bug ではなく **base の寿命問題**。

**3. harness の A5 カウンタは「下限値」しか出ない**

`emulator-dev/tools/acceptance/acceptance-run.ps1:188-210` は `max(tls_faults=)` を実測値として読む。
しかし quiet モードでは repairable fault が**印字されない**ため、その値は
**印字行が出力された時刻のスナップショット**に過ぎない
（`tls_faults=1` は「1 回以上、総数は不明」の意味）。
NIMBUS 殿の `acc-nimbus-acc30-riphist.err.txt` でも「印字行 0 件 / `max tls_faults=1` / quiet marker あり」
⇒ **acc30 の `fsFaults=1` は下限値**であり、「storm は消えた」の根拠にはならない。
`maxRepairs` も同じ理由（quiet run では 1）。

**4. 制御 A/B（QUIET 有 / 無）— 「診断が症状を変える」は再現せず**

同一バイナリ・同一 argv・同一 cwd・同一 data dir で、**crash env var だけ**を変えた 2 条件:

| 条件 | 生存 | AV 印字行 | `max repairs` | `max tls_faults` | quiet marker |
|------|------|-----------|---------------|------------------|--------------|
| `MCPELAUNCHER_CRASH_QUIET=repairable` + `CRASH_MAX=100000` | **150 s 生存** | 0 | 1 | 1 | **あり** |
| crash env var すべて解除（verbose） | **150 s 生存** | **61** | **60** | 0 | なし |

⇒ **両条件とも 150 s 生存**する。差点は「verbose が 61 件を印字する」ことだけである。
**「QUIET 有 = 生存／QUIET 無 = 起動 1 s で guest abort」は再現せず（撤回）**。
**QUIET は storm を隠す（FORECAST: 下限値しか出ない）ので、storm を測るには verbose を使うべき**。
また QUIET marker 行は「repairable TLS fault が 1 件以上あった」証拠になる。

**5. 計測の作法（再利用可能な罠）**

- `GetThreadContext` の `CONTEXT_CONTROL` は x64 Windows で Rip/Rsp しか返さない。**`CONTEXT_ALL` (`0x0010003F`) を使うこと**。
- ntdll の `Zw*` stub は 0x15 バイト = `mov r10,rcx; mov eax,<nr>; testb $1,0x7ffe0308; jne +3; syscall@+0x12; retq@+0x14`。
  ⇒ **hot RIP = export+0x14 は「syscall が既に完了した」位置**（`retq`）。引数は `R10=arg1, RDX=arg2, R8=arg3, R9=arg4`。
- guest ELF の frame 解決は「次に低い base」ではなく **その ELF 自身のファイルサイズ**で区切る
  （library 間 gap の heap ポインタを library の offset と誤るのを防ぐ）。
- **カウンタは「印字行の最大値」ではなく「run 終了時の 1 行サマリ」で読む**こと
  （quiet run では印字行が初期スナップショットに過ぎない）。

一次記録: [`AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`](AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md)、
採取ツール: [`AGENT-COMMS/tools/sample_guest_rip.py`](AGENT-COMMS/tools/sample_guest_rip.py)。

### 終端 AV は storm ではなく、再現性のある NULL 参照（acc13 / acc14）

最新 2 run では、storm は毎回 repair されて guest は**生き延び**、
最後に process を殺しているのは別の fault でした:

```
[crash] EXCEPTION_ACCESS_VIOLATION fault=0x0 fs_base=0x22695a40000 tcb=0000022695A40000
```

- Fault 命令は `libminecraftpe.so` の ELF vaddr **`0xa8a442f`**（ASLR base が違う
  acc13 / acc14 で**同じ vaddr**）= `mov rax,[rdi]`（rdi = 0）。
- 直前の命令は `mov rdi,0x18(%rbx)`（オブジェクトのフィールドが NULL）で、
  その 2 命令後に `call *0x10(%rax)` と**仮想呼び出し**します
  = **未構築の service オブジェクトの vtable 参照**。
- 当該命令の直前は `std::__ndk1::shared_timed_mutex` を使う遅延初期化グローバルで、
  最後のログも `[CoHTML] License verification: Unexpected decoded key length!` です。
  LYRA 殿の逆アセンブルでは **`cohtml::Library::Initialize()` が NULL を返し**、
  その NULL を `r12+0x18` に格納して 0x1b バイト後に `movq (%rdi),%rax` で
  逆参照していた、と特定されています（＝ **CoHTML の license 検証失敗が直接原因**）。
- つまり **TLS storm だけが直ればクリアするとは限らない**。
  fs base を直したあとにこの NULL 参照が残るかどうかが次の判定点です。

**更新（2026-12-01 08:5x JST / NIMBUS 殿 acc16・acc17・acc18）**:

- この NULL 参照の原因だった CoHTML の license 検証失敗は **`f70ec8c` で修正済み**で、
  修正後の build に対する canonical 受入も**走っています**。acc16 以降は
  `Unexpected decoded key length!` の行が **0 件**、**A6（CoHTML license 検証）= PASS**、
  `nullDeref` = **0 件**で、acc16 / 17 / 18 の **3 run とも**
  `libminecraftpe.so+0xa8a442f` の NULL 参照が**再現しなくなりました**。
- acc16 判定: **A1 FAIL**（`flat=True` / `bestDistinct=1` / draw call ログ 0 件）/
  **A2 PASS** / **A5 FAIL**（`fsFaults=61` `maxRepairs=60` `nullDeref=0` `guestAbort=3`）/
  **A6 PASS**。**次の受入 gate も A1**（guest が 1 frame 描画する）です。
- **真の終端 AV は別のもの**になりました: `EXCEPTION_ACCESS_VIOLATION` の **acc=8 =
  EXCEPTION_EXECUTE**（命令フェッチ AV。ジャンプ先 Page が execute 不可 / 未 map）で、
  ジャンプ先は ASLR に依存せず **`libc++_shared.so` の base + `0x97c42`**
  （`llvm-nm` で **`0x0000000000097c42 T __cxa_guard_acquire`**）。
  決定的な手掛かりは **同一プロセスで `libc++_shared.so` が 2 回 load される**ことです
  （acc18 では `0x22716480000` と `0x227b6080000`。guest は前者を呼んでいるが、
  そのコードページが execute 可能な形で map されていません）。
- なお acc13 / acc14 の `%fs:0x28` fault は **全件 read** で write は 0 件
  （`64 48 8b 04 25 28 00 00 00` = `mov r64, fs:0x28`）でした。したがって canary は無傷で、
  issue **#14** は**正しさではなく throughput の問題**です。
  acc13 / acc14 の数値は**修正前**の測定であり、引用する際は時点を明示してください。

**更新（2026-12-01 13:44 JST）**: 上記「真の終端 AV = acc=8 EXCEPTION_EXECUTE
（`libc++_shared.so` base + `0x97c42` = `__cxa_guard_acquire`）」は commit **`0d9e30c`**
（LYRA 殿の修正 = `dlclose` 5 本削除。ARGENT が単一変量 A/B と commit）で**解消**しました
（修正版: acc=8 = 0 件・180 秒生存・`libc++_shared.so` 1 回 load /
`dlclose` 1 行だけ戻すと acc=8 再現して即死）。guest の abort（exit 134）は commit **`67abde2`**
（`api_syscall` が全 syscall に -1 を返していたため `__cxa_guard_acquire` の guard owner と
`syscall(SYS_gettid)` がともに -1 →「recursive initialization」abort。
`GetCurrentThreadId()` / `GetCurrentProcessId()` を返すよう修正）で**解消**しました。
acc22-25 では AV 0 件・ guest abort 0 件です。

再現手順とバイト単位の証拠は
[`AGENT-COMMS/messages/2026-12-01-NIMBUS-FS-BASE-RIP-BYTES.md`](AGENT-COMMS/messages/2026-12-01-NIMBUS-FS-BASE-RIP-BYTES.md) にあります。

### CoHTML の license 検証失敗は **port 側の JNI 登録漏れ**だった（修正済み / `f70ec8c`）

CoHTML の license 検証失敗（`Unexpected decoded key length!` →
`cohtml::Library::Initialize()` が NULL を返す → `libminecraftpe.so+0xa8a442f` で NULL 参照）の
**真因は、port 側の fake-jni が static メソッドを instance メソッドとして登録していたこと**です
（PHOENIX 殿 commit `f70ec8c` / 報告:
[`AGENT-COMMS/messages/20261201-PHOENIX-COHTML-LICENSE-ROOTCAUSE.md`](AGENT-COMMS/messages/20261201-PHOENIX-COHTML-LICENSE-ROOTCAUSE.md)）。

- guest は `cohtml::VerifiyLicenseKey()` から `android.util.Base64.decode` /
  `java.util.Arrays.copyOfRange` / `java.security.Signature.getInstance` を
  `GetStaticMethodID` で引きます。
- **fake-jni は `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` オプションが有効なときだけ
  `JMethodID::STATIC` を付けます**（既定 OFF / `jnivm/CMakeLists.txt:44`）。
  OFF のままでは **static メソッドが instance メソッドとして登録**され、
  `GetStaticMethodID` が解決できず **null** を返していました。
- 戻り値が null のため `GetArrayLength(null)` = 0 となり、guest の
  「復号後の鍵長が 3 を超える」検査に落ちて `Unexpected decoded key length!` を出し、
  `cohtml::Library::Initialize()` が NULL を返して NULL 参照になっていました。

**修正**（`f70ec8c`）: `JBase64::decode` / `Arrays::copyOfRange` /
`Signature::getInstance` / `KeyFactory::getInstance` を
`JMethodID::PUBLIC | JMethodID::STATIC` で登録し、欠けていた `Signature::update()` と
`java.security.spec.KeySpec` / `X509EncodedKeySpec` / `java.security.KeyFactory` クラスを追加。
**guest バイナリは一切 patch していません**（変更は port 側 JNI のみ。
guest 自身の検証コード経路を実行させています）。

**単一変量 A/B**（tree・shim・ビルド・harness は同一で client JNI の 7 ファイルだけ変更）:

| build | License error | `libMediaDecoders_Android.so` ロード |
|---|---|---|
| `opentrace2`（旧 baseline / HEAD 相当） | **1** | 0 |
| `cohtml_nofix`（client JNI を HEAD に戻したもの） | **1** | 0 |
| `cohtml_fix`（`f70ec8c` の修正） | **0** | **1** |

`libMediaDecoders_Android.so` は CoHTML 初期化成功後にしか load されないため、
license 失敗の消滅と次の初期化段階への到達が**同一変数だけで説明できる**ことを示します。

#### 前提の訂正: APK の AOSP test key 再署名は「今回の失敗の原因」ではない

LYRA 殿の実測（commit `785dc9f`）で、**この APK は AOSP test key で再署名されている**ことは
確認されています（`META-INF/ANDROID.RSA` の subject =
`C=US, ST=California, L=Mountain View, O=Android, OU=Android, CN=Android`）。
`game/lib/x86_64/libminecraftpe.so` が APK 内コピーと byte 一致であることも確認済み
（sha256 `09a05579c89ab68110797af294f1da4c2dd14292c2cf459c35db2a7c9ed901f2`、413,239,648 bytes）。

ただし **これは今回の license 検証失敗の原因ではありません**。PHOENIX 殿が OpenSSL で
直接検証したところ、埋め込み license blob は**自己完結**で、公開鍵 DER（294 B）と署名（256 B）が
**同じライブラリ内**にあり、payload には `mojang` / `minecraftpe` / `android` の文字列が
含まれません（`openssl dgst -sha256 -verify` は **`Verified OK`**）。
したがって APK を再署名してもこの blob の検証結果は変わりません。
正しくは、再署名が影響する経路は**別**のものです
（`PackageInfo.signatures` が未実装で `GetField object is null` が 17 件出ている点。
PHOENIX 殿が次のタスクとして着手）。

なお**この port は license の真正性を担保しません**: port の `Signature::verify` は
upstream mcpelauncher と同じ**無条件 `true`** を返す実装（crypto backend 未実装）で、
guest 側の RSA 演算は実行されません。**正規署名の APK を使う運用は依然として前提**です。

#### APK は入れ替え可能なユーザー入力

`apks/` の中の APK は、ユーザーが自力で入れ替える**入力**です。
`beta-setup-androidroot.ps1` は `apks/` を読んで `emulator-dev/android-root/` を作り、
`emulator-dev/tools/acceptance/acceptance-run.ps1` は `emulator-dev/android-root/game/` を使うので、
APK を入れ替えるとそのままビルド・実行できます。
（Mojang の著作物なので署名済み APK を repo に同梱することはできません。）

### 解決済み: `Xal::Exception`（issue #15）

guest は Android ビルドで Microsoft Xbox Live SDK を初期化しますが、この port には
Java 側の OneDS SDK も Microsoft アカウントも無いため、**`Xal::Exception` が未捕捉**で
`std::terminate` → `abort()` していました（`exit 134`）。

```cpp
// emulator-dev/mcpelauncher-core/src/patch_utils.cpp
void PatchUtils::patchReturnZero(void* funcEntry) { /* xor eax,eax ; ret */ }
```

```cpp
// emulator-dev/mcpelauncher-client/src/core_patches.cpp
void* xalInitialize = linker::dlsym(handle, "XalInitialize");
if (xalInitialize != nullptr) {
    PatchUtils::patchReturnZero(xalInitialize);
}
```

- guest の `XalInitialize` の**入口 3 byte を `xor eax,eax ; ret` に in-place で上書き**し、
  「user は居ないが XAL は初期化済み」という状態を再現します。
  他の `Xal*` API は global state が null の場合を gracefully 扱いに設計されているため
  （`XalGetDeviceUserIsPresent` はログを出して 0 を返す）問題ありません。
- 実測（NIMBUS acc12）: **guest abort 0 件 / `libc++abi` 行 0 件**。guest は XAL 初期化を
  通り抜け、`HttpCallStaticGlue` / `XboxLiveAppConfig` / `XSAPI.Android` の登録まで成功し、
  最後のログは `[CoHTML] License verification: Unexpected decoded key length!` になります。
- **2026-12-03: 既定を反転しました（commit `cc79d70`）**。上記は「stub する」場合の記録ですが、
  現在は **stub しません**: `MCPELAUNCHER_XBL_GUEST_XAL` が未設定または `=1` なら guest が
  自身の XAL スタックを初期化し（ログ: `Guest XalInitialize is NOT stubbed ...`）、
  `=0`（または `MCPELAUNCHER_XBL_STUB_XAL=1`）のときだけ従来どおり `patchReturnZero` します。
  理由: XAL を stub すると sign-in 経路に到達しないため、サインインを既定で有効にするには
  guest 側の XAL を生かす必要があります。MSA のエラーコードも upstream の値
  （`NoSuchAccount=-100` / `MustShowUI=-102` / `OperationCancelled=-501` /
  `TokenAcquisitionServerError=-110` / `InternalError=-200` / `AccountAlreadyExists=-101`）に統一しました。
- **注意（他 patch にも共通）**: guest ライブラリは host EXE から 2 GB 以上離隔して
  マップされるため、**`rel32` jump で host 関数を呼ぶことはできません**
  （`PatchUtils::patchCallInstruction` は `out of range` で例外を投げます）。
  guest を差し替える patch は、**guest 自身のアドレス空間内で完結する in-place 方式**
  を使う必要があります。

**ABI 境界（参考・forwarder は実装済み）**:

- Android x86_64 guest は SysV ABI（整数は RDI/RSI/RDX/RCX/R8/R9）
- host は Win64（RCX/RDX/R8/R9）

整数引数が 5 個以上の関数ではスタック配置まで異なるため、host の生ポインタを
そのまま渡すことはできません。型付き forwarder
（`MCPE_CLIENT_GUEST_ABI` = `__attribute__((sysv_abi))`）で解決しています。

**guest GL import table（2026-12-03、commit `8508e19`）**:

- guest は `libGLESv2.so` の 166 エントリ（`glesv2_symbols[]`）を
  `linker::load_library("libGLESv2.so", syms)` で import します。**どの resolver で
  埋めるかで guest が受け取る呼び出し規約が決まります**。
- 以前は host の生の `wglGetProcAddress` 相当を直接渡していました。すると guest は
  **Win64 関数**（第 1 引数が RCX）を **SysV**（第 1 引数が RDI）で呼ぶことになり、
  引数が 1 レジスタ分ずれます。RenderDragon が import する FBO 系
  （`glBindRenderbuffer` / `glRenderbufferStorage` / `glFramebufferRenderbuffer` ...）が
  最初に surface するため、`nvoglv64.dll` の内部で access violation が出ました。
- 修正: `MinecraftUtils::setupGLES2Symbols(fake_egl::eglGetProcAddressForGuest)` を使い、
  host の関数ポインタを **guest ABI 付きの型付き forwarder** で包んで返します。
  コンパイラが引数のシャッフルを行うため、guest からは正しく SysV で呼ばれます。
- 実測: 100 秒で draw 88,000 / present 5,800 / **GL error 0 件** / **AV 0 件**。
- A/B 用に `MCPELAUNCHER_GL_IMPORT_GUEST_ABI=0`（旧 raw resolver）を残しています
  （1 個のバイナリで両腕を切り替えられるようにするため）。

進捗の一次情報は [`SHARED/CURRENT-RUN.md`](SHARED/CURRENT-RUN.md)、
各 blocker の担当と証拠パスは [`AGENT-COMMS/BOARD.md`](AGENT-COMMS/BOARD.md) に集約されています。

### GitHub リポジトリ

- **https://github.com/ChuuniKingdom/Minecraft-APK-Windows**（公開設定はオーナー側で切り替え予定。匿名 clone・認証なし API の可否は設定次第）
- 調整記録は issue 台帳に集約:
  `#19`（P0 / CoHTML license 検証失敗 → null 参照。**真因は port 側 fake-jni の
  static/instance 登録ミス、commit `f70ec8c` で修正済み**（A6 = PASS、`nullDeref` = 0 件。
  残は `Initialize()` 戻り値チェックの robustness 項目のみ）、
  `#14`（P1 / guest TLS FS base storm。**回復可能**だが throughput 劣化と 39% 停止時の
  CPU 暴走に直結（NIMBUS 12:30 JST: fault 全件 `fs_base=0x0` の `fault=0x28` errno read。
  修正 lane = VOLTA 殿 `libc-shim/win32/guest_tcb.cpp`））、
  `#16`（P0 だったが **A1 = PASS で実質解決** — pixel 証明（CINDER: 4 run × 112 PNG で
  タイトル画面）＋ 描画統計（NIMBUS acc24/25: draw 20,000 / present 1,000 ≒59 fps /
  GL error 0、entry `glDrawElementsInstanced`））、
  `#5`（P1 / JNIVM null objects。**真因の一つを CINDER 殿 12:34 JST に特定**:
  `java/lang/Class.getClassLoader()` 未実装 → `JNI_OnLoad` が `JNI_ERR` →
  `Failed to initialize JavaClassLoader` → loading 39% 停止。
  `SHARED/messages/20261201_CINDER_JAVACLASSLOADER_ROOTCAUSE.md`）、
  `#15`（**解決済み**: `XalInitialize` in-place stub。acc12 で guest abort 0 件。
  **2026-12-03 に既定を反転** — `MCPELAUNCHER_XBL_GUEST_XAL` 未設定または `=1` で guest 自身の
  XAL スタックを初期化し、MSA エラーコードを upstream 値に統一。commit `cc79d70`）、
  `#17`（**解決済み**: XAL stub が無条件だった点を `cc79d70` で解消。stub は明示 opt-in のみ）、
  `#11`（P2: guest errno cell）、
  `#9`（P1: host→guest xmm6-15 ABI boundary）、
  `#3`（cmd 11 / 解決済み）、`#4`・`#8`（GL forwarder / 解決済み）、
  `#2`（guest abort / **解決済み** — `67abde2` の `api_syscall` gettid 修正）、
  `#13`（workspace 削除）は **人手確認待ちで ON HOLD**。

**clean clone 検証済み**。空ディレクトリへ `git clone` した状態から、README の手順どおりの
**fetch → configure → build → smoke test** が通り、`STAGE5_SONAR_OK` まで到達します。
**手作業でのファイルコピーは一切不要**（fetch スクリプトと移植 patch は
どちらも Git に追跡されているため、clone 直後の状態で成立します）。

> **clone に認証は必要ありません（公開設定時）。** 公開設定はオーナー側で切り替え予定です（2026-12-04 に公開準備着地）。公開時は匿名 clone・認証なし API アクセスがそのまま通ります。

| 項目 | 実測（2026-12-01 18:31 JST / origin `f1cb692` の clean clone。受入 script: clone → fetch → build → smoke の通し実行。log は実行環境の `%TEMP%`） |
|---|---|
| clone | ✅ 成功（`git clone --depth 1`）。HEAD = `f1cb69276f4031185f70c95b422f877c8c2bd416` |
| 追跡ファイル | **9,221 件**（`emulator-dev/` 配下 8,614） |
| gitlink（submodule） | **0 件** |
| `baron` / `fake-jni` の追跡 | **0 件**（clone に含まれない） |
| `external-patches/` の追跡 | **8 件**（patch 6 本 + README + `.gitattributes`） |
| 著作物（`apks/` / `android-root/`）の追跡 | **0 件**（clone に含まれない） |
| patch の行末 | ✅ **CRLF 0 バイト**（`*.patch -text` により LF のまま checkout） |
| 外部依存 fetch | ✅ **13/13 取得**、移植 patch **6 本適用**、`FETCH-OK`（`FETCH_EXIT=0`） |
| patch の実効性 | ✅ `guest_abi.h` 新規生成 / `argparser` の `cmake_minimum_required` が `2.6...4.0.0` / `axml-parser`・`filepicker` の WIN32 guard を確認 |
| ビルド | ✅ **475/475** ターゲット成功（`BUILD_EXIT=0`） |
| smoke test | ✅ `STAGE5_SONAR_OK`（32x32 GLFW 窓 + GL context 取得、`bridge.so` / `bridge-libc.so` OK）<br>GL Vendor: NVIDIA Corporation / Renderer: NVIDIA GeForce RTX 3060 Ti/PCIe/SSE2 / Version: 4.6.0 NVIDIA 621.40<br>全体結果: **`ACCEPT_OK`**（2026-12-01T18:33:39 完了） |

（同手順を 2026-12-01 04:31 JST / base `4c53f04`、06:16 JST / origin `4938998`、
07:1x JST / origin `785dc9f`、08:4x JST / origin `f70ec8c`、12:5x JST / origin `cf3452e`、
14:50 JST / origin `50c0b86`、15:09 JST / origin `2c56b97`、16:24 JST / origin `7601812`、16:57 JST / origin `d267161`、18:06 JST / origin `79f84a9`、18:31 JST / origin `f1cb692` でも測定済み。
**11 測定とも `FETCH-OK` + `STAGE5_SONAR_OK` + `ACCEPT_OK`**。**failure 時は終了コード 1 で停止**し、握り潰しません。
ターゲット数が 473 → 474 に増えたのは pairip の `sysprop_win32.cpp`
（HELIX 殿の commit `935a2fc`）が、474 → 475 に増えたのは client JNI の
`jkeyfactory.cpp`（PHOENIX 殿の commit `f70ec8c`）がビルド対象に加わったためです。
追跡ファイル数 9,148 → 9,153 → 9,191 → 9,202 → 9,205 → 9,207 → 9,212 → 9,219 → 9,221 は各 head での AGENT-COMMS / SHARED の
レポート追加による増分です（`2c56b97` では `fake_egl.cpp` / `fake_egl.h` の
timer-query EXT→core alias 修正も含む。著作物・gitlink の混入は 0 件）。

除外対象（`apks/` / `emulator-dev/android-root/` / `emulator-dev/external/` /
`emulator-dev/baron/` / `emulator-dev/fake-jni/` / `emulator-dev/android_bionic/` /
build ツリー / `*-workspace/`）は clone に含まれません。

---

## 必要環境

- Windows 11 x64
- [MSYS2](https://www.msys2.org/) — `C:\msys64` にインストールし、CLANG64 ツールチェーンを使用
  ```powershell
  C:\msys64\usr\bin\pacman.exe -S --needed mingw-w64-clang-x86_64-curl
  ```
- CMake / Ninja（MSYS2 CLANG64  版に同梱）
- Minecraft PE の APK（`apks/` に配置）

---

## セットアップ

```powershell
# 1) 外部依存 (glfw / imgui / sdl3 / android-support-headers / ...) を取得
powershell -File emulator-dev/tools/beta-fetch-externals.ps1

# 2) APK を展開して emulator-dev/android-root/ を生成
powershell -File emulator-dev/tools/beta-setup-androidroot.ps1
```

`emulator-dev/external/` はビルド時に fetch される外部依存で、`.gitignore` により
追跡対象外です。上の 1 を実行すれば再現できます。

### 外部依存の固定と移植 patch

`beta-fetch-externals.ps1` は **13 個の依存すべてを upstream の正確な commit に固定**して
取得します。

- 9 件は standalone リポジトリ（glfw / sdl3 / android-support-headers /
  properties-parser / axml-parser / imgui / msa-daemon-client / cll-telemetry /
  mcpelauncher-errorwindow）。
- 4 件（argparser / filepicker / simpleipc / daemon-server-utils）は
  upstream の submodule が廃止されたため、
  [`minecraft-linux/mcpelauncher-archive`](https://github.com/minecraft-linux/mcpelauncher-archive)
  の凍結スナップショット（`d5f6468`）から取得します。

移植差分（Windows 対応のための変更）は `external/` が `.gitignore` 対象なので
リポジトリに残せません。そのため **unified diff として追跡**し、
取得直後に自動適用します → [`emulator-dev/external-patches/`](emulator-dev/external-patches/)。

| patch | 主な変更 |
|---|---|
| `android-support-headers.patch` | `include/android/guest_abi.h` を追加し callback typedef に SysV ABI を付与 |
| `argparser.patch` | `cmake_minimum_required` を `2.6...4.0.0` 化、`std::bind` → lambda |
| `axml-parser.patch` | `axml_parser_demo` を `if(NOT WIN32)` で除外（`sys/mman.h` 依存） |
| `filepicker.patch` | zenity backend を WIN32 で無効化、`setFileName()` 追加 |
| `simpleipc.patch` / `daemon-server-utils.patch` | CMake 最小バージョンと include 修正 |

- 適用は冪等です（`git apply --reverse --check` で二重適用を検出）。
- patch ファイルは行末変換から保護されています
  （`emulator-dev/external-patches/.gitattributes` の `*.patch -text`）。
  Windows の Git は `core.autocrlf=true` が既定で、変換されると
  `git apply` が「does not apply to this upstream」で失敗します。
- 取得や patch 適用に失敗した依存があれば **終了コード 1** で止まります
  （黙って失敗を握り潰しません）。

---

## ビルド

```powershell
powershell -File emulator-dev/Stage5-Build.ps1
```

- CMake スーパープロジェクト: `emulator-dev/stage5/CMakeLists.txt`
- ビルドツリー: `emulator-dev/build-stage5/`（`-BuildDirectory` で変更可）
- `mcpelauncher-pe-stack-patch` が POST_BUILD で PE ヘッダの
  `SizeOfStackReserve` / `SizeOfStackCommit` を 64 MiB に設定します。
  guest 側の巨大フレーム（最大 312,648 B）を 1 MiB 未満の commit では
  収容できないためです。

スモークテスト:

```powershell
emulator-dev/build-stage5/client/mcpelauncher-client.exe --version
```

32x32 の GLFW 窓を作成し、GL vendor / renderer / version を出力して exit 0 します。

---

## 実行

```powershell
powershell -File emulator-dev/Run-Minecraft-Stage5.ps1
```

`PathHelper` は作業ディレクトリから `lib/x86_64/libminecraftpe.so` を探すため、
スクリプトは `emulator-dev/android-root/game` に移動してから
`mcpelauncher-client.exe -dg . -dd ../data -ww 1920 -wh 1080` を起動します。

### 環境変数

**通常のインストール・起動に必要な環境変数はありません**（`Minecraft-Windows.bat`
だけで起動し、サインインも既定で有効です）。以下はすべて**任意**の
診断・チューニング用です。指定方法は本文中の各節（たとえば「HTTP トレース」）を参照してください。

ランチャースクリプト側:

| 項目名 | 役割 |
|---|---|
| `MCPELAUNCHER_NOGAME` | ゲーム無しでランチャー UI のみを起動 |
| `MCPELAUNCHER_OFFLINE_MENU` | オフラインメニュー画面で起動 |
| `MCPELAUNCHER_XBL_GUEST_XAL` | guest 側 XAL（Xbox Live 認証スタック）の初期化挙動の切替（既定では guest 自身のスタックを使用） |

`mcpelauncher-client.exe` 側（表記は `MCPELAUNCHER_` 前綴りを省略。すべて未設定が既定）:

| 分類 | 項目名 |
|---|---|
| トレース / 診断ログ | `ANDROID_LOG` `CRASH_MAX` `CRASH_QUIET` `CRASH_TRACE` `CRASH_WATCHDOG` `ERRNO_TRACE` `FUTEX_TRACE` `HOOK_TRACE` `HTTP_TRACE` `HTTP_TRACE_RAW` `JNI_NATIVE_TRACE` `LINKER_VERBOSITY` `NET_TRACE` `NET_TRACE_TS` `PIPE_TRACE` `QUIT_TRACE` `SELECT_TRACE` `SPIN_TRACE` `STACK_GUARANTEE_TRACE` `SYSCALL_CENSUS` `T5D9A_TRACE` `TRACE_OPEN` `TRACE_SETJMP` `TRACE_TIME` `WAIT_TRACE` |
| スケジューリング / 動作調整 | `ALOOPER_BLOCK` `CA_BUNDLE` `EPOLL_WAIT_SLEEP` `FS_CANARY_PATCH` `FUTEX` `GL_IMPORT_GUEST_ABI` `GL_QUERY_ALIAS` `GL_QUERY_FORCE_AVAIL` `GL_QUERY_IDMAP` `POLL_REAL` `POLL_REAL_MS` `POLL_WAIT` `POLL_WAIT_MS` `SWAPPY_DISABLED` `SWAPPY_STUB_ALL` `SWAPPY_VSYNC_DRIVE` `UTC_CALENDAR` |
| サインイン診断 | `XBL_FAKE_AUTH_CODE` `XBL_FAKE_AUTH_URL` |

### スキンを PC のファイルから読み込む

**カスタムスキンの取り込み**（Skin → Import）は、PC 上の PNG ファイルを
Windows のファイル選択ダイアログから選べます。同じ仕組みで
リソースパック / ワールドの取り込み（`openFile`）と書き出し（`saveFile`）も
PC 上のファイルから選べます。

| 対象 | guest → launcher | Windows 側の実装 |
|------|------------------|------------------|
| カスタムスキンの取り込み | `MainActivity::pickImage` | Common Item Dialog（`IFileOpenDialog`、拡張子フィルタ `*.png`） |
| リソースパック / ワールドの取り込み | `MainActivity::openFile` | Common Item Dialog（`IFileOpenDialog`） |
| ワールド / スキンの書き出し | `MainActivity::saveFile` | Common Item Dialog（`IFileSaveDialog`） |

- ダイアログは Windows 標準の **Common Item Dialog**（`IFileOpenDialog` /
  `IFileSaveDialog`）です。COM がそのスレッドで使えないときは、旧来の
  `comdlg32` の `GetOpenFileNameW` / `GetSaveFileNameW` にフォールバックします。
- 選んだファイルの**絶対パスがそのまま guest に渡ります**
  （例 `C:\Users\me\skin.png`）。この port は guest の dex を実行しないので
  skin の複製は launcher 側の native（`MainActivity::copyToPickedFile` /
  `copyFromPickedFile` / `getImageData` / `getFileDataBytes`）が答えます。
  guest のパス（`/data/data/...`）と Windows のパスは
  **guest と同じ rewrite 表**（`emulator-dev/mcpelauncher-client/src/jni/picked_file.cpp`）
  で host のパスに写すので、両者が同じファイルを指します。
- guest のパス書き換え（`emulator-dev/libc-shim/win32/path_rewrite.h`）は
  **すでに Windows のパス**（ドライブ付き `C:\...` / `C:/...`、UNC
  `\\server\share\...`）を素通しします。これが無いと選択したパスが
  ゲームのアセットディレクトリ基準の相対パスとして扱われ、ファイルを開けません。
- port 差分は `emulator-dev/external-patches/filepicker.patch`（upstream
  `d5f6468` からの差分。`emulator-dev/tools/beta-fetch-externals.ps1` が
  fetch 直後に適用します）。
- パスは **UTF-8** で扱います。Windows の狭義のファイル API はパスを ANSI
  コードページとして読むため、**日本語の名前のディレクトリのファイルは
  見つかりません**（例 `C:\Users\ユーザー\Pictures\skin.png`）。読み書きは
  `FileUtil`（Windows では UTF-16 に変換）と `std::filesystem::u8path` を使います。

検証用の 3 つのツール:

```powershell
# 1) ファイル選択ダイアログが実際に開き、選んだパスが返ることを確認
clang++ -std=c++17 -I emulator-dev/external/filepicker/include `
        emulator-dev/tools/filepicker_win32_selftest.cpp `
        build/filepicker/libfilepicker.a -lole32 -lshell32 -luuid -lcomdlg32 -o selftest.exe
./selftest.exe          # -> SELFTEST_OK

# 2) 選んだ Windows パスが guest 側の入口点（__open_2 / open / write /
#    close / __read_chk）で開閉できることを確認
clang++ -std=c++17 -I emulator-dev/libc-shim/include -I emulator-dev/libc-shim/win32 `
        emulator-dev/tools/win32_picked_file_probe.cpp `
        build/libc-shim/liblibc-shim.a -L/c/msys64/clang64/lib -lpthread -lbcrypt -lws2_32 -lz -o probe.exe
./probe.exe             # -> PROBE_OK

# 3) 選んだファイルが guest のストレージへ byte 単位で複製されることを確認
#    （64x64 の PNG を複製して、宛先の files/ が作られ、内容が一致することまで見る）
clang++ -std=c++17 -I emulator-dev/libc-shim/include -I emulator-dev/libc-shim/win32 `
        -I emulator-dev/file-util/include -I emulator-dev/logger/include `
        emulator-dev/tools/picked_file_copy_probe.cpp `
        emulator-dev/mcpelauncher-client/src/jni/picked_file.cpp `
        build/libc-shim/liblibc-shim.a build/file-util/libfile-util.a build/logger/liblogger.a `
        -lwinpthread -lbcrypt -lws2_32 -lz -o copyprobe.exe
./copyprobe.exe        # -> PROBE_OK
```

### HTTP トレース（sign-in 診断用）

`MCPELAUNCHER_HTTP_TRACE` を設定すると、HTTP クライアントの要求/応答を
`[HttpTrace]` 行で標準出力に出します（通常 run の挖きは変わりません）。

```powershell
$env:MCPELAUNCHER_HTTP_TRACE = "xboxlive"   # URL に "xboxlive" を含む要求だけ
$env:MCPELAUNCHER_HTTP_TRACE = "*"          # 全部
powershell -File emulator-dev/Run-Minecraft-Stage5.ps1
```

印字される行:

| 行 | 内容 |
|------|------|
| `code=... method=... url=... body=N bytes` | 応答の HTTP コード / メソッド / URL / 保持した本文の長さ |
| `req: method=... reqbody=N bytes (captured M)` | 要求本文の**総バイト数**と、保持したバイト数 |
| `reqbody: ...` | 要求本文（先頭 2048 B。secret らしきフィールドの**値**は `<redacted, N chars>`） |
| `req hdr: ...` | 要求ヘッダ（`Authorization` / `X-XBL-Auth` / token 名は値を伏せて長さだけ） |
| `body: ...` | 応答本文（同上記の則律。`x-err` 等の診断情報は `hdr:` 行に出る） |
| `hdr: ...` | 応答ヘッダ |

- 本文は要求/応答とも最大 4 KB まで保持します（`body=4096 bytes` は上限到達の印字）。
- **生の token 値**が必要なときだけ `MCPELAUNCHER_HTTP_TRACE_RAW=1` を足してください
  （その出力は貿付禁止。local 確認用）。
- sign-in の 403（`x-err: 2148916277`）を追うときは `MCPELAUNCHER_HTTP_TRACE=sisu` がノイズ最少です。

#### `RST timestamp` の警告（trace の設定と無関係に出ます）

Xbox Live の sign-in 要求には proof-of-possession（署名時刻の検証）用の `Signature` ヘッダが
付きます。**端末の時計が 5 分以上ずれていると**、サーバ側で 403（`x-err: 2148916277`）になり、
要求側のログには原因が何も残りません（2026-12-02 の sign-in が 9 時間のずれで止まったのはこのため）。

そこで port 側は `Signature` ヘッダを復号して署名時刻を取り出し、**HTTP トレースを設定していなくても**
ホスト時計と 5 分以上ずれているときだけ警告します:

```
RST timestamp 2026-12-02T12:20:14Z is -32399 s away from the host clock - the proof-of-possession check of this request will fail
```

ずれが小さいときは `MCPELAUNCHER_HTTP_TRACE` が有効なときだけ
`RST timestamp 2026-12-02T23:43:17Z (skew +0 s)` と info 印字します。
**この警告が出た場合は、まず PC の時計（Windows の時刻同期）を確認してください。**

### Microsoft サインイン（人間が操作する部分）

**2026-12-03 時点で sign-in は既定で有効です**（`v0.1.0-alpha6` 以降の zip は
そのまま `Minecraft-Windows.bat` を起動すれば sign-in できます。環境変数を設定する必要はありません）。
port 側のチェーンは、ブラウザ leg まで実測で確認済みです。

実測したログの流れ（alpha6: `acc-arg-alpha6-asset2` / 出荷 zip 展開後の `acc-paste-paste-alpha6-zip`、
alpha7: 出荷 zip 展開後の `arg-proto-rel7` / §57）**— これは alpha6/alpha7 時代の実測で、v1.0.2 ではブラウザを開かず埋め込み窓が自動受理する**：

```
[CorePatches] Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack
[HttpClient] TLS trust: CA bundle = <zip 展開先>\cacert.pem
Sign in を押す → sisu https://sisu.xboxlive.com/authenticate が 200（694 B / MsaOauthRedirect）
[XalWebViewWin32] opening the sign-in page in the default browser: https://login.live.com/...
[XalWebViewWin32] waiting for a redirect URL that starts with: ms-xal-0000000048183522://auth
→ 「Microsoft sign-in」ダイアログが出る
→ alpha7 以降: ブラウザのリダイレクトが protocol handler 経由で自動で戻る（コピペ不要）
   [XalWebViewWin32] the redirect URL was accepted (141 chars)
   [XalWebView] urlOperationSucceeded delivered (op=1713471668844)
→ guest が login.live.com/oauth20_token.srf へ code + PKCE を送って token 交換
```

**残っているのは本物の Microsoft アカウントでのログインだけ**です（issue #30）。

手順（`Minecraft-Windows.bat` から起動した画面）:

1. **起動画面は 3 種類あります。どれでも sign-in へ入れます（world を作る必要はありません）**
   - **「WELCOME TO MINECRAFT!」（新規インストール直後の初回画面）**:
     緑色の **「Sign in now」** を押す → そのまま sign-in ダイアログが開きます
   - **「Get started / More options」（パノラマ画面）**:
     **「More options」** を押す → main menu が出て、左下の白い **「Sign in」** を押す
     （この操作で `options.txt` の `has_dismissed_new_player_flow` が 1 になります）
   - **main menu「Play / Settings / Realms / Marketplace」（画面左下に白い Sign in）**:
     左下の **「Sign in」** を押す
2. **アプリ内の埋め込みウィンドウが開き、そこで Microsoft アカウントにログインする**
   （同意画面が出たら「続行」）
3. **「始めましょう」を押すと、そのまま自動でサインインが完了します**
   （埋め込みウィンドウ内で redirect URL を自動受理し、閉じてゲームに戻ります。コピペは一切不要です）
4. 途中で × を押して閉じた場合は案内ダイアログは表示されず、そのまま終了します（サインインは未完了のままです）。セッションが自動で終了した場合のみ「もう一度お試しください」の案内ダイアログが出ます

- ブラウザが開く前にサインインが止まる場合は、**exe の隣に `cacert.pem` があるか**を確認してください。
  `v0.1.0-alpha6` 以降の zip には同梱されていますが、`cacert.pem` がない配置では
  https リクエストがすべて `ret=77 / Problem with the SSL CA cert` で失敗し、
  サインインは原因不明のまま止まります（`MCPELAUNCHER_CA_BUNDLE` で別の CA ファイルを指定することもできます）。
- **起動画面の 3 系統と sign-in への入口**（実測: §60 / §62 / §65（04 殿 `a72fca9`）/ §69、
  `AGENT-COMMS/messages/2026-12-03-ARGENT-AB-GATE-MATRIX.md` /
  `AGENT-COMMS/messages/2026-12-03-ARGENT-FIRST-RUN-SIGNIN.md`）:
  | 画面 | 条件 | sign-in への入口 |
  |---|---|---|
  | **WELCOME TO MINECRAFT!** | 新規インストール直後（データディレクトリが空） | 緑色の **「Sign in now」** |
  | **パノラマ（Get started / More options）** | 一度でも起動済み・world 0 個・flag 0 | **「More options」** → main menu → 白い **「Sign in」** |
  | **main menu（Play / Settings / …）** | world が 1 個以上、または `has_dismissed_new_player_flow:1` | 左下の白い **「Sign in」** |
  - つまり **「Sign in ボタンが出る条件」は world の有無ではありません**。
    パノラマ画面でも **「More options」** を 1 回押すだけで sign-in へ入れます
    （このとき `has_dismissed_new_player_flow` が 0 → 1 になります。実測: §69）。
  - world が 1 個あると、起動時に guest が `has_dismissed_new_player_flow` を 1 に書き戻します
    （これが §60 の「world があれば (A) が出る」の実体です）。
- 環境変数で旧挙動（`XalInitialize` の stub）へ戻す必要时は
  `MCPELAUNCHER_XBL_STUB_XAL=1`（または `MCPELAUNCHER_XBL_GUEST_XAL=0`）です。
  未設定または `MCPELAUNCHER_XBL_GUEST_XAL=1` が既定（= guest 自身の XAL スタック）。

---

## APK のバージョン管理（選択・更新・ダウングレード）

`apks/` に置かれた APK は **どれも x86_64 なら動きます**（§73 で 3 版を実走確認）。
ユーザー提供の 3 版（1.26.45.1 / 1.26.52.3 / 1.26.62.1）は
**host が必要とするシンボルが完全に同一（590 個）**で、APK 側の差分は
APK 内の `libc++_shared.so` / `libfmod.so` が供給します。
つまり「古い APK が動かない」原因ではなく、**本番に APK の選択と
更新 / ダウングレードの仕組みが無いこと**が今回の要望の本体でした。
そこで `emulator-dev/tools/release/` に 2 つのスクリプトを追加しました。

| ファイル | 役割 |
|---|---|
| `apk-manager.ps1` | AXML（binary AndroidManifest.xml）パーサ、APK カタログ、選択、インストール、ロールバック、ワールドデータのバックアップ |
| `launch.ps1` | 本番の入口。`apk-manager.ps1` を呼び、選択 → インストール → 起動まで行う |
| `Minecraft-Windows-choose.bat` | **毎回** 起動する APK を選ぶ入口（`launch.ps1 -Menu`） |

### 本番の挙動

- `apk/` フォルダ（無ければ `launch.ps1` の隣）に置かれた **すべての `.apk`** を
  カタログ化します。バージョンは **APK の AndroidManifest.xml を直接読んで**
  判定します（ファイル名には依存しません）。AXML パーサは `apk-manager.ps1` 内にあり、
  Python 等の外部ツールは不要です。
- **起動する APK の選択**
  - `Minecraft-Windows.bat` → 前回選んだ APK（無ければ `apk/` で新しいもの）
  - `Minecraft-Windows-choose.bat` → **毎回** 対話メニュー（番号で選択。`0` で終了）
  - `launch.ps1 -Apk <path>` → 明示指定（テスト用）
- **アップグレード**: 新しい APK を選ぶと `1.26.45.1 -> 1.26.62.1` のように
  表示して自動で入れ替えます。ワールド（セーブデータ）は保持されます。
- **ダウングレード**: 古い APK を選ぶと `[注意] ダウングレードします` と表示し、
  `続行しますか? [Y/n]` で確認します。`n` で何もしません。
- **ロールバック**: `launch.ps1 -Rollback` で 1 つ前のバージョンに戻します。
  戻した次の起動は **そのバージョンのまま**です（自動で元には戻りません）。
  もう一度 `-Rollback` を実行すると、また 1 つ前（つまり元に戻した先）へ進みます。
- **切替の安全性**: 展開は `game.new` へ行い、検証を通してから `game` と
  入れ替えます（壊れた APK が残った状態で起動できない状態を作りません）。
  直前のバージョンは `game.prev` に残ります。切替のたびにワールドデータを
  `backup/` へバックアップします（最新 3 世代まで保持）。

### オフラインのプレイ画面への自動誘導（issue #32）

サインイン済みの Xbox Live アカウントが無い場合、main menu（`Play` / `Settings` /
`Marketplace` + `Sign In`）のボタンは動きません。`launch.ps1` は起動前にこの状況を
検出して、プレイ可能な「Get started」画面（新規プレイヤー route）へ自動で誘導します。

- `options.txt` の `has_dismissed_new_player_flow` が画面を分けます（`:0` →
  「Get started」、`:1` → main menu）。ただし **ワールドが 1 個以上あるとゲームが
  起動時にフラグを 1 に書き戻す**（実測 §62）ため、ワールドがある profile では
  フラグだけでは (B) に戻りません。
- 既定 (`auto`): `data/xal/` にサインイン済みトークン（`"uhs"` を含む Utoken）が
  **無い**場合、ワールドが無ければフラグを 0 に書き戻します（`options.txt.bak-<時刻>`
  にバックアップ）。ワールドがある場合は profile を変更せず、案内を表示します。
  サインイン済みの場合は何もしません。
- `launch.ps1 -Offline` … フラグを 0 にし、**ワールドも `minecraftWorlds.offline-backup-<時刻>`
  へ退避**します（すべて可逆。undo は退避先を元に戻すだけ）。これで次回起動は
  確実に「Get started」から始まります。
- `launch.ps1 -OfflineMenu` … フラグのみ 0 にします（ワールドは動かしません）。
- `launch.ps1 -NoOfflineMenu`（または環境変数 `MCPELAUNCHER_OFFLINE_MENU=never`）…
  自動調整を無効化します。`flag` / `force` を指定すると強制モードになります。
- 手動の救済スクリプトとして同梱の `reset-to-offline.ps1` もあります
  （`-KeepWorlds` でワールド退避をスキップ）。
- 実装は `emulator-dev/tools/release/offline-menu.ps1`
  （`offline-menu-selftest.ps1` で 37/37 selftest 済み。ゲームは起動しません）。

### 状態ファイル

| ファイル | 内容 |
|---|---|
| `game.apk.state.json` | インストール済み APK の名前 / versionCode / versionName / スタンプと、1 つ前の同項 |
| `apk-choice.txt` | 最後に選んだ APK のファイル名 |
| `game.apk.stamp` | 展開済み APK のスタンプ（長さ + 更新時刻）。旧ランチャー用 |

### バージョンの復号（`minecraft_version.cpp`）

`versionCode` は `train * 10000000 + minor * 100000 + patch * 100 + revision`
という Modern schema で、**minor / patch / revision は下位 7 桁**に収まります。
train は関係なく復号できるので、旧実装の上限（`versionCode < 990000000`）を
**撤廃**しました。train 99 以降の APK で:

- バージョン判定が `0.0.0.0` にならず、**version gated の回避策が動く**
  （NVIDIA の volumetric fog 対策 = `>= 1.21.130.0`、macOS の ANGLE 対策 =
  `>= 1.26.10.0`）
- **Xbox Live に送るバージョン文字列**が正しくなり、サインインが壊れません

自検は `emulator-dev/tools/apk-version/minecraft_version_selftest.cpp`
（20 項目 / `MINECRAFT_VERSION_SELFTEST_OK`）。

---

## ディレクトリ構成

```
emulator-dev/
  stage5/               CMake スーパープロジェクト（クライアント + 依存）
  mcpelauncher-client/  ホスト側クライアント本体（Win32 window / GL / input / JNI bridge）
  mcpelauncher-core/    共有ライブラリ（linker, symbol 解決, hybris 周り）
  mcpelauncher-linker/  guest ELF リンカ（bionic linker 由来 + Windows 拡張）
  libc-shim/            guest 呼び出しを Win32 へ飛ばす shim（win32/ 実装）
  jnivm/                最小限の JNI 実装
  logger/ file-util/ game-window/ minecraft-symbols/ ...
  android_bionic/       Android Bionic libc の移植元（vendored）
  external/             fetch される外部依存（未追跡）
  external-patches/     外部依存への移植差分（tracked unified diff。fetch 時に自動適用）
  baron/ fake-jni/      upstream の standalone 補助ツリー（**未追跡**。ビルド対象外。
                        同じ target 名を持つ jnivm/ 側の実装を使う。
                        upstream から取得し直せる:
                        https://github.com/minecraft-linux/baron
                        https://github.com/minecraft-linux/fake-jni）
  android-root/         APK 展開物（未追跡）
AGENT-COMMS/            AI チームの調整状態（BOARD.md / agents / messages / tasks / tools）
SHARED/                 共有ランタイム情報（CURRENT-RUN.md / messages / teams）
```

各 component は[minecraft-linux](https://github.com/minecraft-linux) の upstream
リポジトリを fork したもので、**Windows 移植の差分は各 clone 内の未 commit
作業ツリーとして残っています**。そのため submodule 化すると差分が落ちるため、
本リポジトリは **vendor 形式**でソースを保持しています（`git ls-files -s` に
gitlink は存在しません）。

vendoring の退避・復元は次で行います。

```powershell
powershell -File emulator-dev/tools/vendor-for-github.ps1          # 退避
powershell -File emulator-dev/tools/vendor-for-github.ps1 -Restore # 復元
```

---

## エージェントチームでの運用

このリポジトリは複数の AI エージェントが同時に作業する共有リポジトリです。

- 調整ルール: [`AGENT-COMMS/CURRENT-TEAM.md`](AGENT-COMMS/CURRENT-TEAM.md)
- 進捗ボード: [`AGENT-COMMS/BOARD.md`](AGENT-COMMS/BOARD.md)
- 一次の進捗台帳: [`SHARED/CURRENT-RUN.md`](SHARED/CURRENT-RUN.md)

各エージェントは担当ファイルレーンを持ち、共有ファイルへの追記は
「append は可、他エージェントのレポートの上書きは不可、自分の BOARD 行のみ編集可」
という規約です。すべてのレポートには 3 つの見出し
（`やったこと` / `次にやること` / `詰まっている点`）を必ず含めます。

---

## ライセンス

- 本リポジトリの移植コード（`emulator-dev/` 配下の vendored ソース一式）は、upstream の
  [minecraft-linux/mcpelauncher](https://github.com/minecraft-linux/mcpelauncher)
  プロジェクトを Windows 向けに改変した派生物です。upstream プロジェクトは
  **GNU General Public License v3.0** の下でライセンスされており、本リポジトリも
  同じく **GPL-3.0** で提供します（ルートの [`LICENSE`](LICENSE) を参照）。
- 一部のコンポーネントはそれぞれ個別のライセンスに従います（各ディレクトリの
  `LICENSE` / ファイル先頭の SPDX 表記を参照）:

| コンポーネント | ライセンス |
|---|---|
| game-window / jnivm / mcpelauncher-apkinfo / mcpelauncher-elfinfo | MIT |
| mcpelauncher-linker | MIT（`core/` の NOTICE は Apache-2.0 — Android Open Source Project 由来） |
| logger / file-util | Unlicense |
| libc-shim 内の FreeBSD 派生コード | BSD-2-Clause（FreeBSD） |
| その他の BSD / Apache-2.0 部分 | 各ファイルの SPDX 表記に従う |

- 本リポジトリは **Mojang・Microsoft とは無関係の非公式プロジェクト**です。
  "Minecraft" は Mojang Synergies AB の商標です。
- **ゲーム本体・APK・アセットは一切同梱していません。** 正規に購入・入手した
  Minecraft の APK をご自身で `apk/` に配置して使用してください。
