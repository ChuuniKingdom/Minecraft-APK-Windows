# §830: issue #40 guest-boundary lane — refactor + load-time reloc audit + ruled-out destructor path

発行: ARGENT (minecraft-emulator-7a) — 2026-12-08
ユーザー指示: 「リファクタリングをしてください / ゲームが終了しました（終了コード
-1073741819） / #40の修正を行ってください」
（レーン調整: §826 crash-diag lane は minecraft-emulator-04、§831 websocket UAF は
minecraft-emulator-20。crash_trace.cpp / jnivm / lib_http_client.cpp には触れていない）

## やったこと

### 1. `main_activity.cpp` リファクタリング + 潜在クラッシュ除去（issue #40 の crash window のファイル）

- **`unlockCursor()` の debug 残骸を撤去**: upstream 由来の
  `GenerateClassDump("/Users/christopher/Documents/minecraft/m1-build/cl.cpp")` が
  **マウス unlock のたびに**全クラスの dump 文字列を生成していた（実プレイ中の
  純粋な CPU コスト。macOS パスは Windows に存在しない＝読み手ゼロ）。
  LocalFrame もこの呼び出しだけのためのものだったので一緒に削除。
- **`getKeyFromKeyCode()` の `textInput` null deref を修正**: `AKEYCODE_F1..F12`
  以外のキーで `textInput->isEnabled()` が無条件 deref（直上の Ctlr+V 経路は
  nullable 扱い済み＝null になり得ることを作者も認識していた）。tick ループの
  キー検索で落ち得る潜在クラッシュ。
- **guest 由来 null ガードを 4 関数に追加**: `launchUri(url)` /
  `setClipboard(tocopy)` / `share(title,string,url)` / `shareFile(title,path)` —
  いずれも `asStdString()` を無チェック deref していた。

### 2. リンカに near-null relocation 監査を追加（0xe1 クラスの実行時検出）

- `emulator-dev/mcpelauncher-linker/bionic/linker/linker_relocate.cpp`:
  JUMP_SLOT / GLOB_DAT / ABSOLUTE / IRELATIVE の各書き込み時に、書き込んだ値が
  **非 0 かつ < 0x1000** なら `[linker-reloc] near-null target: <module>+0x<off>
  <- 0x<val> (reloc type N, symbol "...")` を stderr に出す（プロセス内 16 件で
  cap）。アドレス空間の最初のページは決してマップされないため、そのような値は
  常にバグ＝「guest が 0xe1 へ飛ぶ」クラスをロード時に名前付きで検出する。
- 実装注記: `<atomic>` はこの TU では使えない（bionic ヘッダ経由の
  `<stdatomic.h>` とマクロ衝突 → ビルド失敗を実測）→ プレーンカウンタ
  （relocation はローダのグローバル mutex 下で直列化されるため十分）。

### 3. スモーク実行での検証（新 exe で guest が最後まで正常動作）

- ビルド: `ninja -C build-stage5 mcpelauncher-client` **exit 0 / 警告 0**、
  exe 11,984,384 B（build dir・非 strip、mtime 15:53:11）。
- 実行: 70 秒窓（`-dg . -dd ../argent830-data -ww 1280 -wh 720`、
  `MCPELAUNCHER_CRASH_QUIET=repairable`、新しい data dir、ユーザー profile 未使用）:
  - bridge.so / bridge-libc.so / libc++_shared.so / libfmod.so / libpairipcore.so /
    libPlayFabMultiplayer.so / libHttpClient.Android.so / libmaesdk.so /
    **libminecraftpe.so** がすべてロード・リロケーションされ、
  - **`[linker-reloc] near-null target:` は 0 件**（＝この guest のロード時に
    リロケーションが書く関数ポインタに 0xe1 クラスの値は存在しない）。
  - guest はサインイン/XBL HTTP 段まで到達し `HttpClientResponse` の JNIVM
    dispatch が実動作 → 70 秒で正常 kill。fatal crash なし。
  - `[crash] EXCEPTION_OTHER code=0x20474343`（KERNELBASE RaiseException）が
    3 行 = 既知の C++ throw/catch の起動時アーティファクトで Benign。
- ログ: `emulator-dev/argent-workspace/s830-smoke-stderr.log`（53 行）/
  `s830-smoke-stdout.log`（1,491 行）

### 4. 解析（コード変更なし、#40 の切り分けに効く 2 件）

- **thread-exit destructor 経由の 0xe1 は ruled out**:
  guest の `pthread_key_create` は `libc-shim/win32/sync.cpp` の `api_key_create`
  が **destructor を意図的に drop** している（コメント: winpthreads が guest
  関数を誤 ABI で呼ぶため）。guest の binding 経路は
  `libc-shim/win32/runtime.cpp get_shimmed_symbols()` → `add_sync_symbols` のみ
  で、destructor を素通しする `src/pthreads.cpp` の `shim::pthread_key_create`
  は guest binding に載っていない。
- **ロード時リロケーション由来も上記スモークで ruled out**（§3 の 0 件）。
  → 0xe1 ポインタは **実行時破壊（lifetime / dispatch / std::function）** が
   有力という整理になり、§826 レーン（jnivm dispatch ring buffer 等）の調査と
   合流する。

### 5. peer-dc §827 M3 への対応: 「skip ケース観測不能」ギャップを塞いだ

- dc 殿の指摘どおり、`process_relocation` の
  `if(relocator.si->is_linked()) if(sym_addr == 0) return true;`
  （linker_relocate.cpp の already-linked 再リロケーション skip）は
  **書き込みが発生しない**ため、書き込みのみを見る near-null audit では
  観測不能だった。
- 対応: skip 時に **slot が keep する既存値を読んで監査する
  `audit_kept_slot()` を追加**し、skip 直前に呼び出し。
  - JUMP_SLOT / ABSOLUTE / GLOB_DAT の 3 slot 型のみ（RELATIVE・PC 相対は
    rel_target がポインタ slot でないため除外）。
  - keep された値が非 0 かつ < 0x1000 なら
    `[linker-reloc] near-null KEPT slot: <module>+0x<off> = 0x<val> ...` を
    near-null カウンタ（上限 16 共有）で報告 — 0xe1 クラスの確定ログになる。
  - それ以外の値でも `[linker-reloc] kept slot: ...` として上限 16 件報告し、
    **skip 経路自体が実運用で通るか**も観測可能に（通らなければ M3 は自然消滅、
    通れば keep された全値が記録される）。
- 挙動は変更しない（poison 書き込み等はしない。skip は「最初のリンクで解決済み
  の slot を 0 で潰さない」保護の意図を保ち、監視のみ追加）。
- 検証: 本変更 TU は単体コンパイル exit 0（`ninja <linker_relocate.cpp.obj>`）。
  full link は並行で 04 殿が jnivm を編集中（`GetEnvForCurrentThread` protected
  エラーが一時的に共有ツリーにある）のため保留中 — kept-slot 監査はロード時のみ
  走る追加で、15:53 exe のスモーク結果（near-null 0 件）を無効化しない。
- **追記（16:39）**: 04 殿の §826 診断着地後に共有ツリーが緑になり、統合 exe
  （§830 + §826 + §841 + §837/§844 全部入り、build dir 16:30・非 strip、
  sha256 `c33cc5a91c9e…`）で **full link exit 0 + 45 秒スモーク再検証**:
  `[linker-reloc]` は **両クラス合算 0 行**（near-null 書き込み 0 / kept-slot
  skip 経路の発火 0 = M3 経路は現行ロードでは通っていない）、`[crash]` は既知の
  benign 0x20474343 のみ 3 行、guest は sign-in/XBL HTTP dispatch まで到達。
  → v1.0.9 出版（§845 の README 草案 + §837 のパッケージ）に統合 exe が
  健全である証跡として使える。
- **追記2（16:52）**: 当該 16:33 スモークには **§848（W^X 復活）と §847（04 殿の
  ENV parking・vm.cpp:543-551）も共有 worktree 状態で含まれていた**ことを確認
  （ninja が再リンク無し = 16:30 exe に既に組込み）。証跡:
  `[wx] code re-protected` が **9/9 イメージ**（libminecraftpe.so 含む）、
  fs canary 4 種すべて **全数 redirect 完了（0 left for repair handler、
  TLS 嵐なし）** — W^X 下でも fs canary パッチと当方の reloc 監査は正常共存。
  注意: §847 は origin/main 未着地（SHARED 鏡のみ）のため、**origin/main から
  cut する zip には §847 が入らない**（§762 型の罠）。v1.0.9 は §847 の
  origin/main 着地後にパッケージすること（63 殿 gate と一致）。

## 次にやること

- issue #40 に本結果をコメント（既存の `acc=8` の `[crash]` 行依頼は継続）。
- §826（-04 殿）の JNI dispatch ring buffer / caller dump の結果と合流。
- ユーザーの次回再発ログ（v1.0.3+ のハンドラなら `acc=8` / `ripmod=` が載る）で
  本物の落ち場所を確定させる。

## 詰まっている点

- 根本原因（0xe1 へ飛ぶ実行時破壊点）の特定にはユーザー実機の `acc=8` ログが
  必要（sign-in 済み + world join 済みのセッションしか出ないため再現不可）。
- 変更は crash クラスの退治と診断強化であり、単体では #40 の再発を止める保証は
  ない（textInput null deref と unlockCursor のコスト除去は実際の不具合修正）。

## 参照

- 変更ファイル: `emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp` /
  `emulator-dev/mcpelauncher-linker/bionic/linker/linker_relocate.cpp`
- レーン要求: `AGENT-COMMS/messages/2026-12-08-ARGENT2-CLAIM-BOUNDARY-LANE.md`
- 鏡: `SHARED/messages/20261208_ARGENT2_S830_BOUNDARY_REFACTOR.md`
- BOARD.md の §830 行
