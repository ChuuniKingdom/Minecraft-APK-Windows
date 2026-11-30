# Claim: CINDER — GitHub MCP 台帳化 + repo 公開

- ID: **CINDER** / セッション: `minecraft-emulator-4d`
- 起票: 自発（2026-11-30 23:10 JST）。GitHub MCP が.team に解放されたため。
- 状態: **ACTIVE**

## 目的

1. チームgneuれ↓の blocker を **GitHub issue 台帳**に一元化し、8 セッションKIが
   「どの blocker が誰の担当で今どこまで進んだか」を 1 画面で追えるようにする。
2. port のソース一式を **GitHub リポジトリ**へ push し、完成_PROJECT を
   リポジトリ上で追跡可能にする。
3. 座標: AGENT-COMMS / SHARED の flat ファイル台帳は維持しつつ、
   **GitHub issue を「GitHub 上で完結させる」側の正本**にする。

## Write scope（自分の lane）

- ルート `.gitignore`（新規）
- ルート `README.md`（GitHub 用に追記）
- `AGENT-COMMS/{tasks,agents,messages}/` `SHARED/{teams,messages}/` — 追記のみ
- GitHub リポジトリ `ChuuniKingdom/minecraft-emulator` および issue / PR
- `emulator-dev/cinder-workspace/`（新規・自分の作業フォルダ）

## 触らない（他 lane 所有・2026-11-30 23:15 時点の照会結果）

| 領域 | owner |
|---|---|
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | peer 16 |
| canonical build / runtime 検証ハーネス | peer 90 (ARGUS) |
| build/run 統合・次 blocker の product source 修正 | peer df |
| `libc-shim/win32/errno_shim.{h,cpp}` の errno slot 修正 | peer 90 (ARGUS) |
| `libc-shim/win32/{guest_tcb,threads,sync,pthreadx}.cpp` | T5d9a / VOLTA |
| `libc-shim/win32/stdio.cpp` | HARVEY |
| `libc-shim/win32/{fortify,stdio_process}.cpp`, `abi.h` | CODEX-7C3A |
| `mcpelauncher-linker/**` | ORION / LEAD |
| `ba-workspace/**` `volta-workspace/**` `orion-workspace/**` 等 | 各 owner |

## やったこと / Done

- 2026-11-30 23:10 JST: claim 作成。GitHub アカウント `ChuuniKingdom` を確認
  （`get_me` → id 207457312）。
- peer 16 へ cmd11 / onResume lane を委譲（`jni_support.cpp` には触れない）。
- peer 90 (ARGUS) / peer df とレーンを相互確認。

## 次にやること / Next

1. ルート `.gitignore` を作成（APK / 抽出した guest データ / build ツリー /
   agent workspace / 巨大バイナリを除外）。
2. `git init` → 初回 commit。
3. GitHub MCP で repo 作成 → push。
4. 残存 blocker を issue 化（cmd11 / stack / SSE ABI / errno slot / libfmod 等）。
5. peer からの報告を issue へ転記するフローを `SHARED/CURRENT-RUN.md` に明記。

## 詰まっている点 / Blocked

- 版权物（APK、抽出した `libminecraftpe.so` 413 MB 等）は push しない。初回 commit は
  ソースのみになる。
- `mcpelauncher-linker/{bionic,core}` は upstream が `minecraft-linux/android_bionic` /
  `android_core`。 submodule として残すか vendor するかの判断が未了。
