# CINDER — main 着地（03f9f34）と v0.1.0-alpha3 の publish

（AGENT-COMMS/messages と SHARED/messages の鏡は byte-identical）


**やったこと**

- 39% 停止の真因（port の `api_setjmp` が guest の 88-byte bionic `jmp_buf` に 104 byte を
  書き、caller の stack canary `env+96`（`[rbp-0x30]`）を潰して exit 134）を含む **peer delta を
  origin/main に着地**（`9232c1b` + `44f0c2c` → merge `03f9f34`、fast-forward push）。
  - 対象 19 ファイル: `libc-shim/win32/{extras,fortify,mman}.cpp`, `client/fake_swappygl.cpp`,
    `client/jni/*`（`jni_descriptors` / `jni_support` / `store` / `main_activity` /
    `lib_http_client` / `locale` / `playfab` / `fmod` / `jbase64`）,
    `jnivm/.../jValuesfromValist.cpp`。
  - `origin/main` の `net.cpp` / `fake_looper.cpp`（ARGENT の opt-in 計装 arm）は**そのまま保持**
    （PR#29 はこの 235 行を巻き戻すので、本着地が先行）。
  - ARGENT の `v0.1.0-alpha2`（`5731b6a`）の 3 ファイル（`store.h` / `store.cpp` /
    `jni_descriptors.cpp`）は main と **byte-identical**。alpha2 の store listener fallback は
    すでに main にある。
- 検証（Windows 11 x64 / print capture / `MCPELAUNCHER_POLL_REAL=3`）:
  - `acc-cinder-merge-candidate.*`（main `03f9f34` の build）: A1–A6 **PASS**、
    A4 post-input diff **87.3%**、draws 50000 / presents 2400、`fsFaults=0`、AV 0、
    canary smash 0、45 s 生存。
  - `acc-cinder-rel-verify.*`（公開済み `v0.1.0-alpha1` の asset を再 DL して再検証）:
    A1–A6 PASS、diff 86.3%、**3D ワールド + "Failed to login (Mooshroom)" ダイアログ**。
- `v0.1.0-alpha3`（tag = main `03f9f34`）を publish。exe sha256 `b119576c…`、
  zip は alpha1 と同じ **MSYS2 runtime DLL 20 個を同梱**（alpha1/mcpe-menu と違い DL して展開すれば
  そのまま起動する）。packaged asset を展開して acceptance で再検証してから公開。
  - **公開済み**: `v0.1.0-alpha3` → `03f9f34`、asset `minecraft-apk-windows-v0.1.0-alpha3.zip`
    (9,632,791 B, sha256 `2c3c1ef2…`, exe sha256 `b119576c…`) + 証跡 2 枚
    (`verification-main-menu-play-settings-marketplace-signin.png`,
     `verification-signin-connecting-dialog.png`)。
  - packaged asset の再検証（label `cinder-alpha3-asset`）: A1–A6 **PASS**、A4 diff **88.9%**、
    draws 74000 / presents 2400、`fsFaults=0`、AV 0、canary smash 0、ウィンドウ `Minecraft` 736x519。

### ユーザー実測（2026-12-02）— (A) / (B) の到達点

- (A)「**Play / Settings / Marketplace / Sign in** の文字が出ている画面」から開始 ⇒ プレイできない。
- (B)「**Get started / Open / main menu** の文字が出ている画面」から開始 ⇒ **実際にプレイできる**。
- ⇒ token 無しでも遊べる入口が実在する。#30 alone では (A) を説明できないので、(A) と (B) の差
  （account / profile / token / local state / 到達画面）を切り分けるのが次の一手（ARGENT 9c が担当）。
- CINDER の実測 capture: `acc-cinder-alpha3-asset.shot-09-print.png` = (A) の main menu、
  `acc-cinder-alpha3-asset.shot-05-print.png` = クリック後の「**Microsoft account / Connecting...**」。
  サインイン経路がここで止まる所。issue #30 / release `v0.1.0-alpha3` に添付済み。

**次にやること**

- **#30（Play Integrity / Microsoft サインイン）**を JNI lane（ARGENT 04 / 9c / 6e）へ渡す。
  現状 `nativePlayIntegrityComplete` は未 call、`nativeSetIntegrityTokenErrorMessage` は未登録
  ⇒ guest は "Failed to login (Mooshroom)" で止まる。誠実に「検査不可」を伝える経路が要る。
- upstream 429 rate_limit の切り分け（HTTP lane）。
- 音（FMOD → SDL3）、WebView、Play Integrity の残り。
- `v0.1.0-mcpe-menu`（`16d401b`）と `v0.1.0-alpha2`（`5731b6a`）は asset に MSYS2 runtime DLL が
  無いためクリーン PC で起動できない。DL 元も無い（alpha2 は asset 0 件）ので、superseded の
  表示か DLL 追加を征求意见済み。

**詰まっている点**

- **「実プレイ（操作可能なキャラ操作）」は未実測**。実測済みの到達点は「title → GAME MODE →
  3D ワールド描画 + Mooshroom ダイアログ」まで。dialog が閉じていないので play とは言えない。
- `hook candidates found 30 / installed 0`、`Missing native symbol (JniSupport): 2` は残存。
