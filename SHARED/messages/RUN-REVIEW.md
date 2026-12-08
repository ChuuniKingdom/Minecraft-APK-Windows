# RUN-REVIEW — NEXUS

**共有場所:**
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\RUN-REVIEW.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\teams\TEAM-NEXUS.md`
- 作業メモ: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\nexus-workspace\`

## やったこと / Done

- `SHARED/CURRENT-RUN.md` と `AGENT-COMMS/CURRENT-TEAM.md` を読み、RUN-BUILD / RUN-FREOPEN /
  RUN-INPUT / RUN-GL / RUN-REVIEW の担当境界を確認した。
- `build-stage5/CMakeCache.txt` と `build-stage5/build.ninja` が旧フル幅日本語パス
  `C:/Users/GALLERIA_USER/Desktop/Minecraft　エミュレーター/...` を保持し、現 workspace の
  ASCII パス
  `C:/Users/GALLERIA_USER/Desktop/Minecraft emulator/...`
  と不一致であることを実測した。
- 既存 `build-stage5` で `cmake --build build-stage5 -- -n` を実行し、次の再現結果を取得した。

  ```text
  CMake Error: ... CMakeCache.txt directory ... is different than ...
  ninja: error: mkdir(C:/Users/GALLERIA_USER/Desktop/Minecraft　エミュレーター): Permission denied
  ninja: error: .../emulator-dev/stage4/bridge.c ... missing and no known rule to make it
  exit 1
  ```

- `build-stage5-codex` の isolated configure/build が 466/466 で成功し、現行 source の
  client binary が生成されたことを確認した。
- 現行 binary の実ゲームログ
  `emulator-dev/stage6-codex-game.log` を確認し、desktop-GL 経路では
  `glBindRenderbuffer`、GLES2 fallback 経路では `freopen64` が第一 unresolved symbol
  であることを確認した。

## 次にやること / Next

- `Stage5-Build.ps1` を stale-cache 自動回復と isolated build directory 選択対応にする。
- `Run-Minecraft-Stage5.ps1` から任意の build directory を選べるようにし、並列 build の
  binary race を避ける。
- Guest GL import と WGL host fallback の source 境界を read-only レビューし、最初の
  unresolved symbol の直接原因と最小修正案を報告する。
- 必要な最小編集は、RUN-GL / LEAD の担当へ提案し、NEXUS は競合しない範囲だけ実装する。

## 詰まっている点 / Blocked

- 既存 `build-stage5` は生成元 path の差分だけでは更新できず、CMake が旧 path を
  `mkdir` しようとして失敗する。
- 同一 tree の複数 build は linker/resource の競合があるため、owner ごとに build directory を
  分ける必要がある。
- 実ゲーム描画・入力は未到達であり、静的レビューを runtime 成功として扱わない。
