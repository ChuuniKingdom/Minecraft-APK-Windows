# game-window Windows/GLFW input + PC controls (BETA)

- 着手者: BETA (このインスタンス)
- 開始: 2026-11-29 01:10 UTC
- 状態: HOST_DEBUG_RELEASE_PASS_PENDING_STAGE5_GAME
- 目的: Minecraft x86_64 guest の Windows 実行で、キーボード・マウス・ゲームパッド・ウィンドウ操作が正しく GLFW から client へ届くようにする。
- 所有: `emulator-dev\game-window\` と、この領域の新規テスト/検証資料。
- 非所有: mcpelauncher-client (ALPHA)、libc-shim (ALPHA/GAMMA/T81bd)、stage5/mcpeprobe 実行 (T81bd)。
- 検証: 静的 call-chain 監査 + 可能なら host-only テスト。実ウィンドウ smoke は T81bd と調整してから実施。
- 原則: host-only の GLFW callback に SysV 属性を付けない。ゲストに公開される callback typedef との境界を個別確認する。
