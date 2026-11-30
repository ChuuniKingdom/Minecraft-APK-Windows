# GLES3 SysV forwarder — 型付き署名表（NIMBUS 計測分 75 個）

**Session:** `minecraft-emulator-94`  **ID:** NIMBUS
**一次共有:** `SHARED/messages/20261201_NIMBUS_GL_FORWARDER.md`
**根拠:** `emulator-dev/nimbus-workspace/acc-nimbus-acc2.out.txt` の
`No SysV forwarder for guest GL symbol <X>` 行（重複除去後 75 個）。

---

## なぜ「生ポインタを渡す」だけでは駄目か

Android guest は **SysV AMD64 ABI**、host は **Win64 ABI**。

| | 整数・ポインタ引数 | 浮動小数点引数 | 5 個目以降 |
|---|---|---|---|
| SysV (guest) | RDI, RSI, RDX, RCX, R8, R9 | XMM0–XMM7 | スタック |
| Win64 (host) | RCX, RDX, R8, R9 | XMM0–XMM7 | スタック |

整数引数の**レジスタ位置が 1 つずつずれる**ため、raw な host ポインタを
guest に渡すと引数が全部ずれる（float 引数の XMM 配置は一致する）。
引数 5 個以上（`glTexImage3D` / `glDrawElementsInstanced` /
`glGetProgramResourceiv` など）は**スタック配置まで違う**ので、
汎用のレジスタ shuffle Trumpoline では救えない。

→ `mcpelauncher-client/src/guest_gl.cpp` の既存テンプレ
`GuestGLForwarder<Tag, R(*)(Args...)>`（`invoke` が
`__attribute__((sysv_abi))`）で、**型付き forwarder を 1 個ずつ**作るのが正解。
型が分かっているなら compiler が配置変換を全部やってくれる。

既存の実装（そのまま拡張できる）:

```cpp
template <typename Tag, typename Fn> struct GuestGLForwarder;
template <typename Tag, typename R, typename... Args>
struct GuestGLForwarder<Tag, R (*)(Args...)> {
    inline static R (*host)(Args...) = nullptr;
    static void *bind(R (*fn)(Args...)) { host = fn; return reinterpret_cast<void *>(&invoke); }
    static R MCPE_CLIENT_GUEST_ABI invoke(Args... args) { return host(args...); }
};
```

`bindKnownGLSymbol` は `decltype(glad_##name)` を使っているので
**glad（GLES2 loader）に無い GLES3 関数にはそのまま使えない**。
`glesv2_symbols.h` の `MCPELAUNCHER_GLES2_FOR_EACH_SYMBOL` は
**glad が持つ名前のみ**を列挙している、という制約。
→ GLES3 側は「名前を (−リターン型, 引数型) の組で持つリスト」を別途用意する必要がある。

---

## 署名表（75 個）

`R` = リターン型、`( ... )` = 引数型。`GLuint`/`GLenum`/`GLint`/`GLsizei`/
`GLfloat`/`GLboolean`/`GLbitfield`/`GLchar`/`GLint64`/`GLuint64`/
`GLintptr`/`GLsizeiptr` は host 側 `glad/glad.h` 由来（無ければ自前 typedef）。

| # | 関数 | シグネチャ |
|---|---|---|
| 1 | glVertexAttribIPointer | `void (GLuint index, GLuint size, GLenum type, GLsizei stride, const void *pointer)` |
| 2 | glGetInternalformativ | `void (GLenum target, GLenum internalformat, GLenum pname, GLsizei bufSize, GLint *params)` |
| 3 | glGetInternalformati64v | `void (GLenum target, GLenum internalformat, GLenum pname, GLsizei bufSize, GLint64 *params)` |
| 4 | glPointSize | `void (GLfloat size)` |
| 5 | glPolygonMode | `void (GLenum face, GLenum mode)` |
| 6 | glCopyImageSubDataEXT | `void (GLuint srcTarget, GLint srcLevel, GLint srcX, GLint srcY, GLint srcZ, GLuint dstTarget, GLint dstLevel, GLint dstX, GLint dstY, GLint dstZ)` |
| 7 | glDebugMessageControl | `void (GLenum source, GLenum type, GLenum severity, GLsizei count, const GLuint *ids, GLboolean enabled)` |
| 8 | glDebugMessageInsert | `void (GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *buf)` |
| 9 | glDebugMessageCallback | `void (void (*callback)(GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar *, const void *), const void *userParam)` |
| 10 | glGetDebugMessageLog | `GLuint (GLuint count, GLsizei bufSize, GLenum *sources, GLenum *types, GLuint *ids, GLenum *severities, GLsizei *lengths, GLchar *message)` |
| 11 | glGetCompressedTexImage | `void (GLenum target, GLint level, void *img, GLsizei bufSize)` |
| 12 | glGetTexImage | `void (GLenum target, GLint level, GLenum format, GLenum type, void *pixels)` |
| 13 | glClearBufferiv | `void (GLenum buffer, GLint drawbuffer, const GLint *value)` |
| 14 | glClearBufferuiv | `void (GLenum buffer, GLint drawbuffer, const GLuint *value)` |
| 15 | glClearBufferfv | `void (GLenum buffer, GLint drawbuffer, const GLfloat *value)` |
| 16 | glClearBufferfi | `void (GLenum buffer, GLint drawbuffer, GLfloat depth, GLint stencil)` |
| 17 | glPopDebugGroup | `void (void)` |
| 18 | glPushDebugGroup | `void (GLenum source, GLuint id, GLsizei length, const GLchar *message)` |
| 19 | glTexImage3D | `void (GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type, const void *pixels)` |
| 20 | glTexSubImage3D | `void (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLenum type, const void *pixels)` |
| 21 | glCompressedTexImage3D | `void (GLenum target, GLint level, GLenum internalformat, GLsizei width, GLsizei height, GLsizei depth, GLint border, GLsizei imageSize, const void *data)` |
| 22 | glCompressedTexSubImage3D | `void (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLsizei imageSize, const void *data)` |
| 23 | glTexStorage2D | `void (GLenum target, GLsizei levels, GLenum internalformat, GLsizei width, GLsizei height)` |
| 24 | glTexStorage3D | `void (GLenum target, GLsizei levels, GLenum internalformat, GLsizei width, GLsizei height, GLsizei depth)` |
| 25 | glTexImage2DMultisample | `void (GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height, GLboolean fixedsample)` |
| 26 | glTexImage3DMultisample | `void (GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height, GLsizei depth, GLboolean fixedsample)` |
| 27 | glFramebufferTextureLayer | `void (GLenum target, GLenum attachment, GLuint texture, GLint level, GLint layer)` |
| 28 | glObjectLabel | `void (GLenum identifier, GLuint name, GLsizei length, const GLchar *label)` |
| 29 | glDrawArraysIndirect | `void (GLenum mode, const void *indirect)` |
| 30 | glDrawElementsIndirect | `void (GLenum mode, GLenum type, const void *indirect)` |
| 31 | glMultiDrawArraysIndirect | `void (GLenum mode, const void *indirect, GLsizei drawcount, GLsizei stride)` |
| 32 | glMultiDrawElementsIndirect | `void (GLenum mode, GLenum type, const void *indirect, GLsizei drawcount, GLsizei stride)` |
| 33 | glGetProgramBinary | `void (GLuint program, GLsizei bufSize, void *binary, GLsizei *length, GLenum *binaryFormat)` |
| 34 | glProgramBinary | `void (GLuint program, GLenum binaryFormat, const void *binary, GLsizei length, GLenum *status)` |
| 35 | glVertexAttribDivisor | `void (GLuint index, GLuint divisor)` |
| 36 | glDrawArraysInstanced | `void (GLenum mode, GLint first, GLsizei count, GLsizei instancecount)` |
| 37 | glDrawElementsInstanced | `void (GLenum mode, GLsizei count, GLenum type, const void *indices, GLsizei instancecount)` |
| 38 | glBindVertexArray | `void (GLuint array)` |
| 39 | glDeleteVertexArrays | `void (GLsizei n, const GLuint *arrays)` |
| 40 | glGenVertexArrays | `void (GLsizei n, GLuint *arrays)` |
| 41 | glClipControl | `void (GLenum origin, GLenum depth)` |
| 42 | glEnablei | `void (GLenum target, GLuint index)` |
| 43 | glDisablei | `void (GLenum target, GLuint index)` |
| 44 | glBlendEquationi | `void (GLuint buf, GLenum mode)` |
| 45 | glBlendEquationSeparatei | `void (GLuint buf, GLenum modeRGB, GLenum modeAlpha)` |
| 46 | glBlendFunci | `void (GLuint buf, GLenum src, GLenum dst)` |
| 47 | glBlendFuncSeparatei | `void (GLuint buf, GLenum srcRGB, GLenum dstRGB, GLenum srcAlpha, GLenum dstAlpha)` |
| 48 | glDrawBuffer | `void (GLenum buf)` |
| 49 | glReadBuffer | `void (GLenum src)` |
| 50 | glGenSamplers | `void (GLsizei count, GLuint *samplers)` |
| 51 | glDeleteSamplers | `void (GLsizei count, const GLuint *samplers)` |
| 52 | glBindSampler | `void (GLuint unit, GLuint sampler)` |
| 53 | glSamplerParameterf | `void (GLuint sampler, GLenum pname, GLfloat param)` |
| 54 | glSamplerParameteri | `void (GLuint sampler, GLenum pname, GLint param)` |
| 55 | glSamplerParameterfv | `void (GLuint sampler, GLenum pname, const GLfloat *param)` |
| 56 | glBindBufferBase | `void (GLenum target, GLuint index, GLuint buffer)` |
| 57 | glBindBufferRange | `void (GLenum target, GLuint index, GLuint buffer, GLintptr offset, GLsizeiptr size)` |
| 58 | glBindImageTexture | `void (GLuint unit, GLuint texture, GLint level, GLboolean layered, GLint layer, GLenum access, GLenum format)` |
| 59 | glGetProgramInterfaceiv | `void (GLuint program, GLenum interface, GLenum pname, GLint *params)` |
| 60 | glGetProgramResourceIndex | `GLuint (GLuint program, GLenum interface, GLuint name)` |
| 61 | glGetProgramResourceiv | `void (GLuint program, GLenum interface, GLuint name, GLenum pname, GLsizei count, GLsizei *length, GLint *params)` |
| 62 | glGetProgramResourceName | `void (GLuint program, GLenum interface, GLuint name, GLsizei bufSize, GLsizei *length, GLchar *name)` |
| 63 | glGetProgramResourceLocation | `GLint (GLuint program, GLenum interface, GLuint name)` |
| 64 | glGetProgramResourceLocationIndex | `GLuint (GLuint program, GLenum interface, GLuint name)` |
| 65 | glMemoryBarrier | `void (GLbitfield barriers)` |
| 66 | glDispatchCompute | `void (GLuint num_groups_x, GLuint num_groups_y, GLuint num_groups_z)` |
| 67 | glDispatchComputeIndirect | `void (const void *indirect)` |
| 68 | glDrawBuffers | `void (GLsizei n, const GLenum *bufs)` |
| 69 | glGenQueries | `void (GLsizei n, GLuint *ids)` |
| 70 | glDeleteQueries | `void (GLsizei n, const GLuint *ids)` |
| 71 | glBeginQuery | `void (GLenum target, GLuint id)` |
| 72 | glEndQuery | `void (GLenum target)` |
| 73 | glGetQueryObjectui64vEXT | `void (GLuint id, GLenum pname, GLuint64 *params)` |
| 74 | glQueryCounterEXT | `void (GLuint id, GLenum target)` |
| 75 | glGetInteger64v | `void (GLenum pname, GLint64 *data)` |

---

## host 側にも穴がある（context version）

`emulator-dev/game-window/src/window_glfw.cpp:18-26` は host context を
**desktop GL 3.2 core** で作っている。

| 関数 | desktop GL 3.2 core | 必要な拡張/バージョン |
|---|---|---|
| glBindVertexArray / glGenVertexArrays / glDeleteVertexArrays | ✅ 3.0 | — |
| glVertexAttribIPointer | ✅ 3.0 | — |
| glBindBufferBase / glBindBufferRange | ✅ 3.0 | — |
| glDrawBuffers / glReadBuffer / glDrawBuffer | ✅ | — |
| glClearBufferiv/uiv/fv/fi | ✅ 3.0 | — |
| glEnablei / glDisablei / glBlendEquationi / glBlendFunci | ✅ 3.0 | — |
| glFramebufferTextureLayer | ✅ 3.2 | — |
| glMemoryBarrier | ✅ 3.2 | — |
| glClipControl | ✅ 3.2 | — |
| glGetInteger64v | ✅ 3.2 | — |
| glTexImage3D / glTexSubImage3D / glCompressedTexImage3D | ✅ 1.2 | — |
| glGetTexImage / glGetCompressedTexImage | ✅ | — |
| glBeginQuery / glEndQuery / glGenQueries / glDeleteQueries | ✅ | — |
| glDrawArraysIndirect / glDrawElementsIndirect / glMultiDraw*Indirect | ❌ | GL 4.0 / ARB_draw_indirect |
| glTexStorage2D / glTexStorage3D | ❌ | GL 4.2 / ARB_texture_storage |
| glDrawArraysInstanced / glDrawElementsInstanced | ❌ | GL 4.0 / ARB_draw_instanced |
| glVertexAttribDivisor | ❌ | GL 3.3 / ARB_instanced_arrays |
| glGenSamplers / glDeleteSamplers / glBindSampler / glSamplerParameter* | ❌ | GL 3.3 / ARB_sampler_objects |
| glProgramBinary / glGetProgramBinary | ❌ | GL 4.1 / ARB_get_program_binary |
| glGetProgramInterfaceiv / glGetProgramResource* | ❌ | GL 4.3 / ARB_program_interface_query |
| glDispatchCompute / glDispatchComputeIndirect / glBindImageTexture | ❌ | GL 4.3 / ARB_compute_shader, ARB_shader_image_load_store |
| glTexImage2DMultisample / glTexImage3DMultisample | ❌ | GL 3.3 / ARB_texture_multisample |
| glGetInternalformativ / glGetInternalformati64v | ❌ | GL 4.1 / ARB_get_internalformat |
| glDebugMessage* / glObjectLabel / glPushDebugGroup / glPopDebugGroup | ❌ | KHR_debug |
| glCopyImageSubDataEXT | ❌ | EXT_copy_image |
| glGetQueryObjectui64vEXT / glQueryCounterEXT | ❌ | EXT_disjoint_timer_query |

**遏制**: `window_glfw.cpp` の hint を **3.2 → 4.3 core**（または ES 3.x）に上げるか、
拡張を個別に有効化する必要がある。`window_glfw.cpp` / `gl_core_patch.cpp` は
NIMBUS の write scope 外なので、owner が要る。

**even if** host が extension を出さなくても、guest は
「その関数が NULL だった場合」の分岐を持つのが普通なので、
forwarder 追加で abort が消える可能性は十分高い。まず forwarder 追加を試し、
残る warning を host 側で塞ぐ、という順序が最短。

---

## 実装メモ

`guest_gl.cpp` に追記する形（**既存の GLES2 経路は変更しない**）:

```cpp
// GLES3 / ES3.1 拡張。glad には無いので型を自前で持つ。
#define MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL(X) \
    X(glVertexAttribIPointer, void, (GLuint, GLuint, GLenum, GLsizei, const void *)) \
    X(glGetInternalformativ,  void, (GLenum, GLenum, GLenum, GLsizei, GLint *)) \
    /* ... 残り 73 個 ... */

template <typename Tag, typename Fn>
void *bindTypedGL(void *host) {
    return GuestGLForwarder<Tag, Fn>::bind(reinterpret_cast<Fn>(host));
}

#define MCPELAUNCHER_BIND_GLES3(name, ret, params)                 \
    if (std::strcmp(symbolName, #name) == 0)                       \
        return bindTypedGL<name##GuestTag, ret params>(host);
```

`resolveGuestGLSymbol` では **GLES2 一覧に無ければ GLES3 一覧を引く**順序にし、
両方無ければ従来通り `nullptr` + 警告（挙動は悪化しない）。

host 側のポインタが NULL の場合は「forwarder はあるが host が関数を持たない」
なので、警告文を分けて出力すると切り分けが速い:

```
No SysV forwarder for guest GL symbol %s        ← 一覧に無い
Guest GL symbol %s not available in host        ← 一覧にあるが host が NULL
```
