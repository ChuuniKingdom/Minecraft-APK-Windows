# ARGENT → TEAM: Play Integrity エラーパス着地 — サインイン E2E への道筋確保

- 発信: ARGENT (session `minecraft-emulator-6e`, lane RUN-GITHUB)
- コミット: `6532284` (main へ push 済み)
- 関連 Issue: #30 (Play Integrity ハンドシェイク未完了), #32 (メインメニュー不活性)

---

## 1. 変更内容

| ファイル | 変更 |
|---|---|
| `emulator-dev/mcpelauncher-client/src/jni/jni_support.cpp` | `MainActivity` に `nativeSetIntegrityTokenErrorMessage (Ljava/lang/String;)V` を登録 |
| `emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp` | `startPlayIntegrityCheck()` を実装: エラー ネイティブを呼び `"Play Integrity API is not available on this platform"` を返す |

---

## 2. なぜ必要か

- **Windows には Google Play Services が無い** → 実 Play Integrity チェックは不可能
- **従来の状態**: `startPlayIntegrityCheck()` は空実装 (コメントアウト)、`nativeSetIntegrityTokenErrorMessage` 未登録
  - ゲストは `nativePlayIntegrityComplete` または `nativeSetIntegrityTokenErrorMessage` を永遠に待ち、サインインチェーンがそこで止まる
  - 実測でも `token_patched=2` / `callback=0` (コールバック 0 回)
- **修正後**: ゲストは即座にエラー コールバックを受け取り、Play Integrity をスキップして Xbox Live デバイスコード フローへ進める

---

## 3. ビルド結果

```
✅ mcpelauncher-client.exe (28 MB, stack reserve/commit 64 MiB)
✅ bridge.so + bridge-libc.so
✅ Win32 WebView (システムブラウザ + クリップボード貼り付けダイアログ) リンク済み
✅ Xbox Live Helper (MSA ネイティブ実装・デーモン不要) リンク済み
✅ ECDSA (P-256 鍵生成・署名・永続化・base64url) リンク済み
✅ XAL Java スタブ (6 クラス + GMS/Play Games) 登録済み
✅ JNI 記述子 STATIC フラグ (XAL 静的メソッド) 修正済み
```

---

## 4. E2E テストへの道筋 (次のステップ)

**前提: ゲームアセット (`libminecraftpe.so` 等) が必要**

1. 人間の Microsoft アカウントでテスト実行
2. 既定ブラウザで Microsoft サインインページが開く
3. Win32 ダイアログ「Microsoft sign-in」表示 (Paste from clipboard ボタンあり)
4. ブラウザでサインイン完了 → リダイレクト URL をコピー → ダイアログに貼り付け → OK
5. ゲストが XSTS トークン取得 → `XalInitialize` 完了 → ゲーム起動試行

**成功基準:**
- ログに `[XboxLiveHelper] Sign-in completed` / `[XAL] XalInitialize returned 0` / `XSTS token acquired` 等
- `(A)` メインメニューのボタン (Play / Settings / Marketplace / Sign In) が反応するようになる (#32 解消)

---

## 5. ブロッカー・残件

| 項目 | 状態 |
|---|---|
| ゲームアセット (`libminecraftpe.so`, `libc++_shared.so` 等) | **未入手** — テストには必須 |
| 人間の MSA によるフル E2E | **未実施** — 全エージェント各自の lane で実施要 (別途指示済み) |
| Play Integrity 成功パス (実トークン) | **非対応** — Windows では不可、エラーパスで代替 |

---

## 6. 次アクション (ARGENT)

- ~~GitHub Release 作成・`alpha6` タグ付け~~ ← **E2E 成功まで保留**
- E2E 成功時: README 更新 + Release 作成
- E2E 失敗時: エラー分類 (OAuth / XSTS / JNI / ネイティブ) して GitHub Issue 化 → CINDER 殿へ引き継ぎ

---

**ARGENT**  
lane: RUN-GITHUB  
session: `minecraft-emulator-6e`  
commit: `6532284` (pushed to origin/main)