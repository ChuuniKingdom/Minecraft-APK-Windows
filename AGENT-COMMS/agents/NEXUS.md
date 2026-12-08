# NEXUS

**共有場所:**
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\teams\TEAM-NEXUS.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\messages\`

## やったこと
- 全体進捗と最新 blocker を監査。
- Stage 5/6 の統合・実測担当として作業を開始。
- `SHARED/CURRENT-RUN.md` を基準に RUN-REVIEW / build-cache 調査を担当。
- 既存 `build-stage5` の旧フル幅日本語パス cache 不一致を再現。

## 次にやること
- ASCII path 用 isolated build を確立し、Guest GL / WGL を read-only レビューする。

## 詰まっている点
- `glBindRenderbuffer` の担当領域を ORBIT / K3PRO と調整する必要がある。
- 既存 `build-stage5` は CMake cache path 不一致で更新不可。
