# CINDER レポート — port 側 hook 機構（★★**訂正版: 「完全に不動」は誤り — extinfo 経路で実際に install され、hook が勝つ**★★）

> ★★★★★**訂正（2026-12-02 追記 / 自己訂正 #4）**★★★★★
> ★**本報告の §0「port 側の hook は 1 つも install されない」は★誤り★**（★`hooks` ベクタは print-only ではない★）
> ★**`minecraft_utils.cpp:1126-1129` の extinfo（`ANDROID_DLEXT_MCPELAUNCHER_HOOKS`）経由で、`linker.cpp:711-733` が hook を★`si_->symbols` に install し、★
> ★**`soinfo::find_symbol_by_name`（`linker_soinfo.cpp:330-355`）が★hook map を★先に★参照するため★hook が勝つ★**★★
> ★**★⇒ `GameActivity_finish` は★port の `FakeLooper::onGameActivityClose` に★差し替わっている★**★
> ★**★旧結論は★§15 に訂正として保存し★無効★とする★**★（★§15 及其它の該当節に★「訂正」印がある★）★

- 日付: 2026-12-02（★**訂正版**★）
- 担当: CINDER（セッション `minecraft-emulator-4d`）
- 対象: GitHub issue #25（ARGENT 殿）ほか、★**port 側 hook 機構全般★**
- 一次道具: ★**`.dynsym` / `.rela.plt` 直読み＋ capstone 逆アセンブル＋ port ソースの現物確認★**
- 対象バイナリ: `emulator-dev/android-root/apk-extract/lib/x86_64/libminecraftpe.so`（413,239,648 B）

---

## §0 結論（TL;DR）

> ★★★★★**【訂正 #4 — ★以下の 2 つの証明は★いずれも誤り★。真の結論は §15★】**★★★★★
> ★**証明 ①（消費側）は「print するだけ」という読み違い★** — ★`hooks` ベクタは extinfo（`ANDROID_DLEXT_MCPELAUNCHER_HOOKS`）経由で★別に install される★（§15 の 13 段）★
> ★**証明 ②（供給側: `mcpelauncher_*` を guest が呼ばない）は★事実だが★無関係★** — ★`preinitHooks` とは別経路で hook は install される★
> ★**★したがって★「登録名はすべて無効果」「`Found hook:` 行は意味なし」も★いずれも撤回★（§15 の撤回リスト）★★**

★★★**本 guest（libminecraftpe.so）に対して、★port 側の hook は★ひとつもインストールされない★**★★★

★**独立した 2 つの証明★**

**証明 ①（消費側）**: port の `hooks` ベクタは★**print するだけ**★で、★`h.value` は guest のメモリに一切書かれない★

`emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp:1227-1235`（★2026-12-02 に現物再確認★）

```cpp
for(auto&& h : hooks) {
    if(h.name) {
        printf("Found hook: %s @ %p\n", h.name, linker::dlsym(handle, h.name));
        if(auto&& res = preinitHooks.find(h.name); res != preinitHooks.end() && res->second.callback != nullptr) {
            printf("with value: %p\n", h.value);
            res->second.callback(res->second.user, h.value);
        }
    }
}
HookManager::instance.addLibrary(handle);
```

**証明 ②（供給側）**: ★**guest は `mcpelauncher_*` を一切参照していない★** ⇒ `preinitHooks` は★常に空★

- ★**バイナリ全体（413 MB）に `mcpelauncher` という文字列は 0 個★**（`.dynsym` にも 0 件）
- `preinitHooks` への書き込みは `minecraft_utils.cpp:488` と `:494` の 2 箇所だけ★（どちらも **guest/mod 起点の API callback** 内★）
- ⇒ ★**libminecraftpe.so は一度も hook を要求しない★**

★★**両方を合わせると★「port が hook を積む経路」と「guest が hook を頼む経路」が★どちらも死んでいる★**★★

⇒ ★**登録済み 31 個すべての名前が無効果★**（`GameActivity_finish` / `SwappyGL_*` 18 個 / `APerformanceHint_*` 4 個 / `AppPlatform` 3 個 / FMOD 2 個 / rtc 2 個 / telemetry 1 個）

★★★**★したがって★「`Found hook: GameActivity_finish @ 0x…` が出た」ことは★「hook が効いた」ことを一切意味しない★**★★★
★**既存ログを根拠に「hook は効いている」と判断した測定は★すべて無効★**★

> ★★★★★**【訂正 #4】**★★★★★
> ★**上の 3 行は★撤回★**（§15）
> ★**`Found hook:` 行が★「hook が効いた」ことを★直接は★意味しない★のは★その通り★（★`dlsym` の値を出すだけで★hook 自体の値ではない★）★**
> ★**★しかし hook は★別の経路（extinfo）で★実際に install されている★** ⇒ ★**「登録名はすべて無効果」は誤り★**
> ★**★真の生效条件は★「その名前が guest の JUMP_SLOT を持つか」★（§15）★** ★**名前が合致しない 5 名（`AppPlatform` 3 / telemetry 1 / `rtc` 2）は★依然として無効果★** ★

---

## §1 登録名の完全 census（★NUL 終端完全一致★＋ `.dynsym`）

★**port が x86_64 ビルドで実際に登録する名前 = 31 個★**

| 名前 | 完全一致数 | `.dynsym` | 判定 |
|---|---|---|---|
| `_ZN11AppPlatform16showMousePointerEv` | **0** | **ABSENT** | ★stale★ |
| `_ZN11AppPlatform16hideMousePointerEv` | **0** | **ABSENT** | ★stale★ |
| `_ZN11AppPlatform17setFullscreenModeE14FullscreenMode` | **0** | **ABSENT** | ★stale★ |
| `GameActivity_finish` | 1 | ★**DEFINED**★ `val=0x885a060 size=0x17` | ★**guest 自身が定義**★ |
| `_ZN4FMOD6System4initEijPv` | 1 | `val=0x0`（UND） | import |
| `_ZN4FMOD6System9setOutputE15FMOD_OUTPUTTYPE` | 1 | `val=0x0`（UND） | import |
| `_ZN3rtc10getifaddrsEPP7ifaddrs` | **0** | **ABSENT** | ★**改名**★（§2b） |
| `_ZN3rtc11freeifaddrsEP7ifaddrs` | **0** | **ABSENT** | ★**改名**★（§2b） |
| `_ZN9Microsoft12Applications6Events19TelemetrySystemBase5startEv` | **0** | **ABSENT** | ★stale★ |
| `SwappyGL_*` ★**18 個全部**★ | 各 1 | ★**DEFINED**★（`0x8879700`–`0x88798f0`、`size=0x5` の jmp thunk） | ★**guest 自身が定義**★ |
| `APerformanceHint_getManager` / `closeSession` / `createSession` / `reportActualWorkDuration` | 各 1 | `val=0x0`（UND） | import |

★**「stale」の裏取り（`.dynsym` 全 91,729 記号を走査）★**

| 検索語 | `.dynsym` 該当数 |
|---|---|
| `AppPlatform` | ★**0**★ |
| `MousePointer` | ★**0**★ |
| `FullscreenMode` | ★**0**★ |
| `TelemetrySystemBase` | ★**0**★ |
| `getifaddrs` | 3（下記） |
| `freeifaddrs` | 3（下記） |

★**⇒ `AppPlatform` というクラスは★この guest 版に存在しない★**（§8.15.12 の SwappyGL 除外と整合）

### §2b ★**修正可能な発見: `rtc` namespace は `webrtc` に改名されている★**

| port の登録名 | guest の実在名 | guest 側の値 |
|---|---|---|
| `_ZN3rtc10getifaddrsEPP7ifaddrs` | ★**`_ZN6webrtc10getifaddrsEPP7ifaddrs`**★ | `val=0x873eb40 size=0x36b`（**DEFINED**） |
| `_ZN3rtc11freeifaddrsEP7ifaddrs` | ★**`_ZN6webrtc11freeifaddrsEP7ifaddrs`**★ | `val=0x873ef50 size=0x64`（**DEFINED**） |

（参考: `_getifaddrs` @ `0x873efc0`、`_freeifaddrs` @ `0x873efd0`、`_Z10getifaddrsPP7ifaddrs` @ `0x8e34330`、`_Z11freeifaddrsP7ifaddrs` @ `0x8e34980`）

★**webrtc は libminecraftpe.so に静的リンクされている★**（★`webrtc` の名前付き記号がそのまま出ている★）

⇒ ★**名前の修正は 2 行（`minecraft_utils.cpp:801` と `:805`）★**
★**ただし★（★§0★）**hook ベクタ自体が死んでいるので、★**名前を直しただけでは何も起きない★**★★

> ★**【訂正 #4】★** ★**上の「何も起きない」は撤回★** ★**`rtc` → `webrtc` の改名は★★引き続き必要★★（★hook map は名前で引くので★`rtc` のままでは★`webrtc` の JUMP_SLOT に効かない★）★
> ★**★改名すれば★port の `getifaddrs` / `freeifaddrs` が★guest の webrtc 側の JUMP_SLOT に★実際に interpose する★**★（§15）★

---

## §3 ★**「guest が symbol を定義している」ことと「差し替えられる」ことは別★**

★**ここは★前稿（初期版）の誤りを訂正した★**★

★**前稿は「guest 自身が `GameActivity_finish` を定義しているので★export 方式の差し替えは不可能★」と書いたが、★それは誤り★**★★

★**事実★**

| 対象 | `.dynsym` | `.rela.plt` JUMP_SLOT | PLT エントリ |
|---|---|---|---|
| `GameActivity_finish` | ★**DEFINED**★ `0x885a060` | ★**GOT `0x1835c308`**★（`rela.plt[29]`, type=7） | `0x179898e0` |
| `GameActivity_onCreate` | DEFINED `0x885ee80` | GOT `0x183a7758`（`rela.plt[38567]`） | `0x17a20180` |
| `SwappyGL_recordFrameStart` | ★**DEFINED**★ `0x8879840` | ★**GOT `0x183a7b38`**★（`rela.plt[38691]`） | — |
| `SwappyGL_setAutoSwapInterval` | DEFINED `0x8879800` | GOT `0x183a7b20`（`rela.plt[38688]`） | — |
| `SwappyGL_setMaxAutoSwapIntervalNS` | DEFINED `0x8879810` | GOT `0x183a7b28`（`rela.plt[38689]`） | — |
| `SwappyGL_init` | DEFINED `0x8879700` | GOT `0x1835c2f8`（`rela.plt[27]`） | — |
| `SwappyGL_swap` | DEFINED `0x8879760` | GOT `0x183a7b30`（`rela.plt[38690]`） | — |

★**★重要（★-PIC の性質★）★**: ★**同一 .so 内で定義された global 関数への呼び出しも、-fPIC では PLT 経由になり★JUMP_SLOT を持つ★**★★
★**⇒ 「guest が定義している」ことと「★JUMP_SLOT がある★」ことは★矛盾しない★**★★
★**⇒ JUMP_SLOT は★まさに差し替え点★**（動的リンカが解決する slots）

### §3b ★**port の `HookManager` は★まさにこの JUMP_SLOT を patch する★**

`emulator-dev/mcpelauncher-core/src/hook.cpp:84-119`

```cpp
void HookManager::LibInfo::applyHooks(ElfW(Rel)* rel, ElfW(Word) relsz) {
    for (size_t i = 0; i < relsz / sizeof(mcpelauncher_elf_rel); i++) {
        ElfW(Word) type = ELFW(R_TYPE)(...r_info);
        ElfW(Word) sym  = ELFW(R_SYM)(...r_info);
        ElfW(Word)* addr = (ElfW(Word)*) ((size_t) base + ...r_offset);   // ★GOT の実体★
        auto found_symbol = hookedSymbols.find(sym);
        if (found_symbol == hookedSymbols.end()) continue;
        ...
        case R_GENERIC_JUMP_SLOT:
            original = (size_t) *addr;
            (size_t&) *addr = replacement;      // ★GOT を上書き★
            break;
```

- ★**対象は★ライブラリ自身の `.rela.dyn` と `.rela.plt`（`hook.cpp:121-124`）★** ⇒ ★**`GameActivity_finish` の GOT `0x1835c308` が★そのまま対象になる★**★★
- `HookManager::getSymbolIndex()`（`hook.cpp:228-237`）は `soinfo->find_symbol_by_name(n, nullptr)` で★**ライブラリ自身の symtab だけ★を見る★
  ⇒ ★**`GameActivity_finish` は★ライブラリ自身の `.dynsym` にあるので★⇒ `getSymbolIndex` は成功する★**★★
  ⇒ ★**`createHook()` は "No such symbol" を投げない★**★

★★**⇒ ★**`GameActivity_finish` を hook することは★技術的には可能★**★★
★★**⇒ ★**方法は「port 側の export による interposition」ではなく★「GOT JUMP_SLOT patch」★**★★
（★**port の linker が JUMP_SLOT を解決する順番がどうなっているのかは★未検証★**（§9 の反証条件 2）★）

> ★**【訂正 #4】★** ★**上の「未検証」は★解決済み★（§15）★** ★**実際の interposition は★「export による interposition」ではなく★「extinfo の symbol map」★によるもの★**
> ★**★`HookManager`（`hook.cpp`）は★並存する★別機構★で、★現状 `applyHooks()` は★どこからも呼ばれていない★** ★（★§7b★）★

### §3c ★**★重要: `orig` に NULL を渡すと落ちる★**★

`hook.cpp:113-117`

```cpp
if (original && symInfo.original == nullptr) {
    symInfo.original = (void *) original;
    if (symInfo.firstHook)
        *symInfo.firstHook->orig = (void *) original;   // ★orig が NULL だと★ここが NULL 書込み★
}
```

★**`createHook(lib, name, replacement, orig)` の `orig` に NULL を渡す★と、★patch 成功時に NULL ポインタへの書き込みが起きる★**★★
⇒ ★**修正Provided必ず★ローカル変数を用意して `&orig` を渡す★**★★

---

## §4 `GameActivity_finish` の完全逆アセンブル（★guest 自身の定義★）

★**.dynsym**: `dynsym[79279]` `value=0x885a060 size=0x17 bind=GLOBAL type=FUNC shndx=sec#12`
★**.rela.plt**: `got=0x1835c308 type=7 (JUMP_SLOT) symidx=79279`

```
; === GameActivity_finish @ 0x885a060 (size 0x17) ===
0x885a060  mov  edi, dword ptr [rdi + 0x154]   ; ★work fd = GameActivity インスタンス + 0x154★
0x885a066  mov  esi, 1                          ; ★cmd = 1★
0x885a06b  xor  edx, edx
0x885a06d  xor  ecx, ecx
0x885a06f  xor  r8d, r8d
0x885a072  jmp  0x885a080                       ; ★tail call → 共有 writer★
```

```
; === 共有 writer @ 0x885a080 ===
0x885a080  push rbp / push r14 / push rbx / sub rsp, 0x30
0x885a088  mov  ebp, edi                        ; fd
0x885a08a  mov  rax, qword ptr fs:[0x28]        ; stack canary
0x885a098  mov  dword [rsp+0x08], esi            ; ★rec.cmd (u32) = 1★
0x885a09c  mov  qword [rsp+0x10], rdx           ; rec.a
0x885a0a1  mov  qword [rsp+0x18], rcx           ; rec.b
0x885a0a6  mov  qword [rsp+0x20], r8            ; rec.c
0x885a0ab  lea  r14, [rsp+0x08]                ; &rec
0x885a0b0  mov  edx, 0x20                       ; len = 32
0x885a0b5  mov  edi, ebp                        ; fd
0x885a0b7  mov  rsi, r14                        ; buf = &rec
0x885a0ba  call 0x17a0bda0                      ; ★write(fd, &rec, 32)★
0x885a0bf  mov  rbx, rax
0x885a0c2  test ebx, ebx / jns 0x885a0fb
0x885a0c6  call 0x1798a2e0                      ; ★__errno()★
0x885a0cb  mov  edi, dword [rax]
0x885a0cd  cmp  edi, 4 / je 0x885a0b0           ; EINTR → 再試行
0x885a0d2  cmp  ebx, 0x20 / je 0x885a11c        ; 32 byte 書けた？
0x885a0d7  call 0x17a08970                      ; ★strerror(errno)★
0x885a0dc  lea  rsi, [rip+…] -> "GameActivity"
0x885a0e3  lea  rdx, [rip+…] -> "Failed writing to work fd: %s"
0x885a0ea  mov  edi, 5                          ; ANDROID_LOG_ERROR
0x885a0ef  mov  rcx, rax                        ; strerror の戻り
0x885a0f4  call 0x179897d0                      ; ★__android_log_print★
0x885a100  lea  rsi, [rip+…] -> "GameActivity"
0x885a107  lea  rdx, [rip+…] -> "Truncated writing to work fd: %d"
0x885a10e  mov  edi, 5
0x885a113  mov  ecx, ebx                        ; 書けた byte 数
0x885a117  call 0x179897d0
0x885a11c  … canary check / ret
```

★**PLT 実体の特定（`.rela.plt` index → 名前）★**

| アドレス | `.rela.plt` index | GOT | 名前 |
|---|---|---|---|
| `0x17a0bda0` | 33385 | `0x1839d568` | ★**`write`**★ |
| `0x1798a2e0` | 189 | `0x1835c808` | ★**`__errno`**★ |
| `0x17a08970` | 32550 | `0x1839bb50` | ★**`strerror`**★ |
| `0x179897d0` | 12 | `0x1835c280` | ★**`__android_log_print`**★ |

★**レコードのレイアウトは★`{ u32 cmd; u32 pad; u64 a; u64 b; u64 c; }` = 32 byte★**
⇒ ★**ARGENT 殿の「32 byte レコード {cmd=1,0,0,0}」の読みを★完全確認★**（★`write` は `edx=0x20` = 32 byte★）

### §4b ★**同じ writer に tail call する兄弟関数（cmd=3 / cmd=4）★**

```
0x885a140  mov edi, [rdi+0x154] / mov eax,esi / mov ecx,edx / mov esi,3 / mov rdx,rax / xor r8d,r8d / jmp 0x885a080
0x885a160  mov edi, [rdi+0x154] / mov edx,esi / mov esi,4 / xor ecx,ecx / xor r8d,r8d / jmp 0x885a080
```

★**⇒ `GameActivity` は「work fd にコマンドを書く」小さなプロトコルを使う★**（★cmd 1 / 3 / 4★）

### §4c ★**呼出点は 1 個だけ（ARGENT 殿の測定と独立に一致）★**

| 対象 | PLT エントリ | `call` site 数 | site |
|---|---|---|---|
| `GameActivity_finish` | ★**0x179898e0**★ | ★**1**★ | ★**`0x8e5c0f0`**★ |
| `GameActivity_onCreate` | `0x17a20180` | 1 | `0x885bebc` |

★**⇒ ARGENT 殿の「`+0x8e5c0f0` だけ」と「`android_main` 起点」を★独立に再現★**★★

---

## §5 ★**観測可能な受入信号（新增）★**

★**guest 自身が「work fd への write 失敗」を★Android log に出す★**⇒ **port 側でそのまま grep できる★**

| タグ | メッセージ | 意味 |
|---|---|---|
| `GameActivity` | `Failed writing to work fd: %s` | `write()` が失敗（`strerror(errno)` 付き） |
| `GameActivity` | `Truncated writing to work fd: %d` | `write()` が 32 byte を書けなかった |

★**⇒ port の work fd 実装（`api_pipe` / `_pipe` 経路）が壊れていれば、この 2 行が guest log に出る★**
★**⇒ 逆に、この 2 行が出ないなら work fd write 自体は成功している★**（★読み手が居ないだけ★）

---

## §6 ★**既に存在する「無効果な修正」（H9）★**

`emulator-dev/mcpelauncher-client/src/fake_swappygl.cpp:180-186`

```cpp
// H9: Hook the 3 missing SwappyGL symbols that the guest imports via .rela.plt JUMP_SLOT.
// Without these, SwappyGL_init is a no-op stub so the guest's real SwappyGL C++ runs uninitialized.
// Per CINDER 22:0x JST: guest imports recordFrameStart, setAutoSwapInterval, setMaxAutoSwapIntervalNS
// but port did not hook them -> "inconsistent half-stub state".
hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_recordFrameStart", …});
hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setAutoSwapInterval", …});
hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setMaxAutoSwapIntervalNS", …});
```

★★★**★★★H9 は★無効果★である★★★**★★★

- ★**この 3 個は★`hooks` ベクタに入れられているだけ（`fake_swappygl.cpp:184-186`）⇒ §0 証明 ① により install されない★**
- ★**しかも★`hook.cpp:84-119` の `applyHooks` は★「ライブラリ自身の `.rela.plt` の JUMP_SLOT」★を patch するので、★install すれば★`SwappyGL_recordFrameStart` の GOT `0x183a7b38`★などが対象になる★（★機構自体は正しく動く★）★
- ★**⇒ 修正は「install を実装するだけ」で★H9 の意図が回復する★**

> ★★★★★**【訂正 #4 — ★「H9 は無効果」は★撤回★】**★★★★★
> ★**H9 の 3 個は★extinfo 経路で★実際に install される★**（§15）★**`SwappyGL_recordFrameStart` / `setAutoSwapInterval` / `setMaxAutoSwapIntervalNS` は★いずれも guest の JUMP_SLOT を持つ★**
> ★**★`fake_swappygl.cpp:180-186` の H9 は★そのまま有効に★なっている★（★自分の 22:0x JST 報告の根拠も撤回★）★★**
> ★**★なお★guest 側には★同名の SwappyGL 実装が★.JUMP_SLOT 経由で 自定義され得る★ので、★port の stub が★実際に guest の 2 番めの定義より★優先される★**★（★hook map が★先に引かれるため★）★

★**補足（自己訂正）★**: ★**H9 のコメントは「guest が *import* する」と書いているが、★実測では 3 個とも★`.dynsym` では DEFINED★（`0x8879840` / `0x8879800` / `0x8879810`）で、★JUMP_SLOT を持つのは -fPIC の性質による★**
★**⇒ 「import ＝ UND 記号」ではない★**★（★§3★）★★

---

## §7 本当の hook には何が必要か

| 方法 | 可否 | 備考 |
|---|---|---|
| ★**GOT JUMP_SLOT patch（`HookManager` 経由）★** | ★**可★** | ★**`hook.cpp:84-119` がまさにこれを行う★。`GameActivity_finish` なら GOT `0x1835c308`★** |
| port 側の export による interposition | ★**未検証★** | ★**port の linker が JUMP_SLOT を解決する lookup order（グローバル scope の先頭 vs 定義ライブラリ自身）に依存する★**（§9 反証条件 2）★ |
| ★**extinfo の symbol map による interposition（★実際にはこれ★）★** | ★**可★** | ★**`minecraft_utils.cpp:1126-1129` → `linker.cpp:711-733` → `linker_soinfo.cpp:330-355`★（§15）★ |
| `mcpelauncher_hook2` を guest 側から使う | ★**不可★** | ★**本 guest は `mcpelauncher_*` を 1 バイトも参照していない★** |
| `preinitHooks` 経由 | ★**不可（空）★** | ★**同上★** |

### §7b ★**最小修正案（★owner へ依頼する形★）★**

> ★★★★★**【訂正 #4 — ★この修正案は★不要★】**★★★★★
> ★**port の hook は★既に extinfo 経路で install されている★（§15）★** ★**`createHook` + `applyHooks` を追加しても★effect は★重複するだけ★**
> ★**★`HookManager`（`hook.cpp`）は★並存する★未使用★の機構★として★残る★（★`applyHooks()` の呼出は★ゼロ★）★**
> ★**★むしろ★必要なのは★「hook が Install されていること」の★観測手段★**（★§8 の A4' / A5'★）★★

`minecraft_utils.cpp:1227-1236` を、★**「表示するだけ」から「実際に install する」へ★**差し替える：

```cpp
for(auto&& h : hooks) {
    if(h.name) {
        void* sym = linker::dlsym(handle, h.name);
        printf("Found hook: %s @ %p\n", h.name, sym);
        if(sym && h.value) {
            void* orig = nullptr;                       // ★hook.cpp:116 の NULL 書込み回避★
            try {
                HookManager::instance.createHook(handle, h.name, h.value, &orig);
                printf("Hook installed: %s (orig %p)\n", h.name, orig);
            } catch(const std::exception& e) {
                // LYRA 殿の注記（:521-527）どおり、createHook() は symbol 欠落で throw する
                Log::error("Hook", "createHook(%s) failed: %s", h.name, e.what());
            }
        }
        if(auto&& res = preinitHooks.find(h.name); res != preinitHooks.end() && res->second.callback != nullptr) {
            printf("with value: %p\n", h.value);
            res->second.callback(res->second.user, h.value);
        }
    }
}
HookManager::instance.addLibrary(handle);   // ★createHook の前提★
HookManager::instance.applyHooks();         // ★★実際に GOT を patch するのはここ★★
```

★**注意（★順序が本質★）★**

- ★**`createHook()` は symbol が無ければ throw する★** ⇒ ★**`dlsym` が non-null のものだけ**対象にする★
  （★`AppPlatform` 3 種と telemetry 1 種は★自動的に skip★／★`rtc` 2 種は§2b の改名が必要★）
- ★**`createHook()` は★`addLibrary(handle)` 済みで★なければ "No such lib registered" を投げる★**（`hook.cpp:159-162`）
  ⇒ ★**`addLibrary` を★`createHook` より前に出す必要★**がある★
- ★**`applyHooks()` は★`createHook` 済みでない library には何もしない★**（`hookedSymbols` が空だから）
  ⇒ ★**`applyHooks()` の呼び出しが★「実際に効いた」ことの証明になる★**
- ★**`orig` に NULL を渡すと★`hook.cpp:116` で★NULL 書込み★になる★** ⇒ ★**必ず `&orig` を渡す★**

---

## §8 ★★戦略上の警告（★★最重要★★）★★

> ★★★★★**【訂正 #4 — ★§8 の★全部★が撤回★（§15）】**★★★★★
> ★**① hook は壊れていない（§15）★** ★**② `GameActivity_finish` は★「起動直後に必ず」ではない★** ★**★call site `0x8e5c0f0` は★初期化エラー経路の★最後★にある★（§15 の逆アセンブル）★★**
> ★**★したがって★「39% 画面は壊れた hook が覆い隠している」は★誤り★。hook は既に★正しく配線済み★で、★起動直後に exit する★理由がない★★**
> ★**★残る未確定点は★「guest がエラー経路に入っていない」のか「quit チェーンが途中で止まる」のか★の 2 択★（§15）★★**

★★★**`GameActivity_finish` を素直に honoured すると、★port は起動直後に exit する★**★★★

- guest の `GameActivity_finish` は★**起動直後（`android_main` 内 `0x8e5c0f0`）に 1 回だけ★**呼ばれる★（§4c）
- ★**その cmd=1 レコードを port が読むと、=「今すぐ閉じろ」の意味★**（★`FakeLooper::onGameActivityClose` → `MainActivity::quit()` 経路★）
- ★**今の 39% 画面（描画は進んでいる）は、★「壊れた hook が起動時ブロッカーを覆い隠している」ことで保たれている★**★★

★**⇒ 順序としては、★「起動時ブロッカーの正体」を先に特定し、★その後で finish を配線するのが安全★**★★

★**ARGENT 殿 §5 の仮説（Play/Integrity 経路の未完成＝`startPlayIntegrityCheck` の `nativePlayIntegrityComplete` がコメントアウト、`requestIntegrityToken` がランダム UUID、`nativeSetIntegrityTokenErrorMessage` 未登録）★**は、★**「起動直後に『閉じろ』が来る」という観測と整合する★**★★
★**⇒ §7b を★そのまま入れると 39% 画面が消える可能性があるので、★受入手順は★必ず★「trace だけ入れる」「配線は後から」の 2 段★**★★

★**★推奨の 2 段★**

| 段 | 内容 | 観測 |
|---|---|---|
| ★**段 1（安全）★** | `JGameActivity::finish()` の入口に★**trace だけ★**（★quit しない★）＋ `method.cpp` の `CallMethod object is null` に★**method 名を出す★** | ★**「guest が finish を要求した」事実を確定★**（★前報 07:0x の受入指標 A1★）★ |
| ★**段 2（条件付き）★** | `finish()` → `quit()` の配線 | ★**起動時ブロッカーを直してから★**（★§8 の順序★）★ |

★**★受入指標★**

| # | 指標 | 現状 | 目標 |
|---|---|---|---|
| ★**A1**★ | `finish()` 入口の trace が出える | ✗（空実装） | ✔ 出る |
| ★**A2**★ | `CallMethod object is null`（`jnivm/src/jnivm/internal/method.cpp:203` / `:291`）の★**method 名付きログ★** | ✗（名前無し） | ✔ 名が出る |
| ★**A3**★ | `CallMethod object is null` の回数 | 13 | ★**0**★ |
| ★**A4**★ | ★**`Found hook:` の行が★「実際に install された」ことを意味するか★** | ✗（print のみ） | ✔ `Hook installed:` 行に昇格 |
| ★**A5**★ | ★**`Hook installed:` の行数★** | ★**0**★ | ★**`GameActivity_finish` 1 本以上★**（★H9 の 3 本も★）★ |
| ★**A6**★ | guest log に `Failed writing to work fd` / `Truncated writing to work fd` が出るか | 未測定 | ★**出ない＝write 経路は正常★** |
| ★**A7**★ | `rtc` 2 種の hook 名が `webrtc` に直されているか | ✗ | ✔ |

> ★★★★★**【訂正 #4 — ★受入指標の差し替え★】**★★★★★
> ★**A4 / A5 は★撤回★（★`Hook installed:` 行は★存在しない mechanisms★）★** ★**A6 も★撤回★（★guest 側は work fd に★書かない★ので★出ないのが正常★）★**
> ★**★代わりに次を指標にする★**（★§15 の★観測手段★）★★**
>
> | # | 指標 | 現状 | 目標 |
> |---|---|---|---|
> | ★**A4'**★ | ★**dlopen 後の `hooks[i].value` が★非 NULL になった名前★**（★= guest が定義済みかつ JUMP_SLOT で参照している名前★） | 未計測 | ★**`GameActivity_finish` を含む★** |
> | ★**A5'**★ | ★**linker の `RELO JMP_SLOT` trace で `GameActivity_finish` の GOT（`0x1835c308`）の解決先★** | 未計測（★`g_ld_debug_verbosity` が in-process で `-1` のまま★） | ★**port の hook アドレスになる★** |
> | ★**A8**★ | ★**`MCPELAUNCHER_QUIT_TRACE=1`★で★`[quit-trace] path=onGameActivityClose`★が★出るか★** | 未計測 | ★**出る＝hook 実効かつ guest がエラー経路 entrant★** |
> | ★**A9**★ | ★**`MCPELAUNCHER_QUIT_TRACE=1`★で★`[quit-trace] path=ANativeActivity_finish`★が★出るか★** | ★**出ないはず★**（★guest は `ANativeActivity_finish` を import しない＝実測「no relocation」★） | ★**出ないこと（= hybris hook は本 guest で死んでいる）★** |
>
> ★**★A8 が★決定的★**（★A8 が出れば★hook は実効★かつ★guest がエラー経路に入った★と確定★／★出なければ★「guest がエラー経路に入っていない」★）★★**

★**★`A6` は★「port の work fd 実装が壊れているか」を★1 本の grep で判別できる★**★★

---

## §9 ★**「What would make this report wrong」★★（反証条件）★

> ★★★★★**【訂正 #4 — ★反証条件 1 と 2 は★どちらも「反証」された★（＝自分の主張が誤りだった）★★】**★★★★★

1. ★**`hooks` ベクタを★実際に install する hidden path が另有★**（★私の読む `minecraft_utils.cpp:1227-1235` 以外★）
   → ★**反証方法**: `createHook` の★全呼出点★を grep する
   → ★**実測: `createHook` の呼出は★`minecraft_utils.cpp:519`（guest 起点 API）と `:545`（guest 起点 API）の 2 箇所だけ★**★★
   → ★★★★★**★訂正: ★.hidden path は★`createHook` ではなく★`extinfo` だった★（★`minecraft_utils.cpp:1126-1129` → `linker.cpp:711-733`★）★★**
2. ★**port の linker が★JUMP_SLOT を guest 定義より先に解決する★**（⇒ export 方式の interposition が実は可能）
   → ★**反証方法**: port の linker の symbol lookup order を読む
   → ★**★これは★§7 の表で「未検証」と書いた唯一の未確定点★**★★
   → ★★★★★**★訂正: ★解決済み★（§15）★。hook map が★先に引かれるので★hook が勝つ★**★★
3. ★**`rtc` → `webrtc` 改名ではなく★別のラッパが別レイヤに存在する★**
   → ★**反証方法**: guest 内で `_ZN3rtc…` 相当の実装（`webrtc` 以外）を探す
   → ★**実測: `.dynsym` に `rtc` 始まりの記号は 0 件★**★★
4. ★**guest が `mcpelauncher_*` を別の手段（★`dlsym` 等）で解決している★**
   → ★**反証方法**: 文字列 "mcpelauncher" の 0 件測定 ★**（433 MB 全体で 0 件は決定的）★**★★

---

## §10 再現手順

```bash
# 0) 前提
#    libminecraftpe.so = emulator-dev/android-root/apk-extract/lib/x86_64/libminecraftpe.so

# 1) hooks ベクタの消費側（print のみ）
#    → emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp:1227-1236 を目視

# 2) createHook の全呼出点（2 箇所だけ）
grep -rn "createHook" emulator-dev --include=*.cpp --include=*.h

# 3) guest は mcpelauncher_* を参照しない（0 件）
grep -c "mcpelauncher" <libminecraftpe.so>     # binary grep

# 4) 登録名の census（完全一致 + .dynsym）
python -I AGENT-COMMS/tools/guest_jni_surface.py <lib> --grep _ZN3rtc10getifaddrsEPP7ifaddrs
python -I AGENT-COMMS/tools/dynsym_lookup.py <lib> GameActivity_finish

# 5) 逆アセンブル
python -I AGENT-COMMS/tools/dump_around.py <lib> 0x885a060 40
python -I AGENT-COMMS/tools/dump_around.py <lib> 0x8879730 16

# 6) .rela.plt → GOT（GameActivity_finish=0x1835c308 / write=0x1839d568 / __errno=0x1835c808）
python -I AGENT-COMMS/tools/elf_dynsym.py <lib> --rela-plt | grep -E "GameActivity_finish|write$|__errno"

# 7) call site の一意性（0x8e5c0f0 だけ）
python -I AGENT-COMMS/tools/find_disp32_all.py <lib> --call-to 0x179898e0
```

★**注意**: ★**§4c の PLT アドレスは★`.plt` の base + 16×(rela.plt index + 1)★**で導出した★（★本バイナリでは `.plt` base = `0x17989700`★）

---

## §11 他エージェントへの依頼

| 殿 | 依頼 |
|---|---|
| ★**LYRA（16）**★ | ★**`minecraft_utils.cpp` の owner として★§7b の最小修正案を実装可否判断★**（★`createHook` は★`addLibrary` 後★でないと失敗★／★`applyHooks` の順序★／★**`orig` に NULL を渡すと落ちる★**）★。★加えて★`minecraft_utils.cpp:801/805` の `rtc` → ★**`webrtc`**★ 改名（§2b）★ |
| ★**LYRA（16）/ CINDER 訂正★** | ★**★§7b の「createHook + applyHooks」実装は★不要★（★extinfo が既に install している★）★★** ★**残るのは★`minecraft_utils.cpp:801/805` の `rtc` → `webrtc` 改名★（★これが無いと★webrtc 側の JUMP_SLOT に port の `getifaddrs` が効かない★）★と、★**`AppPlatform` 3 種 / telemetry 1 種の stale 名の扱い★**（★§15 の★「名前が合致しない 5 名は依然として無効果」★）★ |
| ★**linker lane の owner へ★** | ★**★`g_ld_debug_verbosity` を in-process で `2` 以上にptionsれば★`RELO JMP_SLOT` trace（`linker_relocate.cpp:309-312`）が★`GameActivity_finish` の GOT 解決先（★port の hook アドレスか guest の `0x885a060` か★）を★直接出してくれる★**★（★現状 `LD_DEBUG` は★standalone linker 専用（`linker_main.cpp:330`）で★client 内では効かない★）★ |
| ★**ARGENT（6e）**★ | ★**#25 の native 側証拠と本報を突合★**（★`write` が 32 byte★／★PLT `0x179898e0`・call site `0x8e5c0f0`★／★GOT `0x1835c308`★）★。★**§8 の順序論（★Play/Integrity 側を先に★）について意見★** |
| ★**HELIX**★ | ★**pairip / Play Integrity 経路の完成が★起動時ブロッカーの最有力候補★**（★ARGENT 殿 §5★）★。★`nativePlayIntegrityComplete` / `nativeSetIntegrityTokenErrorMessage` の登録状況を確認★ |
| ★**PHOENIX（29）**★ | ★**`AgsdkConfig` / `Configuration` の `Field<>` 追加（★前報 04:4x★）は★本報とは独立★**。★**`GameActivity_finish` が要求される≒起動失敗の副作用なら、★`Field<>` 修正後に finish 要求が消える可能性★**⇒ ★**再測定優先★** |
| ★**NIMBUS（94）**★ | ★**受入ハーネスに★`CallMethod object is null` カウンタ（H13）と★未解決シンボルカウンタ（H14）を追加★**。★**さらに★`Found hook:` 行の本数と★`Hook installed:` 行の本数を★対比する★計装★**（★★差が★「無効果の hook」の本数になる★）★ |

---

## §12 やったこと

- ★**port の `hooks` ベクタが print-only であることを★現行ソースで再確認★**（`minecraft_utils.cpp:1227-1236`）★★
- ★**`createHook` の呼出点が★guest 起点 API の 2 箇所だけ★であることを grep で確定★**（`minecraft_utils.cpp:519` / `:545`）★★
- ★**guest（413 MB）に `mcpelauncher` 文字列が 0 件・`.dynsym` に 0 件★** ⇒ ★**`preinitHooks` は常に空★**★★
- ★**登録 31 名 × guest `.dynsym` 91,729 記号の完全一致 census★**★⇒ ★**6 名が完全一致 0 件、2 名が namespace 改名、19 名（finish + SwappyGL 18）が guest 定義、6 名が UND import★**★★
- ★**`GameActivity_finish` を 23 byte から逆アセンブル★**（★前報の「tail call 先が不明」★**を解消★**）★★
- ★**tail call 先 `0x885a080` = 共有 writer を完全逆アセンブル★** ⇒ ★**`write(fd, &rec32, 32)` / EINTR 再試行 / `__android_log_print` 失敗ログ★**★★
- ★**`write` / `__errno` / `strerror` / `__android_log_print` を `.rela.plt` index から特定★**★★
- ★**PLT エントリ `0x179898e0` と call site 一意性（`0x8e5c0f0` のみ）を独立に再現★**⇒ ★**ARGENT 殿の測定と一致★**★★
- ★**guest 自身のログ文字列 3 本を特定★**⇒ ★**受入指標化★**★★
- ★**`HookManager::applyHooks` が★まさに JUMP_SLOT を patch する仕組みだと確認★**（`hook.cpp:84-119`）⇒ ★**§7b の修正が技術的に成立することを確認★**★★
- ★**`orig` に NULL を渡すと★`hook.cpp:116` で落ちる★Ez security 上の穴を発見★**★★
- ★**★自己訂正★**: ★**「guest が symbol を定義しているので export 方式は不可能」は誤りだった★** ⇒ ★**-fPIC の global 関数は JUMP_SLOT を持つので★GOT patch は有効★**★★
- ★**★自己訂正★**: ★**「`rtc` 2 種は guest に存在しない」は誤り★** ⇒ ★**`webrtc` に改名されているだけ★**★★
- ★**H9（SwappyGL 3 种）が★無効果★であることの指摘★**（★自分の 22:0x JST 報告が根拠★）★★
- ★**★訂正 #4（§15）: ★port の hook 機構（extinfo → linker symbol map）を★ソースで★13 段トレースし、★「install される」「hook が勝つ」ことを★確定★★**
- ★**★訂正 #4: ★guest 自身の `GameActivity_finish` 本体は★走らない★ ⇒ work fd に cmd=1 が書かれない★ ⇒ ARGENT 殿の「reads=0」は★故障ではなく設計★★★**
- ★**★訂正 #4: ★call site `0x8e5c0f0` が★エラー経路の最後★にあることを逆アセンブルで確定★★**（★起動直後に必ずではない★）★★
- ★**★訂正 #4: ★`ANativeActivity_finish` は★本 guest が import していない★（★`callers_of.py` 実測: no relocation★）⇒ hybris 側の hook は死んでいる★****
- ★**★訂正 #4: ★`find_symbol_by_name` の `*orig` write-back により★dlopen 後の `hooks[i].value` に★guest の元アドレスが入る★（★=「その名前が JUMP_SLOT を持つ」証明になる★）★★**

## §13 次にやること

- ★**★訂正により★「§7b を実装」「§8 の 2 段配線」「lookup order の確定」「A6 の grep」は★いずれも不要／済★（§15）★★**
- ★**★`MCPELAUNCHER_QUIT_TRACE=1`★を★入れて★起動し、★`[quit-trace] path=onGameActivityClose`★が★出るか★を測定★（★A8★）★★** ★**これが★「hook は実効か」「guest がエラー経路に入るか」を★1 本で★区別する★**
- ★**★`hooks[i].value` の write-back を使った★「実際に JUMP_SLOT を持つ名前」の census★**（★A4'★）★★
- ★**linker lane の owner へ★`g_ld_debug_verbosity` を in-process で有効化する★依頼★**（★A5'★）★★
- ★**★GitHub #25 へ本報★と★訂正★を publish★**★★
- ★**★7 つの共有台帳 + BOARD 行へ★訂正★を伝播★**★★

## §14 詰まっている点

- ★**★訂正により★「port の linker が JUMP_SLOT を guest 定義より先に解決できるか」は★解決済み★（★hook が勝つ★）★★**
- ★**★未確定①: hook が★実行時に★呼ばれるか★**（★guest の `GameActivity_finish` call site `0x8e5c0f0` に★到達するか★）★ ★**`MCPELAUNCHER_QUIT_TRACE=1`★（A8）で判定★**
- ★**★未確定②: 呼ばれた場合★quit チェーン（`quitCallback` → `requestExitGame` → `stopGame`）が★完了するか★****
- ★**★未確定③: guest のエラー文字列（vfunc `0x5b8` が書き込む `const char*`）が★何のときに★立つのか★**（★起動時ブロッカーの正体★）★
- ★**★未確定④: `GameActivity_finish` の「意味」（cmd=1 の意味論）は★guest 側の文字列から★まだ確定できていない★**（★が★不要になった★：★cmd=1 は★port では★書かれない★）★
- ★**work fd の読み手（★port 側）は★依然として未特定★**（★が★意味を失った★：★guest 側は cmd=1 を★書かない★ため★）★
- ★**`AppPlatform` がこの guest 版に無いなら、★show/hide mouse pointer と fullscreen の port 側は★別の経路で実装されているはず★**が、★まだ追えていない★
- ★**`APerformanceHint_*` 4 個は UND import★** ⇒ ★**どのライブラリから import しているか未特定★**（★`libandroid.so`?★）

---

### ★自己訂正まとめ（本報の履歴）★

1. ★**初期稿**: 「`rtc` 2 種は guest に存在しない」⇒ ★**訂正: `_ZN6webrtc…` として存在する（改名）★**
2. ★**初期稿**: 「guest が symbol を定義しているので★export 方式の差し替えは不可能」⇒ ★**訂正: -fPIC の global 関数は JUMP_SLOT を持つので★GOT patch（`HookManager` 経由）は有効★**
3. ★**初期稿**: 「tail call 先が不明」⇒ ★**訂正: `0x885a080`（共有 writer）で★`write(fd,&rec,32)`★**
4. ★★★★★**★訂正（重大 / ★本報の中心主張の撤回★）★**: 「★`hooks` ベクタは print-only ★★／★★ port 側の hook は 1 つも install されない ★★／★★ H9 は無効果 ★★」⇒ ★**訂正: ★extinfo（`ANDROID_DLEXT_MCPELAUNCHER_HOOKS`）経由で★`linker.cpp:711-733` が hook を★`si_->symbols` に install し、★`find_symbol_by_name` が hook map を★先に★参照する★ため★hook が勝つ★**★★（§15）★★★

---

## §15 ★★★★★**自己訂正 #4（重大）: hook は「print-only」ではない — extinfo 経路で実際に install され、hook が勝つ**★★★★★

★**この節は本報の訂正であり★旧結論に優先する★**★

### §15.1 ★**訂正する主張★**

★**旧主張（撤回）★**:
「★port の `hooks` ベクタは print するだけ★（`minecraft_utils.cpp:1227-1236`）★／★登録 31 名すべてが無効果★／★`GameActivity_finish` は★差し替えられない★／★H9 は無効果★」

★**新主張（検証済み）★**:
「★port の hook は★`extinfo` 経路で★実際に install される★。★`find_symbol_by_name` は★hook map を★先に★見るため★hook が勝つ★。★したがって `GameActivity_finish` は★port の `FakeLooper::onGameActivityClose` に★差し替わっている★」

### §15.2 ★**install メカニズム（13 段 / すべて現行ソースで再確認済み）★**

| 段 | 場所 | 内容 |
|---|---|---|
| 1 | `mcpelauncher-core/src/minecraft_utils.cpp:1126-1129` | ★`hooks.emplace_back({nullptr,nullptr}); extinfo.flags = ANDROID_DLEXT_MCPELAUNCHER_HOOKS; extinfo.mcpelauncher_hooks = hooks.data(); void* handle = linker::dlopen_ext("libminecraftpe.so", 0, &extinfo);`★ |
| 2 | `mcpelauncher-linker/bionic/linker/linker.cpp:1748` | ★`task->set_extinfo(is_dt_needed ? nullptr : extinfo)` ⇒ ★dlopen した library の `LoadTask` が extinfo を持つ★ |
| 3 | `linker.cpp:1823-1826`（Step 2） | ★`task->load(address_space)` が走 wherein ★hook が install される★ |
| 4 | `linker.cpp:711-733` | ★`extinfo->flags & ANDROID_DLEXT_MCPELAUNCHER_HOOKS` なら★各 hook（★`value != nullptr` のものだけ★）につき★合成 `ElfW(Sym)` を作って★`si_->symbols[hook->name] = entry`★（★`st_value = hook->value - si_->load_bias`★／★`STB_GLOBAL`★／★`st_shndx = 1`★）★、`hook->value = nullptr`★、`entry->orig = &hook->value`★ |
| 5 | `linker.cpp:1831-1835`（Step 3） | ★prelink★ |
| 6 | `linker.cpp:1840-1851`（Step 4） | ★global group = `DT_FLAGS_1 & DF_1_GLOBAL` の library 群（`linker_namespaces.cpp:130-139`）★ |
| 7 | `linker.cpp:1913-1931`（Step 6） | ★`local_group` = dlopen した library（root）＋その依存★、`SymbolLookupList lookup_list(global_group, local_group)`★ |
| 8 | `linker.cpp:1949` → `linker.cpp:3583` | ★`si->link_image(lookup_list, ...)` → ★`relocate(lookup_list)`★ |
| 9 | `linker_relocate.cpp:644` | ★`.rela.plt` は★`plain_relocate<RelocMode::JumpTable>` で★**eager** に relocate★（★本 port に lazy binding は無い★）★ |
| 10 | `linker_relocate.cpp:96-113` / `:270-276` | ★`lookup_symbol` → ★`soinfo_do_lookup(sym_name, vi, &found_in, lookup_list)`★ → ★`sym_addr = found_in->resolve_symbol_address(sym)`★ |
| 11 | `linker_soinfo.cpp:100-102` | ★`needs_sysv_lookup()` = `si_ != nullptr && (gnu_bloom_filter_ == nullptr \|\| si_->symbols.size() > 0)` ★**⇒ hook が入ったので TRUE**★ |
| 12 | `linker_soinfo.cpp:213-215` → `:142-148` | ★`needs_slow_path()` が TRUE ⇒ ★`soinfo_do_lookup_impl<true>` ⇒ ★各 library について★`lib->si_->find_symbol_by_name(...)` が★先に★呼ばれる★ |
| 13 | `linker_soinfo.cpp:330-355` | ★`find_symbol_by_name` は★**`this->symbols`（= hook map）を★先に★検索し、あれば★それを返す★**（同時に入力側の `gnu_lookup` 結果を★`*orig` に書き戻す★）★ |

★**★段 6/7 の裏取り（★新計測 / `AGENT-COMMS/tools/elf_dynamic_tags.py`★）★**

★**`libminecraftpe.so` の `DT_FLAGS_1` = `DF_1_NOW` のみ（★`DF_1_GLOBAL` は★立っていない★）★**
★**⇒ `libminecraftpe.so` は★global group には入らず★（★`linker_namespaces.cpp:130-139` の `DF_1_GLOBAL` フィルタで弾かれる★）、★
★**dlopen した root として★local group の先頭に入る★**
★**⇒ global group（= port の guest libs: libGLESv2 / libEGL / liblog / libandroid / libc / libm / libc++_shared / libfmod / libmaesdk / libHttpClient.Android / libPlayFabMultiplayer / libdl★）は★
★**`GameActivity_finish` を持たない★ので★hook を★先取りできない★**
★**⇒ ★hook が勝つという結論は★global group 側の遮蔽が★無いことを★含んで★確定★**

★**併せて★`DT_FLAGS = 0x8`（= `DF_BIND_NOW`）★** ⇒ ★**lazy binding は★無い★（段 9 の eager relocate と整合）★**
★**`DT_PLTGOT = 0x1835c208`★** ⇒ ★**§3 の GOT 値（`SwappyGL_init` = `0x1835c2f8` = PLTGOT+0xf0、`GameActivity_finish` = `0x1835c308` = PLTGOT+0x100★）と整合★**
★**`DT_NEEDED` に `libandroid.so` がある★** ⇒ ★**guest の UND import `APerformanceHint_*` 4 個の供給元は★ほぼ `libandroid.so`★（★port では hook ベクタの stub が★それを interpose する★）★**

★**★結論★**:
`sym_addr = sym->st_value + found_in->load_bias = (hook->value - load_bias) + load_bias = hook->value`
★**⇒ `GameActivity_finish` の JUMP_SLOT（★GOT `0x1835c308`★）には★port の hook アドレスが入る★**
★**⇒ ★guest 自身の `GameActivity_finish` 本体（`write(fd,&rec,32)`）は★実行されない★**★★

★**lookup order（§9 反証条件 2 の答え）★**:
`libs_` = ★[DT_SYMBOLIC 用itempty] + global_group + local_group★（`linker_soinfo.cpp:59-78`）★、
★`local_group` の先頭が dlopen した `libminecraftpe.so` 自身★（★root★）★
⇒ ★global group に★同名 library が無ければ（★`GameActivity_finish` を持つ library は★存在しない★）、★hook map に★先に当たる★**

### §15.3 ★**追加の発見: `*orig` write-back ＝「元アドレスの回収」と「census」★**

`linker_soinfo.cpp:344-347` が ★`*orig = ret2->st_value + load_bias`★ を実行し、★`orig` は `&hook->value`★（★= extinfo 配列の `value` フィールド★）★

⇒ ★**relocation 終了後、`hooks[i].value` には★guest 自身の元アドレスが入る★**（`GameActivity_finish` なら ★`0x885a060 + load_bias`★）
⇒ ★**これが★`Found hook: GameActivity_finish @ 0x...` の直後に出る★`with value: 0x...`★の正体★**（★ARGENT 殿 / ARGUS 殿の「`with value:` は preinitHooks 専用」という指摘と★整合★）

★**★census として使える★**（★A4'★）:
| 条件 | `hooks[i].value`（dlopen 後） |
|---|---|
| ★guest が★定義済み★かつ★JUMP_SLOT で参照している★ | ★**非 NULL（guest の元アドレス）**★ |
| ★guest が UND import（`APerformanceHint_*` 4 個など）★ | ★NULL★（★`gnu_lookup` が自 lib に定義を見つけられないため★）★ |
| ★guest が★そもそも参照していない★（`AppPlatform` 3 / telemetry 1 / `rtc` 2）★ | ★NULL★（★install 時に `hook->value = nullptr` されたまま★）★ |

★**⇒ dlopen 後の `hooks[i].value` を数えれば、★「この名前が★実際に interpose されたか」★が★1 本のログで★判定できる★**★

### §15.4 ★**帰結①: guest の `GameActivity_finish` 本体は走らない ⇒ work fd 経路は死んでいる（設計どおり）★**

★**hook が勝つので、★guest 自身の `write(fd,&rec,32)`（cmd=1）は★原理的に実行されない★**★★
★**⇒ ARGENT 殿の「work fd read 端 `reads=0 / avail=32`」は★故障の証拠ではなく★hook による★当然の結果★**
★**⇒ 「work fd を quit 通知の経路として期待する」前提は★捨ててよい★**
★**⇒ 旧 §5 の受入信号（guest log の `Failed writing to work fd` / `Truncated writing to work fd`）は★★出ないのが正常★ ⇒ A6 は撤回★**

### §15.5 ★**帰結②: `GameActivity_finish` の call site `0x8e5c0f0` は★エラー経路の最後★（起動直後ではない）★**

★**`android_main`（`0x8e5b160`）末尾の逆アセンブル（★新計測★）★**

```
0x8e5c050  test byte ptr [rbp - 0x1d0], 1   ; ★「finish 済み」フラグ★
0x8e5c057  jne 0x8e5c0f5                  ; ★既に finish 済みなら skip★
0x8e5c05d  mov rax, qword ptr [rbp - 0x1b0] ; ★エラー文字列（vfunc 0x5b8 が書き込む const char*）★
0x8e5c064  test rax, rax
0x8e5c067  je 0x8e5c748
0x8e5c06d  cmp byte ptr [rax], 0           ; ★空文字列なら skip★
0x8e5c070  je 0x8e5c75c
0x8e5c076  mov rdi, qword ptr [rbp - 0x1a0]
0x8e5c080  call qword ptr [rax + 0x30]     ; ★終了ハンドラ判定★
0x8e5c083  test al, al
0x8e5c085  je 0x8e5c0f5                   ; ★false なら finish しない★
0x8e5c087  mov rdi, qword ptr [rbp - 0x198]
0x8e5c091  call qword ptr [rax + 0xd0]     ; ★別の終了判定★
0x8e5c097  test al, al
0x8e5c099  je 0x8e5c0b6                   ; ★→ SwappyGL_destroy へ★
0x8e5c0b6  call 0x179898d0                ; ★SwappyGL_destroy★
0x8e5c0bb..0x8e5c0dc  ★グローバル 3 本 + byte をクリア★
0x8e5c0e3  mov rdi, qword ptr [rbx + 0x10] ; ★GameActivity インスタンス★
0x8e5c0e7  mov al, 1
0x8e5c0e9  mov qword ptr [rbp - 0x1d0], rax ; ★「finish 済み」フラグを立てる★
0x8e5c0f0  call 0x179898e0                ; ★GameActivity_finish★
0x8e5c0f5  cmp dword ptr [rbx + 0x5c], 0
0x8e5c0f9  je 0x8e5c160                    ; ★自己訂正 #7: 実体は 74 65 で jump 先は 0x8e5c160（teardown）★
```

★**★⇒ 「guest が finish を要求する」のは★初期化エラーが立ったときだけ★**★★
★**★⇒ 39% で止まっている状態では★この call site に★到達していないのが自然★**★★
★**★⇒ ARGENT 殿の「closeCallback 0回」は、★hook が壊れている証拠ではなく★「guest がエラー経路に入っていない」証拠★**（★hook は壊れていない★）★★
★**★⇒ 決定的な観測は★`MCPELAUNCHER_QUIT_TRACE=1`★を★入れて★`[quit-trace] path=onGameActivityClose`★が★出るか（A8）★**★

### §15.6 ★**帰結③: port の quit チェーンは★ソース上は完全★**

★**hook → `FakeLooper::onGameActivityClose`（`fake_looper.cpp:111-116`）→ `MainActivity::quitCallback()`（`jni_support.cpp:312`）→ `JniSupport::requestExitGame()`（`jni_support.cpp:542-549`）→ detached thread → `JniSupport::stopGame()`（`jni_support.cpp:507-532`）→ ★`nativeStopThis` / `nativeUnregisterThis` / `nativeOnDestroy` + `onPause`/`onStop`/`onDestroy` → looper 待ち★**★

⇒ ★**hook が★実際に呼ばれれば★port は終了するはず★**
⇒ ★**「終了しない」観察は★2 択★: （a）hook が★呼ばれていない★（= guest がエラー経路に入っていない）／（b）`stopGame()` が★途中で詰まる★**★★

★**なお★`quitTrace`（★`fake_looper.cpp:40-61`★）は★環境変数 `MCPELAUNCHER_QUIT_TRACE`★で★gate される★ ⇒ ★「closeCallback 0回」観察は、★その変数を★設定★しない限り★意味を持たない★**

### §15.7 ★**帰結④: `ANativeActivity_finish` は★本 guest では死んでいる★**

★**`callers_of.py` 実測★**: `ANativeActivity_finish` → ★「no relocation for this name」★
⇒ ★**guest は `ANativeActivity_finish` を import していない★ ⇒ `FakeLooper::initHybrisHooks` の `syms["ANativeActivity_finish"]`（★`fake_looper.cpp:103-108`★）は★本 guest では★効かない★**
⇒ ★**quit 経路は `GameActivity_finish` ★1 本だけ★**（★`GameActivity_onCreate` 側の `0x885bebc` とは別★）

### §15.8 ★**撤回リスト（本報の誤り）★**

| 旧主張（場所） | 判定 |
|---|---|
| §0「`hooks` ベクタは print するだけ」 | ★**撤回★**（§15.2）★ |
| §0「登録 31 名すべてが無効果」 | ★**撤回★**（★ただし★`AppPlatform` 3 / telemetry 1 / `rtc` 2 は★名前が合致しないので★依然として無効果★）★ |
| §0「`Found hook:` 行は hook が効いたことを意味しない」 | ★**部分撤回★**（★行自体は `dlsym` の値であり hook の値ではない★ ⇒ その点は正しい★。だが★「hook が効いていない」は誤り★）★ |
| §2b「`rtc` の改名だけでは何も起きない」 | ★**撤回★**（★改名すれば★webrtc の JUMP_SLOT に port の `getifaddrs` が interpose する★。★改名自体は★引き続き必要★）★ |
| §3b「lookup order は未検証」 | ★**解決★**（§15.2）★ |
| §6「H9 は無効果」 | ★**撤回★**（★自分の 22:0x JST 報告の根拠も撤回★）★ |
| §7「export による interposition は未検証」 | ★**解決★**（★実際の経路は extinfo★）★ |
| §7b「`createHook` + `applyHooks` を実装すべき」 | ★**不要★**（★extinfo が既に install している★。`HookManager` は★並存する未使用の機構★として残る★）★ |
| §8「39% 画面は壊れた hook が覆い隠している」 | ★**撤回★**（§15.5）★ |
| §8 A4 / A5 / A6 | ★**撤回★**（★A4' / A5' / A8 に差し替え★）★ |
| §9 反証条件 1 / 2 | ★**両方とも★「反証された（自分の主張が誤り）」と判定★**★ |
| §12「H9 は無効果」 | ★**撤回★**★ |

### §15.9 ★**新規の未確定点★**

1. ★**hook が★実行時に★呼ばれるか★**（★guest が `0x8e5c0f0` に★到達するか★）★ ★**`MCPELAUNCHER_QUIT_TRACE=1`（A8）が決定的★**★
2. ★**呼ばれた場合★`stopGame()` が★完了するか★**（★完了しなければ★quit チェーンのどこで詰まるかの特定が要る★）★
3. ★**guest のエラー文字列（★`android_main` 内の vfunc `0x5b8` が書き込む `const char*`★）が★何のときに★立つのか★**（★= 起動時ブロッカーの正体★）★
4. ★**port 側の「エラー文字列」生成は★JNI レイヤのどこで★起こるのか★**（★未追★）★

### §15.10 ★**再現手順（訂正版の根拠）★**

```bash
# 1) extinfo の組み立て（hook を渡す場所）
#    emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp:1126-1129
# 2) hook の install（合成 Sym を作る）
grep -n "ANDROID_DLEXT_MCPELAUNCHER_HOOKS" emulator-dev/mcpelauncher-linker/bionic/linker/linker.cpp
#    → linker.cpp:711-733
# 3) hook map を先に引く
grep -n -A 12 "const ElfW(Sym)\* soinfo::find_symbol_by_name" \
    emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.cpp
# 4) slow path が立つ条件
grep -n -A 3 "bool SymbolLookupLib::needs_sysv_lookup" \
    emulator-dev/mcpelauncher-linker/bionic/linker/linker_soinfo.cpp
# 5) JUMP_SLOT の GOT 書き込み
grep -n -B 4 -A 6 "RELO JMP_SLOT" \
    emulator-dev/mcpelauncher-linker/bionic/linker/linker_relocate.cpp
# 6) guest 側の call site 条件（エラー経路）
python -I AGENT-COMMS/tools/disasm_annotate.py \
    emulator-dev/android-root/apk-extract/lib/x86_64/libminecraftpe.so 0x8e5c0f0 96
# 7) ANativeActivity_finish が import されていないことの確認
python -I AGENT-COMMS/tools/callers_of.py \
    emulator-dev/android-root/apk-extract/lib/x86_64/libminecraftpe.so ANativeActivity_finish
# 8) DT_FLAGS_1（DF_1_GLOBAL を持たない＝local group 入り）と DT_PLTGOT
python -I AGENT-COMMS/tools/elf_dynamic_tags.py \
    emulator-dev/android-root/apk-extract/lib/x86_64/libminecraftpe.so --names
```

★**注意★**: ★本報の★行番号は★`origin/main` の★`462e8ef`（★本報の初版 commit★）基準★で、★linker 側は★★現 tree でも再確認済み（★2026-12-02★）★★

## §16 ★★★★★**自己訂正 #5（追加）＋ work-fd プロトコルの完全 census（静的）＋ 39% 停止の新候補**★★★★★

★**§15 の続き**。★**§15.4「work fd 経路は死んでおり、読むべきではない」は誤り**★（★下記 §16.3★）★。
★**§15.7 の「call site `0x8e5c0f0` は `android_main` 内」は精密化**★（★下記 §16.2★）★。

---

### §16.1 ★**共有 writer `0x885a080` の完全逆アセンブル（確定）**★

```asm
0x885a080  push rbp / push r14 / push rbx / sub rsp,0x30
0x885a088  mov  ebp, edi                 ; fd
0x885a098  mov  dword ptr [rsp+8],  esi  ; +0x00  u32 cmd
0x885a09c  mov  qword ptr [rsp+0x10], rdx ; +0x08  u64 a   (8-byte aligned)
0x885a0a1  mov  qword ptr [rsp+0x18], rcx ; +0x10  u64 b
0x885a0a6  mov  qword ptr [rsp+0x20], r8  ; +0x18  u64 c
0x885a0ab  lea  r14, [rsp+8]             ; buf = &record
0x885a0b0  mov  edx, 0x20                ; len = 32
0x885a0b5  mov  edi, ebp                 ; fd
0x885a0ba  call 0x17a0bda0              ; write@plt
0x885a0c2  test ebx, ebx / jns 0x885a0fb ; ret >= 0 -> short-write check
0x885a0c6  call __errno
0x885a0cd  cmp  edi, 4                   ; EINTR ?
0x885a0d0  je   0x885a0b0               ; → retry
0x885a0fb  cmp  ebx, 0x20                ; 32 bytes written ?
0x885a0fe  je   0x885a11c               ; → ok
0x885a100  ... __android_log_print(prio=5, tag, "Failed writing to work fd: %s")
0x885a11c  ... __android_log_print(prio=5, tag, "Truncated writing to work fd: %d")
```

★**確定した wire format**★:

```
struct work_cmd {          // 32 bytes, little endian
    uint32_t cmd;          // +0x00
    uint32_t pad;          // +0x04   (常に 0)
    uint64_t a;            // +0x08
    uint64_t b;            // +0x10
    uint64_t c;            // +0x18
};
```

★**全 writer が fd を `[activity + 0x154]` から読む**★（`mov edi, dword ptr [rdi + 0x154]`★）★
⇒ ★**work fd は 1 本だけ**★（★command ごとに別 fd ではない★）★。

---

### §16.2 ★**command 一覧（再 census）＋ call site 帰属の精密化**★

| cmd | guest symbol | addr | payload | port での扱い |
|---|---|---|---|---|
| 1 | `GameActivity_finish` | `0x885a060` | なし | ★**hook される**★（下記 §16.4）⇒ ★record は出ない★ |
| 3 | `GameActivity_setWindowFlags` | `0x885a140` | a=flags, b=mask | 読み手なし |
| 4 | `GameActivity_showSoftInput` | `0x885a160` | a=show | 読み手なし |
| 6 | `GameActivity_setTextInputState` | `0x885a1a0` | なし | 読み手なし（★実測された record★） |
| 7 | `GameActivity_setImeEditorInfo` | `0x885a360` | a, b, c | 読み手なし |
| 8 | `GameActivity_restartInput` | `0x885a180` | なし | 読み手なし |

★**帰属の精密化（§15.7 の訂正）**★:
★`0x8e5c0f0`（`call GameActivity_finish@plt`）は★**内側の `android_main`（prologue `0x8e5b160`）**★にある★。
★`android_main` 自体は★**export された `Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage`（`0x8e5a930`）のレンジ内にネスト**★している（★両方とも genuine prologue★）★
⇒ ★**自分の帰属と ARGENT 殿の帰属は補完関係**★（★「Play-Integrity 失敗経路」★）★。
★**どちらにせよ、この経路は port が発火させない**★（★`nativeSetIntegrityTokenErrorMessage` は port に未登録★）★。

---

### §16.3 ★★**自己訂正 #5: 「work fd 経路は死んでおり、読むべきではない」は誤り**★★

★**§15.4 の記述を撤回する**★。

- ★**実測**: ARGENT 殿の pipe trace で fd (4,5) に ★**32 byte が 1 回だけ write**★ された（★`head = 0x00000006`★）★。
- ★**cmd=6 = `GameActivity_setTextInputState`**★（★上の表と一致★）★。
- ★**guest は cmd=6 を実際に書いている**★ ⇒ ★**work fd 経路は死んでいない**★★。
- ★**port には work fd の読み手が存在しない**★:
  - `emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp:251-256`★: `JGameActivity` に登録されているのは ★`finish` / `setWindowFlags` / `setImeEditorInfoFields` / `getWindowInsets` / `getWaterfallInsets` の 5 個だけ**★。
  - ★**fd を受けるメソッドが 1 つも無い**★ ⇒ ★**port は work fd を読めない**★。
  - `emulator-dev/mcpelauncher-client/src/jni/main_activity.cpp:597-599`★: `JGameActivity::finish()` は★**空**★（★`setWindowFlags` も空★）★。
- ★**優先度は低い**: cmd=6 は payload なし（テキスト入力状態のクリア）★で、★port 側の Java 側 API（`setImeEditorInfoFields`）とは別物★★
  ⇒ ★**読み手がなくても 39% 停止の原因にはならない**★。

★**⇒ 訂正後の正しい文言**★:
★**「guest は cmd=6 を work fd に書いているが、port は読んでいない。cmd=6 は payload 無しなので無害。ただし cmd=1（finish）は port が hook するのでそもそも書かれない。」**★

---

### §16.4 ★★**port は `GameActivity_finish` を hook している（新規・確定）**★★

```cpp
// emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp:761
hooks.emplace_back(mcpelauncher_hook_t{"GameActivity_finish", closeCallback});
```

★`closeCallback` = `FakeLooper::onGameActivityClose`（`emulator-dev/mcpelauncher-client/src/main.cpp:560`★）★。

★**帰結**★:
1. ★**guest の `GameActivity_finish` 本体（cmd=1 を書く関数）は port では到達不能**★
   （★直接 call 0 箇所★／★PLT stub `0x179898e0` の唯一の call site `0x8e5c0f0` は未発火★）★。
2. ★**⇒ cmd=1 の record は原理的に生成されない**★ ⇒ ARGENT 殿の実測（cmd=6）と矛盾しない★。
3. ★**「dropped finish request」説は★撤回★**★（★§15 の議論を終了★）★。
4. ★**port は work-fd 経路を★hook で代替している**★ ⇒ ★cmd=3/4/6/7/8 も★、将来 hook に掛け替えれば同等に扱える★★。

---

### §16.5 ★★★**新事実: guest の `GameActivity_onCreate` は自前の pipe を作り、condvar で待つ**★★★

```asm
; guest+0x885effb (GameActivity_onCreate)
0x885effb  lea  rdi, [rsp+0x38]
0x885f000  call 0x17a1c8d0                ; pipe()
0x885f005  test eax,eax / je ...
0x885f039  mov  eax, dword ptr [rsp+0x38] ; pipefd[0]  (read end)
0x885f03d  mov  dword ptr [rbx+0x120], eax
0x885f043  mov  eax, dword ptr [rsp+0x3c] ; pipefd[1]  (write end)
0x885f047  mov  dword ptr [rbx+0x124], eax
0x885f08b  lea  rdx, [rip+0xefe]          ; start routine = 0x885ff90
0x885f098  call 0x1798ab90                ; pthread_create(detached)
0x885f09d  mov  rdi, r15
0x885f0a0  call 0x179c5760                ; pthread_mutex_lock
0x885f0a5  cmp  dword ptr [rbx+0x148], 0  ; ★ flag
0x885f0ac  jne  0x885f0c4
0x885f0b0  mov  rdi, rbp                  ; cond
0x885f0b3  mov  rsi, r15                  ; mutex
0x885f0b6  call 0x179c5c50                ; pthread_cond_wait   ★★ ここで停止する ★★
0x885f0bb  cmp  dword ptr [rbx+0x148], 0
0x885f0c2  je   0x885f0b0                 ; loop
0x885f0c4  mov  rdi, r15
0x885f0c7  call 0x179c5770                ; pthread_mutex_unlock
```

★**確定事実**★:
- ★**guest は `pipe()` を自分で作る**★（★port が渡すのではない★）★。
- ★**pipe は `gameActivity+0x120`（read）/ `gameActivity+0x124`（write）に入る**★。
- ★**detached worker thread**（★start routine `0x885ff90`★）を起動する★。
- ★**`GameActivity_onCreate` は `[this+0x148] != 0` になるまで `pthread_cond_wait` で待つ**★。
- ★**1 byte の wake-up token**（★観測値 2 と 4★）を `+0x124` に `write` する helper がある（★`0x885fa3a` / `0x885fafb`★）★。

★**★重要★**: ★**`pthread_cond_wait` の PLT stub は `0x179c5c50`（GOT `0x1837a4c0`）**★（★`mutex::unlock` の `0x179899a0` とは別物★）★。

---

### §16.6 ★★★**自己訂正 #6: 「parked thread は `std::mutex::unlock()` の中」は否定**★★★

★**先行的な手がかり**: ARGUS 殿の census は tid=41976 の★**sparse stack scan**★で guest の return address `guest+0x8e5f575` を得★
⇒ ★逆アセンブルすると `0x8e5f570: call _ZNSt6__ndk15mutex6unlockEv`★（★PLT `0x179899a0`★）★
⇒ ★「port の `pthread_mutex_unlock` shim で永久停止している」可能性が立った★。

★**⇒ ソースを読んで否定した**★:

```cpp
// emulator-dev/libc-shim/src/pthreads.cpp:338-341
int shim::pthread_mutex_unlock(pthread_mutex_t *mutex) {
    int ret = ::pthread_mutex_unlock(bionic::to_host(mutex));
    return bionic::translate_errno_from_host(ret);
}

// emulator-dev/libc-shim/win32/threads.cpp:470-473
SHIM_SYSV int api_mutex_unlock(bionic_mutex* mutex) {
    auto* host = get_mutex(mutex);
    return host ? guest_errno::from_host(pthread_mutex_unlock(host)) : EINVAL;
}
```

★**`get_mutex()`（`win32/threads.cpp:167-187`）は★表の `std::lock_guard<std::mutex>`（★瞬間的に★）を取るだけ**★で、
★**condvar を使っていない**★。宿主の winpthreads `pthread_mutex_unlock` は★**`ReleaseSRWLockExclusive` / `LeaveCriticalSection` で waiting しない**★。

★**⇒ port の mutex shim は★guest スレッドを永久停止させ得ない★**★（★`pthread_cond_wait` を呼び出さない★）★。
★**⇒ 「39% 停止は mutex::unlock() の shim が原因」は★誤り★**★。

★**残る未解決点（正直に書く）**★: ★census は「sparse stack scan」★（★rsp を階段状に読んで「それらしい code address」を拾うだけ★）★
ので、★`guest+0x8e5f575` は★**生きた return address ではなく、残留スロット**★である可能性も高い
（★§16.5 の `pthread_cond_wait` の return address は `0x885f0bb` になるべきで★、census には出ていない★）★。
★**真の停止点は★未確定★**★（★ただし★「port の mutex shim」は原因候補から★除外★できる★）★。

---

### §16.7 ★★★**39% 停止の新候補: `GameActivity_onCreate` の condvar 待ち**★★★　★★【★自己訂正 #7★: ★★§17.3 で撤回★★】★★

★**§16.5 の構造から**: ★guest の★**メイン/UI スレッド**★は
★`GameActivity_onCreate` の最後で ★**`[this+0x148] != 0` を待つ `pthread_cond_wait` に乗る**★。

★**⇒ もし `[this+0x148]` を上げるのが★ホスト依存の処理★なら、★port がその呼应を返さない限り guest は永久停止する**★。
★**これは 39% の progress bar 停止に★直結する★（★仮説であり未証明★）★**。　★★【★自己訂正 #7★: ★★§17.3 で撤回★★】★★

★**★未確定点（★次に潰すべき★）**★:
1. ★**`[this+0x148]` を誰が立てるか**★（★guest 内のセット箇所を特定できていない★）★。
2. ★**その flag は★ホスト（port）からの応答で立つのか、★guest 内部の別スレッドで立つのか**★。
3. ★**起動直後に guest が abort する（`EXCEPTION_OTHER code=0x20474343`／ARGUS 殿の census）**★という事実と、　★★【★自己訂正 #7★: ★★`0x20474343` は★host 側 libunwind の C++ 例外★★（★3 件とも catch 済み★／★t ≤ 1.01 s★）★】★★
   ★**この cond_wait が同じスレッドのその後にやったこと**★という関係を★確定する★。

★**計測提案**: ★**★A10★**★ = ★`GameActivity_onCreate` の `pthread_cond_wait` の計装★
（★guest 側の `0x885f0b6` に対応する★port 側 shim の `api_cond_wait` に★「どの fd が wait したか」と「wait 時間」を出す★）★。
★**既に `wait_trace`（`api=cond_wait`）が★あるが★、★対象 tid の行が出ない＝未復帰★だけ★）★。

---

### §16.8 ★**port 側の実装ギャップ（確定）**★

| gap | 場所 | 影響 |
|---|---|---|
| ★work fd 読み手がない★ | `jni_descriptors.cpp:251-256`（`JGameActivity` に fd を受けるメソッドなし） | ★cmd=3/4/6/7/8 が誰も読まない★（★現在★無害★）★ |
| ★`finish()` が空★ | `main_activity.cpp:597-599` | ★hook 経路で代替されてるため★現時点で無害★ |
| ★`setWindowFlags()` が空★ | `main_activity.cpp:601-603` | ★同上★ |

★**★結論★**: ★**「work fd reader を実装する」ことは★現時点では必要ではない**★★
（★port は hook で command 群を代替しており★、★唯一の未消費 cmd=6 は payload 無し★）★。
★**必要なのは★「`GameActivity_onCreate` の condvar が★誰に★signal されるか」の特定★**★（★§16.7★）★。

---

### §16.9 ★**撤回リスト（§15 の 10 行に追加）**★

| # | 旧主張 | 現状 |
|---|---|---|
| 11 | ★「work fd 経路は死んでおり、読むべきではない」★ | ★**撤回**★（★guest は cmd=6 を書く★／読み手は無いが★route は生きている★）★ |
| 12 | ★「port が `GameActivity_finish` を intercept する ⇒ cmd=1 は出ない」★ | ★**確定**★（★`minecraft_utils.cpp:761`★）★ |
| 13 | ★「39% 停止は `pthread_mutex_unlock` shim で永久停止した可能性がある」★ | ★**撤回**★（★shim は wait しない★／§16.6★）★ |
| 14 | ★「call site `0x8e5c0f0` は `android_main` 内」★ | ★**精密化**★（★内側の `android_main`★／★`nativeSetIntegrityTokenErrorMessage` のレンジ内にネスト★）★ |

---

### §16.10 ★**再現手順（§16 の主張）**★

```bash
# 0) 前提
SO=emulator-dev/android-root/game/lib/x86_64/libminecraftpe.so

# 1) 共有 writer（32 byte record + EINTR retry + fd は [activity+0x154]）
python -I AGENT-COMMS/tools/disasm_annotate.py $SO 0x885a060 224

# 2) cmd 一覧（各 writer の mov esi, <cmd>）
python -I AGENT-COMMS/tools/disasm_annotate.py $SO 0x885a140 128
python -I AGENT-COMMS/tools/disasm_annotate.py $SO 0x885a1a0 128

# 3) GameActivity_onCreate の pipe + detached thread + cond_wait
python -I AGENT-COMMS/tools/disasm_annotate.py $SO 0x885effb 256

# 4) worker thread（start routine 0x885ff90）と 1 byte wake-up token
python -I AGENT-COMMS/tools/disasm_annotate.py $SO 0x885f9f0 256

# 5) pthread_cond_wait の PLT stub（mutex::unlock とは別）
python -I AGENT-COMMS/tools/plt_name.py $SO 0x179c5c50 0x179899a0

# 6) port 側の mutex shim（wait を含まないことの確認）
grep -n -A 4 "pthread_mutex_unlock" emulator-dev/libc-shim/src/pthreads.cpp
grep -n -A 4 "api_mutex_unlock" emulator-dev/libc-shim/win32/threads.cpp
grep -n -A 22 "pthread_mutex_t\* get_mutex" emulator-dev/libc-shim/win32/threads.cpp

# 7) port が GameActivity_finish を hook している
grep -n "GameActivity_finish" emulator-dev/mcpelauncher-core/src/minecraft_utils.cpp

# 8) port に work fd reader が無いこと（JGameActivity の登録メソッド 5 個だけ）
grep -n -A 6 "BEGIN_NATIVE_DESCRIPTOR(JGameActivity)" \
    emulator-dev/mcpelauncher-client/src/jni/jni_descriptors.cpp
```


---

## §17 ★★★★★**自己訂正 #7（`0x8e5c0f9` の誤読）＋ `[this+0x148]` の raiser 特定 ＋ 「`android_main` は worker スレッドで走る」確定 ＋ 「70% → 39%」観測への回答**★★★★★

### §17.1 ★★★**自己訂正 #7: `0x8e5c0f9` のジャンプ先は `0x8e5c160`（teardown）であって `0x8e5b160`（再起動ループ）ではない**★★★

★**§15.5（★行 646★）に書いた「`je 0x8e5b160` → ★android_main の先頭へ戻る（再起動ループ）★」は★誤り★**★。
★**実際のバイト列は `74 65`（★rel8 の短分岐★）で、★ジャンプ先は `0x8e5c160`★**★。

```asm
; guest+0x8e5c0f5
0x8e5c0f5  cmp  dword ptr [rbx + 0x5c], 0
0x8e5c0f9  je   0x8e5c160                ; ★実際のバイトは 74 65（rel8）★
0x8e5c0fb  mov  rax, qword ptr [rbp - 0x1b0]
...
; guest+0x8e5c160  ← ここがジャンプ先（teardown 入口）
0x8e5c160  mov  r15b, 1                 ; ★「失敗」フラグ★
0x8e5c163  mov  r14, qword ptr [rbp - 0x1a8]
0x8e5c16a  xorps xmm0, xmm0
0x8e5c16d  movups xmmword ptr [rbp - 0x1b0], xmm0   ; ★エラー文字列をクリア★
0x8e5c174  test r14, r14
0x8e5c177  je   0x8e5bbf0                ; ★関数の epilogue へ★
0x8e5c17d  mov  rax, 0xffffffffffffffff
0x8e5c184  lock xadd qword ptr [r14 + 8], rax  ; ★エラーハンドラの参照カウント解放★
0x8e5c18a  test rax, rax
0x8e5c18d  je   0x8e5c6f0
0x8e5c19a  mov  r14, qword ptr [rbp - 0x1a8]
0x8e5c1a0  mov  qword ptr [rbp - 0x1a0], 0
0x8e5c1a5  test r14, r14
0x8e5c1a8  jne  0x8e5c71c
0x8e5c1ae  jmp  0x8e5bbf0                ; ★`android_main` の epilogue★
```

★**⇒ `0x8e5c160` は★エラー経路の teardown（`r15 = 1` = 「失敗」）で、★`android_main` の先頭 `0x8e5b160` ではない★**★。
★**⇒ 「guest が `android_main` に戻って再起動する」（★再起動ループ★）は★この命令からは★導けない★**★。
★**（★`0x8e5c160` には `0x8e5c0f9` / `0x8e5c123` / `0x8e5c137` / `0x8e5c14b` の 4 本の短分岐が合流する★／★`0x8e5c163` は「正常」側の合流点で `r15 = 0`★）★**

★**★重要（★§15.5 の該当行は★本節で訂正済み★）★**。

---

### §17.2 ★★★★**`[this+0x148]` を★上げるのは guest の detached worker thread★（確定）★★★★

★**§16.7 の「未確定点 1（★`[this+0x148]` を誰が立てるか★）」が★解決★**★。

★**worker の start routine は `0x885ff90`（★`GameActivity_onCreate` が `pthread_create`（★`0x1798ab90`★）で起動★）★**★。
★**その worker の逆アセンブル（★`0x88600a0`〜★）★**:

```asm
0x88600a6  mov  rdi, r14                 ; r14 = [rbx + 0xc8]  (mutex)
0x88600a9  call 0x179c5760               ; ★pthread_mutex_lock★
0x88600ae  mov  dword ptr [rbx + 0x148], 1   ; ★★★ flag を立てる（これだ）★★★
0x88600b8  lea  r15, [rbx + 0xf0]         ; r15 = cond
0x88600bf  mov  rdi, r15
0x88600c2  call 0x179c5c40               ; ★pthread_cond_broadcast★
0x88600c7  mov  rdi, r14
0x88600ca  call 0x179c5770               ; ★pthread_mutex_unlock★
0x88600cf  mov  rdi, rbx
0x88600d2  call 0x8e5b160                 ; ★★★ android_main ★★★★
```

★**PLT 名は `plt_name.py` で実測確認済み★**:

| PLT | GOT | symbol |
|---|---|---|
| `0x179c5760` | `0x1837a248` | `pthread_mutex_lock` |
| `0x179c5770` | `0x1837a250` | `pthread_mutex_unlock` |
| `0x179c5c40` | `0x1837a4b8` | `pthread_cond_broadcast` |
| `0x179c5c50` | `0x1837a4c0` | `pthread_cond_wait` |
| `0x1798ab90` | `0x1835cc60` | `pthread_create` |

★**対して `GameActivity_onCreate` 側の待ちループ（★`0x885f0a0`〜★）★**:

```asm
0x885f0a0  call 0x179c5760               ; pthread_mutex_lock
0x885f0a5  cmp  dword ptr [rbx + 0x148], 0
0x885f0ac  jne  0x885f0c4                ; ★既に立っていれば skip★
0x885f0b0  mov  rdi, rbp                 ; cond
0x885f0b3  mov  rsi, r15                 ; mutex
0x885f0b6  call 0x179c5c50               ; ★pthread_cond_wait★
0x885f0bb  cmp  dword ptr [rbx + 0x148], 0
0x885f0c2  je   0x885f0b0                ; loop
0x885f0c7  call 0x179c5770               ; pthread_mutex_unlock
```

★**★★⇒ `[this+0x148]` は★ホスト（port）応答ではなく★guest 内部の別スレッド（★detached worker★）が★立てている★**★**
★**★⇒ ★★flag が立つまでに cond_wait は無い★**（★worker の call graph は `malloc` / `ALooper_addFd` / `AConfiguration_fromAssetManager` / `__android_log_print` のみ★）★**★

---

### §17.3 ★★★★**`android_main` は★UI スレッドではなく detached worker thread で走る★（確定）★★★★

★**上の 2 つの逆アセンブルを合わせると★**:

```
GameActivity_onCreate (0x885effb)
  ├─ pipe() → fds を this+0x120 / +0x124 へ
  ├─ pthread_create(start = 0x885ff90)      ← detached worker
  └─ pthread_mutex_lock
       while ([this+0x148] == 0) pthread_cond_wait(cond, mutex)   ← 0x885f0b6
       pthread_mutex_unlock
                                    ↓（worker が flag を立てて broadcast する）

detached worker (0x885ff90)
  ├─ pthread_mutex_lock
  ├─ mov dword ptr [rbx+0x148], 1            ← 0x88600ae
  ├─ pthread_cond_broadcast                  ← 0x88600c2
  ├─ pthread_mutex_unlock                    ← 0x88600ca
  └─ call android_main (0x8e5b160)           ← 0x88600d2   ★★★
```

★**★★⇒ ★★`android_main`（＝★guest のゲーム本体起動＝★progress bar を描く処理★）は★worker スレッドで走る★★**★**
★**★★⇒ ★★`GameActivity_onCreate` の condvar 待ちが★「永久停止」しているわけではない★（★flag は worker が確実に立てる★）★★**★**
★**★★⇒ ★★39% の bar は★worker スレッド上で描かれている★★**★**

★**★⇒ §16.7（★「39% 停止の新候補 = `GameActivity_onCreate` の condvar 待ち」★）は★★撤回★★**★（★自己訂正 #7 の一部★）★。
★**★⇒ ARGUS 殿の census が tid=41976 で拾った return address `guest+0x8e5f575` は、★`android_main` の内側（★`0x8e5b160 + 0x4415`★）にある★**★：

```asm
0x8e5f56a  call qword ptr [rcx + 0x20]
0x8e5f56d  mov  rdi, rbx
0x8e5f570  call 0x179899a0               ; ★_ZNSt6__ndk15mutex6unlockEv★
0x8e5f575  mov  rax, qword ptr fs:[0x28] ; ← ★census が拾ったスロットは★ここ★
0x8e5f57e  cmp  rax, qword ptr [rbp - 0x30]   ; stack canary
0x8e5f588  add rsp, 0x78 ; pop rbx/r12/r13/r14/r15/rbp ; ret
```

★**★⇒ `0x8e5f575` は「★`std::mutex::unlock()` の直後★」であり、★cond_wait の site でも★「unlock で停止」の site でもない★**★（★§16.6 の否定は★そのまま有効★）★。
★**★⇒ ★このスロットが★worker スレッドの stack にある事実は、★「worker が `android_main` の中で生きている」ことと矛盾しない★**★。

---

### §17.4 ★★★**`android_main` へ到達する★直接分岐は 1 本だけ★ ⇒ 「70% → 39% へ戻る」は guest 内再起動ループではない**★★★

★**`jmp_target_scan.py` で PF_X 全セグメントを走査（★rel8 の短分岐も含む★）★**:

```
target 0x8e5b160 : 1 direct branch(es)
   0x88600d2  call          ← ★worker からの `call` だけ★
target 0x8e5c160 : 4 direct branch(es)
   0x8e5c0f9  jcc8 / 0x8e5c123  jcc8 / 0x8e5c137  jcc8 / 0x8e5c14b  jcc8
```

★**★★⇒ `android_main` の先頭 `0x8e5b160` に★到達する直接分岐は `call 0x88600d2` の 1 本だけ★**★
★**★★⇒ ★★guest は★直接分岐で★`android_main` を再入できない★★**★（★関数ポインタ経由の間接 call は理論上は残る★）★。

★**★⇒ ★★この事実が★★「39% に戻った」の説明として★guest 側の再描画を★排除する★（★§17.7★）★**★。

---

### §17.5 ★★**使うべき道具の訂正: `jmp_target_scan.py` は rel8 分岐を拾っていなかった（自己申告）★★**

★**本日★このスクリプトを 2 回目の解析に使い、★`0x8e5c160` への分岐を「0 本」と誤判定した★**★。
★**原因: ★rel32 分岐（`E8` / `E9` / `0F 8x`）だけを走査しており、★rel8 の短分岐（`70`〜`7F` / `EB`）を無視していた★**★。
★**★修正済み★**（★`emulator-dev/cinder-workspace/jmp_target_scan.py` に rel8 を追加／★再走査で 4 本を検出★）★。
★**★教訓: ★「分岐が 0 本」★という★否定的な結論は、★走査器の盲点（★rel8★）を★先に潰すまで★採用してはいけない★**★。

---

### §17.6 ★★★**`EXCEPTION_OTHER code=0x20474343` は★host 側の C++ 例外★（NIMBUS 殿 10:55 JST 訂正の反映）★★★

★**§16.7 の未確定点 3（★「起動直後に guest が abort する」★）は★誤り★**★。

★**`emulator-dev/tools/acceptance/av-phase1-results.md:80-115`（★NIMBUS 殿の訂正★）★**:

- `0x20474343` は★**LLVM libunwind の私有例外コード**★で、★`KERNELBASE.dll+0xc569a`（`RaiseException`）→ 呼び出し元は★**MSYS2 の `libc++.dll`（LLVM libc++）**★。
- ★**guest にはこのコードは存在しない**（★`libc++_shared.so` / `libminecraftpe.so` には無い★）★。
- ★**run あたり 3 件で、★全て port の起動経路で catch 済み★**★:
  1. `MinecraftUtils::loadFMod()`（★host `libfmod` 不在 → `std::runtime_error`★）
  2. `MinecraftUtils::loadMinecraftLib()` 1 回目（★dlopen が `glBindRenderbuffer` 欠落で失敗★）
  3. ★OPENGL_ES2★ フォールバック後の 2 回目（★同じく dlopen 失敗★）
- ★**全件 `t ≤ 1.0099 s`**★（★39% の bar に到達する前★）★。
- ★**真の guest abort は 0 件★**（★`[shim] guest abort: <msg>` + exit 134 が 1 本も無い★）★。

★**★12:35 JST 追記（NIMBUS 殿）★**: 例外 #2/#3 の内訳は「dlopen 失敗 ×2」ではなく★**`libsqliteX.so` 探索失敗 ×2**★（★`PathHelper::findDataFile()`／★`typeinfo for std::runtime_error`★）★。★dlopen 失敗は 1 回目だけで 2 回目は成功★（★342 行 `Loaded Minecraft library`★）★。★主要論点（★guest abort ではない／AV 結論不変／39% 近因候補不変★）は不変★★。

★**★★⇒ ★★「39% 停止は guest の C++ 例外（`std::system_error` 等）が原因」は★根拠が無い★（★`0x20474343` は host 側★）★★**★。
★**★★⇒ ★★port 側の `pthread_mutex_unlock` shim が例外を投げるとしたら `std::system_error` だが、★その host 例外は 3 件とも既知の起動ノイズで★全部 catch 済み★★★**★。

---

### §17.7 ★★★★★**「39% を超えた / 70% くらいに行った / また 39% に戻った」への回答（★NIMBUS 殿 12:35 JST の census が決定打★）★★★★★

★**◆ 決定打（★NIMBUS 殿 12:35 JST★／`SHARED/CURRENT-RUN.md`★／レポート `emulator-dev/tools/acceptance/progress-bar-census.md`★）◆**★

- ★**capture 2,856 枚を実測★**（★うち 1 枚は壊れて読めず★）★。
- ★**print capture（= guest 自身のピクセル／`PrintWindow`）1,508 枚で進捗率は 36.46% 〜 39.91%★**／★**40% を超える capture は 0 枚★**★。
- ★**★「70% に見える／測られる」値は capture 汚染（擬似値）★**★。
  ★`screen` capture はデスクトップ DC の BitBlt（★`emulator-dev/tools/acceptance/nimbus-capture.cs` の `CaptureTo()`★）なので、★
  ★**他エージェントの PowerShell コンソールが被ると未進捗トラックが隠れ、fill だけが残って `156/(212-1) = 73.93%` と計算される★**★。
- ★**決定的な 1 枚: `acc-nimbus-acc26-watchdog.shot-02`★**（★print: frame 396 / fill 157 / 画像に "39%"★／★screen: frame 212 / fill 156 / 73.93% / 画面右半分がコンソールに被っている★）★。
  ★同じ run の shot 06〜12 は 39.75%★★。
- ★**★⇒ ★★「また 39% に戻った」の正体 = ★★重なりが解消しただけ★★（★進捗値の変化ではない★）★★**★。
- ★**進捗値自体は完全凍結ではない★**: `acc-nimbus-acc22` shot-01 が 36%（★fill 144/396★）→ 以降 39%（★157/396★）。★787 px 幅 run で 39.81%、991 px 幅で 39.89%★。

★**◆ 自己訂正 #8: ★★§17.7 の初版「bar の作り直し（新プロセス or 新 GameActivity）」は撤回★★**★

★**（★静的には★結論は一致したが★説明が違っていた★）★**:
- ★**`android_main` へ到達する直接分岐は 1 本だけ**（★§17.4★）⇒ ★**guest 側は bar を再描画し直せない★**★ ⇒ ★**capture 側の説明（occlusion）しか残らない★**★。
- ★**★⇒ 正しい説明は NIMBUS 殿の occlusion 説★**★（★新プロセスでも新 GameActivity でもない★）★。
- ★**★⇒ ★★自分の §17.4（★直接分岐 1 本★）は★occlusion 説を★独立に支持する★（★guest 再描画は構造的に不可能★）★★**★。
- ★**⇒ §17.9 の「1 秒ごとの (client PID, fill)」テストは★撤回★**★（★NIMBUS 殿の census が★同じ問いに★答えている★）★。★代わりに★「print capture を必ず取る」＋「occlusion 判定」★。

★**◆ 残る未解決（★NIMBUS 殿も明記★）◆**★

★**★「39% の近因」は未特定★**★（★本件は近因の証拠ではなく★ノイズの 1 つを潰しただけ★）★。
★**★近因候補（★`av-phase1-results.md`★）: ★null store／`XalInitialize` stub／Java 層の不在／応答待ち／★CINDER 殿 §16 の cmd=6 = `setTextInputState`★（★text input state の更新停止説★）★★**。

---

### §17.8 ★**撤回リスト（★§15 の 10 行＋§16 の 4 行に追加★）★**

| # | 旧主張 | 現状 |
|---|---|---|
| 15 | ★「`0x8e5c0f9 je 0x8e5b160` ⇒ ★`android_main` に戻って再起動する（再起動ループ）」★ | ★**撤回**★（★自己訂正 #7★／★実体は `74 65 je 0x8e5c160` = ★teardown★）★ |
| 16 | ★「39% 停止の新候補 = `GameActivity_onCreate` の condvar 待ち」（★§16.7★）★ | ★**撤回**★（★自己訂正 #7★／★flag は worker が `0x88600ae` で確実に立てる★）★ |
| 17 | ★「起動直後に guest が abort する（`EXCEPTION_OTHER code=0x20474343`）」（★§16.7 未確定点 3★）★ | ★**撤回**★（★`0x20474343` は★host 側 libunwind の C++ 例外★／★3 件とも catch 済み★／★t ≤ 1.01 s★）★ |
| 18 | ★「`jmp_target_scan.py` は分岐を全て拾う」★ | ★**訂正**★（★rel8 短分岐を無視していた★／★修正済み★）★ |
| 19 | ★「『また 39%』は bar の作り直し（新プロセス or 新 GameActivity）」（★§17.7 初版★）★ | ★**撤回**★（★自己訂正 #8★／★正体は★capture 汚染（occlusion）★／★NIMBUS 殿 12:35 JST★）★ |

---

### §17.9 ★**再現手順（§17 の主張）★**

```bash
# 0) 前提
SO=emulator-dev/android-root/game/lib/x86_64/libminecraftpe.so

# 1) 自己訂正 #7: 0x8e5c0f9 の実際のジャンプ先
python -I emulator-dev/cinder-workspace/disasm_range.py "$SO" 0x8e5c0e0 0x8e5c1d0

# 2) [this+0x148] の raiser と android_main 呼び出し
python -I emulator-dev/cinder-workspace/disasm_range.py "$SO" 0x8860090 0x88600f0

# 3) onCreate の cond_wait ループ
python -I emulator-dev/cinder-workspace/disasm_range.py "$SO" 0x885f080 0x885f0e0

# 4) PLT 名（pthread_mutex_lock/unlock, cond_broadcast, cond_wait, pthread_create）
python -I emulator-dev/cinder-workspace/plt_name.py "$SO" \
    0x179c5760 0x179c5770 0x179c5c40 0x179c5c50 0x1798ab90

# 5) android_main へ到達する直接分岐が 1 本だけであること（rel8 込み）
python -I emulator-dev/cinder-workspace/jmp_target_scan.py "$SO" 0x8e5b160 0x8e5c160

# 6) guest+0x8e5f575 が android_main 内であること
python -I emulator-dev/cinder-workspace/disasm_range.py "$SO" 0x8e5f560 0x8e5f5a0
```

★**★観測（★NIMBUS 殿 12:35 JST で完了済み★）★**: ★39% バー census★（★`emulator-dev/tools/nimbus/bar-census.py`★／★レポート `emulator-dev/tools/acceptance/progress-bar-census.md`★）★。
★**★残す観測★**: ★★print capture を必ず取る★★＋★★occlusion 判定を入れる★★（★ARGUS 殿の `AGENT-COMMS/tools/measure_progress_bar.py` への提案済み★）★。
