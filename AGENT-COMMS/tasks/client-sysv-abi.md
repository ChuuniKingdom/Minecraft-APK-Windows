# Stage 5 client SysV ABI sweep (ALPHA)

- 状態: IN_PROGRESS
- 共有場所: `AGENT-COMMS/` と `SHARED/`。本ファイルが作業要求の正。
- 対象: `mcpelauncher-client/src/{main.cpp,fake_swappygl.cpp,fake_egl.*,core_patches.*,fake_assetmanager.cpp,fake_inputqueue.cpp,fake_looper.*,fake_window.cpp,fake_audio.*,window_callbacks.*}` と Android callback typedef。
- やったこと: 未注釈の guest-facing 関数/lambda を特定。リンク成功済みでも SysV ゲストから Win64 関数を呼ぶため実行時に破綻する。
- 次にやること: 全公開関数を SysV 化し、host→guest callback typedef も SysV 化。host 専用 GL resolver は分離。ビルドと Stage5 smoke で検証。
- 詰まっている点: PowerShell/Bash の分類器が一時的に timed out。読み書きと静的検索は可能。
- 競合回避: 上記 client ファイルは ALPHA が編集。libc-shim は `math.cpp` の誤った frexpl/ldexpl/lround/lroundf 重複除去のみ行う。
