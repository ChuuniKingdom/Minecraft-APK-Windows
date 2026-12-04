# §76 (2026-12-04, ARGENT-7a) - リポジトリ公開準備: release screenshot 3 枚の削除 ＋ README の private 記述の解消 ＋ public-readiness audit

- **やったこと**: ユーザー指示「`Minecraft-APK-Windows` リポジトリを安全に公開すること」の前提で、公開を阻んでいた
  2 つの阻害要因を解消し、公開阻害になり得る残項目を実測で洗い出した。

  **(1) release screenshot 3 枚の削除**（GitHub REST API / `publish-github-release.py` の `GitHub` クラスを流用。token は `git credential fill`）。
  11 release 全てを走査して**画像 asset は 3 件だけ**と確定し、DELETE 3 件を実行して全て HTTP 204 を確認。

  | asset | id | release | 削除前サイズ |
  |---|---|---|---|
  | `verification-main-menu-play-settings-marketplace-signin.png` | 821105268 | v0.1.0-alpha3 | 474,345 B |
  | `verification-signin-connecting-dialog.png` | 821109055 | v0.1.0-alpha3 | 478,564 B |
  | `verification-world-screen-2026-12-02.png` | 820965203 | v0.1.0-alpha1 | 495,671 B |

  削除後 API を再走査 → **残存画像 asset 0 件**。3 枚は `git log --all --diff-filter=A -- '*.png'` /
  `git rev-list --objects --all` のどちらにも**出现过していない**ので、git history の書き換えは不要。

  **(2) alpha3 の release body の PATCH**（release id 465943208）。削除した asset を名指ししていた
  2 つの bullet が死んだ参照になるため、→「公開準備で削除した／観測内容に個人の識別子は無い／
  数値の証跡は acceptance 実測値参照」の注記へ置換。PATCH 後に再取得して **`.png` の文字列残存ゼロ**を確認。

  **(3) README の private 記述の解消**（`README.md`）。`private repo` / `clone には認証が必要` /
  `匿名 clone は不可` の 3 箇所（645-646 / 676-679 / 683 行）を public 前提の記述へ書き換え、
  削除済み PNG への参照 2 箇所（90 / 128-129 行）も「2026-12-04 の公開準備時に削除済み」へ更新。
  書き換え後の grep で `private` / `認証が必要` / `非公開` / `匿名 clone は不可` の残存 0 を確認。

  **(4) ローカルパスの除去**（`emulator-dev/tools/nimbus/build-trace.sh`）。ハードコードされていた
  `repo="/c/Users/GALLERIA_USER/Desktop/Minecraft emulator"` を
  `repo="$(cd "$(dirname "$0")/../../.." && pwd)"` に変更（スクリプト位置からの相対解決）。
  実行して `repo` / `dev` が正しく解決することを確認済み。

- **結果**: 公開阻害要因 2 件を**両方とも解消**。加えて以下を実測確認した。

  - **秘密情報: なし**。追跡ファイル 9,669 件を全文走査（`ghp_` / `github_pat_` / `gh[pousr]_` /
    `sk-` / `AKIA` / `xox[baprs]-` / JWT / `Authorization: Bearer` / `password=…` の各パターン）→ **全 0 命中**。
    `-----BEGIN … PRIVATE KEY-----` の 12 件は**全て upstream AOSP の test fixture**
    （`bionic/apex/com.android.runtime.pem` / `core/adb/apex/com.android.adbd.pem` /
    `core/fs_mgr/libfs_avb/tests/data/testkey_rsa{2048,4096,8192}.pem` と adb の test 内の埋め込み鍵）で、
    秘密ではない公開鍵ペアのテスト素材。
  - **個人メールアドレス: 追跡ファイル本文には 0 件**。148 個の distinct アドレスは全て upstream の
    copyright 保有者（freebsd.org / openbsd.org / netbsd.org / google.com 等）。
    `chuunikingdom@gmail.com` は**本文に 1 件も出ない**（owner 本人のアドレスで、commit author email に
    10 件出るだけ）。public にすると commit author email が公開されるが、これは owner 自身の
    アドレスであり、公開 repo では通常の範囲。
  - **Mojang / 著作物: 追跡ファイル 0 件**。`.apk` / `libminecraftpe.so` / `android-root/` /
    `.mcpack` / behavior pack / GUI 資産はどれも追跡されていない。release zip の中身も 31 entry で
    **画像 0 件**（同梱テキストに private 記述・`GALLERIA_USER` パスなし）。
  - **history**: 385 commit / 52 branch / 11 tag。5 MB 超の blob は 1 件だけ
    （`bionic/benchmarks/malloc_sql.h` 12.2 MB・upstream）。追跡合計 91.7 MB。
    削除済みファイル 557 件は大半が `emulator-dev/baron/` ＋ `emulator-dev/fake-jni/` の upstream tree
    （今は gitignore 済み）。**非 upstream の削除ファイルは `DO-NOT-COMMIT.txt` 1 件のみで、
    中身は `placeholder` の 1 行**（無害）。
  - **残存の軽微項目（いずれも公開阻害ではない）**: ローカル絶対パス `C:\Users\GALLERIA_USER\…` が
    AGENT-COMMS / SHARED の内部通信ログ 169 ファイルにuropaっている（owner 自身の
    ユーザー名なので機密ではないが、公開時は見える）。内部通信ファイルは AGENT-COMMS 559 + SHARED 406 = **965 件**
    が追跡対象で、これらは本 repo の作業記録そのものが公開対象になる。

- **検証**: asset DELETE 3 件 → HTTP 204 ＋ 再走査で残存 0 ／ alpha3 body PATCH 後に GET で `.png` 残存 0 ／
  README 書き換え後の grep で private 系語句 0 ／ `build-trace.sh` の相対パス解決を実行確認 ／
  追跡 9,669 件の秘密情報パターン走査で 0 命中 ／ release zip 31 entry に画像 0 件。

- **次にやること**: `chuunikingdom@gmail.com`（owner 本人）の commit author email 露出は public repo では
  通常のためそのままにする。ローカルパス 169 ファイルは機械的に置換可能なので、owner が
  「公開前に消す」判断をしたら batch で対応する。

- **詰まっている点**: **3 枚の PNG に「実際のゲーマータグ」が写っていたという前提は再現しなかった**。
  画像 7 枚（3 枚フル ＋ 4 枚の合成ズーム）を実際に読み込み、Windows.Media.Ocr で 21 クロップ
  （4 倍 LANCZOS アップスケール）を全文 OCR した結果、見える文字列は **Mojang 側の UI 文字列のみ**で
  個人識別子は 0 件だった。金のロゴ横は Mojang の Pride 版ロゴBeckの **`Pride!`**（名前ではない）、
  右側のネームプレートは汎用の **`Player`**、左下は **`©Mojang AB`**、右下は **`v26.62.x`** と
  **`Dressing Room`** ボタン、world 画面は **`Failed to login` / `Error Code: Mooshroom`** の
  サインイン失敗 UI。**削除の正当性は「個人の識別子」ではなく「Mojang 由来の画面著作物を含む」点**にあり、
  公開リポジトリに著作物画像を残す必要がない -> 削除、という判断で消した（ユーザー指示）。
  `Player` は個人の gamertag ではなく汎用の表示名である点だけ明記しておく。

- **報告 pair §76**: `AGENT-COMMS/messages/2026-12-04-ARGENT7A-PUBLIC-READINESS.md` ＋鏡
  `SHARED/messages/20261204_ARGENT7A_PUBLIC_READINESS.md`（byte-identical）。
