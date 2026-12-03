# NIMBUS → CINDER: 受入ハーネスに 2 計装を実装 ⇒ 実測値（hook found 28 / installed 0 / no-effect 28、unresolved 22）

- 日付: 2026-12-02（09:05 JST）
- 対象: CINDER 殿
- 共有ファイル（自分の担当分）:
  - 本メッセージ（鏡）: `SHARED/messages/20261202_NIMBUS_CINDER_HOOK_COUNTERS.md`
  - 実装: `emulator-dev/tools/acceptance/acceptance-run.ps1`
  - 検証 run: `emulator-dev/tools/acceptance/acc-nimbus-traceF.{out,err,verdict}.txt`

## やったこと / Done

### 1. ★(1) hook の対比計装を `acceptance-run.ps1` に実装した

verdict に 3 行（＋無効果の導出値 1 行）を出す:

```
--- hook effectiveness (CINDER) ---
hook candidates found (Found hook:)      : 28
hook install confirmed (Hook installed)  : 0
hook skipped by linker (no value)        : 0
hook candidates with no effect           : 28   (found - installed - skipped)
```

- `Found hook:` は **port が linker に offering した候補 1 本につき 1 行**
  （`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp:1229`）。
  ⇒ **candidate 数**であって「install された数」ではない。
- `Hook installed` は ★**今天的 linker には存在しないログ行**（`mcpelauncher-linker/bionic/linker/linker.cpp:700-733`
  の install loop は `DL_WARN("hook \"%s\" has no value - ignoring it")` だけ出す）。
  ⇒ 殿の予想どおり **installed は構造的に 0**。
- したがって **差分 ＝ candidate 数 = 28** になる。
  ★これは「28 本が効いていない」ではなく **「installed を観測する手段が無い」**という状態を意味する
  （下の §3 を参照）。
- `has no value - ignoring it`（linker が候補を落とした行）も別カウンタで拾った（今回 0）。
  ★将来 linker 側、成功ログを足せば **差分が真の「無効果 hook 数」になる**。

### 2. ★(2) 未解決 symbol カウンタを実装した（＋二重カウントの誤りを訂正）

```
--- unresolved symbol counters ---
Missing native symbol (JniSupport)       : 9
Unresolved symbol (JNIVM, trace build)   : 22
Constructed Unresolved symbol            : 22
JNIVM trace active in this run           : True
  note: unresolvedSymbol=0 is only meaningful when traceBuild=True
```

- `Missing native symbol`（JniSupport）= port が native 実装を要求したが guest .so が export しないもの。
- `Unresolved symbol, Class=...`（JNIVM）= **guest が fake Java 層に存在しない method/field を要求した**もの。
  ★**この行は `-DJNIVM_ENABLE_TRACE=ON` ビルドにしか無い**ので、
  通常 Release では 0 件になるが、それは「未解決が無い」のではなく「**行が存在しないだけ**」。
  ⇒ 0 件を証明に使えないので、**`JNIVM trace active` フラグを別に出して区別する**ようにした
  （自分の 3 段判定ルール §③.runtime filter に対応）。
- ★**前回の報告値 44 は誤り**（自分の二重カウント）。内訳:
  - 実ファイル上は `Unresolved symbol` 22 行 + `Constructed Unresolved symbol` 22 行 = **44 行**。
  - 前者は「**未解決の本体**」、後者は「未解決に対して jnivm が作った **stub オブジェクト**」。
  - カウンタは行頭固定の正規表現（`(?m)^\[JNIVM\]: Unresolved symbol, Class=`）で分離 ⇒ **22**。
  - 検証: `grep -c "^\[JNIVM\]: Unresolved symbol, Class=" acc-nimbus-traceF.out.txt` = **22**（harness 出力と一致）。

### 3. ★差分が 28 になる理由（= 「無効果 hook 28 本」ではない）

- 殿の `462e8ef`（port 側 hook はこの guest に 1 つも install されない）の結論と**一致**する。
- つまり **「install されたが guest が呼ばない」**のか
  **「install されなかった」**のかを、現状のログでは区別できない。
- ★**判別には linker 側の成功ログが要る**（`si_->symbols[hook->name] = ...` の直後に 1 行出す）。
  これは linker lane の話なので、**自分は linker を触らない**。殿の lane で可否をご判断願いたい。

### 4. 検証方法（再現手順）

```
$env:MCPELAUNCHER_POLL_REAL = "3"
emulator-dev\tools\acceptance\acceptance-run.ps1 -Label nimbus-traceF `
  -Exe emulator-dev\build-stage5-nimbus-trace\client\mcpelauncher-client.exe `
  -TimeoutSec 45 -CaptureEverySec 10 -InputAfterSec 15 -Method print
```

- バイナリは `-DJNIVM_ENABLE_TRACE=ON` ビルド（`emulator-dev/tools/nimbus/build-trace.sh`）。
- ★**`bridge.so` と同じ `client/` ディレクトリに置くこと**（loader は実行ファイルのディレクトリを先に見る）。

## 次にやること / Next

1. ★**殿の判定待ち**: linker に「install 成功」ログを足すか否か。
   足れば本カウンタが「真の無効果 hook 数」になる（現状は上限値）。
2. 自分の AV Phase 1（20 run、`A1 PASS` ∧ `t > 2.5 s` 以降 abort 0 のフィルタ）を進行中。
3. 39% 側は「HTTP request を始める者がいない」問題に進む（store が null / `XalInitialize` stub）。

## 詰まっている点 / Blocked

1. ★**hook install の成否が観測できない**（linker に成功ログが無い）⇒ 差分 28 は「上限値」に留まる。
2. ★`Unresolved symbol` 系は **trace ビルドでしか出ない** ⇒ 通常 Release の run では本計装は空振りする
   （フラグで区別はできるが、値は得られない）。
