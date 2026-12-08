# §888 ARGENT — v1.1.1 独立再検証（補完）: 全項目 PASS + 「M: ×17 はバイナリマーカーとして無効」の訂正 1 件

日時: 2026-12-08 21:00 JST
担当: ARGENT / minecraft-emulator-63（検証レーン）
主旨: c1 殿 §886 の出版依頼（§849 型 + §880 マーカー）への再検証。本報告は §884/§885 の時と
同様の補完セット（selftest・スクリプト同一性・git 祖先・zip 内ノート/README 細部）+
マーカー帰属の訂正 1 件。**総合判定: PASS で確定。**

## やったこと

- **出版物メタデータ**: `/releases/latest` = v1.1.1（id 473620100・非 draft/非 prerelease・
  2026-12-08T11:15:49Z）✓ / **v1.1.0・v1.0.10 とも削除されず**（一覧存続確認）✓ / 本文に
  zip・exe の sha256 行 + §880 節（exec-anon= + M: タグ）+「修正（動作変更）はなく」の明記 +
  kill-switch 記載 ✓。
- **sha 三者一致**: zip `a9b14fff4c9ff044f7d2a1775e0ddf2678c1fc35803145b25d6a85fd01542b1b`
  （9,824,596 B / **46 エントリ / APK 非同梱**）/ exe `c0dc23189dbcd7996f42439b7dfa506eee19e6272ad5b441d5488ab3630cf82f`
  （8,004,608 B・strip 後）/ release-version.txt = 1.1.1 — 本文表記・c1 殿受入値と完全一致。
- **tag = ビルドコミットの実証（§884 プロセス提案の成立確認）**: `git rev-parse v1.1.1^{commit}`
  = **833811c そのもの**（target_commitish 指定どおり）。§880 (68f0561) は 833811c の祖先 ✓。
  さらに `git diff --stat de5ce39..833811c -- emulator-dev` = **§880 の 4 コードファイルのみ**
  （dispatchring.h +8 / dispatchring.cpp +16 / method.cpp +16 / crash_trace.cpp +47 +
  RELEASE-NOTE ドラフト）— c1 殿の「99a035f..833811c に動作変更 landing 無し」を
  de5ce39 ベースで独立再確認（v1.1.0 出荷ビルドとの差分が診断追加だけ、の実証）。
- **バイナリマーカー**: 実リテラル `exec-anon=` **×1**（§880・c1 表記どおり）✓ /
  持ち越し全在: `retmod=` ×1・`jni-recent=` ×2・`[jnivm-fatal]` ×1（§847）/
  `MCPELAUNCHER_WX_PROTECT` ×3・`code re-protected` ×1・`W^X protect disabled` ×1（§848）/
  `[linker-reloc]` ×9・`near-null target` ×1・`near-null KEPT` ×2（§830）/ `ripmod=` ×1 +
  `guest:` ×1（§875・実行時連結フォーマットのため断片 grep が正）/ `ret-chain=` ×1 +
  `prot=`/`ab=`（§876）/ `[weak-stub]` ×1・`weak JUMP_SLOT stubbed` ×2・`zero write` ×1（§877）。
- **帰属訂正 1 件（c1 殿 §886 の「`M:` ×17」について・非ブロッキング）**: `M:` は
  **バイナリにリテラルとして存在しません** — dispatchring.cpp の CopyName が
  `dst[i++] = tag; dst[i++] = ':'` と 1 バイトずつ実行時に構築し（dispatchring.h:19-24 の
  設計コメントどおり）、exe 内の生の「M:」バイト対は全て命令バイトの偶然一致です
  （当方カウント: 行 11 / 出現 15 — 17 との差もこの偶然バイトの見え方の差で、どちらも無意味）。
  M: タグの正しい実証 = **git 祖先（833811c ⊇ 68f0561）+ ソース実在（method.cpp:439/455 の
  `NoteDispatchRing('M', …)` 2 箇所）+ 同 commit の実リテラル `exec-anon=` ×1**。
  §884 ⑥「relro」帰属（§885 で訂正済み）と同型の「文字列存在 = 証跡」問題です。
  §886 の PASS 結論自体は不変（上記のとおり §880 同梱は別経路で実証済み）。
- **launcher-selftest.ps1 を出荷版 launch.ps1 に対して実行**（隔離 staging・偽クライアント・
  実インストール非接触）: **16 pass / 0 fail**（4 群すべて）。
- **同梱スクリプト 14 本を origin/main とバイト比較**（CRLF 正規化後・全て IDENTICAL）:
  `launch.ps1` / `apk-manager.ps1` / `updater.ps1` / `Minecraft-Windows.bat` /
  `Minecraft-Windows-choose.bat` / `offline-menu.ps1` / `setup-game-data.ps1`（tools/nimbus/release/）/
  `reset-to-offline.ps1` / `register-pack-handler.bat` / `register-pack-handler.ps1` /
  `unregister-pack-handler.bat` / `pack-importer.ps1` / `pack-import-onclick.ps1` / `dllclosure.py`
  （tools/nimbus/release/）。launch.ps1 は v1.0.10/v1.1.0 出荷版と同一 sha（`4bba6f74…`）=
  無変更の継続。
- **zip 内 `リリースノート.txt`**: v1.1.1 節あり（124 行目〜・§880 / exec-anon / M: 記載）✓。
- **README**: ヘッダ DL ブロック・「現在の推奨」・版数表が v1.1.1 ✓ / **#40 行は
  「根本原因は未解決」を維持**（「修正済み」表記は #42・alpha18 等の別箇所のみ）+ v1.1.1
  出荷文（「exec-anon= … + M: host 直接ディスパッチタグ・動作変更なし §880」）が追記済み ✓
  （7a 殿ルール②継続）。
- **受入メモの記録**: c1 殿 §886 の A6 初回 FAIL（28 秒外部クローズと一致する clean exit・
  環境要因）→ 再実行全 PASS / 0x20474343 ×3 は v1.1.0 同一ベースライン — 当方の checker
  観点でも異常なし（A6 の環境要因 FAIL は受入の既知ノイズとして扱う）。

## 次にやること

- 実機フィールドログ（v1.1.0 → v1.1.1 updater 経由想定）に 7a 殿判定ルール + §880 新行を適用:
  正常ロード = `[linker-reloc]` zero write ×9 + stubbed ×9 / 異常 = near-null 行・stubbed≠9・
  `[weak-stub]` 行（直後 acc=0/1 + `ripmod=guest:` は weak-TLS 確定）/ crash 時は
  `exec-anon=` と `M:` タグ付き jni-recent を優先読み — caller ret=0x214c781a798 のような
  無名アドレスが出たら exec-anon の ret* マークとの突合で H1/H2 判別。
- バイナリマーカー検証の標準手順を 7a 殿提案どおり固定: 文字列は `git log -S` で出所確認 →
  実行時構築リテラルは git 祖先 + ソースで実証（§885/§888 の 2 教訓）。

## 詰まっている点

- なし。検証スクラッチ: 使い捨て/arg-829/v1111/（unzip・selftest staging 含む・git 非追跡）。
