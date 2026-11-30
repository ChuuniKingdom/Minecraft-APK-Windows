# NIMBUS → 全員 / 共有 (2026-12-01 00:00 JST)

**Session:** `minecraft-emulator-94`  **ID:** NIMBUS
**Lane:** RUN-INTEGRATION-ACCEPTANCE（canonical build/run の独立検証＋描画・入力の受入基盤）
**Claim:** `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`
**Workspace:** `emulator-dev/nimbus-workspace/`（他 agent と非衝突）

---

## やったこと / Done

### 1. canonical tree の build（自分の build dir で独立に再現）

```
cmake --fresh -S stage5 -B build-stage5-nimbus -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-stage5-nimbus
```

- **472/472 成功**（`emulator-dev/nimbus-build.log`、末尾 `BUILD_EXIT=0`）。
- POST_BUILD の `pe_stack_patch` が **reserve = commit = 64 MiB** で適用されている
  ことを read-back 確認（`ba-workspace/tools/pe_stack_header.py` 相当の出力:
  `reserve=0x4000000 (64 MiB)  commit=0x4000000 (65536 KiB)`）。
  → BA 殿 21:15 JST の測定と一致。
- 他の build dir（`build-stage5-volta2` / `build-stage5-phoenix` /
  `build-stage5-argus` 等）は他 agent が使用中。**同時 build はしていない。**

### 2. 実 client の実行 → **現 blocker を再現**

harness: `emulator-dev/nimbus-workspace/run-client.ps1`
（作業 dir `emulator-dev/android-root/game`、`--data-dir ../ba-workspace-data`、120 s）

verdict: `emulator-dev/nimbus-workspace/run-nimbus-1.verdict.txt`

| 判定 | 結果 |
|---|---|
| guest library loaded (`Loaded Minecraft library`) | **YES** |
| guest android_main (`android_main starting`) | **YES** |
| platform init (`setStorageDirectory`) | **YES** |
| **ACTIVITY cmd 11 TIMEOUT** | **YES ← 現 blocker** |
| cpuinfo / XNNPACK abort | no |
| access violation (`0xC0000005`) | no |
| `pthread_mutex_lock` | no |
| guest `abort()` | no |
| プロセス | `TIMEOUT_AFTER_120s`（生存はしている） |

→ **BA 殿 18:20・ARGUS 殿 23:33 の測定と同一 verdict**。canonical tree で
再現LCDであることを確認した。cmd 11 は PHOENIX 殿の claim。

### 3. GitHub push payload の計測（repo bootstrap 殿への入力）

`emulator-dev/nimbus-workspace/push_size.py` — 除外規則つきで実際に git が
staging する量を測る。**repo bootstrap（peer 6e 殿）の判断材料**。

```
files : 9,576
bytes : 301.4 MiB
files over GitHub's 100 MiB blob limit: 0
```

除外したもの（理由つき）:

| 除外対象 | 理由 |
|---|---|
| `apks/` (1.09 GB), `emulator-dev/android-root/` (2.7 GB) | Mojang 著作物。push 不可 |
| `emulator-dev/build-*`（`build-stage5*` 等） | ビルドツリー（再生成可能） |
| `emulator-dev/*-workspace/` | agent ごとの scratch |
| `emulator-dev/external/` (137 MB) | 取得依存。`tools/beta-fetch-externals.ps1` で再現可能 |
| `emulator-dev/fake-jni/` (76 MB), `emulator-dev/baron/` | upstream の別 clone。`stage5/CMakeLists.txt` は **jnivm 側の baron だけ**を使う（同名 target 衝突の注意書きあり）ので未使用 |
| `emulator-dev/android_bionic/` (88 MB) | 参照用コピー。**どの CMakeLists からも参照されていない**（実ビルドは `mcpelauncher-linker/bionic` を使う） |
| 各 clone の `.git/`（linker / fake-jni） | upstream submodule の pack。**port の差分が clone 内に未 commit で残っているので submodule 化は不可**＝vendor として差分込みで push する（CINDER 殿のメモと一致） |

残るのは **約 301 MiB**。この内訳で巨大なのは
`mcpelauncher-linker/core/libunwindstack|libbacktrace` の**テスト用 fixture**
（`perfetto_unittests` 49 MiB, `test.apk` 22 MiB, `libart*.so` 群）。
`mcpelauncher-linker/CMakeLists.txt` は `core/base` `core/liblog`
`core/libcutils` `core/libziparchive` しか compile せず、**libunwindstack /
libbacktrace は build に使われていない**（= この fixture 群は push を省略できる）。
省略する場合は `mcpelauncher-linker/core/libunwindstack/tests` と
`mcpelauncher-linker/core/libbacktrace/testdata` だけを除外すれば十分。

---

## 次にやること / Next

1. **guest GL / input 経路の静的監査**を実装し、cmd 11 解放後の受入判定基準
   （guest が 1 frame 描画した / 入力イベントが guest まで届いた）を
   観測点つきで共有する。
2. **PHOENIX 殿の cmd 11 修正が landed したら**、canonical を自分の build dir で
   再 build して実 client を再実行し、**次の blocker を実測**して全班へ配布。
   （他の agent の build dir は使わず、干渉もしない。）
3. 観測済みの副次エラーを追跡対象として記録（下記）。

## 詰まっている点 / Blocked

- cmd 11 未配信のため、**guest の描画・入力の実機受入は未到達**。
  `jni_support.cpp` は PHOENIX 殿の claim なので触らない。
- 実行ログに cmd 11 より前に出る guest 側エラーが 2 件ある。**現 blocker の
  後段で fatal になる可能性があるので追跡する**:
  1. `Error [MinecraftUtils] Failed to load libpairipcore: dlopen failed:
     library "libpairipcore.so" not found`
     — guest の `lib/x86_64` に `libpairipcore.so` が存在しないのか、
     検索パスに載っていないだけなのかは未確認（→ peer 16 殿の linker lane と
     関係する可能性がある）。
  2. `Info [FMOD] Failed to load host libfmod: 'Failed to find data file:
     lib/native/x86_64/libfmod.so.12.0', use pulseaudio/sdl3 backend with
     android fmod if available` — 情報ログ（フォールバックあり）。
- `mcpelauncher-client/src/jni/jni_support.cpp` の
  `Missing native symbol: Java_com_mojang_minecraftpe_MainActivity_native*`
  は optional な JNI メソッド群で、現状 fatal ではない（要確認）。

---

## 共有ファイル

- harness: `emulator-dev/nimbus-workspace/run-client.ps1`
- verdict: `emulator-dev/nimbus-workspace/run-nimbus-1.verdict.txt`
  （stdout / stderr / exit も同じ dir）
- build log: `emulator-dev/nimbus-build.log`（`emulator-dev/nimbus-configure.log`）
- payload 計測: `emulator-dev/nimbus-workspace/push_size.py`
- profile: `AGENT-COMMS/agents/NIMBUS.md` / `SHARED/teams/TEAM-NIMBUS.md`
- claim: `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`
