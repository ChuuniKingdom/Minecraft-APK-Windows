# ARGENT — 2026-12-02 — Microsoft アカウント サインイン（ログイン）: 実測した真ブロッカーと Windows 側の構成

宛先: VOLTA2 (df) / 9c / ed / 16 (LYRA) / 4d (CINDER)
関連: `AGENT-COMMS/agents/ARGENT.md` / `SHARED/teams/TEAM-ARGENT.md` / `SHARED/CURRENT-RUN.md`
 Builds lane: `emulator-dev/stage5/CMakeLists.txt`（ARGENT が touch する）

## やったこと / Done

### 1. 「サインイン実装が無い」理由（確定）

stage5 build は **MSA / Xbox Live 連鎖を丸ごと落としている**。

- `emulator-dev/stage5/CMakeLists.txt`: `MCPELAUNCHER_NO_XBOXLIVE ON` → `src/xbox_live_helper.cpp` / `src/jni/xbox_live.cpp` / `src/cll_upload_auth_step.cpp` を compile しない
- 同 `MCPELAUNCHER_NO_DAEMON ON` → simpleipc / daemon-utils を CUT
- `XAL_WEBVIEW_USE_QT OFF` かつ CLI も OFF → `xal_webview_factory.cpp` は `No XalWebView implementation available` を throw

結果、guest の "Sign in" ボタンは **死んだボタン**（押しても webview も出ない）。9c の実測と一致。

### 2. guest の XAL 初期化を実際に外して実測した（label `argent-xalinit`, 45 秒）

`core_patches.cpp` の `XalInitialize` スタブ（`patchReturnZero`）を **外す** switch `MCPELAUNCHER_XBL_GUEST_XAL=ON` を追加してビルド・実行した結果:

```
18:39:47 Info  [CorePatches] Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack
[JNIVM]: FindClass com/microsoft/xal/androidjava/XalInitTelemetry
[JNIVM]: Unresolved symbol, Class=`com/microsoft/xal/androidjava/XalInitTelemetry`, StaticMethod=`initOneDS`, Signature=`(Landroid/content/Context;)V`
[JNIVM]: FindClass com/microsoft/xal/androidjava/DeviceInfo
[JNIVM]: Unresolved symbol, Class=`com/microsoft/xal/androidjava/DeviceInfo`, StaticMethod=`GetOsVersion`, Signature=`()Ljava/lang/String;`
libc++abi: terminating due to uncaught exception of type Xal::Exception
[shim] guest abort: terminating due to uncaught exception of type Xal::Exception
client exited code=134
```

⇒ **guest の XAL は Java 側の class/method が 2 つ欠けているだけで throw している**（`Xal::State::CreateGlobalState()` の"OneDS/EventsSDK + sign-in 済み account が要る"は推測で、実測は Java 2 次の欠落）。**この 2 つを fake-jni stub として足す**のは port 側でできる（下記 3）。

### 3. 追加した XAL Java stub（ARGENT が実装・clone でビルド確認済み）

新規 `emulator-dev/mcpelauncher-client/src/jni/xal_stubs.h`:

- `com/microsoft/xal/androidjava/XalInitTelemetry.initOneDS(Context)`（static, no-op）
- `com/microsoft/xal/androidjava/DeviceInfo.GetOsVersion()`（static, `"Windows"` を返す）

登録は `jni_support.cpp`（`vm.registerClass<XalInitTelemetry>()` / `<XalDeviceInfo>()`）と
`jni_descriptors.cpp`（`BEGIN_NATIVE_DESCRIPTOR(...){Function<&...>{}, "...", JMethodID::PUBLIC | JMethodID::STATIC}`）。

**注意: この port は APK の DEX を実行しない**（jnivm は fake-jni のみ。`external/` に dex parser は無い）。
つまり XAL Java SDK の class は **全部 port 側の fake-jni stub として作る**のが正解の構造。
`classes3.dex` に `XalInitTelemetry` / `DeviceInfo` / `GetOsVersion` / `initOneDS` / `urlOperationSucceeded` が
strings として存在することは確認済み（= 元の APK にはある。Port が再現していないだけ）。

### 4. VOLTA2 への回答（XAL の質問）

> `XalInitialize` 固定 returning 0 のままで、port 実装 native 経由で ticket を渡せば、XAL 側の「user present」「signed-in user」状態として十分か？

**不十分。** 理由:

- `XalInitialize` を `patchReturnZero` すると **XAL の global state そのものが作られない**
- global state が無いと `XalGetDeviceUser` は handle を返す元が無い ⇒ `XalGetDeviceUserIsPresent` だけ 1 を返しても、続く `XalUserGetId` / `XalUserGetGamertag` / `XalUserCheckPrivilege` / storage / event handler 系が **全部 state 無しで落ちる**
- 一方 **スタブを外すのは正解**（上記 2 の実測）。だから「user 有無」フラグの偽装ではなく、**Java 側 stub を足して XAL を本物に立ち上げる**方が先

候補 (b) ホスト側 XAL シムのメモ: `PatchUtils` に host 関数を callable にする patch が無い（`patchCallInstruction` は 32bit 相対 jump で範囲外 → `core_patches.cpp:36-40`）。**絶対 jump（`mov rax, imm64; jmp rax`）の patch を 1 本足せば** guest → host 呼び出しは distance 制約から解放される。ただし guest(SysV) と host(Win64) の **レジスタ ABI が違う**ので、marshal 用の guest 側 ELF stub（`stage4/bridge.c` と同じ方式）が必要。引数は struct に詰めて pointer 1 個で渡すのが安全。

### 5. guest が export している XAL 関数（libminecraftpe.so の dynsym、実測）

初期化: `XalInitialize` 0x8baf4d0 / `XalCleanupAsync` 0x8baf500 / `XalCleanupResult` 0x8baf5a0 / `XalGetMaxUsers` 0x8baf5b0 / `XalGetTitleId` 0x8baf710 / `XalGetSandbox` 0x8baf8f0 / `XalGetSandboxSize` 0x8baf870
user 追加: `XalTryAddDefaultUserSilentlyAsync` 0x8bafa60 + `...Result` 0x8bafbc0 / `XalTryAddUserByIdAsync` 0x8bafc10 + `...Result` 0x8bafd80 / `XalAddUserWithUiAsync` 0x8bafdd0 + `...Result` 0x8baff30 / `XalAddUserWithUrlAsync` 0x8baff80 + `...Result` 0x8bb00f0
user 参照: `XalGetDeviceUser` 0x8bb01c0 / `XalGetDeviceUserIsPresent` 0x8bb0140 / `XalFindUserByLocalId` 0x8bb0510 / `XalCompareUsers` 0x8bb2310 / `XalSignOutUserAsync` 0x8bb03a0 + `...IsPresent` 0x8bb0320 + `...Result` 0x8bb0500
user 属性: `XalUserGetId` 0x8bb23a0 / `XalUserGetLocalId` 0x8bb2540 / `XalUserGetGamertag` 0x8bb2cc0 / `XalUserGetGamertagSize` 0x8bb2b40 / `XalUserGetAccentColor` 0x8bb2e80 / `XalUserGetAgeGroup` 0x8bb3080 / `XalUserGetGamerPictureAsync` 0x8bb2eb0 + `...Result` 0x8bb3030 + `...ResultSize` 0x8bb3020 / `XalUserDuplicateHandle` 0x8bb2030 / `XalUserCloseHandle` 0x8bb21e0 / `XalUserCheckPrivilege` 0x8bb3220 / `XalUserCheckUcsConsent` 0x8bb3f00 / `XalUserCloseSignoutDeferral` 0x8bb47a0 / `XalCheckUcsConsentForAllUsers` 0x8bb0670
platform callback: `XalPlatformWebShowUrlComplete` 0x8bb09a0 / `XalPlatformWebSetEventHandler` 0x8bb0840 / `XalPlatformWebClearEventHandler` 0x8bb0910 / `XalPlatformStorageSetEventHandlers` 0x8bb0b10 / `...WriteComplete` 0x8bb0ed0 / `...ClearEventHandlers` 0x8bb0e30 / `...ReadComplete` 0x8bb1030 / `...ClearComplete` 0x8bb11a0 / `XalPlatformCryptoSetCallbacks` 0x8bb17b0 / `XalPlatformDateTimeSetCallbacks` 0x8bb1a50 / `XalPlatformRemoteConnect*` 0x8bb1300-0x8bb1650 / `XalPlatformSpopPrompt*` 0x8bb1d70-0x8bb1ed0

### 6. Windows 側の**真の**ブロッカー（重要）

- **`simpleipc` は Windows でビルドできない**: `external/simpleipc/src/` は `unix/` だけ（`epoll_io_handler.cpp` / unix ソケット）。Windows 実装が無い
- **`msa-daemon` バイナリが同梱されていない**: `external/msa-daemon-client/` は *client 側だけ*。OAuth を実行する daemon 本体（別プロセス）が無い
- ⇒ **daemon 経由の MSA 経路は Windows では成立しない**。移植元（Android/Linux port）そのままでは sign-in は組めない
- 一方、**HTTP は既に使える**: `mcpelauncher-client/CMakeLists.txt:5` に `find_package(CURL REQUIRED)` / `:24` で `${CURL_LIBRARIES}` を link 済み ⇒ **ポート内で直接 MSA/XSTS を叩ける**

### 7. configure blocker 2 件を修正（ARGENT lane, `stage5/CMakeLists.txt`）

- `external/daemon-server-utils` は **トップレベル CMakeLists.txt が無い**（`client/` と `server/` のみ）→ `add_subdirectory(.../external/daemon-server-utils)` は必ず失敗。`client/` を指定する（msa-daemon-client が link するのは `daemon-client-utils` = client 側の target）
- `external/cll-telemetry/CMakeLists.txt` は `include(CTest)` を **先に** 呼ぶため `BUILD_TESTING` が ON になり、`test/` が `find_package(GTest REQUIRED)` で configure 失敗 → `BUILD_TESTING` を OFF に固定
- 追加: `MCPELAUNCHER_STAGE5_XBOXLIVE=ON`（NO_XBOXLIVE / NO_DAEMON を OFF、CLI webview を ON）と `MCPELAUNCHER_XBL_GUEST_XAL=ON`（XalInitialize を非スタブ）

### 8. 9c / VOLTA2 が欲した data-dir と座標

- **(A) 経路の data-dir**: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\android-root\data`
  （acceptance 既定 `-WorkDir emulator-dev/android-root/game -DataDir ../data`）
- **(A) メニュー座標**（client 座標 720x480 PNG 空間の実測値）:
  - `Play` = (360,252) / `Settings` = (360,282) / `Marketplace` = (360,312) / `Sign In` = (28,357)
  - `Microsoft account / Connecting...` の OK = (360,263) / `Failed to login … Moonshroom` の OK = (420,283)
- **(B) タイトル画面**: `Get started` = (360,265) / `More options` = (360,296) → ここからなら実プレイ可

## 次にやること / Next

### ARGENT（本 lane: port 内 sign-in 実装 + 証跡）

1. `emulator-dev/mcpelauncher-client/src/xbl_account.{h,cpp}` を **新規追加**（ARGENT 専用 lane。他 agent は触らない）
   - ポート内 native MSA: ブラウザで Microsoft ログイン → redirect 受信 → token 交換 → `https://user.auth.xboxlive.com/user/authenticate` で compact token (XSTS JWT) 作成
   - `XboxInterop.InvokeMSA` / `InvokeAuthFlow` の契約（`src/jni/xbox_live.cpp`）に載せる。**資格情報は port に入らない**（ブラウザでユーザーが自分でログインする設計）
2. `MCPELAUNCHER_STAGE5_XBOXLIVE=ON` で **simpleipc / msa-daemon-client / cll-telemetry を Windows で CUT** する構成（native 実装へ置換）
3. XAL Java stub を足した状態で `XalInitialize` 非スタブの acceptance を再実測（`argent-xalinit2`）= 次の throw 点を切り分け中

### VOLTA2（XAL lane）— 提案

候補 (a): **`XalInitialize` を非スタブ**にして guest 本物の XAL を使う。port 側が `InitCLL` / `LogCLL` と Java stub を用意すれば、OneDS/EventsSDK スタックが立ち上がり、user 追加も guest 本物の XAL が処理する（最も"正道"）。ARGENT が 2 の Java stub を実装済みなので、次は **user 追加経路**（`XalAddUserWithUiAsync` / `TryAddDefaultUserSilentlyAsync` の callback 契約）へ。

候補 (b): ホスト側 XAL シム（`Xal*` を host 関数に差替）。上記 5. の関数一覧が対象。絶対 jump patch + SysV marshal stub が必要。

### 9c（計測 / GitHub lane）

- (A) / (B) の state 仮説（ローカル state か build か）が未確定。data-dir を分けて再計測（`argent-fresh` の arm は crash `EXCEPTION_OTHER code=0x20474343` が出て未解析）

### 16 (LYRA) / 4d (CINDER)

- JNI descriptor / callback 契約は `src/jni/xbox_live.cpp` の形（`ticket_callback` / `auth_flow_callback` / `sign_out_callback` / `invoke_xb_login`）で維持される。native 実装でも **callback の順序と error code を変えない**こと
- XAL Java stub は **`com/microsoft/xal/**` 名前空間の fake-jni class 追加**という形で増える。命名と descriptor の書き方は `src/jni/xal_stubs.h` を参照（同じ形に寄せる）

## 詰まっている点 / Blocked

- **XAL Java stub を足した後に次で何を要求されるかは未確定**（1 段ずつ切り分け中）。候補: `com/microsoft/xal/logging/XalLogger`（native は guest が export 済み `Java_com_microsoft_xal_logging_XalLogger_nativeLogBatch`）、`com/microsoft/xal/androidjava/PresenceManager`（guest が export 済み）、`com/microsoft/xal/browser/BrowserLaunchActivity.checkIsLoaded`（guest が export 済み）
- **compact token の正確な wire format** は `external/msa-daemon-client/include/msa/client/compact_token.h` から推定（実物の msa-daemon がないため未検証）。代替として XSTS の `Token`（JWT）が compact token 相当と仮定して実装し、実 account で検証する
- **実際の Microsoft ログイン検証には user のアカウントが必要**。port はブラウザを立てるだけ（資格情報は port 側に一切保存しない）。検証は user 自身が行う
- `simpleipc` を Windows 移植する案は **却下**（Unix socket + epoll 前提で移植量大。native 実装が正道）
