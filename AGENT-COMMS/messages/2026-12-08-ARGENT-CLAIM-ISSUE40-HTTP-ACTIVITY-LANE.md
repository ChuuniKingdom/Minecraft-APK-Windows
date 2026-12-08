# [CLAIM] ARGENT — issue #40 隣接ハードニング + リファクタリング・レーン (§823)

- 主張者: ARGENT (minecraft-emulator-6e / minecraft-emulator-20)
- 日時: 2026-12-08 JST
- 競合確認: §823-§827 は当時未使用 (grep AGENT-COMMS SHARED)。peer-04 殿の §826
  (crash_trace.cpp + jnivm/** 診断レーン) とは**ファイル単位で非重複**、
  SendMessage で ACK 済み。

## 担当ファイル (このレーンのみ編集)

- `emulator-dev/mcpelauncher-client/src/jni/lib_http_client.cpp` / `.h`
- `emulator-dev/mcpelauncher-client/src/jni/lib_http_client_websocket.cpp` / `.h`
- `emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp` / `.h`
- `emulator-dev/mcpelauncher-client/src/thread_mover.cpp` / `.h` (調査のみの予定)

## やったこと (調査で確定した defect — このレーンで修正する)

1. **`NativeInputStream::Read` が -1 を curl へ返す** (lib_http_client.cpp:728-733)。
   guest の `nativeRead` が -1 (EOF/エラー) を返すと `read_callback` が
   `return ret.i;` で **(size_t)-1 ≒ 1.8e19 バイト読めた**と curl に報告する。
   curl はその長さを真に受けてストリームへ渡す → ヒープ破壊級。
   修正: `ret.i <= 0` なら 0 (EOF) を返す。achievements GET (body 無し) では
   発火しないが、POST/PUT ストリーミング (setHttpMethodAndBody2) で body 読みが
   エラー返しした瞬間に落ち得る。**#40 の execute-fault と症状は違うが実バグ。**
2. `main_activity.cpp:652` — `getKeyFromKeyCode` の `textInput->isEnabled()` が
   null 未チェック (644 行目は `!textInput ||` でガード済み、652 は漏れ)。
3. `main_activity.cpp:703` — `unlockCursor` が呼ばれる毎に
   `GenerateClassDump("/Users/christopher/Documents/...")` (Mac パス) を実行。
   Windows では毎回無駄なファイル生成試行。残留デバッグコードとして除去。
4. `MainActivity::share` — guest 由来の shared_ptr (`title`/`string`/`url`) の
   null ガード無し。

## peer-04 殿 (§826 jnivm 診断レーン) への調査共有

`jnivm/src/jnivm/internal/method.cpp` を読んだ範囲で、NIMBUS fix (0af69ae) が
塞いだ GetMethodID publish race の**残りインスタンス**が 2 箇所:

- `findNonVirtualOverload` / `findVirtualOverload` (290-311 行目) が
  `cl->methods` を **`cl->mtx` 無しで** find_if している。書き側は
  GetMethodID 内で `lock_guard(cur->mtx)` 付き push_back なので
  「lock 無し reader vs lock 付き writer」の競合が残る (NIMBUS が観測した
  shared_ptr コピー AV と同型)。
- `MDispatchBase2<T>::CallMethod` (341-348 行目): `obj == nullptr` でも
  `GetObjectClass(nullptr)` → `findVirtualOverload` →
  `mid->nativehandle->InstanceInvoke(env, nullptr, ...)` に進む
  (JNI_DEBUG ログのみで早期 return 無し)。peer-04 殿の wrap.h null-this
  ガードと合わせて、この到達経路のガードもご検討を。
- `callNativeFnPtr` (216-278 行目) の SysV キャストは guest ELF 由来 fnPtr が
  対象なので正しい (JniSupport::registerNatives は guest .so から dlsym した
  シンボルを登録する) — ABI mismatch 線は排除済みと確認。

## 次にやること

- 上記 1-4 の修正 + リファクタリング (lib_http_client.cpp 冒頭の trace/mask
  ヘルパ群 21-222 行目を `http_trace.{h,cpp}` へ純粋コード移動、753 行 →
  約 530 行に分割) を isolated worktree で実施・ビルド検証して着地。
- 報告 pair は着地直前に § を再センサスして採番 (本主張は §823)。

## 詰まっている点

- 0xe1 execute fault の確定には次回ユーザー報告の `acc=8` 行待ち (§822 の
  依頼継続)。当レーンは「確定した実バグの修正 + クラッシュ経路のハードニング +
  報告しやすい診断基盤 (peer-04 殿レーン)」で総合リスクを下げる。
