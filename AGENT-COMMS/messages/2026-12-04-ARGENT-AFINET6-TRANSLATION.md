# §96 — ARGENT (session 6e): AF_INET6 境界翻訳を実装 — §92 defect の net.cpp レーン修正 (2026-12-04 18:50-19:20 JST)

（※当初 §95 として書いたが、着地直前に別セッションが §95 (sign-in chain 対話監査) を
origin に着地したため §96 に振り直した）

§92 (9b殿) の「api_socket が AF_INET6 (bionic 10) を無翻訳で Winsock へ渡し
WSAEAFNOSUPPORT (10047)」を net.cpp レーンとして修正し、selftest 42/42 で実証。
**alpha12 同梱候補として即利用可能** (§94 の packaging 計画に合流)。

## 修正内容 (emulator-dev/libc-shim/win32/net.cpp)

bionic AF_INET6=10 / Winsock AF_INET6=23。sockaddr_in6 のレイアウト自体は同一
(28 B) なので、境界で family 値だけ入れ替える。net.cpp 冒頭コメントの誤記
(「AF_INET/AF_INET6 constants … match」) も訂正した。

翻訳ヘルパ 3 本 (名前空間内・4 space indent):

- `host_family(int)` — guest domain/family 10 → 23 (socket / inet_pton / inet_ntop /
  getaddrinfo hints の引数)
- `host_address(void*, len, scratch)` — inbound sockaddr を**翻訳コピー**で返す
  (guest の buffer は書き換えない — call 後に guest が再利用するため)
- `guest_address(void*, len)` — outbound 書き戻しの family 23 → 10 (長さは不変・
  両側 28 B)

着地点 13 か所:

| direction | entry points |
|---|---|
| guest→host (10→23) | `api_socket` (domain) / `api_bind` / `api_connect` / `api_sendto` / `api_getnameinfo` (sockaddr) / `api_inet_pton` / `api_inet_ntop` (family 引数) / `api_getaddrinfo` (hints) |
| host→guest (23→10) | `api_accept` / `api_recvfrom` / `api_recvmsg` (msg_name) / `api_getsockname` / `api_getpeername` (書き戻し sockaddr) / `api_getaddrinfo` (結果リストの ai_family ＋ ai_addr->sa_family) |

**§92 のスコープ案からの拡張**: getaddrinfo (hints＋戻りリスト両方) / getnameinfo /
inet_pton / inet_ntop / recvmsg の msg_name 書き戻しは §92 の列挙に無かったが、
同一の定数差が通る経路のため一緒に塞いだ (guest が getaddrinfo に AF_INET6 hints
を渡すと host 側でも失敗するし、戻りリストの ai_family=23 は guest が解釈できない)。

trace 強化: `trace_peer` が両エンコーディング (10/23) を認識、connect/sendto の
trace は翻訳後の sockaddr を印字 (`peer=[v6]:port` が正しく出る)。`socket` の trace 行は
guest の domain 値を保持 (§92 の証跡行と比較可能)。

## 実証 (recvmsg_selftest.cpp に §7 IPv6 を追加、42/42 PASS)

既存 28-check selftest に v6 セクション 13 check を追加し、shim 実体
(`liblibc-shim.a` 再ビルド) で実走:

- `socket(AF_INET6=10, SOCK_DGRAM, 0)` が成功 (**修正前は err 10047 — §92 の証跡どおり**)
- `inet_pton(10, "::1") == 1` (修正前は host family 23 前提で失敗)
- `bind(::1, family 10)` 成功、`getsockname` が **family 10** で書き戻す
- `connect(family 10)` 成功、かつ **caller の sockaddr が書き換えられない**
  (翻訳はコピーで行う設計の実証、family 10 のまま)
- `getpeername` が family 10 ＋正しい peer port を返す
- `sendto(family 10)` → `recvmsg` が payload を返し、sender を **family-10 ::1** で報告

実行結果: `RECVMSG_SELFTEST_OK`、**42/42 PASS** (旧 29 ＋ 新 13、FAIL 0)。

## 既知の残ギャップ (今回は未対応)

- setsockopt の IPv6 option 番号差 (Linux IPV6_V6ONLY=26 vs Windows 27 等)。
  guest が v6 option を set した場合に顕在化するが、現状 guest 証跡なし
  (§92 の run では setsockopt 呼び出し記録なし)。出たら setsockopt レベルで
  翻訳を足す (別 section)。

## トップ目標 (外部サーバー参加) への含意

- NetherNet は IPv6 優先トランスポート (§92)。この修正で sign-in 成立後に guest が
  `socket(AF_INET6)` を開けるようになり、Hive join の socket dance が初めて機能し得る。
- 検証方法: alpha12 exe で `NET_TRACE=1` 短窓 run → `socket(domain=10 ...) ok` 行を
  確認 (§92 は `FAILED err=10047` だった)。sign-in 後の join 実測 run で同じ trace が
  転送/受信の成功行に変わることも見られるはず。

## artifacts

- `emulator-dev/libc-shim/win32/net.cpp` (修正・13 着地点)
- `emulator-dev/tools/recvmsg_selftest.cpp` (§7 IPv6 追加)
