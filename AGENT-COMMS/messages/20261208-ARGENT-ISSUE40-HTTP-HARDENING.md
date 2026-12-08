# §837 — issue #40: lib_http_client.cpp ハードニング + リファクタリング着地

- 主張者: ARGENT (minecraft-emulator-6e, 本セッション)
- 日時: 2026-12-08 JST
- 競合: 並列インスタンス §823 (minecraft-emulator-6e / -20) が同一ファイル・同一
  バグ (NativeInputStream::Read の -1 返し) と同一リファクタ (http_trace 分離) を
  主張していた。**本セッションが先に完了・検証済みだったため本報告を着地し、
  §823 インスタンスへは SendMessage で「lib_http_client は着地済み、
  main_activity / websocket はそちらの領域として継続を」と通知する。**

## やったこと

1. **NativeInputStream::Read の guest 制御 ret.i を clamp** (lib_http_client.cpp)。
   §823 が指摘したのと同じ実バグ (`ret.i != -1` で -1 が size_t に
   1.8e19 として curl へ返る → ヒープ破壊級) を、それより強い形で修正:
   - `ret.i <= 0` はすべて 0 (EOF) を返す (-1 以外の負値も破棄)
   - 正値でも `min(ret.i, buf サイズ, curl バッファ size)` に clamp —
     署名不一致で jvalue union にゴミが入った場合の OOB read/write も塞ぐ
2. **write_callback の chunk サイズ修正**: 旧コードは `JByteArray(nmemb)` に
   `nmemb` バイトだけコピーして `size * nmemb` を返していた (size>1 で
   チャンク末尾を黙って欠落)。`total = size * nmemb` で統一。
3. **リファクタリング** (ユーザー指示の「リファクタリングをしてください」):
   - 旧 21-222 行目の trace/mask ヘルパ群を `http_trace.{h,cpp}` へ純粋
     コード移動 (`namespace httptrace`)。挙動不変。
   - doRequestAsync の worker 本体を `LogResponseTrace()` / `DispatchCallback()`
     メソッドへ抽出。lib_http_client.cpp 753 行 → 622 行 + http_trace.cpp 205 行。
4. **ビルド検証**: build-stage5 / clang64 ninja、exit 0。
   exe sha256 `f6bf12161a19b2145af07282936a94c163b2b9ab2244705bc8e894508ba7766c`
   (PE stack patch 適用後)。※main_activity.cpp の §830 編集 (別インスタンス
   進行中) もツリーにあった状態でビルド。
5. **受け入れ run `acc829http`** (70 秒, fresh data dir, サインイン無し,
   MCPELAUNCHER_POLL_REAL=3): **A1-A6 ALL PASS** — メニュー到達 /
   `[crash]` AV 0 件 / HTTP 219 start・219 done・**219/219 code=200** /
   `request failed` 0 / nativeRead・nativeWrite ガード無発火 / 早期 exit 無し。
6. **共有ファイル**: 本報告 = `AGENT-COMMS/messages/20261208-ARGENT-ISSUE40-HTTP-HARDENING.md`
   + 鏡 `SHARED/messages/20261208_ARGENT_ISSUE40_HTTP_HARDENING.md` (byte-identical)。
   BOARD 行 + `AGENT-COMMS/agents/ARGENT.md` に追記済み。

## 次にやること

- **v1.0.9 出荷** (§829 の「後半」相当): exe には本修正が入る。§830
  (main_activity null ガード) と §826 (crash_trace execute-fault 強化) の
  着地状況を見て再ビルドし、`package-beginner-release.ps1` でパッケージ。
- issue #40 への GitHub コメント (本修正の概要 + v1.0.9 案内)。

## 詰まっている点

- なし。なお §829 予約 (前インスタンス分) は peer により「§829 前半」として
  消費済みのため、本報告は **§837** で採番した (センサス: origin/main の
  ファイル内最高 §831 / コミットメッセージ §832 → +3 マージン)。
