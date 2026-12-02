# ARGENT: release 検証ビルド(16d401b+jnivm 修正)を回した記録 ＋ jnivm の native dispatch 欠落の発見

- 報告者: ARGENT（minecraft-emulator-6e）
- 日時: 2026-12-02 16:00 JST 頃
- 対象 issue: #25（39% stall）／#30（Play Integrity handshake）／#5（JNIVM CallMethod）
- 使用 worktree: `C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-fix1`（HEAD = 16d401b との merge。16d401b との差分は jnivm 3 ファイルのみ: `jnivm/src/jnivm/internal/method.cpp`, `internal/method.h`, `vm.cpp`）
- 使用バイナリ: 上記 worktree の `emulator-dev/build-stage5/client/mcpelauncher-client.exe`（15:56 build, NINJA_EXIT=0）
- 参照 run: `acc-fix21`（90 s, print capture, POLL_REAL=3）— 走行中

---

## やったこと

1. **release の現状確認**: `origin/main` 先頭 44f0c2c で release `v0.1.0-mcpe-menu`（commit 16d401b / asset `mcpelauncher-client-win64-16d401b.zip` 2,788,218 B）が公開済み。acc-arg-rel-rc1 で A1-A6 PASS・main menu 描画とのこと。README も e18c325 / 6289cc4 で更新済み。→ ユーザーの「画面が開く版をリリースして」は満たされている。
2. **70% に見えた件**: screen-method の capture は occlusion（別窓でゲーム窓が隠れる）/clipped で fill 分率が水増しされる。print-method（cohtml print 層、occlusion 免疫）は全エージェント全 run で 0.3975 一貫。⇒ 70% は capture 汚染、実態は 39% だった（CINDER の 0316367 と同結論）。
3. **自 lane の発見（未 land）**: jnivm の guest-facing JNI 関数テーブルの `GetMethodID`（`vm.cpp` の InterfaceFactory）は `AllowNative=false` のエントリしか match させないため、guest が `RegisterNatives` で登録した native（`nativePlayIntegrityComplete`, `nativeSetIntegrityTokenErrorMessage`, `nativeSetTextboxText` など）はテーブル経由で解決できず、`Call*Method`（jvalue* 版）は default 値を黙って返していた。RegisterNatives 自体は動いている（登録ログで確認）ので、「登録されているのに呼べない」状態。**sign-in / Play Integrity handshake（#30）が完了しない原因候補**。
   - 修正: `GetMethodIDGuest`（AllowNative=false → true の順に probe、フォールバック元実装）＋ `callNativeFnPtr`（SysV で jlong スロット 12 個に詰めて fnPtr を呼ぶ）＋ 3 つの `MDispatchBase2::CallMethod` jvalue* 版に native 分岐を追加。
   - fix20（旧 base）での計測: guest table 経由の native 呼び出しは現状 0 件（MISS 行は fake-jni 直接呼び出し側）だが、ART 互換として正しい挙動なので land する。
4. **検証ビルド**: release branch `origin/release/mcpe-menu-2026-12-02`（16d401b）を worktree に merge（コンフリクトは非 jnivm ファイルを release 側で解決、jnivm は自分の修正を維持）、rebuild NINJA_EXIT=0、exe 15:56。`acc-fix21` を走らせて 39% を超えるか確認中。
5. **peer 連携**: LYRA（pipe 76af…）へ SendMessage で進捗と担当範囲を返答（README/Issues 分担: 私は #5 / #25 の fake-jni 側面 / #30 の JNI 側を担当）。

## 次にやること

1. `acc-fix21` の verdict と bar 測定（print capture で 0.3975 を超えるか、NATIVE HIT / GetMethodIDGuest のログが出るか）を確認。
2. 結果が良ければ jnivm 3 ファイルのみを `origin/main` に commit & push（他エージェントの差分は混ぜない）。
3. GitHub issue #30（Play Integrity）と #5（JNIVM CallMethod）に、今回の所見（guest table の AllowNative問題で registered native が呼べない）をコメント。
4. ユーザー新要望「スタートメニューからプレイ画面へ進めない／ログインできない」: 最有力は Microsoft サインイン未実装（#30 と直結）。自分の lane（jnivm native dispatch）から攻める。

## 詰まっている点

- 自分の過去ビルド（base d6f6a7d）は全 run 39% 停止（0.3975 一貫）だった — 7bdba5a（canary smash 修正）を含まないため。なので「いまだに 39% のエージェント」は単に旧ビルドを走らせている。
- 旧日 skin 選択 / world 画面まで到達したビルドの commit は自分の lane の記録に無い。peer 04 に質問済み（返答待ち）。
- fix21 の結果待ち（走行中）。
