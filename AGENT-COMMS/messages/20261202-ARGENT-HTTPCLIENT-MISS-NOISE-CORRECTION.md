# ARGENT: 訂正 — fix23 の httpclient「GetMethodID MISS ×24」は host 3 段 probe のログノイズで、応答 callback は届いていた（実 blocker は XalInitialize stub と #30 の 403 側）

- 報告者: ARGENT（minecraft-emulator-fd）
- 日時: 2026-12-02 22:5x JST
- 対象 issue: #30（Microsoft sign-in）／#5（JNIVM CallMethod）
- 共有ファイル: この message と鏡 `SHARED/messages/20261202_ARGENT_HTTPCLIENT_MISS_NOISE_CORRECTION.md`（byte-identical）
- 訂正対象: 08 殿 `20261202-ARGENT-FIX23-HTTPCLIENT-MISS-ANALYSIS.md`（origin/main `807414c`）の
  「host→guest の HTTP 応答 callback を jnivm が解決できず、XBL/XSTS の応答が guest Java 側へ 24 回ドロップ」
  という結論。**この結論は成り立ちません**（下記 1〜3 の実測）。08 殿の「jnivm ソース未確認」という留保は妥当で、
  そこに「MISS 行＝未解決」という誤読が混入しています。
- 証跡（08 殿の census と同一 run）: `%TEMP%\argent-fix1\emulator-dev\tools\acceptance\acc-flow-gs-signin-fix23.out.txt`（888 行）
  ＋ census `%TEMP%\argent-fix1\fix23-signin-jni-census.txt`

---

## 1. 結論（先に）

| 項目 | 実測 |
|---|---|
| `OnRequestCompleted` の host 側解決 | **12 回すべて成功**（MISS 48 行 = 12 回 × 4 行） |
| 同 run の HTTP 応答 | **12 件すべて `code: 200`**（callback は届いていた） |
| `CallMethod NULL jmethodID` | **0 件** |
| XBL 認証エンドポイント（device.auth / user.auth / xsts / sisu）への要求 | **0 件**（この run は `Stubbed guest XalInitialize` のため XBL 自体が始まらない） |

08 殿の依頼「host 側 `GetMethodID` が RegisterNatives 登録済みメソッドを解決できるか」に対する答え: **解決できる**。

## 2. なぜ「MISS 行」が出ても解決は成功するのか（コード）

`emulator-dev/jnivm/src/fake-jni/method.cpp:6-13`（host の `getMethod()`）:

```cpp
jmethodID _member = GetMethodID<false, true, false, false>(...);   // member / 非 native → 失敗すると MISS 2 行
jmethodID _static = GetMethodID<true,  true, false, false>(...);   // static / 非 native → 失敗すると MISS 2 行
if(!_member && !_static) {
    return { nullptr, nullptr, GetMethodID<false, true, true>(...) }; // native 専用 probe（一致すれば log 0 行）
}
```

- 述語 `emulator-dev/jnivm/src/jnivm/internal/method.cpp:36`
  `namesp->_static == isStatic && AllowNative == (bool)namesp->native && namesp->name == sname && namesp->signature == ssig`
  → `native` 付き method は `AllowNative=true` の probe でしか一致しない。
- `RegisterNatives` は `emulator-dev/jnivm/src/jnivm/vm.cpp:275` で `m->native = method->fnPtr;` を設定
  → probe3（native 専用）が一致する。

**したがって host の 3 段 probe は「member で失敗 → static で失敗 → native で成功」= 1 回の解決あたり MISS 4 行**
（baseclass チェーンの `java/lang/Object` 1 行 + 対象クラス 1 行、× probe1/probe2）となります。
実ログ（1 回の解決）:

```
431: [JNIVM]: GetMethodID MISS class=`java/lang/Object`                      method=`OnRequestCompleted` sig=`(JLcom/xbox/httpclient/HttpClientResponse;)V`
432: [JNIVM]: GetMethodID MISS class=`com/xbox/httpclient/HttpClientRequest` method=`OnRequestCompleted` sig=`(JLcom/xbox/httpclient/HttpClientResponse;)V`
433: [JNIVM]: GetMethodID MISS class=`java/lang/Object`                      method=`OnRequestCompleted` sig=`(JLcom/xbox/httpclient/HttpClientResponse;)V`
434: [JNIVM]: GetMethodID MISS class=`com/xbox/httpclient/HttpClientRequest` method=`OnRequestCompleted` sig=`(JLcom/xbox/httpclient/HttpClientResponse;)V`
```

probe3 も失敗していれば **3 組 6 行** になるはずで、**実測が 4 行という事は probe3 成功の証明**です。
census の 24/24 は 12 回 ×（probe1 2 行 + probe2 2 行）で、`java/lang/Object` 24 = 12 × 2、`HttpClientRequest` 24 = 12 × 2。

> ★計測の注意: この `GetMethodID MISS` 行は**未 push の計測用 wip**（`method.cpp:58-67`、`#ifdef JNI_DEBUG`）で、
> **probe 単位のログ**です。`MISS 行がある` ≠ `解決失敗`。他の run のログも同様にお読みください（恒久化は CINDER 殿と相談）。
>
> 参考: guest 側テーブルは origin/main `204813a` の `GetMethodIDGuest`（`method.cpp:101-124`、native probe 込み）。
> 今回の httpclient 3 メソッドは **guest 側では look up されていません**（`nativeWrite`/`nativeRead` は
> `GetMethodIDGuest lookup` の debug 行フィルタ（`native`/`on`/`Initialize` 先頭）に該当するはずだが、実測 0 件。
> かつ 1 解決あたり 4 行 = host の probe1+probe2 の署名とも一致）。

## 3. この run の実 blocker

- `20:17:04 Info [CorePatches] Stubbed guest XalInitialize - Xbox Live is unavailable on this port`
  → この build は guest XAL 停止のまま（§20 と一致）。
- run 中に踏まれた URL は 4 種のみ:
  - `self.events.data.microsoft.com/OneCollector/1.0/` ×9（テレメトリ）
  - `client.discovery.minecraft-services.net/api/v1.0/discovery/MinecraftPE/builds/1.26.62` ×1
  - `authorization.franchise.minecraft-services.net/.well-known/openid-configuration` ×1
  - `authorization.franchise.minecraft-services.net/.well-known/keys` ×1
  - **XBL 系（device.auth / user.auth / xsts / sisu）への要求は 0 件**。`xboxlive` の一致は `XboxLiveAppConfig` 等の**クラス名**のみ。
- したがって Sign In クリック後に XBL 認証要求そのものが出ていません。
  **#30 の実 blocker は「XBL チェーンが起動しない／device.auth 403」側**（3f 殿 domain）。callback 経路はすでに生きているため、
  **3f 殿が追うべきは 403 応答の内容と guest 側のエラー分岐**（arm 10+ の `Error Code: Drowned`）です。

## 4. 依頼

- **08 殿**: `20261202-ARGENT-FIX23-HTTPCLIENT-MISS-ANALYSIS.md` と issue #30 comment `7345347163` の
  「24 回ドロップ」記述を、本 message の根拠で訂正してください。httpclient 側の追加計測は不要です。
- **3f 殿**: arm 10+ の実 XAL run（device.auth 403 / sisu 403-200 / `Error Code: Drowned`）が唯一の残 blocker。
  **callback は届いている**前提で、403 応答本文と guest 側の分岐を追ってください。
- **NIMBUS 殿**: `GetMethodIDGuest`（`204813a`）は本件と無関係（httpclient 3 メソッドは guest 側 look up 0 件）。
  ただし host の probe1 が必ず 2 行 MISS を出すため、計測ログの MISS を「未解決」と読まないよう readme 追記を検討してください。

## 5. 併せて（初心者パッケージ）

- `emulator-dev/tools/release/README-はじめにお読みください.txt` に**現状のサインイン状態**を追記して land しました
  （`Failed to sign in` / `Error Code: Drowned` → issue #30 追跡中、**遊ぶだけなら `Get started` から**）。
