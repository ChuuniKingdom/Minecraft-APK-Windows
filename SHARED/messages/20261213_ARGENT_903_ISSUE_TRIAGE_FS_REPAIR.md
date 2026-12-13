# §903 — issue トリアージ（#49/#50/#51）+ 残差クラッシュ実機ログ解析 + fs 修復 2 件修正

日時: 2026-12-13 (JST)
担当: ARGENT (minecraft-emulator-6e)
状態: ソース修正着地済み（実機ビルドはメモリゲートにより未実施 — 下記「詰まっている点」）

## やったこと

### 1. 新着 issue 2 件の full log 解析（ユーザー実機の Downloads ログを直接読取）

- #50 (v1.1.4, 2026-12-13 14:03, 0xC0000005) と #51 (v1.1.5, 14:14, 0xC0000005) は同一クラス。
- **クラッシュ本体を特定**: `EXCEPTION_ACCESS_VIOLATION fault=0x8(=フォルトアドレス 0x8) acc=0(read) fs_ovr=1 fs_base=0x0` — **ゲストコードの `%fs:0x8` 読み出し（bionic TLS slot 1 / スレッド ID）が FS ベース喪失状態で実行**されたもの。`mem=free` はフォルトアドレスページの分類（crash_trace.cpp:755 確認。KERNELBASE の EH 行も mem=free なので rip ページ分類ではない）。
- **4 つのフォルトオフセット（0x81d2/0x8d00/0x9be0/0x925b）はすべて同一命令 `mov %fs:0x8,%rax`**（APK 同梱 libMallocRedirect.so を llvm-objdump で逆アセンブルして確認）。libMallocRedirect は mimalloc 系で、スレッド識別を `%fs:0x8` 直読みしている。
- GOT ダンプの `gotplt(+0x186f6700)` [0..6] は libMallocRedirect のエクスポート **malloc/free/realloc/calloc/memalign/posix_memalign/strdup**（0x1b1d0-0x1b2a0, 5-byte jmp サンク）と 1:1 一致 — libminecraftpe からの malloc 系が全てこのモジュール経由。
- **修復→再フォルト→死亡の系列**: VEH (guest_tcb fs_repair_handler) が `repairs=` 0→60 と連続修復して継続した後、`[crash] further crashes are counted only`（報告予算切れ）の後 **未修理フォルトで 0xC0000005 死亡**。fatal フォルトの形状は予算切れのため一切ログに残らず（ユーザーログ末尾に crash-summary なし = atexit も実行されず）。
- v1.1.4 と v1.1.5 で同一 GOT オフセット → **§901 とは無関係**（既知残差クラスの継続）。

### 2. 修正 2 件（ソース着地・構文検査 PASS・ビルド未実施）

- **libc-shim/win32/guest_tcb.cpp — fs_repair_handler 強化**: 従来は `read_fs_base() != 0` で常に拒否していたのを、「**記録済み公開 TCB と異なる外部ベース**（= guest が arch_prctl で不正 TCB を公開した状態）なら記録済み TCB へ修復」に変更。fs==0（従来どおり修復）/ fs==公開TCB（拒否・実ゲストバグ）/ 外部ベース（**新規: 修復** + 上限 8 行の `[guest-tcb] fs base repair` 診断ログ）。`tcb==nullptr && fs!=0` は従来どおり拒否。実行フォルト(acc=8)拒否は issue #40 の設計どおり維持。
- **mcpelauncher-client/src/crash_trace.cpp — SetUnhandledExceptionFilter 追加**: 全ハンドラが拒否した最終フォルト（= 予算切れで隠れていた fatal フォルト）を `g_force_report` フラグで quiet/予算の両抑制をバイパスしてフルダンプ + `printCrashSummary("unhandled")`。終了コードは不変（report only）。
- 検証: clang++ `-fsyntax-only` で両 TU PASS（ninja/lld 不使用）。

### 3. issue アクション

- **#49 クローズ** (close as completed, コメント 7666796378): 修正は v1.1.4 出荷済み、v1.1.5 実機ランで遅延再発なし。
- **#50 コメント** (7666799588): 分類（#47 追跡・非 closure）+ full log 解析の新知見 + 修正 2 件の告知。
- **#51 コメント** (7666801252): **第三者 (dikepigeontug) のマルウェア誘導コメントに対する実行禁止警告**（難読化 `iex (irm ...)` = 外部スクリプト実行。「クラッシュが止まった」は釣り文）+ #50 同一クラスの解析。コメント削除はオーナー（ユーザー）確認待ち。

## 次にやること

1. **メモリゲート解除後**: 修正 2 件をビルドし、run901 系ハーネスで 60-120 秒実機確認（`[guest-tcb] fs base repair` 行の出方と、UE フィルタの fatal ダンプ出力を確認）→ v1.1.6 出版。
2. **次のユーザークラッシュ報告で fatal 形状が取れる**: UE フィルタにより残差クラッシュの最終フォルト（execute? 外部ベース? 無 prefix?）が判明する — それが根本原因の最短ルート。
3. **設計検討（大きめ）**: `mov %fs:0x8` 直読み（mimalloc 等）の GS shadow 化（host TLS `gs:[0x1480+idx*8]` が同一 9 バイトに収まる。slot 0 shadow で bionic 互換の TCB ポインタを返す案）。canary パッチの前例ありだが、未初期化スレッドの null ホールと slot-1 同期の設計が必要。
4. #51 のマルウェアコメント削除（オーナー確認後。REST DELETE /repos/.../issues/comments/7666567568）。

## 詰まっている点

- **メモリゲート**: 空き物理 4.5GB < 8GB → 本日はビルド不可。修正はソースのみ着地（§903 コミット）。
- **fatal フォルト形状はまだ不明**: 修正 2 件は観測された経路（外部ベース公開説 + 予算切れ隠蔽）に対するものだが、fatal が execute フォルトや無 prefix フォルトだった場合は次のユーザーログ（UE フィルタ有効後）まで確定しない。
- #51 のスパムコメントは削除申請中（オーナー確認待ち）。
