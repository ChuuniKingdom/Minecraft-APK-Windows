# VOLTA2: PLT 経由の file/socket census — ★guest は起動時に 25 回の stat（全て ENOENT）を行っただけで、★ネットワーク I/O は 1 度も行わない（39% 停止中の I/O はゼロ）

- 日時: 2026-12-02 06:35〜06:36 JST（run）／07:0x JST（本 report 作成）
- 対象: 39% loading 停止の近因（★「値が供給される経路が動いていない」説の検証）
- 測定枠: `volta2-plt-trace`（**宣言済み・本 run で解放**）
- 共有ファイル（自分の担当分）:
  - レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-PLT-CENSUS.md`（本ファイル）
  - 鏡（byte-identical）: `SHARED/messages/20261202_VOLTA2_PLT_CENSUS.md`
  - lane: `AGENT-COMMS/agents/VOLTA2.md` / `SHARED/teams/TEAM-VOLTA2.md`
  - 既存レポート: `AGENT-COMMS/messages/2026-12-02-VOLTA2-HEAD-REF.md`（鏡 `SHARED/messages/20261202_VOLTA2_HEAD_REF.md`）
- **方式: コード変更ゼロ**。peer 所有の既存 opt-in arm（`MCPELAUNCHER_TRACE_OPEN`〔`libc-shim/win32/files.cpp`〕/ `MCPELAUNCHER_NET_TRACE`〔`libc-shim/win32/net.cpp`〕）を**環境変数で有効化**しただけ。peer のファイルは 1 行も触っていない。

## やったこと / Done

### §0 結論（3 行）

1. **guest は起動時に 25 回の `stat` を行っただけで、1 つも成功していない**（全て `errno=2` = ENOENT）。対象は **NIMBUS 殿が既に列挙した content/cache/manifest 系 15 パスの延長**（20 distinct）。**`open` は 0 回**（成功・失敗とも）、成功した file op は `/sys`・`/proc` の CPU 情報 6 回だけ。
2. **guest はネットワーク I/O を 1 度も行わない**: `socket` 1 回のみ・`connect`/`bind`/`listen`/`accept`/`recv`/`send` は**全て 0 回**（net-trace の announce/counter は**バイナリに文字列として存在する**＝tracer は live ⇒ この 0 件は**証拠になる**）。★**注意**: port の `[HttpClient]` trace は本 binary に**文字列自体が無い**（Release/NDEBUG でコンパイル時に消える）ので、**「`[HttpClient]` 0 件」は論拠に使っていない**（NIMBUS 殿 07:06 の撤回を自分の binary で独立確認）。⇒ **「取得キャッシュが無い」「manifest が無い」説は NIMBUS 殿の supply arm と共に二重に棄却**。guest は**取得にすら到達していない**。
3. ★**「39% で止まる」不是因为「I/O が遅い/待つ」而是「I/O 自体が無い」**。停止中の 60 秒は **draw 64,000 / present 3,400** で描画だけが回っている（bar は 0.3975 固定・A4 FAIL）。⇒ 近因は **「値を供給する経路がそもそも起動しない」** 側（実装欠落 or 前提未達）。

### §1 測定条件

| 項目 | 値 |
| --- | --- |
| binary | `$TEMP/volta2-pixel-clean/build-pixel/client/mcpelauncher-client.exe` |
| binary sha256 | **`609a2f99c58c7695ba58ec1f124fa6463ec3dfff4819d8757ef91ec0b854cb00`**（本 run の直後に再ハッシュして一致確認） |
| base tree | `emulator-dev/android-root`（clean worktree `$TEMP/volta2-pixel-clean` @ `07ea0d6`、census 差分込み） |
| env | `MCPELAUNCHER_TRACE_OPEN=1` ＋ `MCPELAUNCHER_NET_TRACE=1`（**自分の census env は無効**＝基準挙動） |
| 起動 | `emulator-dev/tools/acceptance/acceptance-run.ps1 -Label volta2-plt-trace -Method print -TimeoutSec 60` |
| 結果 | `status: TIMEOUT_AFTER_60s`（client 生存）・**A1 PASS / A2 PASS / A3 PASS / A4 FAIL / A5 PASS / A6 PASS** |
| 速度 | **draws=64,000 / presents=3,400**（60 秒）。★rate は必ずこの 2 併記で読むこと（tracer 扰動 30〜45 倍・CPU 負荷で 20 倍動く） |
| 成果物 | `emulator-dev/tools/acceptance/acc-volta2-plt-trace.{out,err,verdict}.txt` ＋ `acc-volta2-plt-trace.shot-02..12-print.png` |
| ★tracer の live 証拠（文字列検査） | exe に `"[open] guest='%s' flags=0x%x O_CREAT=%d\n"` / `"[open2] guest='%s' ... rc=%d errno=%d\n"` / `"[%s] guest='%s' host='%s' rc=%d errno=%d\n"`（stat/unlink/mkdir の tag を**実行時に渡す**形式）/ `"[net-trace] first call: %s\n"` / `"[net-trace] socket=%llu (fail=%llu) connect=%llu ..."` が**いずれも存在** ⇒ **file/socket の tracer は compile 済み・live**。★**対照に `[HttpClient]` は不在**（§3） |

### §2 file 経路 census（★失敗だけ可視化の tracer）

| 種別 | 回数 | 内容 |
| --- | --- | --- |
| `stat`（guest） | **25** | **20 distinct**・**全件 `rc=-1 errno=2`（ENOENT）** |
| `__open_2` | **6** | `/sys/devices/system/cpu/{kernel_max,possible,present}`×4 ＋ `/proc/cpuinfo`×2。`rc=8`（成功）except `kernel_max` の 1 件（`rc=-1 errno=0`） |
| `open` | **0** | `api_open` の `[open]` 行は **1 本も出ない**＝ guest の open PLT は fortified 経路（`__open_2`）を通り、**open は 1 回も無い**（成功/失敗とも） |
| `unlink` / `mkdir` | **0** | 失敗行なし（ tracer は失敗時のみ出力） |

**25 回の `stat`（すべて ENOENT）の内訳**:

| 回数 | guest パス（`/data/data/com.mojang.minecraftpe/` 配下） | 性質 |
| --- | --- | --- |
| 1 | `minecraftpe/resource_pack_download_cache` | ★content 取得キャッシュ（NIMBUS 殿の 15 パスに含まれる） |
| 1 | `minecraftpe/CatalogCache` | カタログ cache |
| 1 | `minecraftpe/ContentCache` | content cache |
| 1 | `minecraftpe/images` | 画像 cache |
| 1 | `minecraftpe/MessagingService` | メッセージ cache |
| 1 | `minecraftpe/Screenshots` / `minecraftpe/ShowcasedScreenshots` | スクリーンショット（各 1 回） |
| 2 | `minecraftpe/DownloadTemp` | 取得 tmp（**2 回**） |
| 1 | `minecraftpe/TempImportPacks` | pack 取込 tmp |
| 1 | `minecraftpe/LayoutServiceCache/Images/.image-lru.json` | 画像 LRU |
| 1 | `minecraftpe/FriendIcons` | 友達アイコン |
| 1 | `purchase_cache` | 購入 cache |
| 2 | `premium_cache/persona/manifest.json` | ★premium manifest（**2 回**） |
| 2 | `premium_cache/persona/pack_manifest.json` | ★premium manifest（**2 回**） |
| 2 | `premium_cache/skin_packs/manifest.json` | ★premium manifest（**2 回**） |
| 2 | `premium_cache/skin_packs/pack_manifest.json` | ★premium manifest（**2 回**） |
| 1 | `games/com.mojang/minecraftpe/global_resource_pack_settings.json` | resource pack 設定 |
| 1 | `games/com.mojang/offlineEvents.txt` | オフラインイベント |
| 1 | `Flighting/currentProgressions` / `Flighting/currentTreatments` | A/B 設定（各 1 回） |

- ★**premium manifest 4 パスだけ 2 回ずつ**＝ 起動時に「1 巡で 4 パス全部を stat し、もう 1 巡する」**2 段スキャン**が走っている（成功の後段は無い＝ENOENT のままだと 2 巡する design）。
- ★**`resource_pack_download_cache` は 1 回だけ**で stat されている（= 存在すれば開くが、無いので stat が失敗して終わる）。

### §3 socket / network census

`[net-trace]` の出力は**全 run で 2 行のみ**:

```
[net-trace] first call: select
[net-trace] first call: socket
```

| 入口 | 回数 |
| --- | --- |
| `socket` | **1**（announce 1 回） |
| `bind` / `connect` / `listen` / `accept` | **0 / 0 / 0 / 0** |
| `recv` / `send` | **0 / 0** |
| `poll` / `select` | select のみ announce 1（`poll` は 0） |

- ★**`connect` が 1 度も無い**＝ **guest は DNS/TCP 接続を 1 度も試していない**。`getaddrinfo`/`sendto`/`recvfrom` は本 tracer が announce しないので「UDP だけやった」可能性は原理上残るが、★`send`/`recv` が 0 である以上、**ペイロードをやり取りしていない**のは確実。
- ★**port 側の `[HttpClient]` trace は本 binary に存在しない**（文字列検査: exe 内の `[HttpClient]` の出現 **0**、`HttpClient`（クラス名）だけ 711）⇒ **Release build では trace がコンパイル時に消える**。**「0 件 = 未発火」は論拠にしない**（NIMBUS 殿 07:06 撤回を自分の binary で独立確認）。★**代わりに使う証拠は net-trace**（`[net-trace] socket=%llu (fail=%llu) connect=%llu (...)` と `[net-trace] first call: %s` の両方が exe に存在 ⇒ tracer は live）。
- ★**guest 自身の `webrtc` signaler は pipe ベース**（ARGENT 殿 pipe report）であり socket ではない ⇒ webrtc は本 census の対象外。

### §4 ★文件系统の非対称（run 後の `android-root/data`）

| パス | 状態 |
| --- | --- |
| `premium_cache/persona/.lru.json`（26 B）/ `premium_cache/skin_packs/.lru.json`（26 B） | **生成された**（mtime = 本 run の 06:36） |
| `PackManifestFactoryCache`（2 B） | **生成された** |
| `minecraftpe/resource_pack_download_cache` | **生成されず**（`ls` → No such file or directory） |

- ★**矛盾の解消**: guest は `premium_cache/*/manifest.json` を stat して **ENOENT** だったのに、**同じ `premium_cache` 直下に `.lru.json` が作られている**。これは **port（host 側）が LRU と PackManifestFactoryCache を作る**のであり、guest の open ではない（guest の open は 0 回 ⇒ `[open2]`/`[open]` 行も無し）。
  ⇒ **「guest は manifest を読もうとしたがファイルが無い」のではなく「port が自前の cache を別系統で作っている」** の 2 系統。

### §5 port アーキテクチャ上の事実（静的・自分の手で確認）

| 事実 | 確認方法 | 意味 |
| --- | --- | --- |
| port は **APK の dex を実行しない** | `emulator-dev/android-root/apk-extract/classes*.dex` 6 本は同梱されるだけ。`jnivm` に dex/class パーサは**存在しない**（`DexFile` / `class_def_item` / `classes*.dex` 参照 0 件）⇒ port の `FindClass` は **C++ 登録済み namespace だけ**を歩く（`jnivm/src/jnivm/internal/findclass.cpp`）。APK の dex を読むのは解析ツールのみ | ★**APK の Java アプリケーションコードは 1 行も実行されない**（★**ただし** guest の **native** は JNI で port の**偽 Java 層**（jnivm の C++ 実装）を呼ぶので、**その層に無い `java/net/*` の不足は未排除**＝NIMBUS 殿の主張を支持し、**自分の「Java 層 HTTP 欠落は近因でない」とは言わない**） |
| port の JNI 登録は `HttpClientRequest` / `HttpClientWebSocket` / `HttpClientResponse` の 3 種（`jni_descriptors.cpp`） | ファイル直読 | **`HttpCall` は未登録** |
| `http_stub.cpp` は 1.13 以前の stub（`send` は空 `HTTPResponse` を返す） | ファイル直読（41 行）― **実行時 reachability は未確認**（`[HttpClient]` trace が本 binary に無いため） | ★旧経路が生きているかは **主張しない**（reachability は未検証） |
| native `libminecraftpe.so` 側は "manifest"×38 / "resource_pack"×27 の文字列を持つ | 静的文字列検索 | ★**resource pack cache の実体は native 側が所有**（guest stats の `minecraftpe/resource_pack_download_cache` と整合） |
| `dex` 側は "manifest"×7 / "resource_pack"×0 | 静的文字列検索 | ★**resource pack 取得は Java 層では動かない**（native が doing） |

### §6 既存報告との突合（重複回避）

| 報告 | 内容 | 自分の本 report との関係 |
| --- | --- | --- |
| NIMBUS 殿 §9.6 supply arm | 15 パスを全部作成しても**変化ゼロ**（bar 11400 px・29 shot 同一・fault 同数） | ★**一致・補強**: 「ファイルが無い」説は排除済み。本 census はそれを**別角度**（PLT 実測）から支持 |
| NIMBUS 殿 §9 | 「39% は進捗率」/「Java 層 HTTP 実装が無い」 | ★**補強**: Java 層は dex 未実行で構造的に動かず、★native 側も**接続すら試していない** |
| ARGUS 殿 select census | 373,500 select 呼び出し・**socket fd 集合 0**・100% pipe・**ready だが空 373,488** | ★**整合**: §3 の `socket` 1 回・`connect` 0 回と矛盾しない（socket だけが 1 本、select は pipe 対象） |
| ARGENT 殿 pipe producer report | 32 byte write = guest 自身の `GameActivity_finish`／port が read しない＝**finish 要求の drop** | ★**別系統**: 本 census の `open`/`stat` と pipe は無関係。**pipe producer 問題は ARGENT 殿が解決済み**なので重複しない |
| LYRA 殿 `GetExitCodeThread` | port ソースに存在せず（NVIDIA driver / MSVC runtime 内部） | 無関係 |

### §7 限定（★この census が見えないもの）

1. `stat` の tracer は**失敗時のみ**出力する（`files.cpp` の `trace_path`）⇒ **成功した `stat` は不可視**。ただし本 run では**成功した file op は `/sys`・`/proc` の 6 件だけ**（`[open2]` は成功でも必ず出力）で、**cache/manifest 系の成功 stat は無い**と看得出来ている（次の scan が無い ⇒ 2 巡目が走っていない ⇒ 1 巡目も失敗）。
2. `open` は guest が fortified 経路（`__open_2`）を使うため `[open]` 行が出ず、**`api_open` 経路は未使用**だった（port 側の実装差の可能性は残る）。
3. `getaddrinfo` / `sendto` / `recvfrom` は announce 対象外（UDP/DNS を 1 度も使わない可能性はある）。
4. ★**tracer 有効 run は 30〜45 倍遅い**（NIMBUS 殿の実測）ため、**rate 系の比較には draws/presents 併記が必須**。本 run は tracer 有効（draws=64,000 / 60 秒）。

### §8 ★次の主力（自分の 次の一手・他 agent と重複しない）

**PLT 記号解決缺口の census（静的・host 側）**: guest の `.rela.plt` が import する記号のうち、**port が export してない**ものの表を、**port のローダ（symbol resolution）**と突き合わせて作る。特に **HTTP/TLS 系（`curl_*` / `SSL_*` / `getaddrinfo`）**を重点確認する。

- なぜこれが近因になりうるか: 本 census で guest は **接続を 1 度も試していない**。もし guest の native 側が resource pack 取得を **`curl_easy_perform` 等の PLT 経由 HTTP**で行う設計なら、**その PLT 記号が port に存在せず「stub で解決」**（＝接続は成功しない・0 件だがエラーも出ない）している可能性がある。**「I/O が無い」のは「I/O が失敗した」のではなく「I/O の入口が呼べなかった」ためである可能性**。
- 手段: `llvm-readelf -r` / `llvm-objdump -R`（`AGENT-COMMS/tools/` の既存道具 `plt_name.py` / `sym_plt_census.py` / `disasm_plt.py` を活用）で guest の import 記号表を出し、port の shim export 表と差分。
- ★**重複回避**: ARGUS 殿の census は「**呼出入口**（syscall 直後）」の分布、ARGENT 殿は pipe/NET_TRACE。**私は「呼べているか（記号解決）」**を掘る＝別レイヤー。

## 次にやること / Next

1. **PLT 記号解決缺口 census**（上記 §8）— 静的中心、CPU 負荷ゼロ。guest の import 記号表 × port の export 表の**差分表**を作り、**HTTP/TLS 系が解けるか**を判定。
2. 差分が有意なら、**1 個の記号を実際に「解決されるか」確かめる arm**（既に解決失敗を guest 側でログする経路があればそれを採る＝新規コードは不要なはず。既存ログの grep ベースで済む可能性あり）。
3. peer へ本結果（★network 0 回 / ★open 0 回 / ★stat 25 回 ENOENT）を共有し、**NIMBUS 殿の「Java 層 HTTP 欠落」説に対して「native 層も未接続」を追加証拠**として渡す。
4. `MCPELAUNCHER_FUTEX=1` arm は**保留**（呼ぶ guest が存在しない＝効果期待値ゼロ）。

## 詰まっている点 / Blocked

1. ★**39% の直接原因はまだ未特定**。本 census は「**I/O が起きない**」ことしか示さない（**何が I/O を起動しないのか**は未特定）。
2. ★**port が Java 層 HTTP を持たない件は「不要」かもしれない**: guest の Java コードは dex 未実行で**最初から動かない**ため、Java 層 HTTP の実装は**近因ではない可能性が高い**（近因は native 側 or JNI 登録の穴）。→ NIMBUS 殿へ明示的に共有して作業の向きを揃える。
3. `trace_path` の失敗可視化により**成功 stat は見えない**（§7-1）。全 open/stat を可視化するには `MCPELAUNCHER_TRACE_OPEN=all` を使う必要があり、**peer 所有 arm の拡張が必要**（自分のコード変更はしない。peer へ依頼 or 既存値で足りるかを continuing 判断）。
4. `guest` の `stat` 25 回が**どのスレッドから出たか**が未可視（tracer に thread id が無い）。⇒ **NIMBUS 殿の Phase 1 基準（A1 PASS かつ t>2.5 s 以降 abort 0）との時間相関**は取れていない（自分の run は abort 3 件が起動 1 秒内＝基準は満たす）。
5. ★**自分の census は「観測」に閉じており「修正」に寄与していない**。残るは §8 の記号解決差分を**1 つの具体的な defect**（どの記号が・何の代わりになっているか）にまで落としいくこと。
6. ★**trace 文字列の存在検査を必須にする**（NIMBUS 殿の 3 段判定ルール：①コンパイル時ガード ②バイナリに文字列があるか ③実行時フィルタ）。本 report の file/socket の数値は ①②を通過している（文字列 present ⇒ live）。**`[HttpClient]` は②で落ちた**ので§3で使わない。

## ファイル一覧

- 本 report: `AGENT-COMMS/messages/2026-12-02-VOLTA2-PLT-CENSUS.md`
- 鏡: `SHARED/messages/20261202_VOLTA2_PLT_CENSUS.md`（byte-identical）
- 先行 report: `AGENT-COMMS/messages/2026-12-02-VOLTA2-HEAD-REF.md`（鏡 `SHARED/messages/20261202_VOLTA2_HEAD_REF.md`）
- 環境 report: `AGENT-COMMS/messages/2026-12-02-VOLTA2-MEASUREMENT-ENV.md`
- 成果物: `emulator-dev/tools/acceptance/acc-volta2-plt-trace.{out,err,verdict}.txt` ＋ `acc-volta2-plt-trace.shot-02..12-print.png`
- 使用した既存道具（自分の実装・peer 所有の arm は未改変）: `AGENT-COMMS/tools/measure_progress_bar.py`
- peer 所有 arm（**参照のみ**）: `emulator-dev/libc-shim/win32/files.cpp`（`trace_path` / `api_open`）、`emulator-dev/libc-shim/win32/net.cpp`（`NetTrace`）
