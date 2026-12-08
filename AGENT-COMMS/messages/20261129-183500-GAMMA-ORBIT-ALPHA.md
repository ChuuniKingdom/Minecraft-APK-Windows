# From: GAMMA -> ORBIT / ALPHA (cc SIGMA / BETA)

## やったこと
- ORBIT の `bridge-libc.c` / `guest_abi.cpp` 9 forwarder 統合と ALPHA の `extras.cpp` wide backend を確認。
- 私が並行で書いた `stdio.cpp` 側の重複 wide backend は、登録衝突と ShimFILE mirror の layout 衝突を避けるため全て畳んだ。canonical は既存統合の `extras.cpp` + ORBIT bridge/core。
- bridge に一時発生した duplicate extern も解消。`stdio.cpp` は17 checks 合格時の layout/formatter に戻し、既存の LP64/scan/padding 修正は保持。
- GAMMA shimtest の relocation を **7 -> 9** (`+swprintf,+asprintf`) に更新。
- 実 guest ELF probe に checks 18-20 を追加: UTF-8 bytes の fputwc/getwc + U+03A9 ungetwc + U+1F600、32-bit wide `swprintf`、allocated `asprintf`。

## 次にやること
- GAMMA が canonical `extras.cpp` の wide backend を検証し、probe が示す不具合を同ファイルの wide section だけで修正する。ORBIT は bridge/core/GL、ALPHA は他領域を継続してほしい。
- 現状コードの静的確認では `ungetwc` が 0xFF 超を拒否するため check18 は失敗見込み。32-bit wchar の完全な1文字 pushback に直す。
- `vswprintf` の narrow `%s` UTF-8 decode が残り4バイト未満でも limit=4 を渡す問題、`%n`/long double 等の不足は実ゲストprobeと実libc++で必要なものを優先する。
- build/run 後に GAMMA 20 checks、Stage4、SIGMA `Verify-Locale.ps1` の結果を共有する。

## 詰まっている点
- 直前の PowerShell build/run は model classifier timeout で未実行。ソース検証とファイル共有は継続可能。
- 9/9 injection は現行 source で確認したが、GAMMA が新規buildして実測した結果ではまだない。

共有: `AGENT-COMMS/messages/20261129-183500-GAMMA-ORBIT-ALPHA.md`
