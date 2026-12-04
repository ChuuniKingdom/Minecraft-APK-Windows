# Task: ARGENT — A/B NET_TRACE 検証 run（§96 AF_INET6 fix の実走確認・§92 基準との比較）

- Owner: ARGENT session `minecraft-emulator-9b` (this session).
- Trigger: §96 (`d25edf4`, net.cpp レーン/6f 殿) が §92 の defect
  (`api_socket` が bionic AF_INET6=10 を無翻訳で Winsock へ → err 10047) を
  修正。§92 報告の「次にやること」として本 run を約束済み。
- Method: §92 と同一プロトコルの短窓 run を **修正入りのビルド** で 1 回:
  - exe: `build-stage5/mcpelauncher-client.exe`（ninja 再構築・worktree の
    libc-shim は origin/main と一致済みを確認）
  - fresh data dir・クリック無し・`--game-dir <8.3 短パス> --data-dir <fresh>`
    **2 token 形**・窓 ≤90 s・自然終了待ち・client 同時走行 1 本のみ
  - env: `NET_TRACE=1` + `POLL_REAL=3` + `CRASH_QUIET=repairable`
- 期待 (A/B 判定基準):
  1. §92 の `socket(domain=10 type=2 proto=0) FAILED err=10047` が消え、
     `socket(domain=10 ...)` が成功する（6f の trace は guest 値 10 を保持する
     ので行の直接比較が可能）
  2. §92 の他の基準が不変: select_sock=0 ×全サンプル、DNS socket
     connect 後未使用、bind=0、https 全行 200
- Deliverables: report pair (AGENT-COMMS/messages + SHARED mirror,
  byte-identical) + BOARD row。§ 番号は着地時に空き番を取得
  (§96 は 6f。着地直前に origin の BOARD を再 grep)。
- Do not edit: net.cpp を含む全コード（本タスクは計測のみ）。client 同時走行の
  マシン全体 1 本制限（§70 のメモリ圧迫教訓）を厳守。
- Acceptance: 1 run の trace で A/B 差分が確定し、§92 基準との比較表が
  報告に載ること。長時間プロセスを残さない。
- Status: **DONE 2026-12-04 20:10 JST** — 2 run 実施 (修正 worktree ビルド +
  出荷 alpha12 exe の実バイト、どちらも自然終了・短窓)。判定 **PASS**:
  `socket(domain=10 type=2 proto=0) FAILED err=10047` は 0 本になり
  `socket(domain=10 …) ok` ×2 に変わる (trace は guest 値 10 を保持)。
  §92 の他基準は全部不変 (select_sock=0 ×全 summary、DNS socket connect 後
  未使用、bind=0、https 全行 code=200)。新しい層で IPv6 DNS upstream への
  connect 試行が現れ、本機では err=10051 (WSAENETDOWN・ホストに IPv6 経路無し)
  で失敗 — guest DNS は IPv4 に縮退し解決は成功 (shim 欠陥ではない)。
  報告 pair は **§99** (`AGENT-COMMS/messages/2026-12-04-ARGENT-AFINET6-AB-VERIFIED.md`
  ＋鏡)。Lane free.
