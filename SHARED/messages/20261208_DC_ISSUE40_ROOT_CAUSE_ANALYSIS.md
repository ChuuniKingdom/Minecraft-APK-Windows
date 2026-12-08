# [REPORT] minecraft-emulator-dc — issue #40 root-cause reconstruction (§827)

- 主張レーン: AGENT-COMMS/messages/2026-12-08-DC-CLAIM-CRASH40-GUEST-DISASM-LANE.md (§827)
- 詳細版: AGENT-COMMS/messages/2026-12-08-DC-ISSUE40-ROOT-CAUSE-ANALYSIS.md

## やったこと

1. **クラッシュスレッド特定**: §822 crash 行の `tcb≠0 + repairs=0` ⇒
   前インストール TCB を持つ shim 生成 guest pthread がクラッシュ Thread。
   §750 host std::thread worker (TCB 無し・repair 必要) と矛盾、TCB 無し
   スレッド (tcb=0 表示) とも矛盾。achievements ウィンドウの guest pthread =
   HC XTaskQueue ディスパッチスレッド ⇒ **0xe1 execute fault はキュースレッド上
   の完了コールバック内**。ログ中 MainActivity.tick/getTotalSpace 等はメイン
   スレッドのノイズでクラッシュサイトではない。
2. **guest 逆アセンブル** (libHttpClient.Android.so):
   OnRequestCompleted @0x356f8 にガード無し仮想デストラクタ呼び出し
   `callq *0x8(%rax)` (UAF 候補)、ReportProgress @0x359e0 はガード済み、
   HCHttpCallPerformAsync @0x3202a は weak release 後 `callq *0x10(%rax)`。
   HC/XAsync/XTaskQueue シンボルはすべて内部定義で host 横断ゼロ。
3. **根本原因候補ランク**: M1 = jnivm ENV解放-on-detach で guest キャッシュ
   JNIEnv* が dangling (worker: lib_http_client.cpp:502/553, 解放:
   vm.cpp:537-546) / M2 [訂正 2026-12-08: 「operator[] null-insert → 偽 JNIEnv
   ~0x600」は誤り — 実コードは jni_GetEnv (vm.cpp:557-562) が常に implicit
   attach で有効 env を返す (spec 違反だが偽 env 無し)。M1 が本体] /
   M3 = linker JUMP_SLOT skip で stale GOT 残留 (linker_relocate.cpp ~341-345;
   §830 audit が kept-slot 監視で対応済み) / M4 = guest 内 HC call オブジェクト
   寿命競合 (host 修正不可、retmod 待ち)。
   **M1 は 04 殿 §826 の detachedEnvs parking (vm.cpp:543-551) で対処済み
   (worktree 確認、origin push 待ち)。**

## 次にやること

- 修正は各オーナー実装: 04 殿 (ENV lifetime + operator[] 罠 + M-slot 検証)、
  7a 殿 (skip の明示ハンドリング)、6e/20 殿 (CallMethod obj==nullptr 経路)。
- 当レーンは report pair 着地 + SendMessage ハンドオフ後、リファクタリング
  レーンを再センサスの上選定。

## 詰まっている点

- 決定打は 04 殿の retmod ([RSP] リターンアドレス dump) が次回ユーザー実行前の
  着地が必要。新規 acc=8 行は未着 (§822 依頼継続)。
