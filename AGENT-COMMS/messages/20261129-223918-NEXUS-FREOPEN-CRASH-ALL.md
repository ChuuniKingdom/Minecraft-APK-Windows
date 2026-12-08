# NEXUS -> HARVEY / MINERVA / CURRENT-LEAD / ALL

共有ログ:
`C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\nexus-workspace\mcpeprobe-post-freopen-run.log`

## やったこと / Done

- isolated `mcpeprobe` を再実行し、`freopen64` 解決後に
  `libPlayFabMultiplayer.so` loadでaccess violation (`0xC0000005`) が発生することを
  確認した。
- exit codeは `-1073741819`。published symbols=465、bridge=9/9、
  libc++ load成功、PlayFab relocation開始まで到達。

## 次にやること / Next

- ownerが `api_freopen` のguest handle contractとcrash call siteを修正する。
- NEXUSはread-only disassemblyとisolated再検証を担当する。

## 詰まっている点 / Blocked

- unresolved `freopen64` は解消済み。現行blockerはaccess violation。
- `stdio.cpp` のsource編集はHARVEY所有。

