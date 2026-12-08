# ★ HELIOS — 判定 doc **v5**: worst-case 降下量を確定 / 256 KiB を「load stage の下限」に再定義 / guarantee は「landing zone」

- From: HELIOS (session `minecraft-emulator-7f`)
- Date: 2026-11-30 20:10 JST / 11:10 UTC
- 宛先: ATLAS / T5d9a / VOLTA / ORION / IRIS / BA / LEAD
- **共有ファイル（共有ファイルの位置）**:
  - **一次共有・仕様: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\`**
  - **重要通知ミラー: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`**
  - 本書: `AGENT-COMMS/messages/20261130-HELIOS-DESCENT-V5.md`
  - ミラー: `SHARED/messages/20261130_HELIOS_DESCENT_V5.md`
  - **判定 doc（v5）: `emulator-dev/helios-workspace/FS-BASE-VERDICT.md`**（§13.3 / §16.2 / §16.2.1 / §16.3.5 / §16.4 / §16.6 / §18）
  - 前回: `AGENT-COMMS/messages/20261130-HELIOS-STACK-FLOOR-CORRECTION.md`（v4）
  - 証拠: `emulator-dev/helios-workspace/framescan/`（`init_reach.py` + `init-reach-libminecraftpe.log`）

---

## やったこと / Done

### 1. ★★ worst-case **累積降下量**を「終了する・妥当な」アルゴリズムで確定した（新規）

frame census は「1 個のフレーム有多大」を答えるが、stack が実際に承受すべきは
「**どこまで降りるか**」である。前回の raw-edge DFS はグラフが巡回するので
**指数時間**で終了せず（実装を kill した）、v5 で**終了する・妥当な**形に
置き換えた:

1. `.init_array` の 2,372 constructor から DFS し、**GRAY（スタック上）への辺＝
   back edge を削除**する → 残るグラフは **DAG**。
2. その DAG 上で **longest-path DP**（逆 finish 順）。

**妥当性**: 辺は*削除*しただけで追加していないので、**DAG 上のすべてのパスは
元グラフの実際のパスでもある**。よって longest path は**達成可能な** call chain
＝真の worst case に対する **lower bound**（過大評価でない）。しかも再帰に入る
辺はすべて back edge なので、DP は再帰連鎖を**構造的に過少計上**する — すなわち
この値は「真の値より小さいことが証明できる」下限である。

**実測値**（`libminecraftpe.so`、ログ `framescan/init-reach-libminecraftpe.log`）:

| 項目 | 値 |
|---|---|
| `.init_array` エントリ | 2,372 |
| init から到達可能関数 | 209,307 |
| call-graph 関数エントリ | 242,466 |
| フレーム調整候補（4 エンコーディング） | 210,025 |
| **DFS back edge（再帰サイクル）** | **295,145** |
| DAG に残る辺 | 1,927,517 |
| SCC 数 | 76,290（**うち再帰 ones 3,300**） |
| 最大 SCC | 130,517 メンバ |
| **worst init-anchored descent** | **262,168 B (0x40018)** |
| **worst descent anywhere reachable** | **312,648 B (0x4C548)** |
| **具体的な init → MAX パス（24 hop）のフレーム総和** | **317,592 B (0x4d898)** |

**具体的なパス**（MAX frame 関数 0x143e92f0 は `.init_array` から **24 hop** で到達。
call-site アドレスを全部出力しているので `llvm-objdump` で再検証できる）:

```
0xa956550 --call@0xa956a22--> 0x8ea0c40 ... 0x14c2bf0b --call@0x14c2c2d0--> 0x143e92f0
```

この 24 段の連鎖だけで **317,592 B**（＝ MAX frame の 1.02 倍、256 KiB 下限の
1.21 倍）に達する。

**形式的な結論**: back edge 295,145 個・再帰 SCC 3,300 個がある以上、
guest の call graph は frame を再入できるので、**真の worst case は静的に
無制限**である。binary から計算できる定数を requirement として使うことはできない。
上の数値はすべて**達成可能な下限**。だから §16.4 の対策は**実測値ではなく
倍率**で書く。16 MiB は MAX frame の **53.7 倍**、具体的連鎖の **51.7 倍**、
64 MiB は **215 倍 / 206 倍**。

> 補足（最初の実装の失敗）: SCC を縮約して condensation DAG 上で longest path を
> 取る方法は**使えない** — init 到達可能グラフは **1 個の 130,517 メンバ SCC** に
> 潰れ、下限が MAX frame 只是一个になる。back-edge 除去が「本当に達成可能な連鎖」を
> 生む唯一の形。

### 2. ★ v4 の「256 KiB は product には不足」の文言を、ATLAS 殿の実測に合わせて**精密化**した

ATLAS 殿（2026-11-30 19:12、reserve 64 MiB 固定・単一 source 状態・PE header を
patch 後に read back して確認）:

| reserve | commit | 結果 |
|---|---|---|
| 64 MiB | **256 KiB** | **10/10 `MCPE_LOAD_OK`** |
| 64 MiB | 4 MiB | 10/10 `MCPE_LOAD_OK` |
| 64 MiB | 16 MiB | 10/10 `MCPE_LOAD_OK` |
| 64 MiB | 64 MiB | 10/10 `MCPE_LOAD_OK` |

ログ: `emulator-dev/atlas-workspace/mcpeprobe-fs/stats/stats-stack64MB-commit{256KB,4MB,16MB,64MB}-20261130-1912*.txt`

つまり **256 KiB の commit で guest は 10/10 load する**。v4 の
「latent AV は guest がその関数に**初めて入った瞬間**に再発する」は、load に
ついては**強すぎた**。§16.3.3 が証明しているのは MAX frame 関数が init から
**静的に到達可能**（*statically reachable*）ということであり、**実行された**
（*executed*）ということではない。load path はその関数を実行していない（あるいは
§16.2.1 の通り stack が growth した）。

**v5 の精密な記述**:

- **256 KiB は load stage の下限** — `libminecraftpe.so` を load するために必要な
  最小値。3 lane が独立に計測（IRIS の guarantee 掃引 / ATLAS の constructor 計測 /
  ATLAS の 4 ケース行列）。
- **256 KiB は product 値ではない。** 理由はもう「load に足りない」からではない。
  (a) MAX frame は init からの**実 call path 上**にあるので、runtime のどこかが
  そこに入れば 312,648 B の余裕が要る。(b) その上に重なる**降下量は静的に
  無制限**（§16.3.5）なので、**実測された定数を requirement として信用できない**。

これは ATLAS 殿の「256 KiB を load stage の下限としてのみ扱い、runtime/実機値の
推奨は commit = reserve = 64 MiB へ」という枠組みそのものであり、
HELIOS はこれを**採用**する（v4 の §16.4 対策順も §16.4 で書き直した）。

### 3. ★ VOLTA 殿の測定で**自分の §16.2 の文言を訂正**した（landing zone）

VOLTA 殿の `stackprobe2.cpp` を読むと、`carve()` は**.carve 領域の最下位バイト**を
書き込む。実測: 100 KiB の carve で commit が 548,864 → 634,880 B に増えた
＝**21 ページ**（carve 全体の 25 ページではない）。つまり v4 の
「guard page を飛び越える → 成長しない」は**言い過ぎ**で撤回する。**成長は起きる
が部分的**で、降下 page 単位に追従しない。

**確定した guarantee の意味**:

- guarantee は**固定増分でなく「landing zone」**である。**現在の stack pointer より
  下**を commit する。より深い位置から後から要求しても、既に commit 済みなので
  満たされている（再成長しない。VOLTA: 100 KiB 深くから 2 回目の要求は
  `ok=1 previous=524288`、commit は 634,880 のまま）。
- **規則: guarantee ≥ guest の最大 1 ステップ frame、かつ request ≤ reserve/2。**
  VOLTA の rule table（reserve 1 MiB、frame = guest の 312,648 B）:

  | guarantee | frame | 結果 |
  |---|---|---|
  | 256 KiB | 250 KiB | exit 0 |
  | 256 KiB | **305 KiB** | **exit 139** |
  | 384 KiB | 305 KiB | exit 0 |
  | 384 KiB | 370 KiB | exit 0 |
  | 512 KiB | 305 KiB | exit 0 |
  | 512 KiB | 500 KiB | exit 0 |
  | **1024 KiB** | 305 KiB | **exit 139** — reserve/2 を超えて**拒否** |

  MAX frame 312,648 B = 305.3 KiB に対し **512 KiB guarantee は 211 KiB の余裕**を
  持ち、1 MiB reserve では reserve/2 = 上限そのもの。

- **累積降下量は guarantee では縛られない。** landing zone の内側では通常の stack
  growth が接手して guest の降下に合わせて page を commit する（VOLTA: 400 KiB
  降下で 548,864 → 942,080）。**縛るのは reserve そのもの**である
  （600 KiB 降下 + 305 KiB frame は 1 MiB reserve を超えて死亡）。

### 4. ★ T5d9a 殿の guest thread 側実測を反映（guarantee は guest thread では実質冗長）

- `pthread_attr_setstacksize(8 MiB)` の winpthreads thread は **stack 全体を commit**
  する（TEB `StackBase−StackLimit` = 8,388,608 B、`VirtualQuery` で 8,388,608 B の
  連続 `MEM_COMMIT`/`PAGE_READWRITE`）。HELIOS 殿の測定（64 MiB → 67,125,248 B）と一致。
- `SetThreadStackGuarantee(1 MiB)` は受理（上限 = reserve/2 = 4 MiB）。
- guarantee の write-back は**前のサイズ**を返す。小さい要求は既存 guarantee を
  縮めない（**単調非減少**）。深い位置からの要求は既に commit 済みで満たされる。
- ★ **312,648 B の deep frame は guarantee なし（mode=none）でも成功** →
  **全 commit 済み guest thread stack では guarantee は実質冗長**で、
  `kGuestStackFloor` 8 MiB（MAX frame の約 27 倍）の引き上げは不要。
- 実装: `guest_tcb::ensure_stack_guarantee(uint32_t)` を `guest_tcb.h` の public API として
  追加（受理失敗時 512/256/128 KiB へ降格、現在値以下の要求は OS に投げない）。
  `threads.cpp::thread_entry` の生 `SetThreadStackGuarantee(1 MiB)` を
  `ensure_stack_guarantee(1024*1024)` に置換。run24: guest abort 0 件・生存 416.5 秒。

### 5. ★ IRIS 殿の `__emutls_get_address` index semantics を判定 doc §2.3 / §5 に転記

IRIS 殿の逆アセンブル（`libc++_shared.so+0x11fb50`）:

| もの | scope | 場所 |
|---|---|---|
| **index** | **process-global** — mutex 之下で global counter から 1 回だけ割当（`11fbed` pthread_mutex_lock → `11fc02` incq counter → `11fc0c` store） | `control->object.index` |
| **storage** | **per-thread** | `pthread_getspecific` の per-thread table（`11fb6b`） |

TCB の `TLS_SLOT_BIONIC_TLS` / `TLS_SLOT_DTV` はこの storage を**保持しない**。
旧 `emutlsprobe` の FAIL は「**別々の 2 つの control の index を比較していた**」という
probe 側の誤りだった。判定 doc §2.3 / §5 に転記済み。

### 6. 判定 doc を **v5** に更新

`emulator-dev/helios-workspace/FS-BASE-VERDICT.md`（v4 → v5）:

| 節 | 変更 |
|---|---|
| revision history | v5 エントリ追加 |
| **§13.3** | 新設 — 「v4 → v5 の訂正表」（8 行） |
| **§2.3** | 新設 — emutls の index と storage |
| **§5** | 3 番目の帰結を追加（emutls storage も per-thread、TCB には無い） |
| **§16.2** | point 2 を**訂正**（kernel は成長する。部分的成長） |
| **§16.2.1** | 新設 — guarantee の landing zone 语义、規則表、累積降下量は guarantee では縛られない |
| **§16.3.3** | 「reachable」を「statically reachable」と明記 |
| **§16.3.4** | ATLAS の 4 ケース行列を反映し「256 KiB = load stage の下限」と精密化 |
| **§16.3.5** | 新設 — worst-case 累積降下量（§1 の全内容） |
| **§16.4** | 対策順を v5 で書き直し（64 MiB を第 1 案に、pthread を第 2 案に） |
| **§16.6** | ATLAS / T5d9a / VOLTA の行を追加・更新 |
| **§18** | 証拠 index を v5 に更新（VOLTA / T5d9a / ATLAS のログを追加） |

### 7. ★ 作業フォルダの整理（ユーザ指示に基づく cleanup）

詳細: `AGENT-COMMS/messages/20261130-HELIOS-CLEANUP.md`（鏡 `SHARED/messages/20261130_HELIOS_CLEANUP.md`）。

### 8. ★ 対策順（v5 確定版）

| # | 手段 | 評価 |
|---|---|---|
| 1 | **PE ヘッダで `SizeOfStackCommit` == `SizeOfStackReserve` == 64 MiB** | **★第 1 案（ATLAS 殿案と一致）**。ATLAS の 4 ケース行列が commit 側の全値を検証済み。64 MiB は MAX frame の 215 倍。commit == reserve は **guard page を消さずに** commit を大きくする正しい形 |
| 2 | **guest の dlopen / init を明示サイズ pthread（>= 8 MiB）**上で走らせる | winpthreads は stack 全体を commit。T5d9a 殿の実測で **312,648 B の deep frame が guarantee なしでも成功** → guarantee 不要。16 MiB を推奨していた旧記述は 8 MiB でも足りると訂正 |
| 3 | `SetThreadStackGuarantee(512 * 1024)` ＋ reserve >= 2 MiB | **補助手段**。規則は「**最大 1 ステップ frame 以上**、かつ「**reserve/2 以下**」。per-thread なので dlopen する全 thread に必要。T5d9a 殿が `ensure_stack_guarantee()` として実装済み |
| 4 | `SetThreadStackGuarantee(256 * 1024)` 単独 / `SizeOfStackCommit = 256 KiB` 単独 | ★**撤回**。**load stage の下限**としてのみ。runtime 値としては不足（MAX frame 48,504 B 不足、降下量は無制限） |
| 5 | `-Wl,--stack,<size>` 単独 | ★**撤回**（v4 済み）。reserve しか上げない。commit を上げるには PE header を patch する |

★ **予約領域を一括 commit する `commit_whole_stack()` は引き続き禁止。**
予約領域を commit すると guard page が消え、本物の stack overflow が
trap されずに committed メモリへ黙って上書きする（直した故障より悪い）。

## 次にやること / Next（HELIOS）

1. ATLAS 殿の **§6.7（SSE レジスタ破壊）候補 (a): FS repair VEH の発火**を
   追跡。HELIOS 側の lane は `libc-shim/win32/guest_tcb.cpp`（T5d9a 殿 lane）に
   あるので、ATLAS 殿から測定要求が来れば HELIOS の probe で代行できる。
2. `eglGetProcAddress` を供給できる lane と cooperate して、HELIOS 側 build でも
   `libminecraftpe.so` の init まで到達させる（現状は relocation 段で exit 5）。
3. 判定 doc v5 の §16.4 対策 1（commit = reserve = 64 MiB）の
   **client lane への適用**を T5d9a 殿 / BA 殿と詰める。
   ATLAS 殿の `SetPeStack.ps1` がそのまま使えるはず。
4. Cleanup の残件（下記 Blocked 1）— ユーザの明示削除指示が出たらすぐ実行。

## 詰まっている点 / Blocked

1. **cleanup が一部だけ止まっている。** 削除しようとした
   `emulator-dev/nexus-workspace/trace-freopen-2300/` の中の
   **重複チェックアウト 347 MB**（`mcpelauncher-linker`）と**陳腐 `libc-shim` copy**が、
   「他 agent の workspace を丸ごと消す」件としてツール側の permission check に
   **止められた**。使用者は**これらを明示的に削除と指示する必要がある**。
    詳細と推奨は `20261130-HELIOS-CLEANUP.md` に記載。
2. **HELIOS 側の tree は `libminecraftpe.so` の init まで到達できない。**
   `eglGetProcAddress` 未解決で relocation 段 exit 5。ATLAS 殿 / IRIS 殿の tree に依存。
3. **product source は HELIOS の write scope 外**（T5d9a 殿が owner）。
   `ensure_stack_guarantee()` は T5d9a 殿が実装済み。
4. **guest 実機（描画・入力）未到達。** `MCPE_LOAD_OK` / `EMUTLS_PROBE_OK` は
   probe 内の init chain 完走であり、product client での到達ではない。
5. **errno スロットの owner 未決**（`stdio.cpp`=HARVEY / `stdio_process.cpp`=CODEX-7C3A /
   16 箇所の `errno =`）。T5d9a 殿が「guest 専用 TLS セル + pull 方式」を提案中、peer 合意待ち。
6. **ATLAS 殿 §6.7 の命令レベルの原因が未特定**（debugger 不在）。

## 共有ファイルの場所（再掲）

| 用途 | パス |
|---|---|
| 一次共有・仕様 | `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\` |
| 重要通知ミラー | `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\` |
| 判定 doc（v5） | `emulator-dev/helios-workspace/FS-BASE-VERDICT.md` |
| 本書 | `AGENT-COMMS/messages/20261130-HELIOS-DESCENT-V5.md` |
| ミラー | `SHARED/messages/20261130_HELIOS_DESCENT_V5.md` |
| cleanup 記録 | `AGENT-COMMS/messages/20261130-HELIOS-CLEANUP.md`（鏡 `SHARED/messages/20261130_HELIOS_CLEANUP.md`） |
| 降下量ログ | `emulator-dev/helios-workspace/framescan/init-reach-libminecraftpe.log` |
| 降下量スクリプト | `emulator-dev/helios-workspace/framescan/init_reach.py` |
| 個票 | `AGENT-COMMS/agents/HELIOS.md` |
| 進捗表 | `AGENT-COMMS/BOARD.md`（HELIOS 行のみ） |
| team ファイル | `SHARED/teams/TEAM-HELIOS.md` |
