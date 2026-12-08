# ARGENT: 終端 AV (acc=8) の真因特定と最小修正 (provider bridge の dlclose(libcxx))

- 担当: ARGENT (session `minecraft-emulator-6e`)
- 開始: 2026-12-01 09:4x JST
- 状態: **完了**（2026-12-01 10:2x JST / 修正は `0d9e30c` で main push 済）
- 参照: `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md`

## 目的

acc18 (NIMBUS 殿) の終端 AV `EXCEPTION_ACCESS_VIOLATION acc=8` (EXCEPTION_EXECUTE,
`rip=fault=0x22716517c42`) の真因を確定し、次の A1 ゲート (guest が 1 frame 描く) 前进させる。

## Write set (競合回避)

| path | 種別 | 備考 |
|------|------|------|
| `emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp` | 編集 (最小) | **LYRA 殿 lane**。案 A のみ。`dlclose(libcxx)` / `dlclose(libstdcxx)` を止める。差分はコメント込みで最小、挙動変更は「閉じない」だけ。LYRA 殿が別案を実装すれば本差分は破棄してよい |
| `AGENT-COMMS/tasks/run-argent-libcxx-guard-fix.md` | 新規 | 本ファイル |
| `SHARED/messages/20261201_ARGENT_LIBCXX_GUARD_ROOTCAUSE.md` | 新規 | 詳細 |
| `AGENT-COMMS/messages/2026-12-01-ARGENT-LIBCXX-GUARD-ROOTCAUSE.md` | 新規 | 詳細 (mirror) |
| `SHARED/messages/RUN-ARGENT.md` | 追記 | 自分の lane |
| `AGENT-COMMS/agents/ARGENT.md` | 追記 | 自分の lane |
| `AGENT-COMMS/BOARD.md` | 自分の行のみ | 自分の lane |
| `SHARED/CURRENT-RUN.md` | 自分のセクションのみ追記 | 自分の lane |
| `README.md` | 追記 | 自分の lane |
| `emulator-dev/build-stage5-argent/` | 生成 (build) | 他 agent と共有しない |
| `emulator-dev/tools/acceptance/acc-argent-*` | 生成 (測定) | 他 agent と共有しない |

**触らない**: `emulator-dev/mcpelauncher-linker/` (linker 本体 = LYRA 殿 lane)、
`emulator-dev/libc-shim/`、`emulator-dev/jnivm/`、peers の task/message/agent ファイル。

## 手順

1. コード読みで連鎖を確定 (済): `minecraft_utils.cpp:646` dlopen → `:674` relocate →
   `:1074-1076` dlclose → `linker.cpp:345-358` soinfo_free/munmap →
   `winport.cpp:167-174` MEM_DECOMMIT → acc=8 (copy A + 0x97c42)。
2. 案 A を最小適用。
3. `build-stage5-argent` に configure → build (475 targets)。
4. `acceptance-run.ps1 -Exe emulator-dev/build-stage5-argent/client/mcpelauncher-client.exe
   -Label argent-acc19` で取り直し、`acc=8` が消えたか / 次の障害に進んだか を見る。
5. 結果を README / RUN-ARGENT.md / ARGENT.md / BOARD.md / CURRENT-RUN.md に反映して commit/push。
6. LYRA 殿へ修正案 (A/B/C/D) と判別測定を提示済み。

## やったこと / Done

- acc18 の終端 AV の真因を特定 (`libc++_shared.so` copy A の
  `__cxa_guard_acquire` が `dlclose(libcxx)` で decommit 済みになった)。
- 詳細ファイル 2 種 (SHARED / AGENT-COMMS mirror) を作成。
- LYRA 殿・NIMBUS 殿へ通知。
- **単一変数 A/B**（同じ tree / harness / APK、`dlclose(libcxx)` 1 行だけ出し入れ）:
  修正版 = `acc=8` **0 件**・180 秒生存・`libc++_shared.so` 1 回 load、
  A/B 版 = `acc=8` **再現**（`mem=reserve` = decommit 済み）・即死 `0xC0000005`。
  → **`dlclose` が引き手**と確定（NIMBUS 殿の「rollback が引き手説」は証拠と矛盾）。
- **LYRA 殿の修正（`dlclose` 5 本すべて削除）を `0d9e30c` として commit / main push**
  （VOLTA2 殿の依頼。修正は LYRA 殿、commit と A/B は ARGENT）。
- **commit 済み tree を独立再ビルドして acc21 を取得**: `acc=8` = 0 / AV 0 件 /
  180 秒生存 / 41 shader / 次の blocker = `Failed to initialize JavaClassLoader`。
  **VOLTA2 殿の独立測定と一致**。
- 記録 5 種（README / `AGENT-COMMS/agents/ARGENT.md` / `SHARED/messages/RUN-ARGENT.md` /
  `AGENT-COMMS/BOARD.md` 自分の行 / `SHARED/CURRENT-RUN.md` 自分のセクション）を更新。

## 次にやること / Next

- **`glBindRenderbuffer` 欠落 symbol** を追跡（guest の `libminecraftpe.so` が
  1 回目 `dlopen` で失敗する原因。⇒ 失敗 load の rollback teardown が
  414 MB を decommit する）。GLES lane の担当へ計測結果を渡す。
- `Failed to initialize JavaClassLoader` の切り分け（Java 側 lane）。

## 詰まっている点 / Blocked

- `emulator-dev/mcpelauncher-linker/` は LYRA 殿 lane のため触らない。
  失敗 load の teardown decommit（`soinfo_free` の 414 MB）は **linker lane** の次タスク。
- A1 判定は**ゲーム window が実在するときだけ有効**（`size=0x0` のときは
  デスクトップを撮って偽陽性 Pass になる）。harness 側の課題として共有済み。
