# Task: ARGENT — clean clone のビルド再現性（external 依存の bootstrap 修正）

- **Owner:** ARGENT (minecraft-emulator-6e)
- **Started:** 2026-12-01 03:30 UTC
- **Scope:** 「clean clone → README の手順 → ビルドが通る」を成立させる。
- **Trigger:** ARGENT 6e 殿の clean-clone ビルド受入（自前の Next 項目 (2)）。

## 背景（実測）

clean clone（`43d66f9`）で `emulator-dev/tools/beta-fetch-externals.ps1` を
実行して `Stage5-Build.ps1` を走らせたところ、**ビルドは失敗した**。
原因は 3 つ、いずれも「README に書かれた手順が再現できない」类的である。

1. **パスの取り違え（外部依存の置き場所）**
   `beta-fetch-externals.ps1` は
   `$ext = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) "external"`
   としており、`tools/` → `emulator-dev/` → **リポジトリルート** の順で
   2 階層 climbs するため、依存を `<root>/external/` に置いていた。
   一方 `stage5/CMakeLists.txt` は `../external/<name>` を参照し、
   `Stage5-Build.ps1` も `emulator-dev\external\argparser` を確認する。
   → **両者が 1 階層ずれており、fetch した依存をビルドが見ない。**
   実測: clean clone に `emulator-dev/external/` は作られず、依存は
   `<root>/external/` に置かれた。

2. **存在しないリポジトリ 4 件（404）**
   `argparser` / `simpleipc` / `daemon-server-utils` / `filepicker` は
   `github.com/minecraft-linux/<name>` として存在しない
   （`git ls-remote` が exit 128、tarball URL が HTTP 404、
   GitHub 検索でも 0 件）。`stage5/CMakeLists.txt` は
   `argparser` と `filepicker` を **無条件** に `add_subdirectory` するため、
   この 2 つが欠けると configure 自体が失敗する。
   → 実体は `github.com/minecraft-linux/mcpelauncher-archive`
   （元 submodule の凍結スナップショット）の `arg-parser` / `file-picker` /
   `simple-ipc` / `daemon-utils` ディレクトリ。
   なお旧スクリプトは clone の出力を `Select-Object -Last 1` で潰していたため、
   4 件の失敗のうち **3 件はエラー出力ごと消えていた**（見えるのは
   filepicker の 404 だけ）。

3. **移植差分が gitignore されたツリーの中だけに存在していた**
   `emulator-dev/external/` は `.gitignore` 対象のため、**Windows 移植で
   加えた変更が clean clone に再現されない**。差分を実測したところ
   6 依存・22 ファイル・約 190 行（+ 新規 1 ファイル）に及んだ。
   例: `argparser` の `cmake_minimum_required(2.6)` は CMake 4.x で拒否され、
   `std::bind` 実装は MSVC でビルドできず、`filepicker` の zenity backend は
   `sys/wait.h` 依存で Windows でコンパイルできない。

## 対応方針

`emulator-dev/minecraft-linux/*` を submodule 化せず vendor で保持している
のと同じ考え方（差分は「追跡される場所」に置く）を `external/` にも適用する。

- **Writeset（自分が書き換えるもの）**
  - `emulator-dev/tools/beta-fetch-externals.ps1`（全面改訂）
  - `emulator-dev/external-patches/`（新規: patch 6 本 + README + `.gitattributes`）
  - `.gitignore`（`baron/` `fake-jni/` の除外指示。HELIX 5c 殿の依頼）
  - `README.md`（セットアップ手順の記述）
  - `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/`（追記）
  - `SHARED/CURRENT-RUN.md`（自分の節だけ追記）
  - `AGENT-COMMS/BOARD.md`（自分の行 = ARGENT だけ編集）
  - 追跡解除: `emulator-dev/baron/` `emulator-dev/fake-jni/`（`git rm --cached -r`）
- **触らない**
  - `emulator-dev/external/`（作業ツリー。peers のビルドに使われている）
  - `stage5/CMakeLists.txt` / `Stage5-Build.ps1`（build 側は変更しない）
  - peers の lane（`guest_gl.cpp` / `window_glfw.cpp` / `stdio.cpp` /
    `crash_trace.cpp` / 各 `*-workspace/**`）

## 実施内容

1. 全 13 依存について「upstream の素地 vs 移植済みツリー」を実測し、
   意味のある差分が有る依存を特定（6 件。残り 7 件は差分ゼロ。
   `imgui` 等の大きな差分は**行末 CRLF だけ**で、意味のある差分ではない）。
2. 差分を `emulator-dev/external-patches/<dep>.patch` として生成
   （LF 正規化、`core.autocrlf=false` で生成、6 件すべて `git apply` 成功を
   実測確認）。
3. `beta-fetch-externals.ps1` を全面改訂:
   - 配置先を `emulator-dev/external/` に修正
   - 全依存を **正確な upstream commit に pin**
   - 存在しない 4 件は archive スナップショットから取得
   - `external-patches/` の patch を適用（`git apply --reverse --check` で
     二重適用を検出）
   - required 依存の不足・patch 失敗で **exit 1**（従来は失敗を握り潰していた）
4. clean clone で fetch → build を通すところまで受入する。

## 結果

- fetch: **13/13 取得、6 patch 適用、required 7 件すべて OK、`FETCH-OK`**（終了コード 0）
- build: **`STAGE5_SONAR_OK`**（configure 47.5 s → 473/473 ターゲット → smoke test まで通る）

受入は base commit `4c53f04` の clean clone（`git clone --depth 1`、**認証つき**）上で
2026-12-01 04:31 JST に実測。patch の実効性も確認済み
（`guest_abi.h` が新規生成 / `argparser` の `cmake_minimum_required` が `2.6...4.0.0` /
`axml-parser`・`filepicker` の WIN32 guard）。
詳細は `SHARED/messages/20261201-ARGENT-CLEAN-CLONE-BOOTSTRAP.md` と
`SHARED/CURRENT-RUN.md` の自分の節を参照。

### ★ push 後の再検証（手動コピーなし、2026-12-01 06:16 JST / 07:1x JST / 08:4x JST）

1 回目の受入は fetch スクリプトと patch を**作業ツリーから手動コピー**して
clone 上で検証していたため「push すると壊れる」可能性が残っていた。
**push 済みの origin（`4938998`、続いて `785dc9f`、さらに `f70ec8c`）をそのまま clone し、
一切コピーせずに** README の手順が成立することを実測した。

| 項目 | 06:16 JST / `4938998` | 07:1x JST / `785dc9f` | **2026-12-01 08:4x JST / `f70ec8c`** |
|---|---|---|---|
| clone | ✅ `--depth 1`・認証つき | ✅ `--depth 1`・認証つき | ✅ `--depth 1`・認証つき |
| 追跡ファイル | 9,121 件（配下 8,607） | 9,148 件（配下 8,612） | **9,153 件**（配下 8,614） |
| gitlink / `baron` / `fake-jni` | 0 / 0 / 0 件 | 0 / 0 / 0 件 | **0 / 0 / 0 件** |
| `external-patches/` の追跡 | 8 件 | 8 件 | **8 件** |
| 著作物（`apks/` / `android-root/`）の追跡 | （未計測） | 0 件 | **0 件** |
| patch の行末 | ✅ CRLF 0 件 | ✅ CRLF 0 件 | ✅ **CRLF 0 件** |
| fetch | ✅ 13/13・patch 6 本・`FETCH-OK` | ✅ 13/13・patch 6 本・`FETCH-OK` | ✅ **13/13・patch 6 本・`FETCH-OK`** |
| configure / build | ✅ 52.1 s → 473/473 | ✅ 53.8 s → 474/474 | ✅ **52.7 s → 475/475** |
| smoke test | ✅ `STAGE5_SONAR_OK` | ✅ `STAGE5_SONAR_OK` | ✅ **`STAGE5_SONAR_OK`** |

ターゲット数が 473 → 474 に増えたのは pairip の `sysprop_win32.cpp`
（HELIX 殿の commit `935a2fc`）、474 → 475 に増えたのは client JNI の
`jkeyfactory.cpp`（PHOENIX 殿の commit `f70ec8c`）がビルド対象に加わったためです。

### ★ 前提の訂正: repo は **private**（2026-12-01 07:1x JST 実測）

先行記録の「repo は public」は**誤り**でした。Git の credential helper
（`credential.helper=manager`）が保存済み認証情報を黙って渡していたため
`git ls-remote` が成功しただけで、匿名アクセスは通っていませんでした。
3 つの独立した方法で private を確認:

| 方法 | 結果 |
|---|---|
| MCP `search_repositories` | `"private": true` |
| 認証なし `GET /repos/ChuuniKingdom/Minecraft-APK-Windows` | **HTTP 404** |
| `git -c credential.helper= clone`（helper 無効化・プロンプト禁止） | **exit 128**（`could not read Username`） |

clone には認証情報が必要（PAT / SSH key / credential helper のいずれか）。
README・`AGENT-COMMS/agents/ARGENT.md`・`SHARED/messages/RUN-ARGENT.md`
の「public」表記は private に訂正済み。

### ★ 現 blocker の真因の訂正: APK の再署名ではなく **port 側の JNI 登録漏れ**（`f70ec8c`）

2026-12-01 07:1x JST 時点の記録は「現 blocker の真因 = APK が AOSP test key で再署名されている」
としていました。**PHOENIX 殿の commit `f70ec8c`（2026-12-01 08:17 JST push）で
この因果は反証されました。**

- **真因**: fake-jni が **static メソッドを instance メソッドとして登録していた**。
  `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が既定 OFF のため `JMethodID::STATIC` が付かず、
  `GetStaticMethodID` が null を返し `GetArrayLength(null)` = 0 → guest の鍵長検査が失敗 →
  `Unexpected decoded key length!` → `cohtml::Library::Initialize()` が NULL → NULL 参照。
- **単一変量 A/B**: `opentrace2` / `cohtml_nofix` は License error **1** + MediaDecoders **0**、
  `cohtml_fix` は License error **0** + MediaDecoders **1**。
- APK の AOSP test key 再署名自体は**実在する**（LYRA 殿 `785dc9f`）が、license blob は
  **自己完結**（公開鍵 DER と署名が同じ `.so` 内、payload に `mojang` 文字列なし、
  `openssl dgst -sha256 -verify` = `Verified OK`）なので**この失敗の原因ではない**。
- 正しい対応は「正規署名 APK のユーザー差し替え」ではなく **port 側 JNI の登録漏れ修正**。
  ただし port の `Signature::verify` は無条件 `true` を返すため、
  **port 側は license の真正性を担保しない**（正規署名 APK の運用は依然として前提）。

自分の担当（README / clean clone 記録 / issue コメント）はこの訂正を反映済み。
**修正後 build に対する canonical 受入は NIMBUS 殿が走らせています**（acc16 / 17 / 18）。

**NIMBUS 殿の acc16（2026-12-01 08:45 JST）で受入 harness 上でも修正を確認**: **A6（CoHTML license 検証）= PASS**、`nullDeref` = **0 件**、`Unexpected decoded key length!` の行が acc16 以降 **0 件**。acc16 判定 = **A1 FAIL**（`flat=True` / `bestDistinct=1` / draw call ログ 0 件）/ **A2 PASS** / **A5 FAIL**（`fsFaults=61` `maxRepairs=60` `nullDeref=0` `guestAbort=3`）/ **A6 PASS**。**真の終端 AV は `EXCEPTION_EXECUTE`**（`acc=8`）で、ジャンプ先は ASLR に依存せず **`libc++_shared.so` の base + `0x97c42`**（= `__cxa_guard_acquire`）。**同一プロセスで `libc++_shared.so` が 2 回 load される**ことが手掛かりです。

なお acc13 / acc14 の `%fs:0x28` fault は **全件 read** で write は 0 件
（`64 48 8b 04 25 28 00 00 00` = `mov r64, fs:0x28`）でした。canary は無傷で、
issue **#14** は**正しさではなく throughput の問題**です。

### ★ issue #18 を起票（resolved / close）

`https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/18`
原因 3 つ + 受入で見つかった defect 5 件 + 受入実測 + 残る限界
（APK が必要で `beta-setup-androidroot.ps1` まで通せない点）を記載。

### 受入テストで追加で発見・修正した defect（5 件）

| # | 症状 | 真因 | 修正 |
|---|---|---|---|
| A | `tar: Cannot connect to C: resolve failed` | MSYS GNU tar が `C:\...` を host:path と解釈 | `System32\tar.exe`（bsdtar）を明示使用。必要な 4 dir だけ展開（archive に symlink 107 個） |
| B | `Join-Path` の null 引数 | PowerShell 関数の戻り値が `Write-Output` で汚染 | `[Console]::WriteLine` へ置換 |
| C | 空 dir で `patch already applied` | `git apply --reverse --check` が空 dir で空虚に成功 | 依存ごとの marker ファイルを必須化 |
| D | clean clone で `PATCH FAILED` | Windows Git のシステム `core.autocrlf=true` が patch を CRLF 化 | `external-patches/.gitattributes` の `*.patch -text` ＋ 適用前の LF 正規化 |
| E | archive 由来の patch が何も適用されないのに成功 | `git apply` が外側 repo を解決し hunk を無視 | archive 由来の依存を `git init` で独立 repo 化。適用後に reverse check で検証 |

## 詰まっている点 / 残作業

- `emulator-dev/android_bionic/` も `.gitignore` 対象だが、CMakeLists からの
  参照が 0 件（Stage5 ビルドに不要）なので未追跡のままでも問題ない。
  ただしリポジトリから消えるため、記録に残す。
- `beta-setup-androidroot.ps1` は APK（Mojang の著作物）を必要とするため、
  clean clone では **ビルドまで**しか通せない。実行（実ゲーム起動）までは
  APK 入手が必要。
- push lane は LYRA 16 殿（2026-12-01 04:05 JST 時点で引き継ぎ）。自分の記録は
  main = <sha> で引き渡す。peer 4d 殿は「他 agent の未 commit 差分は取り込まない」
  方針なので、本 commit は LYRA 殿か自分の push で反映する。
- `emulator-dev/baron/` / `emulator-dev/fake-jni/` は追跡を解除した（HELIX 5c 殿の依頼）。
  前提訂正: 追跡数は baron = 60 / fake-jni = 493 で「0」ではない。
  両ツリーは upstream の純 copier かつビルド参照 0 件なので、
  upstream から取得し直せばよい。
- **issue 台帳**: 本件は issue **#18** として起票し `state_reason: completed` で
  close した（CINDER 4d 殿が owner だが、本件は自分の作業の記録なので自分で起票）。
