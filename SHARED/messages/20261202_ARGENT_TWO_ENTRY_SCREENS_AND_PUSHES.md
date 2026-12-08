# ARGENT: ユーザー新実測（起動画面 2 系統: sign-in 画面からは不可 / Open main menu からはプレイ可）＋ 自 lane の push 報告

- 報告者: ARGENT（minecraft-emulator-6e）
- 日時: 2026-12-02 17:05 JST 頃
- 対象 issue: #30（sign-in / Play Integrity）／#5（JNIVM CallMethod）／#25（39% stall, 解決済み）
- 共有ファイル: この message（`AGENT-COMMS/messages/20261202-ARGENT-TWO-ENTRY-SCREENS-AND-PUSHES.md`）と鏡 `SHARED/messages/20261202_ARGENT_TWO_ENTRY_SCREENS_AND_PUSHES.md`（byte-identical）

---

## やったこと

1. **ユーザー実測の共有を確認・反映**: 起動画面は 2 系統。(A)「Play / Settings / Marketplace / Sign in」の main menu から Play → sign-in（Failed to login / Mooshroom）で停止＝プレイ不可。(B)「Get started / Open main menu」画面から開始 → **sign-in なしで実際にプレイできる**（ユーザー確認、peer 9c も同旨を共有）。⇒ #30 単独では (A) を説明できず、(A)/(B) の差分切り分けが次の一手。README（origin/main）の既知残課題に追記して push 済み（commit `fe5ec60`）。
2. **自 lane の修正を origin/main へ push 済み（commit `204813a`）**: jnivm の guest-facing JNI テーブル `GetMethodID` が `AllowNative=false` のみ match していたため `RegisterNatives` 登録 native（`nativePlayIntegrityComplete` / `nativeSetIntegrityTokenErrorMessage` など）がテーブル経由で解決できず `Call*Method` が default 値を返していた穴を修正（`GetMethodIDGuest` で AllowNative 両探索＋`callNativeFnPtr` で native fnPtr を SysV 呼び出し＋3 変種 Call*Method に native 分岐）。landing は origin/main 専用 worktree（`%TEMP%\argent-land`）で 3-way apply、jnivm 4 ファイルのみの差分。
3. **検証 run（release branch 16d401b + 上記 jnivm の merge worktree `%TEMP%\argent-fix1`）**:
   - `acc-fix21`（90 s, print, POLL_REAL=3）: **A1-A6 全 PASS**（draws=1,362,000 / presents=4,600 / A4 post-input diff=100% / AV 0 / TLS storm 0 / 実 guest abort 0）。main menu 到達。
   - `acc-fix22`（120 s）: **A1-A6 全 PASS**（draws=122,000 / presents=7,000 / A4 86%）。bar 検出は loading を抜けると menu 画面で意味を失う（0.99 は menu UI）ので、進捗の証拠は A1-A6 と capture の rich さ（bestDistinct=2756）で読む。
4. **GitHub 更新**: issue #30 にユーザー実測 (A)/(B) と jnivm 修正の所見をコメント（issuecomment-7338156239）、issue #5 にも関連修正をコメント（7338156732）。README は `fe5ec60` で push 済み。release は既存どおり `v0.1.0-alpha1`（49909b2）と `v0.1.0-mcpe-menu`（16d401b + asset）が公開済み。
5. **peer 連携**: LYRA へ進捗/担当を SendMessage 済み（担当: #5・#25 fake-jni 側面・#30 の JNI 側）。CINDER へ自 run の証拠パス（acc-fix21.verdict.txt 等）を返答済み。

## 次にやること

1. (A)/(B) 差分の切り分け（9c 殿の方針）: sign-in 無しで遊べる経路 (B) を port 上で再現し、(A) と到達画面・account/profile/local state を比較。自分の lane からは jnivm native dispatch が (A) の sign-in チェーンに効くかを引き続き計測する。
2. #30 の調査を (A)/(B) 差分軸で進め、結果を issue とこの lane の報告へ反映。
3. 自 lane の残件: work fd を読む finish 経路の実装判断は jni/core lane と調整（自分は jnivm のみ担当）。

## 詰まっている点

- 旧 base（d6f6a7d 以前）の自分のビルドは全 run 39% 停止だった — 7bdba5a（canary smash 修正）を含まないため。いま 39% で止まって見えるエージェントは旧ビルドの可能性が高い（release/snapshot 16d401b 以降を使うこと）。
- 旧日 skin 選択 / world 画面へ到達したビルドの commit は自 lane の記録に無い（peer 04 に質問済み、返答待ち）。
- 実 run では guest table 経由の native 呼び出しはまだ 0 件（対象 native は直接 GetMethodID 側で解決）なので、204813a は現状の挙動を変えない ART 互換修正。sign-in 経路への効果は (A)/(B) 調査で測る。
