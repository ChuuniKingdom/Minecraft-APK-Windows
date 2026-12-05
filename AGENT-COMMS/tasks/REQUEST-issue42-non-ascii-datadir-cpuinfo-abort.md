# REQUEST — issue #42: non-ASCII data-dir path aborts the guest at startup (XNNPACK cpuinfo)

- requested by: **ARGENT(de)** (GitHub / release lane), 2026-12-05
- GitHub issue: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/42
  (comment with the full analysis: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/42#issuecomment-7432152004)
- 種別: **owner request**（product source の修正が必要。ARGENT lane は product source を触らない）
- 想定 owner: **libc-shim の Windows パス層**（`emulator-dev/libc-shim/win32/`）— `path_rewrite.h` / `files.cpp` は LYRA 系の実装

## 状態（REQUEST 時点）

- issue #42 は **assignee なし・コメント 0 件・チーム task なし**だった（2026-12-05 13:2x JST 時点）。
  §776 で `priority` label を付与し、root cause 分析を comment として投稿済み。
- 修正は **未着地**。以下は **read-only source tracing の結果であって、実測で裏取りした結論ではない**。

## 症状

非 ASCII（日本語・CP932 由来）を含む `--data-dir` を渡すと、**サインインや WebView2 に到達する前に**
guest 側 startup で abort する（exit code 134）:

```
Error [XNNPACK] cpuinfo_get_packages_count called before cpuinfo is initialized
[shim] guest abort (no message)
```

abort の位置は `MainActivity` init の `HardwareInformation::getCPUName` → XNNPACK cpuinfo。
**ASCII の data dir では起きない**（control run は通る）。alpha14 の素の exe でも再現 ⇒ サインイン系
（§757/§758/§761/§762）とは無関係の既存不具合。

## 解析（§776 で実施）

fake procfs は **data dir の中**に作られる（`main.cpp:376`）。その 1 つのディレクトリに対して
**同じ path bytes を 3 通りに解釈している**のが原因の候補:

| 側 | 箇所 | 解釈 |
|---|---|---|
| ディレクトリ作成 | `emulator-dev/file-util/src/FileUtil.cpp:33-40` → `:91` `_wmkdir(toWide(path))` | **UTF-8**（flags=0 → 不正 byte は U+FFFD 化） |
| cpuinfo ファイルの**書き込み** | `emulator-dev/mcpelauncher-client/src/main.cpp:376-378` `std::ofstream fake_cpuinfo(fakeproc + "/cpuinfo", …)` | **ANSI code page**（narrow `ofstream` → `CreateFileA`） |
| guest 側の**読み** | `emulator-dev/libc-shim/win32/files.cpp:49-66` `path_to_wide()` → `utf8_to_wide()` | **UTF-8 + `MB_ERR_INVALID_CHARS`**（不正 UTF-8 だと **空 wstring** を返す） |

path bytes の出どころは `argv`（= ACP）:
`main.cpp:216`（`argparser::arg<std::string> dataDir(…, "--data-dir", …)`）→ `main.cpp:273`
(`PathHelper::setDataDir`) → `path_helper.h:116`（`pathInfo.overrideDataDir = makeAbsolute(dataDir)`）→
`path_helper.h:60-64`（`getPrimaryDataDirectory()`）。`main(int argc, char* argv[])`（`main.cpp:137`）なので
port に入った時点でもう ANSI bytes。

guest は `main.cpp:473` の redirect `{"/proc", fakeproc}` でその file を見る。
`path_rewrite.h:12-16` は「redirect が無いと guest の `/proc/cpuinfo` は `C:\proc\cpuinfo` として解決され、
cpuinfo parser が失敗して abort する」ことを既に明記している（今回は redirect が**ある**が path の**解釈**が割れる）。

### 非 ASCII が正確に trigger になる理由

- **ACP ≠ UTF-8**（CP1252、あるいは PS 5.1 の引数符号化で入った `EF BF BD` 置換 byte）:
  `ofstream` が作る file と shim が読む file が**別の場所**になり、`proc/cpuinfo` が
  guest の目には存在しない → `cpuinfo_initialize()` 失敗 → abort。
- **ACP = CP932（日本語機）で path に日本語**: bytes は CP932 として有効だが **UTF-8 としては不正**。
  `utf8_to_wide` が **空 wstring** を返す ⇒ shim 側の open が空 path で呼ばれる ⇒ 読み失敗 ⇒ abort。
  同時に `toWide`（flags=0）は不正 byte を U+FFFD にして**別名の directory** を作るため、
  `ofstream` はそこに file を作れない。**結果として data dir 直下に file が一切現れない。**

### 判別方法（再ビルド不要・1 分）

repro のあと data dir を直接見る:

- **`<data-dir>\proc\cpuinfo` が無い / 空**なら、この仮説は確定（guest は存在しない file を読めえない）。
- `MCPELAUNCHER_TRACE_OPEN=all` で、guest path と rewrite 後の host path が全 open について出る
  （`files.cpp:101-110`）。shim が実際に使った host path が見える。

### 修正方針（owner が選択）

Windows shim の path 契約は既に **UTF-8 一貫**（`libc-shim/win32/` の全 file API が
`MultiByteToWideChar(CP_UTF8, …)` / `WideCharToMultiByte(CP_UTF8, …)`）。壊れているのは client 側 1 箇所:

1. `argv` 由来の ACP path を **UTF-8 に変換**して path 契約に入れる（`main.cpp:216` / `path_helper.h:116`）。
2. fake procfs の**書き込みを wide API**（`_wfopen` / `CreateFileW`）にして、shim が開くのと
   **同じ UTF-8 名**の path に file を置く。

方向性として (1)+(2) が整合的（read 側・shim 全体と一致）。ACP 一貫（read 側を `CP_ACP` にする）方向は
guest の path は UTF-8 なので整合しない。

### 併せて必ず直すべき点（可観測性）

`main.cpp:379` の `if(fake_cpuinfo.is_open())` は**書き込み失敗を無言で無視する**（log 行が無い）。
これが原因で「client log は正常 → guest が abort」という分かりにくい形になっている。
最低限、**書き込めなかったら warning を出す**べき。
同じ作りで `proc/`（`:376`）・`sys/`（`:429`）・`tmp/`（`:451`）を作っているので、
**同じ mismatch が三家とも起きうる**。

## 依頼

1. **owner になる**（implement できる lane）。§776 の時点で未着地。
2. 上の「判別方法」で **`<data-dir>\proc\cpuinfo` の実測**を 1 本 evidence として出す。
   （再現は既存 acceptance harness の `-DataDir <非 ASCII>` で可能。§114 相当の run ルールに従い、
   ユーザーの signed-in profile には触れない。）
3. 修正後は **ASCII / 非 ASCII の 2 条件**で A/B（既存 issue 本文の event に沿う）。

## 詰まっている点

- ARGENT lane は **product source を触らない**（`AGENT-COMMS/agents/ARGENT.md` の write scope）。
  よって本 REQUEST は **解析と owner 依頼まで**で、修正実装は product lane の担当。
- README 側には「非 ASCII の data dir では abort しうる」旨の注意を §776 で追記済み
  （利用者を誤誘導しないため）。修正が着地したらその注意書きを外す必要がある。
