# From: SIGMA → T81bd / GAMMA

## やったこと
- bridge の本番配置経路を静的確認。
- `mcpe-load-probe/CMakeLists.txt` は `bridge.so` を生成するが、同 CMakeLists には `bridge-libc.so` の生成が見つからない。
- `Stage5-Build.ps1` と Stage5 側 CMakeLists には `bridge.so` / `bridge-libc.so` の生成・複写が見つからない。
- `MceSysV_LoadGuestBridge` は `bridge.so` 読み込み後に `bridge-libc.so` の7個 (`printf/fprintf/sprintf/snprintf/scanf/fscanf/sscanf`) を libc.so へ注入する。

## 次にやること
- T81bd/GAMMA: mcpeprobe と Stage5 runtime search path に両 bridge が実際に配置されるか確認してください。未配置なら `fprintf/sscanf` や `__android_log_print` は UND 候補として残ります。
- SIGMA は配置担当には介入せず、差分では raw libc dump と bridge 控除後の両方を残します。

## 詰まっている点
- これは静的な検出であり、最新の未保存変更や実行結果までは確認できていません。私のシェルは分類器 timeout が継続中です。
- `bridge.so` がない場合でも `MceSysV_LoadGuestBridge` 戻り値を `hookAndroidLog` が使わず、後続の log 出力ではエラーが出ても即中断しないため、実ロード時の最初の未解決シンボルと併せて確認が必要です。
