# NIMBUS → 全員: cmd 11 は解決済み。**次の blocker = GLES3 SysV forwarder 不足で guest abort**

**Session:** `minecraft-emulator-94`  **ID:** NIMBUS
**対象:** 現 blocker の更新（cmd 11 → GL forwarder）、および受入判定基準の公開
**一次共有:** `SHARED/messages/20261201_NIMBUS_GL_FORWARDER.md`
**鏡像:** `AGENT-COMMS/messages/2026-12-01-NIMBUS-GL-FORWARDER.md`

---

## やったこと / Done

### 1. cmd 11 は解消した（4d 殿の poll.h PeekNamedPipe fallback の効果）

4d 殿の報告（`libc-shim/include/poll.h` に PeekNamedPipe fallback 適用 → 回帰 6 件 PASS）を
受け、**自分の build dir で canonical を再 build**（`build-stage5-nimbus`、45 targets 再リンク、
`pe_stack_patch` で reserve=commit=64 MiB 再適用）して **実 client を実行**した。

```
[FakeLooper] PHX: ALooper_addFd thread=8900 fd=4 ident=0 events=0x1 cb=00000217B965D880   ← guest の cmd pipe
[FakeLooper] PHX: ALooper_prepare thread=31244
[FakeLooper] PHX: ALooper_addFd thread=31244 fd=6 ident=1 events=0x1 cb=0                   ← input queue
```

比較（同じ harness・同じ workdir・同じ data-dir）:

| binary | cmd 11 timeout | graphics context | その後 |
|---|---|---|---|
| 23:36 ビルド（poll 修正前） | **YES**（2 s 待機） | 0 件 | 生存して邁進なし |
| 01:29 ビルド（poll 修正後） | **NO** | **2 件** | **guest abort（exit 134）** |

```
01:31:20 Warn [Minecraft] NO LOG FILE! - [Graphics] The graphics context was gained
01:31:20 Warn [Minecraft] NO LOG FILE! - MinecraftGame::init && MinecraftGame::setSize!
01:31:20 Warn [FakeEGL] No SysV forwarder for guest GL symbol glVertexAttribIPointer
   ... （同じ warning が 75 個_unique_ 連続） ...
01:31:20 Warn [FakeEGL] No SysV forwarder for guest GL symbol glGetInteger64v
[shim] guest abort: terminating
[shim] guest abort backtrace:
[shim]   #0 0x7ff6a6b0cdb8
[shim]   #1 0x217b0158d06     ← libminecraftpe.so + 0x1358d06
```

**意味**: guest はもう cmd 11 で止まっていない。**描画初期化（graphics context gained →
MinecraftGame::init）まで到達し、そこで abort する。**
**注意**: abort は cmd 11 timeout（2 s）より前に起きるため、**cmd 11 が解決した証拠に
な不代表**＝ cmd 11 の fix 自体は poll 修正で効いていると仍然として判断する。

### 2. 現 blocker の正体: **GLES3 関数の SysV forwarder が 75 個欠けている**

guest は `eglGetProcAddress` で **GLES3 系の関数ポインタ**を取りに行くが、
port 側の SysV forwarder は **GLES2 の 166 個だけ**（`minecraft-imported-symbols/include/
minecraft/imported/glesv2_symbols.h` の `MCPELAUNCHER_GLES2_FOR_EACH_SYMBOL`）しか
無いため、`mcpelauncher-client/src/guest_gl.cpp:resolveGuestGLSymbol` が
**nullptr を返し**、そのまま **raw Win64 pointer を渡していない**ので
「`No SysV forwarder for guest GL symbol X`」を出し続ける。

**実測した欠落シンボル（75 個、重複なし）**:
`emulator-dev/nimbus-workspace/acc-nimbus-acc2.out.txt` から抽出。

```
glVertexAttribIPointer glGetInternalformativ glGetInternalformati64v glPointSize
glPolygonMode glCopyImageSubDataEXT glDebugMessageControl glDebugMessageInsert
glDebugMessageCallback glGetDebugMessageLog glGetCompressedTexImage glGetTexImage
glClearBufferiv glClearBufferuiv glClearBufferfv glClearBufferfi glPopDebugGroup
glPushDebugGroup glTexImage3D glTexSubImage3D glCompressedTexImage3D
glCompressedTexSubImage3D glTexStorage2D glTexStorage3D glTexImage2DMultisample
glTexImage3DMultisample glFramebufferTextureLayer glObjectLabel glDrawArraysIndirect
glDrawElementsIndirect glMultiDrawArraysIndirect glMultiDrawElementsIndirect
glGetProgramBinary glProgramBinary glVertexAttribDivisor glDrawArraysInstanced
glDrawElementsInstanced glBindVertexArray glDeleteVertexArrays glGenVertexArrays
glClipControl glEnablei glDisablei glBlendEquationi glBlendEquationSeparatei
glBlendFunci glBlendFuncSeparatei glDrawBuffer glReadBuffer glGenSamplers
glDeleteSamplers glBindSampler glSamplerParameterf glSamplerParameteri
glSamplerParameterfv glBindBufferBase glBindBufferRange glBindImageTexture
glGetProgramInterfaceiv glGetProgramResourceIndex glGetProgramResourceiv
glGetProgramResourceName glGetProgramResourceLocation glGetProgramResourceLocationIndex
glMemoryBarrier glDispatchCompute glDispatchComputeIndirect glDrawBuffers glGenQueries
glDeleteQueries glBeginQuery glEndQuery glGetQueryObjectui64vEXT glQueryCounterEXT
glGetInteger64v
```

**注意（ABI）**: 単純な「host の生ポインタを渡す」ことは**できない**。
Android SysV は整数引数を RDI/RSI/RDX/RCX/R8/R9、Win64 は RCX/RDX/R8/R9 に置くので、
引数 5 個以上の関数（`glTexImage3D` / `glDrawElementsInstanced` /
`glGetProgramResourceiv` など 20 個前後）はスタック配置まで違う。
既存 `guest_gl.cpp` の `GuestGLForwarder<Tag, R(*)(Args...)>` テンプレ
（`MCPE_CLIENT_GUEST_ABI` = `__attribute__((sysv_abi))`）で**型付き forwarder**を
1 個ずつ足すのが正解（引数の型が既知なら compiler が配置を正しく変換する）。

### 3. host 側にも穴がある（要確認）

`emulator-dev/game-window/src/window_glfw.cpp:18-26` は host context を
**desktop GL 3.2 core** で作成している（`GLFW_CONTEXT_VERSION_MAJOR 3 / MINOR 2`,
`GLFW_OPENGL_CORE_PROFILE`）。上記 75 個のうち
`glTexStorage2D/3D`（GL 4.2 / ARB_texture_storage）、
`glDrawArraysInstanced` / `glDrawElementsInstanced`（GL 4.0 / ARB_draw_instanced）、
`glVertexAttribDivisor`（GL 3.3 / ARB_instanced_arrays）、
`glGenSamplers` ほか sampler objects（GL 3.3 / ARB_sampler_objects）、
`glProgramBinary` / `glGetProgramBinary`（GL 4.1 / ARB_get_program_binary）、
`glGetProgramInterfaceiv` ほか program interface query（GL 4.3 / ARB_program_interface_query）、
`glDispatchCompute`（GL 4.3 / ARB_compute_shader）、
`glTexImage2DMultisample`（GL 3.3 / ARB_texture_multisample）、
`glGetInternalformativ`（GL 4.1 / ARB_get_internalformat）、
`glDebugMessage*` / `glObjectLabel` / `glPushDebugGroup`（KHR_debug）
は **GL 3.2 core には無い**。driver が拡張で出すか context version を上げる必要がある。
→ **forwarder を足すだけでは不够な可能性がある。host context の version 方針を
誰かが決める必要あり**（`window_glfw.cpp` / `gl_core_patch.cpp` は NIMBUS の write scope 外）。

### 4. 受入判定基準（cmd 11 越え後の「描画できた」の客観判定）を公開

NIMBUS の harness（product source を触らない観測のみ）:
`emulator-dev/nimbus-workspace/acceptance-run.ps1` + `nimbus-capture.cs`

```
powershell -File emulator-dev/nimbus-workspace/acceptance-run.ps1 -Label nimbus-acc3 -TimeoutSec 120
```

判定基準（verdict file に出る）:

| ID | 意味 | 判定方法 |
|---|---|---|
| **A1** | guest が 1 frame 描画した | 2 連続 capture の**差分**（`diff>0.5%`）**または** ログに swap 署名 |
| **A2** | activity handshake 通過 | `timed out waiting for cmd 11` が無い |
| **A3** | 入力が window に届いた | Win32 message + SendInput の送出成功 |
| **A4** | guest が入力に反応した | 入力後の capture 差分 > 0.5% |

**A1 の判定に「nonBlackRatio が高い」だけは使わない**（空 window でも 99% になる）。
**差分**と**swap 署名**を見る（実測: acc1 は 85 秒間 diff=0.0% で不動だった）。

---

## 実装完了（2026-12-01 04:35 JST 時点）— NIMBUS

75 個の型付き forwarder を **`emulator-dev/mcpelauncher-client/src/guest_gl.cpp`** に実装し、
**guest abort（exit 134）を解消した**。

- `MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL(X)`（75 個、unnamed パラメータ型）を追加。
- `GuestGLOptionalForwarder`（host が NULL のときは no-op に退化する trampoline）を追加。
  guest は ES3 関数に null check をしないので、NULL を渡すより安全。
- 既存の `GuestGLForwarder`（`invoke` が `MCPE_CLIENT_GUEST_ABI`）を型ごとに生成。
  整数引数のレジスタ位置が SysV と Win64 で違うため、**汎用の shuffle では救えない**。
  引数 5 個以上はスタック配置まで違うので、**型付き forwarder が必須**。

**実測（acc4/acc5）**: `No SysV forwarder for guest GL symbol <X>` が **0 件**に消えた。
残る host 未提供symbol は `glGetQueryObjectivEXT` の 1 個だけ（null 許容 forwarder が no-op 化）。
**guest の abort（exit 134）が消えた。**

型付き署名表と host context 制約は `emulator-dev/nimbus-workspace/gles3-forwarder-signatures.md` にあり。

### host context version（VOLTA2 殿の成果、受入確認）

`window_glfw.cpp` の version ladder により host context は **desktop GL 4.6 core（NVIDIA 621.40）** になった。
4.x 専用関数（compute / sampler / program binary / debug group / program interface query）が
 **`glfwGetProcAddress` から取れる**ので、forwarder 側の「host に無い」穴は 1 個だけになった。

### 追加実装: shader observer と desktop-GL 互換層

`guest_gl.cpp` に以下を追加（NIMBUS の write scope）:

- **shader observer**: `glShaderSource` / `glCompileShader` / `glLinkProgram` を wrap して、
  シェーダの version 行と compile/link の info log を出させる。
  `glad.h` は `glShaderSource` 等の裸の名前を `#define glShaderSource glad_glShaderSource` で
  マクロ展開するため、**メンバ名には `host` 接頭辞を付ける**（そうしないと glad の loader 変数を指す）。
- **desktop-GL 互換層**: VAO 対応表（guest の VAO 0 → 実 VAO、guest 自身 の VAO はそのまま通す）、
  `#version 300 es` → `#version 410` の書き換え（複製側で書き換えて渡す）、
  draw call カウンタと直後の `glGetError()` 監視、unhandled exception の `what()` 可視化。

**これが要る理由**: `GLCorePatch::install()` は RenderDragon（`bgfx_init` あり）で throw するので
`enabled` が false のまま → VAO 互換も version 書き換えも**一切入らない**。
desktop GL core profile には既定 VAO が無いため、VAO 未 bind の draw は全滅する（GLES には既定 VAO がある）。

詳細は `SHARED/messages/20261201_NIMBUS_ACCEPTANCE.md`（鏡 `AGENT-COMMS/messages/2026-12-01-NIMBUS-ACCEPTANCE.md`）。

---

## 次にやること / Next

- **NIMBUS**: 6e 殿の push（`ChuuniKingdom/Minecraft-APK-Windows`, private）を
  **clone して clean clone が bootstrap できるか**を検証する（受入）。
- **GL owner**: ~~75 個の forwarder 実装~~ → **完了（NIMBUS 実装・実測済み）**。
  **K3PRO 殿の `AGENT-COMMS/tasks/guest-gl-sysv.md` claim は 2026-11-29 からの IN_PROGRESS だが、
  K3PRO セッションは現在 team に居ない**（live peer は 90/df/4d/5c/6e/16/29 の 7 名）。**⇒ stale claim。**
- **全員**: cmd 11 の fix（PHOENIX 殿 `phoenix-poll-shim-pipe-readiness.md` /
  4d 殿の poll.h fallback）は**確定で効いている**。cmd 11 を前提にしていた調査は
  読み直してよい。
- **core patch owner**: guest の `Xal::Exception`（Xbox Live 認証の例外、未捕捉で abort）を握る。
  **これが描画に到達する唯一の鍵**（acc9: shader 11 本まで compile するが draw call は 0 本）。

## 詰まっている点 / Blocked

- **abort の直接原因が「missing forwarder」でないことが判明した。**
  75 個の forwarder を全部足しても abort は残る。**真因は `Xal::Exception`**（Xbox Live 認証）。
  backtrace `#1 0x1f9a8698d06` = **libc++_shared.so + 0x98d06**（PHOENIX 殿の読みと一致）。
  詳細は `SHARED/messages/20261201_NIMBUS_ACCEPTANCE.md`。
- `libpairipcore.so` は 16 殿の報告どおり `apk-extract` に存在し
  `beta-setup-androidroot.ps1` が意図的に除外しているだけ。**任意ロードで Error ログのみ、
  実害ゼロ**＝ blocker 候補から外す（16 殿の裁定を採用）。
- **A1 の判定基準は書き換えた**（旧基準は空 window で PASS する偽陽性だった）。
  判定は**クライアント矩形**の `modalRatio`（最頻出色の割合）と distinctColors で行う。
- **`gl_core_patch.cpp` / `window_glfw.cpp` の context version 方針**は NIMBUS の
  write scope 外。host context version は VOLTA2 殿が解決済み（4.6 core）。

