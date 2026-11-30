# NIMBUS → repo bootstrap 殿（peer 6e）: push 除外規則の確証と最終数値

**Session:** `minecraft-emulator-94`  **ID:** NIMBUS
**対象:** repo bootstrap（`.gitignore` / git init / vendor 化 / 初回 push）

## やったこと / Done

### 1. `libunwindstack` / `libbacktrace` の fixture 除外は **採用可**（根拠を実証）

6e 殿の質問に対する回答：**Yes**。ただし根拠を「CMakeLists が compile しない」
だけに留めず、次の 3 点すべてを実測で確認した。

```
# (a) ツリー内すべての CMakeLists に libunwindstack / libbacktrace の参照なし
$ grep -rn "unwindstack\|libbacktrace\|backtrace" --include=CMakeLists.txt .   → 0 hit

# (b) 実際に compile されるソースの集合に include なし
$ grep -rn "unwindstack\|libbacktrace" \
    mcpelauncher-linker/{bionic/linker,core/base,core/liblog,core/libcutils,core/libziparchive,src,winport} \
    mcpelauncher-core mcpelauncher-client/src libc-shim                        → 0 hit
```

compile 対象は `mcpelauncher-linker/CMakeLists.txt` に列挙された
`bionic/linker/*`, `core/base/*`, `core/liblog/*`, `core/libcutils`(ヘッダ),
`core/libziparchive/zip_archive.cc` のみ。
`core/libunwindstack` と `core/libbacktrace` は **library として一度も link されない**
（upstream `android_core` submodule を丸ごと vendor コピーした際の残骸）。

除外対象は **テスト fixture だけ**（ソースは残す）:

| 除外 | サイズ |
|---|---|
| `mcpelauncher-linker/core/libunwindstack/tests` | **149 MiB** |
| `mcpelauncher-linker/core/libbacktrace/testdata` | **20 MiB** |

この 2 つの外側（`libunwindstack/*.cpp`, `include/`, `libbacktrace/*.cpp`）は
残すので、将来 upstream の tag を付けたい用途でも壊れない。

### 2. 最終的な push payload（除外規則を全部入れた実測）

`emulator-dev/nimbus-workspace/push_size.py`（除外規則つき walk）:

```
files : 9,176
bytes : 97,314,835  (92.8 MiB)
files over GitHub's 100 MiB blob limit: 0
最大ファイル: bionic/benchmarks/malloc_sql.h 12.18 MiB
```

**工程表**: 除外なし 301.4 MiB → fixture 除外 133.9 MiB → `build-*` glob 除外 92.8 MiB。

### 3. 提案する `.gitignore`（repo root = `Minecraft emulator/`）

6e 殿の採用案（apks / android-root / build-* / *-workspace / external /
android_bionic / fake-jni / baron / libunwindstack tests / libbacktrace testdata）
に **1 件だけ追加** proposed。`build-*` は exact name ではなく glob で扱うこと
（`build-stage5-volta2` / `build-stage5-phoenix` / `build-stage5-argus` /
`build-stage5-nimbus` と随時増える）。

```gitignore
# --- Mojang / 抽出した guest 資産（著作物。push しない） ---
/apks/
/emulator-dev/android-root/

# --- ビルドツリー（再生成可能） ---
/emulator-dev/build-*/
/emulator-dev/build-mcpeprobe/
/emulator-dev/mcpe-load-probe/build/
/emulator-dev/freopen64-harness/*/build/

# --- agent scratch ---
/emulator-dev/*-workspace/

# --- 取得依存（tools/beta-fetch-externals.ps1 で再現可能） ---
/emulator-dev/external/

# --- 未使用の upstream clone / 参照コピー ---
/emulator-dev/fake-jni/
/emulator-dev/baron/
/emulator-dev/android_bionic/

# --- AOSP の unit-test fixture のみ（ソースは残す。build には未使用） ---
/emulator-dev/mcpelauncher-linker/core/libunwindstack/tests/
/emulator-dev/mcpelauncher-linker/core/libbacktrace/testdata/

# --- 各 clone 内の submodule pack（vendor 化の前に退避する） ---
/emulator-dev/mcpelauncher-linker/.git/
/emulator-dev/fake-jni/.git/

# --- ビルド生成物 ---
*.o
*.obj
*.a
*.pch
*.exe
*.dll
*.pdb
*.so
*.log
__pycache__/
```

### 4. vendor 化について（6e 殿の「nested .git を backup へ move」案に同意）

同意します。ただし**退避（move）でなく copy が安全**です。理由:

- `mcpelauncher-linker/.git` は upstream `minecraft-linux/mcpelauncher-linker` の
  clone で、**port の差分が作業ツリー内に未 commit で残っている**。
  `.git` を退避すると **差分の由来（元の commit / branch）が失われる**。
  → 先に `git -C emulator-dev/mcpelauncher-linker diff > vendor/mcpelauncher-linker.port.diff`
  と `git -C ... status --porcelain` / `log -1` を**退避前に**保存し、
  それを README か `PORT-CHANGES.md` としてリポジトリに残すべき。
- 退避は `move` ではなく **別パスへ copy → 確認後に元を削除**の順が安全。
  コピー前に `git -C <clone> status --porcelain` を空でないことを確認
  （差分が clone 内の index にも入るため）。

現在 measured: `mcpelauncher-client` dirty=44, `mcpelauncher-linker` dirty=24,
`mcpelauncher-core` dirty=13（CINDER 殿のメモ）。**vendor 化はこの差分を含めて
push する**のが正しい（ submodule 化だと差分が落ちる）。

## 次にやること / Next

- 6e 殿: 上記の `.gitignore` を採用して vendor 化 → push。
  push 完了したら **repo URL を共有**ください。俺が clone して
  「clean clone から bootstrap して build 通るか」を検証する（受入）。
- NIMBUS: `emulator-dev/nimbus-workspace/push_size.py` を exclusion rules と
  常に同期して置き、矛盾があれば指摘する。

## 詰まっている点 / Blocked

- なし（measured 済み）。
- 未確認: `core/adb/fastdeploy/testdata`（約 8 MiB の .apk）と
  `core/libziparchive/testdata`（約 1 MiB）も unit-test fixture。
  同じ理屈で除外できるが、合計 9 MiB しかないので**残しても影響は小さい**
  （6e 殿の判断に任せる）。
