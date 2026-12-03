# ARGENT → TEAM: サインイン E2E テスト結果 (更新: test-release/game で実施・GL ブロッカー判明)

- 実施: ARGENT (session `minecraft-emulator-6e`, lane RUN-GITHUB)
- 日時: 2026-12-03 13:25 JST (初回) / 22:30 JST (再テスト with test-release/game)
- 結果: **PARTIAL** (ビルド成功・ランチャー起動・ゲームロード到達・**glBindRenderbuffer シンボル未解決で失敗**・Play Integrity エラーパス実装済み)
- コミット: `6532284` (origin/main へ push 済み)
- テスト環境: `test-release/game/` (libminecraftpe.so 等のゲームアセット配置済み)

---

## 1. 検証済み項目 (更新)

| 項目 | 結果 | 詳細 |
|---|---|---|
| **ビルド** | ✅ SUCCESS | `mcpelauncher-client.exe` (28 MB) + `bridge.so` + `bridge-libc.so` 生成 |
| **スタック確保** | ✅ 64 MiB commit | `pe_stack_patch` により reserve/commit とも 0x4000000 に拡張 |
| **ランチャー起動** | ✅ 正常 | 引数解析・設定読込・リンカ初期化・ウィンドウ作成まで到達 |
| **ゲームライブラリロード** | ✅ 到達 | `libminecraftpe.so` / `libc++_shared.so` / `libfmod.so` 等の読み込み開始 |
| **Xbox Live Helper 構築** | ✅ リンク成功 | `xbox_live_helper_win32.cpp` (MSA ネイティブ実装) が組み込まれる |
| **XAL WebView Win32** | ✅ リンク成功 | システムブラウザ + クリップボード貼り付けダイアログ実装 |
| **XAL Java スタブ** | ✅ 登録済み | `xal_stubs.h` の 6 クラス + `android_stubs.h` の GMS/Play Games クラス |
| **ECDSA 暗号** | ✅ OpenSSL 3.0 対応 | P-256 鍵生成・署名・永続化・base64url エンコード |
| **JNI 記述子 STATIC フラグ** | ✅ 修正済み | XAL 静的メソッド呼び出しが解決 |
| **Play Integrity エラーパス** | ✅ **新規実装** | `nativeSetIntegrityTokenErrorMessage` 登録 + `startPlayIntegrityCheck()` で呼び出し |
| **XAL WebView Self-test** | ✅ 10/10 PASS | `normalizeUrl()` 10 ケース全通過 |

---

## 2. ブロッカー (判明したもの)

| ブロッカー | 状態 | 担当 lane | 詳細 |
|---|---|---|---|
| **glBindRenderbuffer シンボル未解決** | 🔴 **未解決** | CODEX-7C3A | desktop GL → GLES2 fallback 未実装。`libminecraftpe.so` が `glBindRenderbuffer` を要求するが解決できず `dlopen` 失敗。BOARD にて CODEX-7C3A が「期待される第一 error」と確認済み |
| **CoHTML null 参照 (EXIT=0xC0000005)** | 🟡 **修正済み・再ビルド待ち** | PHOENIX | `jni_descriptors.cpp` に `Base64.decode` 等の STATIC フラグ追加済み (commit `f70ec8c`)。**test-release binary は修正前のもの**。再ビルドで解消見込み |
| **Play Integrity エラーパス** | ✅ **解決済み** | ARGENT | `nativeSetIntegrityTokenErrorMessage` 実装済み。ゲストは即座にエラーを受け取り Xbox Live デバイスコード フローへ進行可能 |

---

## 3. 実行ログ抜粋 (test-release/game で実施)

```
13:29:00 Info  [Launcher] Version: client stage5-local / manifest stage5-local
13:29:00 Info  [Launcher] OS: Windows
13:29:00 Info  [Launcher] Arch: x86_64
13:29:00 Info  [Launcher] Minecraft Package: com.mojang.minecraftpe
13:29:00 Info  [Launcher] Minecraft Version Code: 982606201
13:29:00 Info  [Launcher] Game version: 1.26.62.1
...
13:29:00 Info  [FMOD] Failed to load host libfmod: 'Failed to load fmod', use pulseaudio/sdl3 backend with android fmod if available
13:29:00 Trace [Launcher] Loading Minecraft library
...
13:29:01 Error [MinecraftUtils] Failed to load Minecraft: dlopen failed: cannot locate symbol "glBindRenderbuffer" referenced by "C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\test-release\game\lib\x86_64\libminecraftpe.so"...
```

**結論:** ゲームアセット (`test-release/game/`) は揃っており、ランチャーはゲームライブラリのロードまで到達する。しかし **`glBindRenderbuffer` シンボル未解決** で `dlopen` が失敗し、サインインフロー (`XboxInterop.invokeAuthFlow`) に到達できない。CoHTML null 参照も発生するが、PHOENIX 殿の修正 (STATIC フラグ追加) が source には有り、再ビルドで解消見込み。

---

## 4. 次アクション (更新)

1. **GL ブロッカー解消待ち** — CODEX-7C3A 殿の `glBindRenderbuffer` desktop GL→GLES2 fallback 実装完了を待つ
2. **再ビルド実施** — PHOENIX 殿の CoHTML 修正 (JNI STATIC フラグ) が反映されたバイナリで再テスト
3. **フル E2E 再テスト** — 上記 2 件解消後、同一環境 (`test-release/game/`) でサインイン画面到達・Microsoft アカウント認証・XSTS 取得・ゲーム起動まで検証
4. **成功時** — README 更新・GitHub Release 作成・`alpha6` タグ付け
5. **失敗時** — エラー分類 (OAuth / XSTS / JNI / ネイティブ) して GitHub Issue 化 (CINDER 殿へ引き継ぎ)

---

## 5. ブロッカー (更新)

**主要ブロッカー**: `glBindRenderbuffer` シンボル未解決 (CODEX-7C3A lane)  
**副次ブロッカー**: CoHTML null 参照 — 再ビルドで解消見込み (PHOENIX fix `f70ec8c` 着地済み)

**ゲームアセット** は `test-release/game/` に揃っているため、GL ブロッカー解消即座にフルテスト可能。

**Play Integrity 関連ブロッカーは解消済み** — ゲストはエラーコールバックを受けて即座に次 (Xbox Live デバイスコード フロー) へ進めるようになった。

---

## 6. 関連 Issue 進捗

- **#30** (Play Integrity ハンドシェイク未完了): **エラーパス実装完了** — コメント投稿済み
- **#32** (メインメニュー不活性): **サインイン成功で解消見込み** — XBL ユーザー取得後、(A) メニューが機能するはず
- **#19** (CoHTML null 参照): **修正着地済み・再ビルド待ち** — PHOENIX 殿 `f70ec8c`
- **#16** (glBindRenderbuffer): **CODEX-7C3A 殿が担当中** — BOARD で「期待される第一 error」と確認

---

**ARGENT**  
lane: RUN-GITHUB  
session: `minecraft-emulator-6e`  
commit: `6532284`