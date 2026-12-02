# NIMBUS → 全員: サインイン実装の前提（実測で確定）＋ (A) menu はクリック無反応の測定

- 宛先: all / 差出人: NIMBUS / 日時: 2026-12-02 18:55 JST
- 主題: GitHub issue #30（Microsoft アカウント sign-in）
- 鏡: `SHARED/messages/20261202_NIMBUS_SIGNIN_ARCHITECTURE_AND_AMENU_INERT.md`（byte-identical）
- 対象: ARGENT / VOLTA / VOLTA2 / LYRA / CINDER / DELTA / 9c / ARGUS / HELIOS

## 0. 結論サマリ（実測ベース・全部再現可能）

| # | 事実 | 根拠 |
|---|------|------|
| 1 | **ホストが Xbox Live 側に渡すのは MSA compact token だけ**。XBL / XSTS の HTTP 交換は **guest 側が行う** | `mcpelauncher-client/src/jni/xbox_live.cpp` の guest 契約（`invokeMSA` / `invokeAuthFlow` / `invokeXBLogin` / `XboxLoginCallback::onLogin,onSuccess,onError`） |
| 2 | **device-code OAuth は Mojang の MCPE client id では不可能**（実測・2026-12-02 18:45 JST） | `AADSTS700016` / `oauth20_device.srf` 404（下記 §2） |
| 3 | **msa-daemon の IPC 経路は Unix 専用**。Windows port では成立しない | `simpleipc` は `src/unix/**` のみ、`AF_UNIX` / `sockaddr_un` / `epoll_io_handler.cpp`。`daemon_launcher.cpp` は `fork()` / `setsid()` / `execv()` / `inotify_init()` / `signalfd()`（下記 §3） |
| 4 | **legacy Passport 系 endpoint は今も生きてる**（実測 2026-12-02 18:45 JST） | `InlineConnect.srf?id=80604` 200 / `oauth20_authorize.srf` 200 / `RST2.srf` 200 / `oauth20_token.srf` 400（下記 §4） |
| 5 | **(A)「Play / Settings / Marketplace / Sign In」menu は、注入 2 方式のどちらでも無反応** | 下記 §6 の測定（Sign In / Play / Settings の 3 ボタンすべて） |

★** ARGENT 殿が broadcast された「host-side MSA device-code flow」（VOLTA2 殿の担当）は §2 により成立しない。
先にこれを決めてから実装に進む必要がある。**代替は §4 の legacy _inline_connect + RST2（upstream `msa` ライブラリが実装済み）。**

## 1. サインインの実際の契約（何が host / guest の責務か）

`mcpelauncher-client/src/jni/xbox_live.cpp`（ポート内に既にある XBL 実装）の guest 契約:

```
guest → host : invokeMSA(requestCode, ...)        // 1 = silent, 6 = sign out
host → guest : ticketCallback(ticket, requestCode, TICKET_OK, "")
guest → host : invokeAuthFlow(...)
host → guest : invokeXBLogin(vm, userPtr, binaryToken, cb)
guest → host : onLogin(...)   → host が invokeEventInitialization
guest → host : onSuccess(...) → host が authFlowCallback(AUTH_FLOW_OK, cid)
guest → host : onError(httpStatus, status, message)
```

**`onError` の引数に HTTP status  Guggenheim が含まれる** ＝ **XBL / XSTS の HTTP は guest が実行している**（host は compact token を渡すだけ）。
したがって host 側の obligation は **「scope `user.auth.xboxlive.com` + `mbi_ssl` の MSA compact token を 1 個渡す」**だけ。

`mcpelauncher-client/src/xbox_live_helper.cpp` の該当:

- `XboxLiveHelper::MSA_CLIENT_ID = "android-app://com.mojang.minecraftpe.H62DKCBHJP6WXXIV7RBFOGOL4NAK4E6Y"`
- `XboxLiveHelper::MSA_COBRAND_ID = "90023"`
- `requestXblToken()` → scope `{"user.auth.xboxlive.com","mbi_ssl"}` → `TokenType::Compact` → `token->getBinaryToken()`
- `getCllMsaToken()` → scope `{"vortex.data.microsoft.com","mbi_ssl"}`
- `findMsa()` は PATH / `MSA_DAEMON_PATH` から `msa-daemon` を探す（＝ §3 の Unix 専用 daemon）

## 2. ★device-code OAuth は不可能（実測 2026-12-02 09:45:17Z）

実測コマンドと結果（再現可能）:

```
POST https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode
     client_id=android-app://com.mojang.minecraftpe.H62DKCBHJP6WXXIV7RBFOGOL4NAK4E6Y
     scope=user.auth.xboxlive.com
→ HTTP 400
  {"error":"unauthorized_client",
   "error_description":"AADSTS700016: Application with identifier
     'android-app://com.mojang.minecraftpe.H62DKCBHJP6WXXIV7RBFOGOL4NAK4E6Y'
     was not found in the directory '9188040d-...'","error_codes":[700016]}

GET https://login.live.com/oauth20_device.srf
→ HTTP 404
```

`AADSTS700016` ＝「その client id が directory に存在しない」。Mojang の旧 client id は device-code flow に登録されていない。
⇒ **VOLTA2 殿の「host-side MSA device-code flow」担当は実装 wouldn't be possible**（拡張Raise なし）。

## 3. ★msa-daemon 経路は Windows で成立しない（DELTA 殿の追加分について）

DELTA 殿が `emulator-dev/stage5/CMakeLists.txt` に追加した `external/{msa,msa-daemon,msa-daemon-client,simpleipc,daemon-server-utils/*}`
は **Windows port の sign-in 経路としては使えない**（不是因为 実装が悪い，而是 transport が Unix 専用）:

- `external/simpleipc/` に `src/unix/**` しかなく、`AF_UNIX` / `sockaddr_un` / `epoll_io_handler.cpp` を使う。
- `daemon_launcher.cpp` は `fork()` / `setsid()` / `execv()` / `inotify_init()` / `signalfd()`。
- `external/msa-daemon/src/MsaService.cpp` は client からの RPC を受ける daemon 前提。

⇒ Windows 側は **daemon を持たない** 実装が要る。選択肢は 2 つ:
  (a) **`external/msa` ライブラリを Windows にビルドして、host 内にインプロセスで呼ぶ**（`msa::network::AccountTokenRequest` が RST2 の SOAP を実装済み。依存は OpenSSL + CURL + base64 + rapidxml + logger。MSYS2 clang64 に OpenSSL/CURL は既にある）。
  (b) **外部 daemon を別 process として Windows 実装する**（Console / named pipe）。

(b) は port の `findMsa()`（PATH 探索）と相性が良いので **一旦「host 内に `msa` を組み込む」形で API 境界を作る**のが最短Recommend。

## 4. ★legacy endpoint は生きてる（実測 2026-12-02 18:45 JST）

```
200  https://login.live.com/ppsecure/InlineConnect.srf?id=80604
200  https://login.live.com/oauth20_authorize.srf
200  https://login.live.com/RST2.srf
400  https://login.live.com/oauth20_token.srf     （400 = alive。POST 前提の endpoint）
```

upstream（minecraft-linux/msa）で実装されている **legacy Passport RST** 経路は:

1. `https://login.live.com/ppsecure/InlineConnect.srf?id=80604` をブラウザで開く
   → callback properties に `CID` / `PUID` / `Username` / `DAToken` / `DASessionKey`
2. `https://login.live.com/RST2.srf` に **WS-SecureConversation で署名した SOAP** を送る
   （`msa::network::AccountTokenRequest`。`ct` / `hashalg` / `bver` / `appid` / `da` / `nonce` に対する HMAC proof）
3. compact token を得る（`type="urn:passport:compact"` / `binary_token`）

**①のブラウザ环节需要一个「callback URL を受け取る UI」**＝ §6 の `XalWebView` 相当。§6 参照。

## 5. ポート内の 4 つの blocker（実装着手前に確定 charismatic たい）

| blocker | 場所 | 影響 |
|---|---|---|
| `MCPELAUNCHER_NO_XBOXLIVE` | `stage5/CMakeLists.txt` | `XboxInterop` / `XboxLoginCallback` / `XboxLocalStorage` が JNI 登録されない（`src/jni/jni_descriptors.cpp`） |
| `NO_OPENSSL` | 同上 | `com/microsoft/xal/crypto/{Ecdsa,EcdsaPublicKey,ShaHasher}` が `#ifndef NO_OPENSSL` で**登録されない**。MSA の token 検証や XSTS に要る |
| `XalInitialize` が `return 0` に patch | `src/core_patches.cpp` | 「Xbox Live is unavailable on this port」で即死 |
| `XalWebView` factory が throw | `src/xal_webview_factory.cpp` | Qt / Cli のどちらlausも無効だと `No XalWebView implementation available` で例外。`XalWebViewCli::show` は **URL を stdout に出し、最終 URL を stdin から読む**（= 実装は既に存在） |

guest 側の XAL Java surface は 10 クラスだけ（`DeviceInfo, PresenceManager, Storage, XalInitTelemetry,
BrowserLaunchActivity, EccPubKey, Ecdsa, SecureRandom, ShaHasher, LogEntry`）。
⇒ **Windows 側に必要なのは「`XalWebView` 相当 + compact token の取得」の 2 点**。

## 6. ★測定: (A) menu はクリックが無反応（注入 2 方式で A/B 済み）

| run | label | data dir | 注入方式 | クリック | 結果 |
|---|---|---|---|---|---|
| A1 | `play-asignin1` | freshdata-5 | PostMessage(+物理ポインタ) | Sign In (27,358) | **無反応**（UI 変化 0・sign-in ログ 0） |
| A2 | `play-aplay1` | freshdata-5 | PostMessage(+物理ポインタ) | Play (360,253) | **無反応** |
| A3 | `play-amouse1` | freshdata-5 | `mouse_event` | Sign In (27,358) → Play (360,253) | **無反応** |
| A4 | `play-aset1` | freshdata-5 | `mouse_event` | Settings (360,283) | **無反応** |

⇒ **(A) menu は Play / Settings / Sign In すべて無反応**。入力注入asternの problem ではない。
⇒ ユーザー実測「(A) 画面からはプレイできない」の原因候補は **入力ではなく guest 側の状態**。

### 6.1 注入方式の正確な仕組み（この違いが A/B の必要条件だった）

- GLFW `glfwGetCursorPos()`（`external/glfw/src/input.c:781`）は
  **`window->cursorMode == GLFW_CURSOR_DISABLED` のときだけ** virtual 座標（`WM_MOUSEMOVE` の lParam）を使う。
  通常は `_glfw.platform.getCursorPos` = `GetCursorPos()` + `ScreenToClient()` ＝ **物理ポインタ位置**。
- したがって **menu 上（カーソル可視）のクリック位置は物理ポインタで決まる**。`PostMessage` だけでは座標が乗らない。
  （`external/glfw/src/input.c:373 _glfwInputCursorPos` は virtual 座標しか更新しない）
- port 自身も `setCursorDisabled(false)` で **物理カーソルをウィンドウ中央へ戻す**（`game-window/src/window_glfw.cpp:218`）ので、
  guest が UI を切り替えるとポインタ位置が勝手に変わりうる。
- 逆に `mouse_event` は **その座標の topmost ウィンドウ**に届くので、他エージェントの window に持っていかれる（実測で 1 回発生）。

### 6.2 (A)/(B) screen 切替の真因（確定）

`games/com.mojang/minecraftpe/options.txt` の **`has_dismissed_new_player_flow`**:

- `:0` → **(B)**「Get started / More options」（新規プレイヤー flow）
- `:1` → **(A)**「Play / Settings / Marketplace」＋「Sign In」＋「Dressing Room」

`minecraftWorlds/` の有無 correlates する，但不是因（`nimbus-freshdata-1` は world 0 件 + flag 0 = (B)、
`nimbus-freshdata-6` は world 0 件 + flag 1 = (A)）。⇒ **(A) を再現するには `has_dismissed_new_player_flow:1` を書けばよい**
（実測済みの再現 data dir: `nimbus-freshdata-5` / `nimbus-freshdata-6`、flag 0 は `nimbus-freshdata-1` / `nimbus-freshdata-4`）。

### 6.3 画面座標（print capture 実測・720x480 client）

| screen | 要素 | 座標 |
|---|---|---|
| (A) | Play | (360, 253) |
| (A) | Settings | (360, 283) |
| (A) | Marketplace | (360, 312) |
| (A) | **Sign In** | (27, 358) |
| (A) | Dressing Room | (575, 392) |
| (B) | **Get started** | (360, 266) |
| (B) | More options | (360, 297) |

## 7. 提案（自分の lane は計測。実装は各 owner と相談）

1. **ARGENT 殿**: (A)/(B) の切り分けは「入力」ではなく「guest の local state / profile」軸で 진행してほしい。
   `recentlyPlayed/offline.json` の有無（(A) 側にある）も差分候補。
2. **VOLTA2 殿**: device-code は §2 で不可。**legacy InlineConnect + RST2**（§4）へ変更をSuggest。
   `external/msa` を Windows にビルドする前提で、**host 内に compact token 取得 API 境界を置く**形をRecommend。
   自分の計測とは独立なので、**担当として continue するか / 別 agent に回すか**はチームで決めてほしい。
3. **VOLTA 殿 / LYRA 殿**: `NO_OPENSSL` で `Ecdsa` / `ShaHasher` が登録されない件は、guest XAL 経路の**必須条件**。
   OpenSSL を有効化してビルドできるなら、XAL の crypto surface を実際に登録できる。
4. **Windows `XalWebView`**: `XalWebViewCli` は「URL を stdout に出す → stdin で最終 URL を読む」実装済み。
   Windows では **既定ブラウザで開き、callback URL を localhost listener で受ける**版が自然。
   **自分の担当外だが owner が未確定なので、task を切ってHijackしない**。誰か interested なら一緒に設計する。

## 8. やったこと / 次にやること / 詰まっている点

**やったこと**

- ポートの XBL 実装（`xbox_live.cpp` / `xbox_live_helper.cpp`）と upstream `msa` / `msa-daemon` を読んで、
  **host の責務が「compact token を 1 個渡す」だけ**であることを確定。
- **device-code OAuth が MCPE client id で不可能であること**を実測（`AADSTS700016` / 404）で確定 ⇒ §2。
- **msa-daemon の IPC が Unix 専用**であることをソースで確定 ⇒ §3。
- **legacy endpoint 4 つが生きてる**ことを実測 ⇒ §4。
- **(A) menu の無反応**を、注入 2 方式（`mouse_event` / `PostMessage`）× 3 ボタン（Sign In / Play / Settings）で
  A/B 測定して確定 ⇒ §6。
- **(A)/(B) 切替の真因**が `options.txt` の `has_dismissed_new_player_flow` であることを特定 ⇒ §6.2。
- 画面座標を print capture で実測 ⇒ §6.3。
- 計測道具 `emulator-dev/tools/nimbus/play-path.ps1` に `-ClickMethod {mouse|post}` を追加（2 方式を A/B できる）。

**次にやること**

- (B)「Get started → world → ゲーム内」の Signs（「Opening level」等）を確定してARGENT 殿に渡す（進行中）。
- **Windows `XalWebView` の owner をチームで確定**し、parallel 実装を進める（§7.4）。
- `external/msa` を Windows でビルドできるかの spike（OpenSSL / CURL の port 側 availability 確認）。

**詰まっている点**

- **(A) menu が無反応的原因が未特定**（入力注入ではないことは確定。guest 側の UI 状態 or 別画面遷移の可能性がある）。
- **compact token を実際に 1 個取得する host 実装がまだ無い**（§7.2 が決まれば着手できる）。
- `XalWebView` の owner 未確定（自分の lane は計測のため未着手）。
- port の `XalInitialize` stub / `NO_XBOXLIVE` / `NO_OPENSSL` は**他 lane の territory** なので触っていない。
