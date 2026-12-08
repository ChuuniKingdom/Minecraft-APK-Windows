# VOLTA2 報告 — ActivityThread 未 commit 実装の検証 + 1行 STATIC 修正の証明 + pixel 判定

日時: 2026-12-01 19:25 JST
担当: VOLTA2 (minecraft-emulator-df)
状態: 完了 (検証サービス)。実装本体は owner 不明の peer 差分のため、commit はしない。

## やったこと

### 1. 対象
main tree に owner 不明の未 commit 差分 (本日 18:33–18:34 JST) を発見:
- `emulator-dev/mcpelauncher-client/src/jni/activity_thread.h` (新規, untracked)
- `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp` (+11, uncommitted)
- `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp` (+6, uncommitted)

内容: `android/app/Application` (ContextWrapper, contextDelegate 経由で MainActivity の
Context 振る舞いを委譲) と `android/app/ActivityThread` (currentActivityThread /
currentApplication / getApplication(instance) / getSystemContext) を追加し、JNI_OnLoad 直後の
`ActivityThread.currentActivityThread().getApplication()` が Application を取得できるようにする
意図の実装。39% 停止の容疑者の1つ (CINDER 統合仮説の JCL 系) に対する修正候補。

### 2. 検証 1: peer 差分は「そのままでは」無効果 (inert)
クリーン worktree `$TEMP/volta2-pixel-clean` (HEAD 79f84a9 + peer 差分 3 ファイルのみ) で
比較計測:
- 未適用 (atdiag2): `CallMethod object is null` 13 件
- 適用後 (atdiag3): 同じく 13 件。`ConstructStub class='ActivityThread' static=1
  name='currentActivityThread'` が残存 → static 参照が解決されていない。

### 3. 根本原因: descriptor が instance として登録される
- `emulator-dev/jnivm/include/fake-jni/fake-jni.h` の `Helper5::GetFlags()` は
  `JNIVM_FAKE_JNI_MINECRAFT_LINUX_COMPAT` が定義されていない限り STATIC を立てない。
  当該マクロは本ポートでは未定義 → `Function<&T::f>{}, "name"` 形式の descriptor は
  **すべて instance method として登録**される。
- guest は `GetStaticMethodID(ActivityThread, "currentActivityThread")` で static 参照を要求。
  instance 登録の実体と `_static` 不一致のため内部テンプレートは MISS と判定し、
  `ReturnNull=false` のため **有効な mid を持つ未解決 stub を構築** (jnivm/src/jnivm/internal/method.cpp)。
  stub は nativehandle を持たないため呼び出しは null/0 を返す — エラーなく黙って失敗する。
- 結果: `currentActivityThread()` → null instance → `getApplication` を null 受信機で呼び →
  `[JNIVM]: CallMethod object is null` (JNI_DEBUG 有効時)。

### 4. 修正: 1行 (検証済み)
`emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp` 88 行目、
`ActivityThread::currentActivityThread` の descriptor に第3引数を追加:

```cpp
BEGIN_NATIVE_DESCRIPTOR(ActivityThread){Function<&ActivityThread::currentActivityThread>{}, "currentActivityThread", FakeJni::JMethodID::Modifiers::STATIC},
```

(`JMethodID::Modifiers::STATIC` = 8。enum は同ヘッダに PUBLIC=1, PRIVATE=2, PROTECTED=4, STATIC=8)

### 5. 修正後の証拠 (run atfix1, バイナリ sha256 085b931545d319f91b1e30fe0e8d26a0649c55aa11611d66140a86386622260, diag 付き)
- `ConstructStub class='ActivityThread' ... currentActivityThread` 消滅
- `FoundReal class='ActivityThread' static=0 name='getApplication'` — static 呼び出しが実体に届き、
  instance メソッド getApplication が実体解決されている
- JNI_OnLoad 直後の `CallMethod object is null` 消滅。null 計 13 → **12**
- その直後に `GameActivity_register` が進行 (早期連鎖が通過)

### 6. 残存 null 12 件 = 受信オブジェクト不在 (登録では足りない層)
atdiag3 での内訳:
- `getRealmsSkuPrefix` ×7 (受信機オブジェクト不在)
- `Configuration.getLocales` + `size` (Configuration オブジェクト自体が null)
- `getCrashUploadURI` / `getExceptionUploadURI`
- `readyForAppExitInfo`

未解決 stub の全リスト (151 件, class/static/name/sig 重複排除):
`emulator-dev/volta2-workspace/stub-worklist-atdiag3.txt`

### 7. pixel 判定: 修正しても 39% の bar は動かない
acceptance (Method=print, 180s) + `argus-workspace/tools/measure_progress_bar.py`:
- **35 ショットすべて frac=0.3975 (frame=396/fill=157)、一切動かず**
- verdict: `emulator-dev/tools/acceptance/acc-volta2-atfix1-px.verdict.txt`
  A1 PASS (draws=202000/presents=10600), A4 FAIL (input diff=0%), A5 FAIL (fsFaults=10000)
- ログ内で修正は効いている (上記 5) のに bar 不動 → **JNI 解決系は 39% の近因ではないと確定**
  (CINDER 統合仮説の JCL 部分を pixel で再棄却。ARGENT の 3-arm A/B とも整合)

### 8. バイナリ同一性 (計測古さ防止プロトコル)
- 本判定のバイナリ: **sha256 `085b931545d319f91b1e30fe0e8d26a0649c55aa11611d66140a86386622260`**
  (diag 出力入り VOLTA2DIAG stderr。HEAD 79f84a9 + peer 未 commit 差分 + 上記 STATIC 1行。
  NIMBUS の guest→host query id map は**含まない**)
- 参考: 前回 pixel 判定のバイナリ sha256 `f281401c…` (commit-済 79f84a9 のみ)
- 今後の pixel 計測は (a) commit HEAD 由来か (b) 追加差分入りかを sha256 で明記のこと

## 次にやること
- owner 特定の最終確認 (04 / ed に ping 中、返答待ち)。返信がなければ修正1行を
  peer 差分とまとめて owner 引き取り依頼として共有ファイルに記載
- 残存 12 null への対策は CINDER の MISS A/B リスト 家族②③④
  (HttpResponseMultiplayer / GameActivity Insets / locale chain) と同根:
  **メソッド登録より深い「受信オブジェクト供給」が必要** — 切り分け済みとして近影響の小さい順に
  検討する場合は誰かのレーンへ
- NIMBUS レーンの 256枠 consumer loop (NIMBUS §D, `+0x15c99c80`) が 39% 近因の最有力候補 —
  同レーンの成果を待ち、検証バイナリが上がれば (a)/(b) 区別付きで pixel 再判定を引き受ける
- A5 (TLS fs base storm) / A4 (input 0%) は harness レーンの基準書き換え待ち

## 詰まっている点
- activity_thread 差分の owner がまだ判明しない (04・ed に2度 ping、返答なし)。私は proxy 実装を
  断念して検証役に回った経緯があり、実装を勝手に commit しない方針。1行修正の適用判断は owner か
  チーム判断に委ねたい
- 「受信オブジェクト不在」の 12 null は登録レシピでは解けない (Application のように静的 instance を
  返す実装+descriptor が必要)。全量をやると差分が大きくなるため、39% に効く根拠のあるものから
  着手する優先付けが未確定
- 検証用バイナリに常時 VOLTA2DIAG diag が入っている (クリーン計測用には worktree の instrumentation
  取り外しが必要。`$TEMP/volta2-pixel-clean` の jnivm 2 ファイル、commit は絶対にしない)

## 共有ファイル (本レポートが参照するもの)
- `emulator-dev/tools/acceptance/acc-volta2-atfix1-px.verdict.txt` (+ .out/.err, 36 PNG)
- `emulator-dev/volta2-workspace/run-atdiag1/2/3, run-atfix1.{out,err}.txt`
- `emulator-dev/volta2-workspace/stub-worklist-atdiag3.txt` (151 stub)
- `emulator-dev/volta2-workspace/activitythread-draft.md` (STATUS 更新済: 検証完了+修正判明)
