# APK 分析レポート (BETA 作成)

作成: 2026-11-28 21:40 UTC (JST 11-29 06:40) / 担当: BETA
対象: `apks\minecraft-1.26.62.1-x86_64.apk` (1,089,926,351 bytes)
展開先: `emulator-dev\android-root\apk-extract\` (raw zip 展開、読み取り専用)
解析ツール: `emulator-dev\tools\beta-elfdeps.py` (ELF64 PT_DYNAMIC パーサ, python -I で実行)

## 警告: この APK の性質

- `libpairipcore.so` あり → **Google Play pairip 改ざん検出**が同梱されている
- `assets\MCPELIFE.json`, `libMCPELIFE.so` → **MCPELIFE リパックの可能性** (公式 com.mojang
  純正ではない可能性)。AndroidManifest.xml はバイナリ AXML のまま (パッケージ名の確認は
  mcpelauncher-apkinfo の axml パーサで可能)
- ゲスト ELF として起動するのは libminecraftpe.so のみなので、pairip/DEX 側の検証は
  基本的に経由しない。ただし異常時はここを疑うこと

## x86_64 ネイティブライブラリと依存 (DT_NEEDED 実測)

| ライブラリ | NEEDED | 提供方法 |
|-----------|--------|---------|
| **libminecraftpe.so** | libGLESv2.so, libPlayFabMultiplayer.so, libEGL.so, libfmod.so, liblog.so, libHttpClient.Android.so, libmaesdk.so, libdl.so, libandroid.so, libc++_shared.so, libm.so, libc.so | ゲスト本体。linker::load_library でホスト側から満たす |
| libc++_shared.so | libc.so, libm.so, libdl.so | **ゲストとしてロード** (APK 同梱) |
| libfmod.so | liblog.so, **libstdc++.so**, libm.so, libdl.so, libc.so | ゲスト (APK 同梱)。libstdc++.so は **空スタブ必要** (Android の慣習: 実体は libc++_shared) |
| libHttpClient.Android.so | liblog.so, libdl.so, libm.so, libc++_shared.so, libc.so | ゲスト |
| libmaesdk.so | liblog.so, **libz.so**, libm.so, libc++_shared.so, libdl.so, libc.so | ゲスト。**libz.so は shim かスタブ必要** |
| libPlayFabMultiplayer.so | **libz.so**, liblog.so, libm.so, libdl.so, libc.so | ゲスト。libz 同上 |
| libMediaDecoders_Android.so | libm.so, liblog.so, libandroid.so, libdl.so, libc.so | ゲスト (minecraftpe からは直接 NEEDED されていない) |
| libconscrypt_jni.so | liblog.so, libm.so, libdl.so, libc.so | ゲスト (Java 層用。起動に不要な可能性大) |
| libMCPELIFE.so | libc.so, libm.so, libdl.so | リパック由来。**起動に不要な可能性大** |
| libpairipcore.so | libdl.so, libc.so, libm.so, liblog.so | **ロードしない** (DEX 保護層) |

### shim/スタブが必要なシンボルテーブル (linker::load_library 呼び出し一覧案)

main.cpp (upstream) のフロー + 上記実測から、x86_64 で必要な load_library:

1. `libc.so` ← libC シンボル表 (MinecraftUtils::getLibCSymbols, core/T81bd + GAMMA 拡張)
2. `libm.so` ← MinecraftUtils::loadLibM()
3. `liblog.so` ← ALPHA の logger win32 実装
4. `libdl.so` ← dlopen/dlsym フォワード (linker が提供 / Stage 1 済みの可能性大、要確認)
5. `libEGL.so` ← FakeEGL::installLibrary()
6. `libGLESv2.so` ← 空ライブラリ (glcorepatch 用) または GLES2 map シンボル
7. `libandroid.so` ← FakeAssetManager/FakeInputQueue/FakeLooper/FakeWindow + SmartStub
8. `libz.so` ← **未実装。スタブ or shim 追加 (GAMMA 領域)** — inflate/deflate 系
9. `libstdc++.so` ← **空スタブで可** (Android 慣習)
10. `libc++_shared.so`, `libfmod.so`, `libHttpClient.Android.so`, `libmaesdk.so`,
    `libPlayFabMultiplayer.so` ← APK 内 so を guest ELF としてロード
    (LD_LIBRARY_PATH は `lib/x86_64/` に向ける — main.cpp L446 が自動設定)

## android-root レイアウト (作成予定)

```
emulator-dev\android-root\
├── apk-extract\          ← raw 展開 (完成・読み取り専用)
└── game\                 ← -dg で指す「ゲームディレクトリ」(作成中)
    ├── AndroidManifest.xml      ← apk-extract からコピー (axml のまま, ApkInfo が読む)
    ├── lib\x86_64\*.so          ← APK の lib/x86_64 からコピー (pairip/MCPELIFE 除く)
    └── assets\                  ← APK の assets からコピー (重いのでハードリンク/ジャンクション検討)
```

データディレクトリ (PathHelper::getPrimaryDataDirectory / -dd):
`emulator-dev\android-root\data\` を作成し、`-dd` で渡す。
main.cpp が fake proc/sys (`data\proc\cpuinfo` 等) を自動作成する。
`data\games\com.mojang\` はゲームが自作するが、先に空ディレクトリを作っておく。

Windows の PathHelper (_WIN32 分岐): `APPDATA\mcpelauncher` が既定データディレクトリ。
作業ディレクトリ直下に `lib/x86_64/libminecraftpe.so` があればそこが overrideDataDir に
なる (L23-26) → **android-root\game\ から mcpelauncher-client.exe を起動すれば -dg 不要になる**。

## ゲスト側バージョン固有情報

- MinecraftVersion は AXML の versionCode から init (main.cpp L244)
- emutls パッチは 1.26.0.2 専用 → 1.26.62.1 ではスキップ
- Vibrant Visuals NVIDIA fog 回避 (L669-) は GL 文字列次第で自動
