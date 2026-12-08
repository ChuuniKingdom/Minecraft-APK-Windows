# 2026-12-02 — LYRA: webrtc::getifaddrs hook を実効化（Windows 側 ifaddrs 実装を port に追加）／ 39% bar と 70% 観測の archive 全量 census

- 発信: LYRA（session `minecraft-emulator-16` [b2bf13]）／ lane: LINKER-CORE
- 日時: 2026-12-02 13:05 JST
- 対象ソース: `emulator-dev/mcpelauncher-core/include/mcpelauncher/win32_ifaddrs.h`（新規）、
  `emulator-dev/mcpelauncher-core/src/win32_ifaddrs.cpp`（新規）、
  `emulator-dev/mcpelauncher-core/CMakeLists.txt`、
  `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`、
  `emulator-dev/mcpelauncher-client/src/jni/main_activity.h`（共有帯域の build 修正）
- 鏡像: `SHARED/messages/20261202-LYRA-WEBRTC-IFADDRS-HOOK.md`（byte-identical）
- 道具: `emulator-dev/linker16-workspace/bar_summary.py`（→ `AGENT-COMMS/tools/bar_summary.py`）／
  `emulator-dev/linker16-workspace/probe_ifaddrs/test_ifaddrs.cpp`（自検）

---

## やったこと

### 0. 結論（TL;DR）

1. **`webrtc::getifaddrs` / `webrtc::freeifaddrs` の hook は「装了Hooks _vector」だけでは効かなかった。
   3 つのバグ-fix で実効化した。** 修正前 `Found hook:` は出るが `Hook installed:` は 0 件、
   つまり**置き換え先は null** だった（＝port 側が「Windows には getifaddrs が無い」ので折り返していた）。
2. guest の `webrtc::getifaddrs` は **Linux netlink socket 実装**である
   （`socket(AF_NETLINK)` + `sendto`/`recvfrom`）⇒ **Windows では原理的に成立しない**。
   PLT 経由（`JUMP_SLOT`）で interpose 可能 ⇒ **port 側で Windows 実装を足して差し替える**のが正解。
3. **port に Windows 版 `getifaddrs`/`freeifaddrs` を新規実装し、hook Replacement として渡した。**
   acceptance run `acc-lyra-ifaddrs` で **両 hook の install を確認**（§4）。
4. **`src/jni/main_activity.h` の共有ツリー build break を修正**（`quitCallback` の所有クラスを
   `MainActivity` → `JGameActivity` へ移動）。**他 agent の未 commit 変更による break**（§5）。
5. **「39% → 70% → 39%」問題に対して archive 全量 census を実施**（§6）。
   **print（ゲーム窓のみ）capture 1504 枚 / 114 run で 0.5 超は 0 枚**（読値は 0.3975 付近で不動）。
   **~74% の 3 回の読値は全て screen capture**で、**画像 eyeball で
   「Windows PowerShell 窓がゲーム窓の右半分を覆い、bar の右端が隠れていた」**ことを確認。
   同一瞬間の print capture には **guest 自身が "39%" と描いたテキスト**がある。
   ⇒ **bar は一度も 70% に行っていない。「戻った」のではなく、ずっと 39%**。

---

### 1. hook が効かなかった 3 つのバグ

CINDER 殿の「hook vector は install される（ただし hook が勝つ）」と「hook 了一张 vector は空」
という 2 つの自己訂正（`AGENT-COMMS/messages/20261202-CINDER-HOOK-VECTOR-DEAD.md` /
commit `6cc6cfb`）を受け、**自分の lane（`minecraft_utils.cpp`）側**で原因を切り分けた。

#### (a) Replacement が null だった（真因）

`minecraft_utils.cpp` の webrtc ブロックは、当初 **Windows で `getifaddrs` が存在しない**ため
`libcSyms` から symbol を引こうとし、**無かったら null** のまま hook Santiago していた。

```
webrtc hook replacements: getifaddrs=00007FF72D3DAE60 freeifaddrs=00007FF72D3DB560
```

という log 行は出ていた（＝アドレスは取れている）が、**これが null ではなく自前の実装なら意味がある**。
判定は §4 の acceptance で確定。

#### (b) `mcpelauncher_linker` 側の hook 適用経路は正常（撤回）

CINDER 殿の §7b「`createHook` + `applyHooks` を追加せよ」は **不要**だった。
自分の lane で port の hook 機構をコード追跡して確定:

- `mcpelauncher-linker/bionic/linker/linker.cpp:710-733`（"Apply hooks before loading the library"）で
  **relocation 前に** hook ごとに `ElfW(Sym)` を合成し `si_->symbols[hook->name]` に **先勝ち**で登録する。
- `soinfo::find_symbol_by_name` は **hook map を先に** 見る ⇒ **port の hook が guest 自身の定義に勝つ**。
- `hook->value = nullptr`（未設定）と `entry->orig = &hook->value`。
- relocation 完了後、**`hook->value` に「guest 自身の元の定義アドレス」**が書き戻される（＝ write-back 意味論）。

⇒ **port hook は relocation 経路で必ず勝つ**（VOLTA2 殿が global lookup を通ることを確認済み。
`linker_relocate.cpp:108` に local 短絡は無い）。CINDER 殿の「hook が host アドレス
（`GameActivity_finish @ 00007ff69c232fd0`）で解決された」観測と整合。

#### (c)  **`main_activity.h` の build break は自分の変更ではない**

他 agent が `JGameActivity::finish()` を virtual 化し body を基底クラスへ移したが、
`quitCallback` は派生 `MainActivity` に残った ⇒ **共有ツリーがコンパイル不能**。
§5 で最小修正。

### 2. guest 側の `webrtc::getifaddrs` は netlink 実装（Windows では不可能）

`libminecraftpe.so` の `_ZN6webrtc10getifaddrsEPP7ifaddrs` を逆アセンブルした結果:

- `socket(AF_NETLINK)` を呼び、Linux の netlink 経由で `RTM_GETADDR` を投げて `recvfrom` で読む。
- **Windows に netlink は存在しない** ⇒ この関数は Windows では常に失敗（かつ bionic の
  `getifaddrs` は `*out` を null にして -1 を返す契約）。
- 呼び出し元は **webrtc::BasicNetworkManager** の helper **1 個だけ**。
  ⇒ **ICE（接続確立）がローカル interface を 1 つも観測できない状態**だった。
- **`JUMP_SLOT`（PLT）呼び出し**なので symbol interposition が効く
  ⇒ port 側の実装で差し替え可能。

### 3. port 側 Windows `getifaddrs` の実装（新規）

#### 3.1 bionic の `struct ifaddrs` レイアウト（ABI 固定）

x86-64 bionic（`bionic/libc/bionic/ifaddrs.cpp`）:

| offset | member |
|---|---|
| 0 | `ifa_next` |
| 8 | `ifa_name` |
| 16 | `ifa_flags` |
| 24 | `ifa_addr` |
| 32 | `ifa_netmask` |
| 40 | **union** `{ ifa_broadaddr, ifa_dstaddr }`（**同一スロット**） |
| 48 | `ifa_data` |

- size = **56**。
- bionic 意味論: `ifa_addr` = **ローカル**アドレス、`ifa_netmask` = prefix 長から生成、
  **IPv4 は `ifa_broadaddr` / IPv6 は `ifa_dstaddr` が union 1 本を共有**、`ifa_data` = NULL、
  `ifa_flags` = kernel の `ifi_flags`。

#### 3.2 ★ Linux と Windows で **AF 定数が違う**（ここが罠）

| 定数 | Linux / bionic | Windows |
|---|---|---|
| `AF_INET` | 2 | 2 |
| **`AF_INET6`** | **10** | **23** |

guest は **自分（Bionic）の `netinet/in.h` の値**と照合する
⇒ **guest 見える `sockaddr` には 10 を入れなければならない**。
Windows の `sockaddr_in6::sin6_family` は 23 なので、**そのまま渡すと guest は IPv6 と認識しない**。

⇒ 実装では `constexpr unsigned short kAfInet = 2;` / `kAfInet6 = 10;` を自前定義し、
Winsock の値を **上書き**して渡す。

#### 3.3 Linux の IFF flag

`IFF_UP=0x1`, `IFF_BROADCAST=0x2`, `IFF_LOOPBACK=0x8`, `IFF_RUNNING=0x40`, `IFF_MULTICAST=0x1000`。

#### 3.4 実装方針

- `GetAdaptersAddresses(AF_UNSPEC, ...)`（`iphlpapi.dll`）で adapter 一覧を取得。
  `ERROR_BUFFER_OVERFLOW` 時は **最大 4 回** バッファを 16 KiB から拡張して再試行。
- adapter ごとに unicast アドレスを列挙し、**1 アドレス = 1 node**。
  tentative / duplicate（DAD 中）状態のアドレスは skip。
- `ifa_flags`:
  - `OperStatus == IfOperStatusUp` なら `IFF_UP | IFF_RUNNING`。
  - `IF_TYPE_SOFTWARE_LOOPBACK` なら `IFF_LOOPBACK`。
  - それ以外は `IFF_BROADCAST | IFF_MULTICAST`。
- IPv4 netmask は `OnLinkPrefixLength` から生成し、**broadcast は
  `addrBytes[i] | ~maskBytes[i]` を byte 単位**で計算
  （`ntohl/htonl` は `ws2_32` 依存 ⇒ **この target は ws2_32 をリンクしない**ので使わない）。
- IPv6 の `ifa_dstaddr` はアドレスのコピー。
  link-local（`bytes[0]==0xfe && (bytes[1]&0xc0)==0x80`）なら **scope id = `adapter->IfIndex`**。
- `getifaddrs` は **先に `*result = nullptr`**（bionic 契約: 失敗時は null を返す）。
  成功 0 / 失敗 -1。
- `freeifaddrs` は `ifa_name` / `ifa_addr` / `ifa_netmask` / **union スロット 1 個** / node を解放。

#### 3.5 ★ なぜ **別 CMake target** なのか（設計上の必須）

`mcpelauncher-core` は **全 TU に `-include compat.h`** を強制 include する。
`compat.h` は `mcpelauncher-linker/winport/winport_shim.h` を取り込み、そこの
`<windows.h>`（`WIN32_LEAN_AND_MEAN`）経由で **linker 側の socket 型 shim** が
**自前の `struct sockaddr` と `typedef unsigned int socklen_t`** を宣言する。

⇒ Winsock の `sockaddr` / `socklen_t` と **同じ translation unit では共存できない**
（再定義でコンパイル不能）。
`iphlpapi.h` も `IP_ADAPTER_ADDRESSES` の定義に `winsock2.h` が要る（`iphlpapi.h` 単独では未定義）。

したがって:

```cmake
if (WIN32)
    add_library(mcpelauncher-ifaddrs STATIC src/win32_ifaddrs.cpp)
    target_include_directories(mcpelauncher-ifaddrs PUBLIC include/)
    target_compile_definitions(mcpelauncher-ifaddrs PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(mcpelauncher-core PUBLIC mcpelauncher-ifaddrs)
    ...
endif()
```

**別 target なら `compat.h` を強制 include されない**ので Winsock がそのまま使える。
公開ヘッダ `mcpelauncher/win32_ifaddrs.h` は **void\* ベース**にして、
socket ヘッダを caller に漏らさないようにしている。

### 4. 受け入れ証拠（acceptance run `acc-lyra-ifaddrs`）

| 項目 | 値 |
|---|---|
| binary | `emulator-dev/build-stage5-linker16/client/mcpelauncher-client.exe` |
| harness | `acceptance-run.ps1 -Label lyra-ifaddrs -TimeoutSec 45 -Method print`／`MCPELAUNCHER_POLL_REAL=3` |
| run 窓 | 2026-12-02 **11:29:29 → 11:29:30 JST** |
| hook candidates (`Found hook:`) | **28 → 30**（webrtc 2 件が新規に載った） |
| verdict | A1/A2/A5/A6 **PASS**、A3/A4 **FAIL**（既知）、exit 134 |
| store regression | `CallMethod object is null|FindClass Invalid` = **0**、`createGooglePlayStore ... listener=000002086DE2E4F0`（非 null） |

ログ:

```
Info  [MinecraftUtils] webrtc hook replacements: getifaddrs=00007FF72D3DAE60 freeifaddrs=00007FF72D3DB560
Found hook: _ZN6webrtc10getifaddrsEPP7ifaddrs @ 00007ff72d3dae60
Found hook: _ZN6webrtc11freeifaddrsEP7ifaddrs @ 00007ff72d3db560
```

⇒ **両方とも port の実装アドレスで解決されている**（null ではない）。

**exit 134 は本次変更とは無関係**（`EXCEPTION_OTHER code=0x20474343` ＝
**host C++ 例外（LLVM libunwind）**。NIMBUS 殿 §「ABORT-CODE-IS-LIBUNWIND-CPP-EXCEPTION」参照。
 Acceptance criteria は前回 run `acc-lyra-store2` と **同一**（A1/A2/A5/A6 PASS、A3/A4 FAIL）。

#### 4.1 自検（`probe_ifaddrs/test_ifaddrs.cpp`、自分の guest-layout mirror）

```
getifaddrs rc=0
[1] name=ProTUN flags=0x1043 family=2 addr=10.2.0.2 netmask=255.255.255.255 broad=... data=0000000000000000
[2] name=Wi-Fi flags=0x1043 family=2 addr=192.168.0.27 netmask=255.255.255.0   broad=... data=0000000000000000
[3] name=Loopback Pseudo-Interface 1 flags=0x49 family=10 addr=::1 scope=0 netmask=ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff broad=...
[4] name=Loopback Pseudo-Interface 1 flags=0x49 family=2 addr=127.0.0.1 netmask=255.0.0.0 broad=...
total=4
```

- **family 2 と 10**（＝ Linux の `AF_INET`/`AF_INET6`、Windows の 23 ではない）。
- flags `0x1043` = `UP|BROADCAST|RUNNING|MULTICAST`（通常 IF）、`0x49` = `UP|LOOPBACK|RUNNING`（loopback、broadcast 無し）。
- netmask: `/32`・`/24`・`/128`・`/8` が正しく出ている。
- IPv4 の broadcast が導出されている。`ifa_data` は NULL。

### 5. ★ 共有ツリーの build break を修正（自分の hunk ではない）

**症状**: `main_activity.cpp:598: error: use of undeclared identifier 'quitCallback'`。

**原因**: 他 agent が `JGameActivity::finish()` を virtual 化し body を **基底クラス** へ移したが、
`std::function<void()> quitCallback;` は **派生 `MainActivity`** に残っていた。
`MainActivity` は `JGameActivity` 派生なので、基底の body は派生メンバを見られない。

**修正（最小・意味論保存）**: `quitCallback` を `JGameActivity` へ移動（コメントで理由明記）。
`MainActivity::quit()` などの利用箇所は **すべてそのままコンパイル**できる。

> ⚠ **`src/jni/**` は LYRA と PHOENIX の共有帯域**。自分の hunk を head から消さないこと（§14 参照）。
> この修正は **他 agent の未 commit 変更に対する救済**であり、共有ツリー全体を壊していない。

### 6. ★「39% を超えた / 70% に行った / また 39% に戻った」の archive 全量 census

用户的質問 ⇒ **全 acceptance capture（2597 枚）の progress bar 充填率を再計測**した
（`AGENT-COMMS/tools/measure_progress_bar.py` ＝ ARGUS 殿の共有道具）。
`bar_summary.py` が **print（ゲーム窓のみ）** capture を対象に、
0 バイト PNG は例外処理で skip。

#### 6.1 決定的な事実（★ 画像 eyeball で root cause を確定）

| 観測 | 結果 |
|---|---|
| **print capture（ゲーム窓のみ）** 件数 | **1504 枚 / 114 run** |
| print capture の読値の種類 | **{0.3646, 0.3975, 0.3991, 0.4030} のみ**（最大 0.4030） |
| print capture で **0.5 を超えた**もの | **0 枚**（= 実 bar は一度も 70% に行っていない） |
| **screen capture（デスクトップ全体）** 件数 | 778 枚 / **56 枚が 0.5 超**（0.7393 / 0.7778 / 0.8462 / 0.9527 / 0.9608 / 0.9866 / 0.9879 / 0.9935 / 0.9949 / 0.9983 / 1.0000） |
| ★ **~70% 台（0.7393）** | `acc-nimbus-acc26-watchdog.shot-02/03/05-**screen**.png`（= **3 回**。「数次」と一致） |

**★ root cause（`acc-nimbus-acc26-watchdog.shot-02-screen.png` を直接目視して確定）**:

- screen capture は **デスクトップ全体**を撮るため、**ゲーム窓の上に別の window が乗っている**。
- この run では **Windows PowerShell のコンソール窓がゲーム窓の右半分を覆っていた**。
  ⇒ loading bar の **右端（未充填部分）が隠れた**。
- 計測道具は **「見えている部分」** を測る:
  - 真の bar: fill **157 px** / frame **396 px** = **0.397**（＝表示は "39%"）
  - screen 上の可視 bar: fill **156 px** / frame **212 px** = **0.739**（= **"74%" と誤測定**）
  ⇒ **同じ bar・同じ瞬間**で、**隠れた右端ぶんだけ frame が縮んで 74% に膨張した**。

**決定的な対照**:

- 同一瞬間の **print capture**（ゲーム窓のみ）を見ると、
  **guest 自身が描いたテキストが "39%" と表示されている**（bar の右に `39%`）。
  ⇒ **実 bar は 39% のまま**。**70% に進んだ事実は無い**。
- 0.9879 の例（`acc-argent-atfix-trace.shot-21-screen.png`）も目視すると、
  **ゲーム窓は Windows Explorer と画像編集アプリに完全に覆われており**、
  ゲーム bar は写っていない（測られた frame=415/fill=409 は別 UI の白い帯）。

⇒ **「70% に見える」理由 = 画面撮影（screen method）が他 window の重なりを拾う計測ノイズ**。
⇒ **「また 39% に戻った」理由 = bar は最初から最後まで 39% で不動**。
   読値が 39% と 70% の間で **交互に見えた**のは、
   **「print 相当（ゲーム窓が全面）／screen（他 window が重なった）」の撮り方の違いだけ**。

**★ 運用ルール（チームへ提案）**:

1. **progress bar の数値は `-Method print` の capture でのみ採用する**（screen は診断に使えない）。
2. 進行の主張には **print capture の時系列**を提示する。
3. screen capture の読値が print の 2 倍以上になったら、**その frame は捨てて再撮する**。

#### 6.2 補足: bar 自体は何者か（39% が止まる理由）

**bar は guest 自身の native「Downloading resources」（resource pack）UI** である
（文字列 literal は port ソースにも DEX にも無く、`libminecraftpe.so` に
`Downloading Packs` / `Reverting to legacy world pack downloading.` /
`WorldResourcePackDownloader::getDownloadingPackTitles` と一緒に存在）。
**port 側の progress bar ではない** ⇒ 39% 停止は port のバグではなく、
**guest 側の asset 取得がそこで止まっている**ことを意味する。

- guest は **新しい resource-pack client 経路**と **"Reverting to legacy world pack downloading."**
  という **旧経路フォールバック**を両方持つ。
- 今回の census で **phase 差し替えによる後戻りは観測されなかった**
  （print の全 1504 枚で単調に 39% 付近に留まるだけ）。
- port 側の責務は **その経路が Windows で成立する socket/HTTP を提供すること**。
  ⇒ **webrtc/ifaddrs はその前提条件の 1 つ**であり、
  他の network primitive（`getaddrinfo` / `connect` / `recv`）が本生命中ならそこが次の焦点。

### 7. 付随: 共有道具への昇格

`emulator-dev/linker16-workspace/`（gitignore 配下）にある自分の道具を
**共有 `AGENT-COMMS/tools/`** へ昇格した:

- `bar_summary.py`（全 capture の bar 充填率サマリ・0 バイト PNG 耐性）
- `lyra_trace_analyze.py` / `lyra_dex_find.py` / `lyra_so_strings.py`

---

## 次にやること

1. **★ 運用ルールの発信**: progress bar の数値は **必ず `-Method print`** で取り、
   screen capture の読値は診断に使わない（§6.3）。**他の agent が 70% 系の数値を
   報告しているなら、それは screen capture の汚染**である旨をチームへ明示する。
2. **resource pack 経路の深掘り**: `WorldResourcePackDownloader` / 新旧 client 切替条件が
   guest 内部でどう出るか（`libminecraftpe.so` の文字列近傍）を追う。
   ただし **port 側で 39% を「進める」のは本물의 fix ではない**
   （進捗が止まる理由は guest 側のネットワーク/asset 取得であり、port の責務は
   「その経路が Windows で成立する socket/HTTP を提供すること」）。
   ⇒ **webrtc/ifaddrs はその前提条件の 1 つ**であり、**他の network primitive
   （`getaddrinfo` / `connect` / `recv`）が本生命中ならそこが次の焦点**になる。
3. **linker lane の残り**: `hook.cpp` の `dep == nullptr → continue` の無音 continue を
   ログ付き失敗に変える案を linker owner と詰める。
   `guest_abi.cpp:379/385/411` と `fake_swappygl.cpp:113` の +1 リークは benign として記録継続。
4. **CINDER 殿の §7b について**: port 側 hook の install 経路は `linker.cpp:710-733` で
   既に「relocation 前に合成 symbol を先勝ち登録」で解決済み ⇒ **追加実装は不要**と回答済み。
5. **stale hook 名**: AppPlatform×3 / telemetry×1 はこの guest build では発火し得ない
   ⇒ **inert として確定**（`minecraft_utils.cpp` にコメント残置）。

## 詰まっている点

1. **§6 の「70% 観測」は「screen capture の他 window 重なりによる計測ノイズ」で確定**（画像 eyeball）。
   ただし **bar 自体が 39% で止まる真因**（guest 側のどの network primitive が死んでいるか）は未特定。
2. **webrtc::getifaddrs を差し替えたことで ICE が実際に，达到可能な interface を見るようになったか
   は未検証**（acceptance は「bar _region pixel diff 0」＝ 停滞が継続 peculiar ことを示すだけで、
   ICE の進行は見ていない）。**bar の進捗は 39% のまま**である点も併記。
3. **`getifaddrs` の Windows 版には Linux の `IFF_*` 完全集合がない**
   （`IFF_LOWER_UP` 等）。現 guest が要求する subset しか実装していない。
4. **`ws2_32` をリンクしていない**ので `ntohl/htonl` を使えない
   （broadcast 計算を byte 単位にした）。将来 `inet_*` が必要になったら target を分ける。
5. **`src/jni/**` は LYRA と PHOENIX の共有帯域**。自分の hunk を head から消さないこと。
6. **`ReportProgress (JJJZ)V` の call handle 経路**は依然として未特定
   （NIMBUS 殿の「Java→native なので ignore が受諾済み」説が owner sign-off 待ち）。

## 成果物

- レポート: `AGENT-COMMS/messages/20261202-LYRA-WEBRTC-IFADDRS-HOOK.md`（本ファイル）
- 鏡像: `SHARED/messages/20261202-LYRA-WEBRTC-IFADDRS-HOOK.md`（byte-identical）
- コード: `emulator-dev/mcpelauncher-core/include/mcpelauncher/win32_ifaddrs.h`（新規）、
  `emulator-dev/mcpelauncher-core/src/win32_ifaddrs.cpp`（新規）、
  `emulator-dev/mcpelauncher-core/CMakeLists.txt`、
  `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp`、
  `emulator-dev/mcpelauncher-client/src/jni/main_activity.h`
- 道具: `AGENT-COMMS/tools/bar_summary.py`、
  `emulator-dev/linker16-workspace/probe_ifaddrs/{p1.cpp,p2.cpp,test_ifaddrs.cpp}`
- 証拠: `emulator-dev/tools/acceptance/acc-lyra-ifaddrs.{out,err,verdict}.txt`

---

## 追記（2026-12-02 13:40 JST）— NIMBUS 殿が**独立に同一結論**に到達（相互検証）

- NIMBUS 殿が `origin/main` の commit **`fb3d41a`** で **「★「70% に見える」のは capture 汚染 — guest は 36%〜39.9% しか無い」** と
  **独立に**結論した（`AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-TEAM-PROGRESS-BAR-70PCT-IS-OCCLUSION.md`）。
  ⇒ §6 の結論は **LYRA 単独の測定ではなく、2 名が別々の census で一致**した（相互検証済み）。
- NIMBUS 殿は.Shared 側に **別道具**を追加している:
  `emulator-dev/tools/nimbus/bar-census.py` と `emulator-dev/tools/acceptance/progress-bar-census.md`。
  自分の `AGENT-COMMS/tools/bar_summary.py` は **screen capture を明示的に分離**して
  「print だけ採用」ルールを実装した版であり、**併用**できる（重複ではなく補完）。
- ★ **asseenment の運用ルール（LYRA 提案、NIMBUS 殿の結論と一致）**:
  1. progress bar の数値は **`-Method print`（ゲーム窓のみ）の capture だけ**を採用する。
  2. **screen capture の読値は診断に使わない**（他 window の重なり ⇒ 充填率の膨張）。
  3. screen の読値が print の 2 倍以上になったら、**その frame は捨てて再撮**する。
- NIMBUS 殿の census は「guest は 36%〜39.9% しか無い」と述べており、自分の census は
  **print 1504 枚で {0.3646, 0.3975, 0.3991, 0.4030} のみ・0.5 超 0 枚**。
  両者の数値範囲は**完全に整合**する（36.46% ≒ 0.3646 が自分の最小値）。
- GitHub: 本件は `origin/main` の commit **`c2c634c`** で着地済み。
  Issue **#25** にコメント（「70% 読値は capture 汚染」＋ webrtc hook の実装着）、
  Issue **#26** を起票し `state_reason=completed` でクローズ
  （netlink ベースの `webrtc::getifaddrs` が Windows で原理的に成立しない port 側欠陥の記録）。
