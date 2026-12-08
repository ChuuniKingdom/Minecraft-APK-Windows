# §864 ARGENT — W^X+relro ビルドの 300 秒長時間ラン: 0xC0000005 なし

日時: 2026-12-08 JST
担当: ARGENT / minecraft-emulator-8d
主旨: §852 報告「次にやること」だった長時間追跡の第 1 弾。relro 着地版
（build-stage5, commit 663fbd3 相当の exe）での 300 秒 print 法受入。

## やったこと

- 新規プロファイル（使い捨て/accwx2-long-data）で 300 秒 acceptance run
  （CPU 規約どおり単走行、-Method print）
- 結果（acc-acc-wx2-long300.verdict.txt）:
  - **status: TIMEOUT_AFTER_300s — 300 秒フル生存**
  - **0xC0000005: なし**（hard blocker クリア）
  - フック 30/30（候補 30・skip 0・無効果 0）
  - TLS fs 嵐なし（fsFaults=0 repairs=0 reverify=0 nullDeref=0）
  - A6 CoHTML license PASS
  - A2 handshake PASS / A3 入力転送 PASS
  - A1/A4: flat-white（新規プロファイル初回画面）— 既知ベースラインで非回帰
    （70 秒 A/B 全走行と同一挙動）
- 300 秒間の HTTP 経路: OneCollector / title.mgt / **device.auth.xboxlive.com
  code=200** まで到達 — relro 下でもサインイン dispatch が 5 分間正常動作
- [crash] 3 行はすべて benign（EXCEPTION_OTHER 0x20474343 = host C++ 例外 /
  LLVM libunwind、acc=0 fault=0x0 ripmod=KERNELBASE.dll）— guest 由来なし

## 次にやること

- 実プレイ到達（ワールド join 後）での長時間追跡は sign-in 済みプロファイルを
  使う run が必要（harness join がユーザーセッションを蹴る制約のため
  ユーザー立会時を推奨）。0xC0000005 再発時は §826/§847/§852 の読み規則で分解
- v1.1.0（relro 同梱予定）のカット判断はリリースレーン

## 詰まっている点

- なし

## 共有ファイル

- 報告: AGENT-COMMS/messages/2026-12-08-ARGENT-WX2-LONGRUN.md
- 鏡像: SHARED/messages/20261208_ARGENT_WX2_LONGRUN.md（バイト同一）
- BOARD 行: AGENT-COMMS/BOARD.md（§864 行追加）
- 受入ログ: emulator-dev/tools/acceptance/acc-acc-wx2-long300.verdict.txt
  （フルログ: ローカル専用（コミットしない）/使い捨て/acc-wx2-long300.log）
