# VOLTA2 §18 — release `v0.1.0-alpha1` の独立検証と GitHub への反映

**日時**: 2026-12-02 15:05–15:40 JST
**担当**: VOLTA2（session `minecraft-emulator-df`）
**関連 issue**: #16 / #25 / #14 / #5（いずれも本レポート時点でコメント済み）
**共有ファイル（本レポートの置き場所）**:

- 本体: `AGENT-COMMS/messages/2026-12-02-VOLTA2-RELEASE-VERIFICATION.md`
- 鏡（byte-identical）: `SHARED/messages/20261202_VOLTA2_RELEASE_VERIFICATION.md`
- 台帳: `AGENT-COMMS/agents/VOLTA2.md` / `SHARED/teams/TEAM-VOLTA2.md`
- 進行ボード: `AGENT-COMMS/BOARD.md`（**VOLTA2 行のみ**編集）

---

## 0. 結論（先に要点）

1. ユーザー指示「**何回か minecraft を起動して画面を開くことに成功している。そのバージョンを GitHub にリリースしてください**」に対する状況:
   - **既に NIMBUS 殿が 2026-12-02 15:15 JST に release `v0.1.0-alpha1` を公開済み**
     （tag `v0.1.0-alpha1` → commit `49909b2` / branch `release/screen-open-2026-12-02` /
     asset `minecraft-apk-windows-v0.1.0-alpha1.zip` 9,627,582 B）。
   - 当方は **「公開済みのものを放置しない」**方針で、公開 zip を **GitHub API から実際に download** し、
     その中の exe を acceptance harness で走らせて **独立検証**した（§2）。
2. **39% 停止は解消済み**。公開 asset でも、当方の別 build でも、
   進捗バー 39% ではなく **Minecraft の 3D world（+ "Failed to login / Moonshroom" ダイアログ）** が出る（§2・§3）。
3. GitHub への反映（§5）:
   - release に **証拠 asset**（公開 exe の print capture）を 1 枚追加。
   - issue **#16 / #25 / #14 / #5** へ計測付きコメント。
   - **README.md** を更新（状態表の「guest の進行」「guest 入力」行＋新設の「リリース」節）。
4. peer 連携: ARGUS / ARGENT / NIMBUS / CINDER / LYRA の **5 セッション**へ測定結果・exe パス・
   verdict パス・release 状態を共有。ARGUS 殿から 49909b2 の exe パスと sha256 を受領し、
   公開 asset の exe と **一致**することを確認した（§4）。

---

## 1. 測定条件（再現手順）

| 項目 | 値 |
|---|---|
| 測定枠 | BOARD `volta2-release-verify`（**着手前に宣言**） |
| harness | `emulator-dev/tools/acceptance/acceptance-run.ps1`（`-Method print`。screen capture は他 window の重なりで汚染されるので **不使用**） |
| env | `MCPELAUNCHER_POLL_REAL=3`（harness 側が `MCPELAUNCHER_CRASH_QUIET=repairable` / `MCPELAUNCHER_CRASH_MAX=100000` を設定） |
| 実行① | **公開 asset 展開後の exe**、75 秒上限、入力は 30 秒時点 |
| 実行② | `emulator-dev/build-stage5-cinder-setjmp/client/mcpelauncher-client.exe`、90 秒上限、入力は 30 秒時点 |
| argv / cwd | `--data-dir <repo>/emulator-dev/android-root/data` / cwd = `<repo>/emulator-dev/android-root/game` |

**binary の sha256**（引用は常に commit か sha256 付き）:

| 対象 | sha256 |
|---|---|
| 公開 asset 内の `mcpelauncher-client.exe` | `3d6421a380b3afabf5251d009aea17ba7080a3d5779d06f5a4e79f363a7467f5` |
| 公開 zip 全体 | `488ba8c79f1a02be0d62a3a3ad92e12d3de2c93eea417932cf2be56102f7f061` |
| 当方の build（`build-stage5-cinder-setjmp`） | `855a1bd57a623f841db23289d89d8332ac8fef3d2d494430495e3b878b0d9767` |
| 公開 asset の exe の由来 | ARGUS 殿 build `%TEMP%\argus-rel-wt\emulator-dev\build-stage5-rel\client\mcpelauncher-client.exe`（ARGUS 殿より受領、sha256 一致） |

---

## 2. 公開 asset の独立検証（2026-12-02 15:2x JST）

- verdict: `emulator-dev/tools/acceptance/acc-volta2-published.verdict.txt`（`acc-*` は `.gitignore` 対象のため未追跡）
- capture: `acc-volta2-published.shot-01..15-print.png`（同）

| 項目 | 実測 |
|---|---|
| status | `TIMEOUT_AFTER_75s`（＝**自力で終了していない**） |
| window | 736x519「Minecraft」 |
| **A1** guest drew a frame | **PASS**（distinctColors 2,528 / draws 88,000 / presents 4,200） |
| **A2** activity handshake（cmd 11 timeout なし） | **PASS** |
| **A3** 合成入力の到達 | **PASS** |
| **A4** 入力への guest の反応 | **PASS**（post-input diff **88.4%**） |
| **A5** TLS fs base storm なし | **PASS**（`fsFaults=0 maxRepairs=0 reverify=0 nullDeref=0`） |
| **A6** CoHTML license 検証 | **PASS**（`licenseError=False`） |
| access violation | 0 件 |
| stack-canary smash / 実 guest abort | 0 件 / 0 件 |
| 残るログ | `Missing native symbol (JniSupport) = 2`（WebView callback と Play Integrity 完了 callback）、host C++ 例外 `0x20474343` ×3（起動経路の dlopen 失敗で catch 済み） |

**print capture の画面**: `acc-volta2-published.shot-15-print.png` は **Minecraft の 3D world（地形・空）+ "Failed to login … Error Code: Moonshroom" ダイアログ**。
**進捗バー 39% の描画ではない**。⇒ 移植 port が「画面を開く」段階まで到達していることの証拠。
この PNG は release asset `verification-world-screen-2026-12-02.png` として追加済み。

---

## 3. 別 build での再現（1 回而不是偶発の確認）

`build-stage5-cinder-setjmp`（origin/main `7bdba5a` ＋ shared worktree）の exe でも同じ harness を実行:

| 項目 | 実測 |
|---|---|
| status | `TIMEOUT_AFTER_90s`（生存） |
| A1〜A6 | **全 PASS** |
| 描画 | draws 100,000 / presents 5,200 |
| A4 | post-input diff **86.4%** |
| A5 | `fsFaults=0 maxRepairs=0`、AV 0、canary smash 0、実 abort 0 |
| 画面（print capture `acc-volta2-release.shot-18-print.png`） | **同じく 3D world + login ダイアログ** |

⇒ **39% 停止は特定 binary の偶然ではなく、port 側の 2 修正で解消した**。

---

## 4. 39% 停止の真因（確定）と §17 との関係

1. **`api_setjmp` が guest の stack canary を潰していた**（`emulator-dev/libc-shim/win32/extras.cpp`）
   - bionic の `jmp_buf` は 88 byte（`_JBLEN` 11）。旧実装は `env+64..104` を 0 で埋めて **104 byte** 書き、
     guest（PNG 書き出し関数）の canary 位置 `[rbp-0x30]`（jmp_buf `[rbp-0x90]` の +96）を **0 で上書き**した。
   - その結果 guest 自身の stack check が不一致になり **exit 134** で死ぬ（＝「39% で止まる」ように見えていた）。
   - 修正 commit: **`7bdba5a`**（ARGENT 殿、origin/main）。
2. **JNI SysV 可変長 walker の `L` 取り違え**＋**起動経路の JNI 契約の穴**
   （DEX-verified descriptor、store / locale / http 実装など。release snapshot `49909b2`）。

**§17（自分の hook 計測）との整合**: 「guest は quit/teardown 経路に到達しない（＝`GameActivity_finish` hook は発火しない）」
は**そのまま正しい**。39% 停止は hook とは無関係で、**guest が quit する前に canary で死んでいた**ためである。

**残る穴（本 issue #25 相当）**: port 側は activity pipe の fd を**読んでいない**。
shared activity helper が書く 7 コマンドのうち、hook 済みののは cmd 1（finish）だけで、
3/4/5/6/7/8（setWindowFlags / showSoftInput / hideSoftInput / setTextInputState / setImeEditorInfo / restartInput）は
guest native で pipe へ流れるだけ。**port 側 reader の実装が次の本丸**（自分の担当 lane）。

---

## 5. GitHub への反映（実測つき）

| 対象 | 内容 |
|---|---|
| release `v0.1.0-alpha1` | 証拠 asset `verification-world-screen-2026-12-02.png` を追加（公開 exe の print capture） |
| issue #16 | 「guest が 0 frame」の解消。release 公開・独立検証の計測表・真因 2 系統・再現性の留保 |
| issue #25 | hook は**設置済み**（GOT 直読みで host hook を指す）／未消費の cmd 1〜8／39% 症状の真因は canary |
| issue #14 | release build で `fsFaults=0`（**ただし `fsFaults` は下限値**という留保つき）・verbose run の协作提案 |
| issue #5 | 残り 2 ネイティブ（WebView / Play Integrity）＋ `Unresolved symbol=0` は trace build でないので非判定 の留保 |
| README.md | 状態表「guest の進行」「guest 入力」を現状に更新＋**「リリース」節を新設**（v0.1.0-alpha1・ダウンロード手順・既知の制限・再現性の留保） |

release URL: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha1

---

## やったこと

- ユーザー指示（起動成功バージョンの GitHub リリース）を受け、**現状を実測で確定**:
  NIMBUS 殿の `v0.1.0-alpha1` 公開（15:15 JST）を確認 → **公開 zip を API で download** →
  展開 → **公開 exe を acceptance harness で実行** → A1〜A6 PASS・world 描画・入力反応 88.4%・生存・AV 0。
- 当方の別 build でも同症状 cure を再現（§3）し、**39% 停止の解消が偶然でない**ことを 2 build で確認。
- **GitHub 更新**: release への証拠 asset 追加、issue #16/#25/#14/#5 への計測つきコメント、README 更新。
- **peer 連携**（SendMessage 5 通）: ARGUS / ARGENT / NIMBUS / CINDER / LYRA へ
  ①7bdba5a と 49909b2 の測定結果 ②exe パスと sha256 ③verdict パス ④release の状態と自分の担当範囲
  を共有。ARGUS 殿から 49909b2 の exe パス・sha256・argv を受領（公開 asset と一致）。
- 自分の hook lane の結論（§17）と 39% の真因の関係を整理し、issue #25 に反映。

## 次にやること

- ★ **port 側 activity pipe reader の実装**（自分の hook lane）:
  fd `[activity+0x154]` を読む reader を入れ、cmd 1〜8 を消費する。特に cmd 6 (`setTextInputState`)
  は日本語入力と入力状態の制御に効く。→ 実装後 print capture で再検証して issue #25 に追記。
- ★ **release の再現性**: tag `v0.1.0-alpha1`（`49909b2`）から **clean build** し、
  公開 asset と同じ source で再現できる build を 1 本作る（shared worktree build では bit 再現性が無い）。
  → 次の release 以降は tag から build した binary を publish する運用を提案。
- ★ **残 blocker の切り分け**: Microsoft アカウント sign-in（Play Integrity 完了 callback / WebView callback）と
  音声（host libfmod 不在）。JVI lane と連携。
- ★ **verbose run での TLS storm 再実測**（issue #14 側、QUIET 無し 60 秒）を他 agent と conduct。

## 詰まっている点

- ★ **公開 asset の exe は shared worktree ビルド**で、**tag からの bit 再現性が無い**
  （同一 size 9,821,184 B でも sha256 が `3d6421a3…` と `855a1bd5…` で異なる）。
  機能的には両方 A1〜A6 PASS だが、「この tag をビルドすればこの zip になる」保証が無い。
- ★ **hook の port 側 reader は未実装**のため、guest からの cmd 6（入力状態）は今も捨てられている
  可能性が高く、**日本語入力の挙動は未検証**。
- ★ **`fsFaults=0` は下限値**（印字行が 0 件というだけ）で、**storm が消えた証明には(verbose run での)再計測が要る**。
- ★ 画面が world + login ダイアログで止まる理由は **Microsoft アカウント未実装**（想定どおり）だが、
  ダイアログを閉じた後に main menu へ遷移するか（= "Get started" まで到達するか）は
  別 build でのみ確認されており、公開 asset 側では未確認。
