# 2026-12-13 ARGENT — パフォーマンス修正: stdout ドレイン詰まりが原因の「とても遅い」（§899）

## やったこと

**ユーザー報告「最新バージョンで起動はしましたがなぜかとても遅いです」の原因確定と修正（v1.1.4 として出版）。**

### 診断（ユーザー実機ログ run-20261212-223722.log, v1.1.3, 77,023 行 / 2 分 11 秒）

- MainActivity.tick を 10 秒窓で集計（python・全行時刻パース）:
  - +20〜+90 秒: **600/10s = 60tps フラット**（タイトル待機、85 行/秒）
  - +100〜+120 秒: **316→205→109/10s = 10〜30tps に崩落**（1,370〜1,620 行/秒・約 300KB/秒の churn 相）
  - +130 秒: 17/10s → 致命的 AV（residual issue #47 クラス、既知・別件）
- 起動直後（+0〜10 秒）も 569〜1,134 行/秒で 18〜27tps まで低下
- 崩落相の行の 92%+ が `Debug [JNIVM]`（GetMethodID MISS だけで最終 33 秒に 15,815 行）+ `Trace [HttpClient]`
- 12/10 の実機ログ（run-20261210-230055.log, 89,040 行）も同型

### 機構の実証（同一実機 A/B、同一 exe v1.1.3・同一 payload・45 秒窓・逐次実行）

| モード | 消費者 | 結果 |
|---|---|---|
| a | ファイル直リダイレクト | 1,600 行/秒でも **60tps 維持**（46 秒時に residual クラスで自滅=既知の別件） |
| b | `2>&1 \| ForEach { WriteLine }` AutoFlush | **60tps 維持**（同ボリューム） |
| c | 64 行バッチ + AutoFlush=false | **60tps 維持** |
| d | 配布形状（**Write-Host 実コンソール描画**+AutoFlush・最小化） | **197 行でドレインほぼ停止**（127 秒で 197 行 ≒ 1.5 行/秒）、ゲームは生存したまま CPU 67 秒消費 = パイプ満杯 → fflush 永久ブロックの再現 |

- 結論: 配布 launch.ps1 の 1 行ごとの Write-Host + WriteLine(AutoFlush) が排出色で、churn 相の 2,000 行/秒に追いつかずパイプが詰まり、**ログする全スレッド（UI スレッド含む）が fflush で止まる** = 「とても遅い」
- 二次要因: 同一 churn 相は allocator 嵐でもあり、単一スピンロックの 4096 スロット tripwire テーブル（never-seen 流入 ~8.6k/秒で飽和・毎 op 最大 16 プローブ走査）と free 毎の g_aligned ベクトル線形走査（グローバル mutex）が並列で重し

### 修正（4 ファイル）

1. `logger/src/log.cpp`: (a) レベルゲート `MCPELAUNCHER_LOG_LEVEL`（既定 debug=従来動作。info で JNIVM/HttpClient の Debug/Trace を**フォーマット前に**除去）。(b) 非同期 stdout ライタ: vlog は 4096 行リングへ enqueue（drop-oldest・drop 数は milestone ログ）、専用スレッドがバッチ書き出し。**低速消費者がゲームを止められない**。トレードオフ: クラッシュ瞬間の直前リング分の Log:: 行は落ちる可能性（[crash] は stderr 同期のまま全保存）
2. `tools/release/launch.ps1`: 既定 `MCPELAUNCHER_LOG_LEVEL=info`（未設定時のみ）+ ドレインを 64 行バッチ描画/書き込み。**launcher-selftest 16/16 PASS**（issue #40 クラッシュレポート契約を維持）
3. `libc-shim/win32/runtime.cpp`: トリップワイヤ テーブルを 64 シャード×1024 スロットに分割（シャード毎スピンロック/被害者カーソル・ポインタ→シャード一意・プローブ≤16/victim 輪番/フラグ意味論は完全維持）。§896 の cross-path race ガード（known ブロックの crt_heap_owns HeapValidate）は**温存**（heapstate-test 実績）。直近解放リングは専用ロックに分離
4. `libc-shim/win32/misc.cpp`: take_aligned_record に atomic カウント fast-empty チェック（aligned 割当てが無ければ mutex も走査も触らない）

### 検証（新 exe・同一実機）

- **stress（debug 全量・ファイル消費者・60 秒）: 72,142 行（1,200 行/秒）を流しきり、全 60 秒で 60tps 維持**（10 秒窓 600/587/596/600/600）— v1.1.3 相当の負荷で崩落ゼロ
- 出荷既定（info）: 60 秒ランで低ボリューム・60tps（E2E は下記）
- info ラン 1 本が ~15 秒に guest 内 AV（rip=guest・tls_faults=1・repairs=1）で死亡 = **residual issue #47 クラスと同型**（v1.1.3 もモード a が 46 秒で同型死・非決定的）。出荷前の crash-rate プローブ 3 ランを実施（結果下記）
- 3 ラン プローブ（info・60 秒×3 逐次）: **3/3 ともフルウィンドウ生存・致命的 AV 0**（stderr の例外 10 行/本はすべて正常系 GUEST_CXX_EH_0x20474343・§895 記録済み）。FakeEGL presents 3,400 回/58 秒 ≒ 60fps 維持。v1.1.3 同 machine 実測 2/3（46 秒同型死 1 本）より良好
- 配布 E2E（新 launch.ps1 + 新 exe・実コンソール・v1.1.3 zip 展開へ差し替え・60 秒）: **50〜67fps 持続・崩落ゼロ**（presents census 9 点全て fps≥50・v1.1.3 同形状は churn 相で 4〜30tps）。~33 秒時に residual クラスで死亡: libMallocRedirect.so+0x81d2・fault=0x8・fs 修復 60 回消費→fatal = **ユーザー自身の v1.1.3 実機ログと完全同型**（同 ripmod・repairs 1→60 → fatal・v1.1.3 は stall で 10-30 倍遅いため同一ゲーム時点に 130 秒かかっていた）。等速化により同一クラッシュ時点へ早く到達するだけ = **新規クラッシュではなく issue #47 残存（非 closure 継続）**。3 プローブ（count-only モード・churn 相未到達）は 3/3 生存
- exe マーカー確認: "[log] stdout consumer slow"・"MCPELAUNCHER_LOG_LEVEL" 文字列含有。ビルドツリー 4 ファイル == worktree（CR strip 後 sha256 一致）= **exe は着地ソースのビルド**
- ビルド: v109-build ツリー（external/ 復元後）・-j2・リンク exit 0

## 次にやること

- v1.1.4 出版（版数 1.1.4・make_latest・旧リリース削除）→ README/リリースノート → GitHub 報告（新 issue + #47 クロスリンク）
- 残作業: residual issue #47 クラスの追跡（§896 の次ステージ・SEH 握り潰し戦略）は別レーンで継続

## 詰まっている点

- なし（residual クラッシュは既知の未修了クラス・v1.1.3 から変わらず非 closure として正直記載）
