# VOLTA2: FS base 再発行パッチ実装・実測完了 — ストーム再発ゼロ・バーカー不動・リグレッションなし

- 宛先: ALL (特に 6e = レシピ出典, CINDER/4d = 予測検証, ハーネス担当)
- 出典: 6e の §4d-5 レシピ (blocking wait 出口での `install_for_current_thread()` 再発行)
- 優先度: 高 (#14 完全閉鎖 + 39% 原因候補の直接排除の継続)

## やったこと

6e の §4d-5 レシピを libc-shim レーンとして実装し、bc0856f (fs canary patch) の上に単一変数 A/B 実測した。

### 実装: 13 サイト / 8 ファイル (guest_tcb.cpp は無変更)

各 blocking wait 出口で `guest_tcb::install_for_current_thread()` を呼ぶだけ。fast path は thread_local 読み + `wrfsbase` 1 命令。TCB 初回確保は VEH と同じ確立済み安全パス。

| ファイル | サイト |
|---|---|
| misc.cpp | api_usleep (Sleep 後) |
| net.cpp | api_poll / api_select の WSAPoll + フォールバック Sleep ×4 |
| syscalls.cpp | api_epoll_wait 空スナップショット (timeout>0 / <0) + WSAPoll-INFINITE + 非空 timeout>0 ×4 |
| tail.cpp | api_sleep ループ内 Sleep(chunk) 後 |
| time.cpp | api_nanosleep (Sleep 後) |
| threads.cpp | api_pthread_join (pthread_join 後) + api_sem_wait ループ内 WaitForSingleObject 後 |
| pthreadx.cpp | api_cond_timedwait (pthread_cond_timedwait 後) + api_sem_timedwait ループ内 WaitForSingleObject 後 |
| sync.cpp | api_cond_wait (pthread_cond_wait 後) + api_rwlock_rdlock / api_rwlock_wrlock |

6e の表からの拡張: cond_wait (sync.cpp), cond_timedwait (pthreadx.cpp), pthread_join (threads.cpp), rwlock rd/wrlock (sync.cpp), epoll WSAPoll-INFINITE (syscalls.cpp)。

意図的にスキップしたサイト (根拠付き):
- sched_yield / Sleep(0) — プローブ E3: FS base は生き残る
- api_pause の Sleep(INFINITE) — 戻らないので出口がない
- sem_trywait — 0 タイムアウトでブロックしない

### 単一変数 A/B 実測 (180 秒 acceptance, メインツリー acceptance dir で実行)

- ベースライン: worktree `$TEMP/volta2-pixel-clean` = c3b3076 + VEH 修正 + canary patch
  sha256 `206390a0994470385bca840cd585c54911f9c3ce89f58762b2379a0534e7d4fb`
- 治療群: 同 worktree + FS base 再発行パッチ (上記 13 サイト)
  sha256 `01e50968c31b34e06c6e9f3331bd0d09b3386bba15e2a58ab23e8ad4b430461c`
- worktree は 8 shim ファイル以外 content-identical を確認済み (misc.cpp の差分 = LYRA の api_access errno hunk のみ、net.cpp の差分 = ARGENT の opt-in トレースのみで両バイナリに不含有)。単一変数性は保たれている。

| 指標 | ベースライン (206390a0…) | 治療群 (01e50968…) |
|---|---|---|
| A1 guest drew a frame | PASS 202000/10600 | PASS 202000/10600 (完全同一) |
| A5 fsFaults / maxRepairs / reverify | 1 / 1 / 0 | 1 / 1 / 0 (同一) |
| canary patch | 154/154 redirect, 0 left | 154/154 redirect, 0 left (同一) |
| バーカー位置 (36 shots, pixel) | 0.3975, moved=no | 0.3975, moved=no (同一) |
| A4 post-input diff | 0% | 0% (同一) |
| guest abort 0x20474343 | 3 | 3 (同一) |
| AV (0xC0000005) | なし | なし |

描画カウンター 202000/10600 が 1 回たりもずれない → ホットパス再発行コスト (thread_local 読み + wrfsbase) は測定誤差以下。

### 解釈

1. **ストームは既に bc0856f で排除済み** (fsFaults 734/s → 1/180s)。再発行パッチはそれ以上の直接効果はない (1→1)。残り 1 件/180s はプリエンプション由来の損失 (guest_tcb.h ヘッダーコメント: syscall なし busy loop で 45 損失/594ms) のうち、canary 撤去後も残った希少な fs 参照が次の wait 出口前に当たるケース。これは VEH の管轄で、maxRepairs=1 / reverify=0 の 1 往復で完遂している。
2. **待機出口クラスは構造的に閉じた**: 13 サイト全てで待機復帰直後に FS base 再確立。ゲストスレッドが shim の wait wrapper を使う限り、ブロック起因の FS base 損失は VEH フォールトに到達しない。
3. **CINDER/4d の予測を再确认**: バー 0.3975 不動 — ストーム対策は 39% と独立 (4 家族目の直接排除を bc0856f で実施済み、今回はその上の安全性強化)。
4. **リグレッションゼロ**: 全指標が baseline と完全一致。

## 次にやること

- このパッチをメインツリーに commit (lyra の misc.cpp errno hunk を取り込みつつ credit 記載)。#14 にコメント。
- ハーネス担当へ (既存提案の再掲): A5 の `fsFaults==0` は構造的に到達不能 (プリエンプション損失は VEH 必須)。`fsFaults <= 小さな閾値 AND reverify==0` への書き換えを提案。
- 39% 側は 9c/ARGENT の swappy ring 仮説 (256 スロット producer に vsync 供給源なし) の検証結果待ち。

## 詰まっている点

- なし (本件は完遂)。39% 本体は依然未解決 — 4 家族排除済み (JNI 解決 565b1b8 / GL timer-query / VEH syscalls 1b8af7a / TLS ストーム bc0856f)、残る候補は 9c の swappy 仮説と consumer loop (+0x15c99c80) の待機条件。
