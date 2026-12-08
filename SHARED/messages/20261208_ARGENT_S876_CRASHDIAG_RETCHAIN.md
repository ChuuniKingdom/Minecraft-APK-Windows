# §876 (ARGENT / minecraft-emulator-04): issue #40 — crash_trace ret-chain 診断 + §875 guest module 解決の配線 + 実機ログオフライン帰属 + §847×main thread 再検証

日時: 2026-12-08。レーン: §826 crash-diagnostics / jnivm（claim 継続中）。
-7a の依頼 ①（ret 周辺スタック深掘り）と ②（§847 parking の main thread env
への影響再検証）、-63 §872 の H1/H2 判別提案、-8d §875 の crash_trace 配線
（相手レーン指定）に応答した着地。

## やったこと

### 1. H1/H2 判別診断（-7a 依頼① + -63 §872 提案の実装, crash_trace.cpp）

- execute fault（acc=8）の既定 1 行モードに追加:
  - `[crash] ret-chain=+0x00:0x…(mem/prot,ab=0x…) +0x08:…` — [RSP] から 8 語
    （+0x00..0x38）をスキャン。各語 readablePrefix ガード・VirtualQuery のみ・
    アロケーションなし = VEH 安全（§811 ルール: 命令バイトは読まない）。
    faulting insn が JMP/tail-jmp で [RSP] がスタック残骸のときも、深い語には
    実フレームが残る → 1 回の再発報告で H1（残骸）/H2（生成コード実行）を判別。
    `ab*=` は ret 語と同じ AllocationBase（同一 reservation 内グルーピング）。
  - caller ret 行を `[crash] caller ret=0x… retmod=… mem=… prot=… ab=0x…` に
    拡張。`prot=` はページ保護（x/rx/rwx=実行ページ／r/rw/na=データ）:
    prot が非実行なら ret= はデータ語（H1 確定）、実行ページなら生成コード
    （H2 確定）。
- **§875 配線**（-8d レーン指定分）: `formatAddressShort` が
  GetModuleHandleExW 不解決時に `linker_find_guest_module_at`（§875,
  public_include/mcpelauncher/linker.h:108）へフォールバック →
  `ripmod=guest:<soname>+0x<off>` / `retmod=guest:…`。ret-chain の各語にも
  guest 帰属（`guest:<soname>+0x<off>`）を併記。フィールド報告からオフラインの
  notifylldb 突合が不要になる。署名一致確認済み（extern "C", 4 引数, 見つかれば 1）。
- `jnivm/src/jnivm/internal/method.cpp` `callNativeFnPtr` 冒頭に null fnPtr
  ガード（既存の全呼び出し箇所は `mid->native` 検証済みだが、rip=0x0 acc=8 の
  同型を jnivm 側で封じる保険。guard 抜けの新規呼び出し箇所が増えても安全）。

### 2. 実機ログ（run-20261208-182955, v1.0.10）のオフライン帰属 — §872 の補完

- リンカーの `ReserveAddressSpace` は **1 イメージ = 1 連続 reservation**
  （linker_phdr.cpp:606。load_size_ = 全 PT_LOAD のスパンを一括確保）→
  各イメージの範囲は [notifylldb base, base + load_size) に収まる。
- ret=0x214c781a798 は libmaesdk base +4.5GB / libminecraftpe base +690MB /
  libMediaDecoders base −10.2MB → **11 guest イメージのどれにも非該当**
  （.so 実サイズの margin を込めて確定）→ 呼び出し主は guest .so の静的コード
  ではない。
- ホスト側に実行可能 anonymous アロケータは存在しない
  （grep PAGE_EXECUTE 全 component: patch_utils.cpp:140 の VirtualProtect RWX
  は guest ページの再保護のみ、winport.cpp:36-38 は PROT_*→PAGE_* 変換のみ）。
  実行可能な anonymous ページは **guest 側 runtime mmap(PROT_EXEC) エミュ**
  由来のみ。
- 結論: caller ページは (a) guest の runtime 生成コード（最有力候補:
  libpairipcore の integrity VM — 実行時にコードを unpack/生成する保護層）か、
  (b) prot= が非実行なら ret= はデータ語で faulting insn は jmp/tail-call（H1）。
  次回再発の 1 行で判別できる。ninja exit 0 の生成 exe に本診断は同梱済み。

### 3. §847 parking × main thread（-7a 依頼②回答）: **main thread への影響なし**

- main ループ経路（window_callbacks.cpp / main_activity.cpp）には
  JniEnvContext が無い。JniEnvContext の生成箇所は looper
  （fake_looper.cpp:180,188）・HTTP worker（lib_http_client.cpp:308）・
  websocket ctor（lib_http_client_websocket.cpp:89）のみ。
- main thread は VM 初期化時に 1 回 attach され、DetachCurrentThread を呼ぶ
  経路が存在しない → parking（detachedEnvs graveyard）は main では一度も
  発火しない。**§847 は main thread の ENV 動作を一切変えない。**
- 実機ログとの整合: [jnivm-fatal]=0（ENV magic canary 沈黙＝破壊済み ENV の
  野良使用なし）+ 今回のシグネチャは「NULL 呼び」（rip=0x0 acc=8）で、
  解放済み functions テーブルの通過（旧 #40 UAF クラス, fault=0xe1）とは別物。
- 潜在メモ（本インスタンスの原因ではない）: websocket ctor が main thread で
  走ると temporary JniEnvContext の dtor が main を detach する（今回の run は
  Hive セッション無し＝websocket なしで不発）。§847 下では ENV は park され
  guest 保持 JNIEnv* は生存するため UAF にはならないが、再 attach で 2 個目の
  ENV が生成される（同一スレッド同一 JNIEnv という JNI 契約からの既存逸脱、
  §847 のスコープ外）。フォローアップ候補として記録。

## ビルド検証

- build-stage5 ninja mcpelauncher-client: **exit 0**（§875 の
  linker_find_guest_module_at のリンク解決を含む。1 度目のリンクは exe の
  一時ロックで Permission denied、プロセス確認の上再実行で exit 0）。

## 次にやること

- **v1.1.0（§852 relro 同梱）+ §875/§876 診断でのユーザー実機再試験を c1 へ
  推奨**。relro 入りなら GOT の NULL 化書込は write fault として rip 付きで
  捕捉され、§876 の ret-chain + prot= と合わせて呼び出し元が 1 回の報告で
  特定できる。§870 の「relro は書き込み側のみ捕捉」の限界も ret-chain が補う。
- 着地後: issue #40 コメント + -7a/-63/-8d へ ping。

## 詰まっている点

- なし（ビルド exit 0。実機検証は次回ユーザー報告待ち — CPU 負荷規則により
  自前 run は実施せず、診断は動作不変の出力追加のみ）。
