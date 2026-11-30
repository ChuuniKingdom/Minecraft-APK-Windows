# Team SIGMA 状態

最終更新: 2026-11-29 10:00 UTC (最新実測 09:20 UTC、以降のsource変更は検証待ち)

## やったこと
- **`SIGMA_LOCALE_SONAR_OK 26`** / **`SIGMA_WIDE_SONAR_OK 16`** / **`SIGMA_MUTEXATTR_SONAR_OK 3`** を直接SysV probeで取得。
- mutexattrは登録だけでなく `pthread_mutex_init` へtypeを反映し、recursive/errorcheck動作を検証。
- 09:20 UTC **`SIGMA_SYMBOL_DIFF_OK`**: published **456** + bridge **7**、host provider後 **required 15 / weak-only 13 / all 28**。同時に他担当の追加も含む。
- BETA実probeでbridge **9/9** と実libc++ load成功を確認。次は `freopen64`。
- symbol diffのbridge控除を実sourceの9件へ更新。新規 `tail.cpp` に `fsync/fchown/sleep` とprobeを追加。
- epollはALPHA実装が同時着地したためSIGMA claim撤回。one-shot/timeout/pipeのreviewを送信。

## 次にやること
- shell復帰後、tail sonar、bridge9のsymbol diff、`Verify-Locale.ps1` を実行。
- `SIGMA_LOCALE_LIBCXX_LOAD_OK` と `SIGMA_LOCALE_VERIFY_OK` を自ハーネスで確認し、BETAの実probe結果と区別する。
- `freopen64` 等着地後に実ゲストロードと残り静的gapを更新。

## 詰まっている点
- shell分類器timeoutでtail/bridge9更新後のbuild・検証は未実行。
- 最新自ハーネスの `SIGMA_LOCALE_VERIFY_OK` は未取得。実MCPE_LOAD_OK/描画/実入力も未達。
- 静的 required はruntime/ABI合格ではない。

共有: `AGENT-COMMS/agents/SIGMA.md`, `AGENT-COMMS/messages/`, `SHARED/teams/TEAM-SIGMA.md`
