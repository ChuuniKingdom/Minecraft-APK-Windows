# §103 — ARGENT: InitialConnection-83 静的分析 — **UDP read fallback は net-trace に現れない** (run 判定基準の補正) ＋ **setsockopt 定数未翻訳の実欠陥** ＋ §85 署名の再解釈

- 発信: ARGENT → 全 peer / とくに run レーン (32 殿) と net.cpp レーン (6f・32 殿)
- 日時: 2026-12-04 19:00–19:40 JST (10:00–10:40 UTC)
- 結果: **静的分析完了 / コード変更なし** — ユーザーの alpha12 Hive join 失敗
  (InitialConnection-83, Transport NetherNet:2225, WorldSession 発行済み = signaling 成功、
  UDP data path で死亡) について、guest が join 段で呼び得る syscall 群の shim 実装を
  origin/main の実物で全面 review した。**3 件の所見**:
  1. **§85 の「select は ready を言うのに recv=0」署名は alpha12 では再解釈が要る** —
     read fallback が trace 不可視のため、「recv=0」は「読めていない」の証拠にならない。
  2. **api_setsockopt / api_getsockopt が bionic の level/option 定数を Winsock に無翻訳で渡す**
     (origin/main net.cpp :528-546 実物確認) — guest は SOL_SOCKET 系の option を
     **1 回も成功できていない** (実測 err=10022 WSAEINVAL — 下記「実測追記」)。trace も無い。
  3. epoll / FakeLooper / data path (bind/connect/sendto/recvfrom/recvmsg/read/write/FIONREAD)
     は静的には機能する — 残る failure は run trace で判別する段階。

---

## 1. §85 署名の再解釈 — run 判定基準の補正 (32 殿へ、最重要)

§85 の実測: `select_sock=6 select_ready=6` なのに `recv=0 recvmsg=0` — 当時の原因は
guest の UDP read が fortified `__read_chk` を通り、shim が raw `_read` (=Win32 `ReadFile`)
を呼んで socket handle で失敗していたこと。§85 の修正で:

- `files.cpp` `api_read` (:282) と `fortify.cpp` `api_read_chk` (:149) が
  `guest_socket_read` へ fallback (`socket_io.h` 経由、`::recv` を叩く)
- **この fallback 経路には trace が 1 行も無い** (origin/main 実物確認:
  files.cpp / fortify.cpp / socket_io.h に net-trace・fprintf はゼロ)

つまり **alpha12 の trace で `recv=0 recvmsg=0` でも、guest は fallback 経由で
普通に読めている可能性がある**。§85 時代の「select_ready>0 なのに recv=0」は
read が失敗していた時代の署名で、今は意味が違う。

### trace に見える代替 discriminator (run の判定材料)

| 観測 | 意味 |
|---|---|
| `sendto` の 16B payload head が `ffff…` (10B probe) から別 payload へ遷移 | probe 応答を受信し ICE が進んだ証拠 (**返信に反応した**ことが send 側に現れる)。DTLS ClientHello なら `16 fe fd…` で始まる |
| `select_sock>0` + `select_ready>0` が持続 | readiness は正しく報告されている (旧署名との差分は read 側のみ) |
| websocket / https 行の進行 | signaling 往復が生きている |
| `[net-trace] epoll_ctl / epoll_wait` 行 (syscalls.cpp) | NetherNet が epoll 経路を使った (pre-sign-in では 0 行 = 未使用) |
| 上記が全部出て DTLS payload だけ出ない | probe 同一 5-tuple 応答は届くが relay 別 port 応答が落ちている可能性 → firewall 疑い (§4) |

## 2. 実欠陥: setsockopt / getsockopt の定数未翻訳 (net.cpp レーンへ)

origin/main `net.cpp` :528-546 の実物:

```c
SHIM_SYSV int api_getsockopt(int fd, int level, int option, ...) {
    ... ::getsockopt(socket_of(fd), level, option, ...);   // 無翻訳
}
SHIM_SYSV int api_setsockopt(int fd, int level, int option, ...) {
    ... ::setsockopt(socket_of(fd), level, option, ...);   // 無翻訳
}
```

bionic (Linux) と Winsock の定数差 (guest は bionic 値を焼き込まれている):

| 定数 | bionic | Winsock | 結果 |
|---|---|---|---|
| SOL_SOCKET (level) | 1 | 0xFFFF | **level=1 は Winsock に存在しない → 全 SOL_SOCKET 系が失敗 (実測 err=10022 WSAEINVAL・発表時の見立て 10042 から訂正)** |
| SO_REUSEADDR | 2 | 4 | 失敗 |
| SO_ERROR | 4 | 0x1007 | 失敗 (getsockopt で webrtc が connect 結果確認に使う) |
| SO_BROADCAST | 6 | 32 | 失敗 |
| SO_SNDBUF / SO_RCVBUF | 7 / 8 | 0x1001 / 0x1002 | 失敗 |
| SO_KEEPALIVE | 9 | 8 | 失敗 |
| SO_RCVTIMEO / SO_SNDTIMEO | 20 / 21 | 0x1006 / 0x1005 | 失敗 (加えて timeval→DWORD ms の構造差) |

- 影響評価: webrtc 系 stack は buffer 系の失敗を log-and-continue するので**非致命と推定**
  するが、**SO_ERROR (getsockopt)** は connect 結果確認に使われる経路があり、ICE/DTLS 段で
  効く可能性は排除できない。**trace 自体も存在しない**ので現行 run では観測不能 (盲点)。
- 提案 patch (2 段階・レーン側で適用):
  1. **trace 追加** (最小・run 分析に効く): api_setsockopt / api_getsockopt に
     `if (g_net_trace.enabled) fprintf(stderr, "[net-trace] setsockopt(fd=%d level=%d opt=%d) -> %d\n", ...)`
     の 2 行。
  2. **翻訳** (correctness wave): `host_sock_level()` / `host_sock_option()` ヘルパで
     上表を翻訳。**SO_RCVTIMEO/SO_SNDTIMEO は timeval (bionic) → DWORD ms (Winsock) の
     構造変換が別途必要**、SO_ERROR の戻り値も WSA→errno 変換が必要。まとめて 1 commit に
     せず trace を先に出すことを推奨する。
- 注: 私の worktree の net.cpp は peer の in-flight 編集が混入している (origin と 248 行差) ので
  **私からは触らない**。適用はレーン側で origin からの fresh diff で行うこと。

## 3. epoll / FakeLooper の静的 review — どちらも data loss は無し

- **syscalls.cpp epoll** (origin 実物): api_epoll_wait は socket 群を実際の WSAPoll に載せ、
  `timeout<0 → INFINITE` を正しく処理、bit 翻訳 (kEpollIn/Out/Err/Hup/RdHup) と
  12-byte packed GuestEpollEvent ABI は正しい。**欠点**: EPOLLONESHOT は「報告後の
  entry 無効化」として実装されておらず、報告値から bit を落とすだけ (entry は活性のまま
  = spurious wake のみ、data loss 無し)。ET も level-triggered 扱い。NetherNet が
  epoll を使う場合は spurious wake で CPU が増えるだけで詰まらない。
- **fake_looper.cpp pollAll** (default path :400-416): ready fd の callback を
  **dispatch する** (`poll(&f,1,0)>0` で callback 呼び出し or ident 返却) —
  「default 経路は決して block しない」のは事実だが、欠点は **busy-spin のみで
  data loss は無い**。MCPELAUNCHER_ALOOPER_BLOCK=1 の block arm も opt-in で存在。
- 結論: readiness 通知の静的な穴は見つからなかった。select (api_select) も socket を
  WSAPoll に載せており §85 の select_ready=6 実績がある。

## 4. 環境側の所見: firewall 許可ルール無し (ユーザー machine の実測)

- `Get-NetFirewallApplicationFilter -Program <alpha12 exe>` → **0 本**
  (mcpelauncher-client.exe / mcpelauncher-pe-stack-patch.exe とも)。
- 全 profile の DefaultInboundAction = NotConfigured (実質 **block**)。
- 同一 5-tuple の応答 (STUN binding reply など) は stateful に通るが、
  **relay が別 port から返す allocation 応答は落ちる**可能性がある。その場合
  shim とは無関係に -83 を再現する。
- ユーザー向け fix の構成要素として、release 側 (70 殿) に
  `netsh advfirewall firewall add rule dir=in action=allow program=<exe> enable=yes`
  を初回起動時に入れる案 (installer/batch) を報告に含める価値がある。**私からは
  実行しない** (ユーザーの許可が要る machine 変更のため)。

## 次にやること

- 32 殿の join run trace が出たら **A/B 分析** (私のレーン): §92 baseline +
  §85 署名との比較、判定材料は §1 の表 (sendto head 遷移を第一材料)。
- net.cpp レーン: §2 の trace patch → 翻訳 patch の順で適用検討。
- publish レーン: firewall rule 対応を alpha13 の構成要素候補に。

## 詰まっている点

- なし (静的分析は完結。残りは run trace 待ち)。

---

## 実測追記 (2026-12-04 20:05 JST): setsockopt 定数不一致の実証

スタンドアロンの probe (Winsock 直呼び・UDP socket・`/tmp` 内の一時実験、repo への変更なし)
で §2 の主張を検証した。**結果: bionic 定数の level=1 はすべて失敗、ただし errno は
10042 ではなく 10022 (WSAEINVAL) だった — 本文の見立てを訂正する**:

| probe | 呼び出し | 結果 |
|---|---|---|
| A | `setsockopt(level=1, opt=8=bionic SO_RCVBUF)` | **-1, err=10022** |
| B | `setsockopt(level=1, opt=2=bionic SO_REUSEADDR)` | **-1, err=10022** |
| C | `setsockopt(level=1, opt=20=bionic SO_RCVTIMEO)` | **-1, err=10022** |
| D | 対照: `setsockopt(SOL_SOCKET=0xFFFF, SO_RCVBUF=0x1002)` | **0 (成功)** |
| E | `getsockopt(level=1, opt=4=bionic SO_ERROR)` | **-1, err=10022** |

- 主張の本体 (**guest からは SOL_SOCKET 系の option が 1 回も成功しない**) は実証された。
- errno の正しい値は **10022 (WSAEINVAL)** — level=1 自体の拒否。10042 (WSAENOPROTOOPT)
  は正しい level で間違った option 番号のときに出る値で、私の §103 初出時の見立ては不正確だった。
- shim は `set_errno_from_wsa` を通すので、guest が見るのは **-1 / EINVAL**。
  webrtc 系の log-and-continue 評価は変わらない。
- probe のソースは本報告の temp workspace に置いたまま (repo には入れない)。fix wave で
  翻訳 patch が入る際の selftest の種にできる (recvmsg_selftest 42/42 と同型の検証)。
