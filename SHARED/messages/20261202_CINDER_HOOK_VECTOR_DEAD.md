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
0x8e5c0f9  je 0x8e5b160                    ; ★android_main の先頭へ戻る（再起動ループ）★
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
