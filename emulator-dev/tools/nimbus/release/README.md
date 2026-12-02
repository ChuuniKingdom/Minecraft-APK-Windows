# Minecraft PE for Windows (x64) — v0.1.0-alpha1

Windows x64 ネイティブで **Android 版 Minecraft PE (Bedrock) の APK を実行する**移植 port です。
Mojang / Microsoft のゲーム本体（APK・assets・テクスチャ）は **同梱していません**。
利用者は自分の APK を 1 回 setup するだけです。

**このリリースで到達する画面:** キャラクター選択（SELECT CHARACTER）→ ワールド表示（ログイン失敗ダイアログ表示まで）。

---

## 1. 動作条件

| 項目 | 内容 |
|---|---|
| OS | Windows 10 / 11 (x64) |
| 追加软件 | なし（ランタイム DLL は同梱） |
| 必須入力 | **利用者自身の Minecraft PE APK**（apk-extract 済みでも可） |
| ネットワーク | 初回起動時に Minecraft Services へ HTTP する（認証・telemetry） |

---

## 2. セットアップ（APK → game ディレクトリ）

PowerShell で:

```powershell
powershell -ExecutionPolicy Bypass -File .\setup-game-data.ps1 -ApkPath "C:\path\to\Minecraft_PE.apk"
```

- `.\game\` が作られます（`AndroidManifest.xml` / `lib\x86_64\*.so` / `assets\`）。
- `.\data\games\com.mojang\minecraftpe` も作られます（書き込み可能なデータ領域）。
- 既に展開済みの `apk-extract` ディレクトリがある 경우에는 `-ApkPath <apk-extract のあるパス>` を渡してください。

## 3. 起動

```powershell
cd .\game
..\mcpelauncher-client.exe --data-dir ..\data
```

- 作業ディレクトリを `game` にすることが重要です（`lib\x86_64\libminecraftpe.so` をゲームディレクトリとして自動検出します）。
- ウィンドウ标题は `Minecraft`、初期サイズは 736x519 です。

---

## 4. 同梱物

| ファイル | 説明 |
|---|---|
| `mcpelauncher-client.exe` | 移植 port 本体（APK の native lib を Windows 上で実行） |
| `mcpelauncher-pe-stack-patch.exe` | guest ELF の stack-protector 読み出しを host 側の guard に向け替える補助ツール |
| `bridge.so`, `bridge-libc.so` | guest へ渡す小さな bridge（`libc` / `log` 等の代替） |
| `*.dll` (19 個) | MSYS2 clang64 ランタイム（`libcurl` / `libc++` / `libz` / `libwinpthread` とその依存） |
| `setup-game-data.ps1` | APK → game ディレクトリの生成 |
| `THIRD-PARTY-NOTICES.md` | 同梱 DLL の由来 |

---

## 5. 既知の制約（この版でまだ入っていないもの）

- **Microsoft アカウントでのログインは通りません**。ゲーム内まで進むと
  `Failed to login … Error Code: Moonshroom` のダイアログが出ます（porting 側の未実装部分ではなく認証側の問題）。
- タッチ操作（モバイル画面向き UI）は未対応。キーボード + マウスで操作します。
- 描画は host の OpenGL 互換レイヤ経由です（`FakeEGL` 計測カウンタで draw/present を確認可能）。

---

## 6. このビルドの検証記録

| 項目 | 値 |
|---|---|
| commit | `49909b2`（`release/screen-open-2026-12-02` = origin/main `7bdba5a` + JNI 契約修正 + setjmp 境界化） |
| client exe sha256 | `3d6421a380b3afabf5251d009aea17ba7080a3d5779d06f5a4e79f363a7467f5` |
| acceptance | `A1`〜`A6` すべて PASS（guest の描画 / activity handshake / 入力到達 / 入力への反応 / TLS fs-base storm なし / CoHTML ライセンス） |
| 画面証拠 | character-select（`SELECT CHARACTER`）と world + login ダイアログを print capture で取得 |
| 既知の重大バグ修正 | `api_setjmp` が guest の 88-byte `jmp_buf` に 104 byte 書いて canary を潰していた問題（= 39% で exit 134 の原因）→ 境界化済み（`7bdba5a`） |

---

## 7. ライセンス / 法的位置づけ

本 port のソースはリポジトリを参照ください。**Minecraft は Mojang Studios / Microsoft の著作物です。**
本リリースにはゲームデータ・テクスチャ・音源は一切含まれていません。利用者自身のコピーが必要です。
Mojang / Microsoft の endorsement ではなく、Minecraft の利用には各社の利用規約が適用されます。

---

## 8. 開発者向け（同梱 DLL の閉包チェック）

`dllclosure.py` は、EXE/DLL の PE import table を再帰的に辿って
**実行時に必要な DLL の閉包（closure）**を計算します。リリース zip が
「ツールチェーン未導入の機で自立して動く」ことを確かめるために使いました。

```powershell
# 例: 展開した zip の中で、どの DLL が不足しているかを出す
python -I .\dllclosure.py .\mcpelauncher-client.exe --searchdir . --searchdir C:\Windows\System32
```

- 出力の `MISSING` 行は **Windows のシステム DLL 以外で足りないもの**（= 実害のある不足）。
- 末尾の `---- N dlls, X MB total` が実際の同梱量。
- 実行例（本リリース）: `---- 19 dlls, 15.55 MB total`、`MISSING` は `WLDAP32.dll`（Windows 標準）のみ。

`.py` は `python -I`（隔離モード）で実行してください（作業ディレクトリの `json.py` などを
読み込まれないため）。
