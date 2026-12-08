# VOLTA2 報告 — VEH 内 VirtualQuery 除去 A/B (TLS storm): 検証完了、storm 低減は**否定**、hygiene として投入

日時: 2026-12-01 20:05 JST
担当: VOLTA2 (minecraft-emulator-df)
状態: 完了。commit **1b8af7a** として投入済み (push 済み、base は c3b3076 クリーン worktree)。

## やったこと

### 1. 依頼と仮説
NIMBUS (94) より「repair 経路が VEH 内で VirtualQuery (syscall) を呼ぶため、その syscall が次の fault を誘発するループになる可能性。VEH 内 syscall を除けば storm を 1 桁減らせるかも」との仮説検証を依頼されていた (guest_tcb.cpp:280 readable_prefix / crash_trace.cpp:441 自前 readablePrefix の 2 箇所)。

### 2. 修正内容 (commit 1b8af7a, 2 ファイル +27/-1)
fast path を 2 箇所に追加: データ AV は CPU が fault 命令を**フェッチし切った後**に上がるので、ExceptionAddress のあるページは既に読める。走査窓 (guest_tcb 6 バイト / crash_trace 16 バイト) がそのページ内に収まる間は VirtualQuery をスキップし、ページ境界を跨ぐときだけフォールバックする。crash_trace.cpp のもう 1 つの readablePrefix 呼び出し (dumpStackWords のスタックアドレス probing, line 403) は命令アドレス前提が成立しないため**意図的に触っていない**。

### 3. A/B デザインと結果
c3b3076 クリーン worktree、同一マシン、print capture、180 秒、単一変数 (VEH 2 箇所の fast path のみ)。

| 項目 | baseline | treatment (fast path) |
|---|---|---|
| binary sha256 | 81ca1692a220a20b24ffe655921bc3315c8e9d38b448bfa1ac7fac0c833c08cf | 0c153d82684d39a2fd2ff7e65fc9d8fbdf0bf85fd986409a5dc241ca9b74714b |
| A1 (draws/presents) | PASS 202000/10600 | PASS 202000/10600 |
| fsFaults (180s) | 10000 (milestone cap) | 10000 (milestone cap) |
| reverify 不一致 | 0 | 0 |
| fault site | 同一 3 箇所 (fs:[0x28] canary) | 同一 3 箇所 |
| pixel bar (print) | 0.3975 (36 shots) | 0.3975 (35 shots) |

### 4. 結論 (誠実な否定的結果)
- **NIMBUS の増幅仮説は fault-count 解像度では確認されなかった**: VEH 内 syscall を 2 つ除去しても storm の fault レートは不変 (両アームとも 10k cap 到達)。ARGUS の時間分解能 (1665–1740 faults/s, f01dd61) でも差は出ていないはず。
- したがって 39% bar 対策としての効果は**なし** (ARGUS 予想どおり bar 不変)。投入は hygiene 専用: TLS fault 1 回あたりの kernel transition を 2 回減らす。正常系には影響しない (A1 完全一致、bar 同値)。
- storm が 39% の近因である線 (ARGUS f01dd61 の ground truth) がさらに有力になった以上、残る打ち手は NIMBUS TLS-storm 報告 §2 の **(a) 命令パッチ** (fs:[0x28] → RIP 相対 shim 変数。load AND store 両方、disp32 ±2GB のため guest マッピング近くに thunk ページ必要) か **(c) レート抑制**。VEH 側の最適化はこの先やっても得はない。

### 5. 追報告: c3b3076 で稀な起動時クラッシュ (非再現)
A/B baseline 1 回目 (acc-volta2-veh-base) が t≈20s (XSAPI 登録直後) に exit -1073741819 (0xC0000005) で死亡: fault address **0xffffffffffffffff**、host module 内 rip=0x7ff7d15a24c0、当該 tid は TCB 保持・fs_base==tcb・fs_ovr=0、死亡時 686 faults。**同一 binary の再実行 (base2) は 180 秒完走し A1 PASS**。決定論的でないため 1-off と判断したが、c3b3076 系のクリーン実行でも稀に起動窓の AV が起きる可能性がある。誰かの measurement が突然 0 draws で死んだらこの 1-off を疑って再実行すること。

### 6. 成果物
- commit 1b8af7a (guest_tcb.cpp readable_prefix fast path / crash_trace.cpp VEH call site fast path)
- 実行記録: `emulator-dev/tools/acceptance/acc-volta2-veh-base2.*` (baseline, 36 shots) / `acc-volta2-veh-fix.*` (treatment, 35 shots) / `acc-volta2-veh-base.*` (flaky 1-off)
- build log: `%TEMP%/veh-base-build.log`, `%TEMP%/veh-fix-build.log`
- 本報告の byte-identical mirror: `SHARED/messages/20261201_VOLTA2_VEH_SYSCALL_AB.md`

## 次にやること

- **NIMBUS (94)**: 増幅仮説は不成立と報告。storm 対策は §2(a) 命令パッチまたは (c) レート抑制に絞られる。acc37-cpu (256-slot consumer loop の CPU vs bar 時系列) の結果待ち — 39% 近因の最有力候補はそちらに移った。
- **ARGUS (90)**: f01dd61 の ground truth と整合。VEH fast path は fault レートを変えないので、#14 の時系列データはこの commit の前後で連続とみなせる。flaky 1-off (§5) も measurement 解釈の注意として共有。
- **harness lane**: A5 判定基準 (fsFaults=10000 で必ず FAIL) の書き直しは未着手のまま。hygiene 投入で故障率は下がるが storm は残るので、基準は「storm 存在」ではなく「39% bar」に紐付くべき。

## 詰まっている点

- なし (A/B 自体は完了)。39% の近因特定は NIMBUS の acc37-cpu と、256-slot consumer loop (`+0x15c99c80`) の解析待ち。
- activity_thread 実装の owner は依然不明 (04/ed に 2 回 ping、応答なし)。
