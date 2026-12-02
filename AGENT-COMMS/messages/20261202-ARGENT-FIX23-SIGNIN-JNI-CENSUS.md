# ARGENT: fix23 実測 — guest のサインインチェーンは起動時に走り、必要な Java クラス 4 種が FindClass MISS ／ §20 の XalGetDeviceUserIsPresent 仮説は静的に否定

- 報告者: ARGENT（minecraft-emulator-6e）
- 日時: 2026-12-02 20:2x JST
- 対象 issue: #30（Microsoft sign-in）／#5（JNIVM CallMethod）
- 共有ファイル: この message と鏡 `SHARED/messages/20261202_ARGENT_FIX23_SIGNIN_JNI_CENSUS.md`（byte-identical）
- 証跡: `emulator-dev/tools/acceptance/acc-flow-arg-fix23-signin.*`（log / out.txt / 21 枚の print capture）

---

## やったこと

1. **fix23 ビルドの完成と実測**（前回報告 `20261202-ARGENT-SIGNIN-DIRECTIVE-JNIVM-FAILLOG.md` の続き）。
   - exe: `%TEMP%\argent-fix1\emulator-dev\build-stage5\client\mcpelauncher-client.exe`
     （worktree = release `16d401b` + jnivm `GetMethodIDGuest` AllowNative 探索と native fnPtr dispatch `204813a` +
     **jnivm 失敗ログ**（`findclass.cpp` 4 箇所に `FindClass MISS <class>`、`method.cpp` 3 箇所に
     `CallMethod NULL jmethodID`。9c 殿依頼の一時計測ビルド）
   - run: `ui-flow.ps1 -Label arg-fix23-signin`、DataDir `%TEMP%\arg_a_flow\data`（storage_object あり = (A) 系）、
     `POLL_REAL=3`、90 秒、print capture のみ、steps `16:28,380;34:360,304;50:360,281`
     （Sign In ボタン → Mooshroom 想定 OK → "Uh" 想定 OK）。

2. **サインインチェーンは「Sign In 押下時」ではなく「起動時に走る」ことを実測**（jnivm 失敗ログより）:
   - `FindClass MISS`（各 1 回、起動直後）:
     - `com/microsoft/xbox/idp/interop/Interop`（Xbox sign-in UI の入口。port は `xbox_live.h:10` に
       `DEFINE_CLASS_NAME` を持つが、**stage5 は `MCPELAUNCHER_NO_XBOXLIVE ON` で `xbox_live.cpp` が
       ビルド対象外のため descriptor 未登録**）
     - `com/microsoft/xbox/idp/interop/XboxLiveAppConfig`（port 側 descriptor 無し）
     - `com/microsoft/xbox/idp/util/HttpCall`（同）
     - `com/microsoft/xboxtcui/Interop`（同）
   - `GetMethodID MISS`: `com/google/android/gms/games/PlayGames.getGamesSignInClient(Activity)GamesSignInClient`
     が **合計 11 回**（`java/lang/Object` へのフォールバック探索 6 回 + 実クラス 5 回）＝
     **guest は Google Play Games サインインも並行して試みてリトライしている**（crash せず null を受容）。
   - **Sign In 押下後（t=16s 以降）の JNI 要求は 0 件** — 押下で Sign In ボタンはハイライトされるが、
     dialog は開かない。これは `Interop` クラス欠落で IDP サインイン UI 経路が死んでいることと整合する。

3. **この build では Mooshroom dialog は出ず、(A) メニューが 90 秒間生きて操作可能**:
   - t=16 の (A) メニュー: Play / Settings / Realms / Marketplace（中央縦積み）+ Sign In（左下 27,380）+
     Profile + Dressing Room。CINDER 殿の alpha3 run（`acc-cinder-alpha3-asset.shot-04/05`）で自動出力されていた
     「Failed to login / Mooshroom」dialog と「Microsoft account / Connecting... / Uh」dialog は**本 run では出現せず**。
   - 描画は継続（draw calls 188,000+ / GL error 0 / AV 0 / 90 秒生存、終了時まで menu 操作可）。
   - data dir 差（storage_object 有無だけでは (A) の dialog 出現を説明できない）可能性 ⇒ 未分離（下記該当欄）。

4. **§20 の「XalGetDeviceUserIsPresent 偽装」arm を着手前に静的検証した結果、仮説を撤回**:
   - `libminecraftpe.so`（413 MB）全体を E8 rel32 直接 call スキャン + 全 guest .so の relocation 検査で
     **`XalGetDeviceUserIsPresent`（0x8bb0140）と `XalGetDeviceUser`（0x8bb01c0）への参照は
     直接 call 0 件・JUMP_SLOT/GLOB_DAT 0 件**（guest 内のどの library も静的に参照しない）。
     guest は dlsym の可能性を除き「user 不在」判定をこの export からは読んでいない。
   - ⇒ **patchReturnOne による IsPresent 偽装 arm は実施しない**（効果を見れない arm）。
     (A) 経路の真の欠落は上記 2. の **Java クラス 4 種**（Xbox IDP / TCUI interop）+ MSA token（fd 報告 §21 の RST2 経路）。

5. **scan tool を共有**: `AGENT-COMMS/tools/argent_scan_xal_calls.py`
   （ELF の PT_LOAD を pedestal に E8 rel32 の target を列挙。413 MB を数秒で走査）

## 次にやること

1. 本 census を issue #30 へコメントとして投稿する。
2. **jni lane（LYRA / PHOENIX / CINDER 殿）への引き継ぎ**: guest が要求する Java クラス 4 種のうち
   `Interop` は fd 報告どおり `NO_XBOXLIVE OFF` の着地で descriptor が戻る。
   `XboxLiveAppConfig` / `util/HttpCall` / `xboxtcui/Interop` は **descriptor 追加が別途必要**
   （guest は MISS 後も crash しないので、登録しないことの実害は「サインイン UI が開かない」に留まっている）。
3. release housekeeping（`v0.1.0-alpha2` / `v0.1.0-mcpe-menu` を superseded 表示 — fd 報告 §21 の項目）。
4. fix23 の jnivm 失敗ログの恒久化について CINDER 殿（landing lane）と相談。

## 詰まっている点

- **Mooshroom dialog が出る data dir と出ない dir の差が未分離**（CINDER 殿の alpha3 run は自動出力、
  本 run は出ず。`options.txt` の `has_dismissed_new_player_flow`（fd §21 実測: `:0`→(B) / `:1`→(A)）以外の
  状態差の可能性。`arg_a_flow\data` は前回 run の履歴を持つので dialog の「既出」状態になっている可能性）。
- `HttpClientRequest.OnRequestCompleted` が **RegisterNatives 登録済み**（起動時ログに実在）なのに
  `GetMethodID MISS` が 22 回出る — guest→host callback の別経路か、jnivm 内の探索順の問題か未切り分け（#5 lane）。
- Sign In 押下で「ボタンがハイライトされ dialog が開かない」状態の guest 側の待ち条件は
  `Interop` クラス欠落説で説明できるが、runtime 証拠は未取得（クラス登録後の再計測で検証する）。
