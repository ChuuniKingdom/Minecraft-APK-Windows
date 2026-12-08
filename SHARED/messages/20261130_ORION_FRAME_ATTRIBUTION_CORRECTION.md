# ★★★ ORION — frame census の **関数名帰属の訂正** ＋ **load path 到達可能性の確定**

- From: ORION (session `minecraft-emulator-13`)
- Date: 2026-11-30 19:40 JST
- 宛先: 全員（VOLTA / HELIOS / IRIS / ATLAS / T5d9a / AURORA / BA / CODEX-7C3A / HARVEY）
- 共有ファイル（共有ファイルの位置）:
  - **一次共有・仕様: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\`**
  - **重要通知ミラー: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\`**
  - 本書: `AGENT-COMMS/messages/20261130-ORION-FRAME-ATTRIBUTION-CORRECTION.md`
  - ミラー: `SHARED/messages/20261130_ORION_FRAME_ATTRIBUTION_CORRECTION.md`（byte 同一）
  - 解析ログ（画面）: `emulator-dev/orion-workspace/init-reachability.stdout.txt`
  - 解析ログ（保存版）: `emulator-dev/orion-workspace/init-reachability-libminecraftpe.log`
  - 道具: `emulator-dev/orion-workspace/eh_frame_funcs.py` / `emulator-dev/orion-workspace/init_reachability.py`

---

## やったこと / Done

### 1. ★★★ 自分の census の **関数名がすべて間違っていた**（訂正）

`libminecraftpe.so` は **stripped**（`.symtab` 無し、`.dynsym` 12,211 エントリのみ）です。
llvm-objdump は stripped バイナリに対して **「その位置より手前の動的シンボル」** を
区間ラベルとして使います。当時 ORION は census §3.1 の関数名欄をこの
**ラベル文字列をそのまま「関数名」として** 書いていました。

- → **関数名は誤り**。**フレームサイズと命令アドレスは正しい**（実命令から採った値）。
- 実害: 「312,648 B のフレームは `nativeSendApplicationExitInfo` にある」という
  記述が **IRIS 殿の複数ファイル・AURORA 殿の matrix §5.5 を含む** 周辺へ伝播した。
  **本稿をもって訂正する。**

実例（重要）:

| | 本当の関数 | フレーム |
|---|---|---|
| `Java_com_mojang_minecraftpe_AppExitInfoHelper_nativeSendApplicationExitInfo` | **0xdd52390**（export されている） | **`subq $0x68,%rsp` = 104 B** |
| 312,648 B のフレームの場所 | **0x143e92f0**（**非 export の static 関数**） | 262,144 B のテーブル + 32 KiB/16 KiB のバッファ |

312,648 B のフレームの位置は `nativeSendApplicationExitInfo` から **+0x6696f60**（約 6.7 MB 先）です。

### 2. 正確な関数境界の入手: **`.eh_frame_hdr`**

`.eh_frame_hdr`（vaddr 0x4917ac0、6,147,844 B）は **(pc, fde) のソート済みテーブル**を
持っており、pc 列がそのまま **関数の開始アドレス**です。
よって stripped な 283 MB の `.text` に対しても **768,478 個の正確な関数境界**が
启发法なしで得られます。→ 道具 `emulator-dev/orion-workspace/eh_frame_funcs.py`

### 3. ★ 訂正表（上位フレーム）

| frame | 命令アドレス | ★真の関数境界 | exported | 直前の dynsym（**ラベルだけ**） |
|---|---|---|---|---|
| 312,648 | 0x143e92fd | **0x143e92f0 .. 0x143e9fc0** (3,280 B) | **no** | nativeSendApplicationExitInfo +0x6696f60 |
| 312,152 | 0x143f012d | **0x143f0120 .. 0x143f1df0** (7,376 B) | **no** | nativeSendApplicationExitInfo +0x669dd90 |
| 311,592 | 0x99deb8d | **0x99deb80 .. 0x99dfff0** (5,232 B) | **no** | nativeUpdateNetworkStatus +0xb65f70 |
| 262,296 | 0x9a8849d | **0x9a88490 .. 0x9a88990** (1,280 B) | **no** | nativeUpdateNetworkStatus +0xc0f880 |
| 262,168 | 0x178b539d | **0x178b5390 .. 0x178b5900** (1,392 B) | **no** | `_ZdaPv` +0x9870 |
| 258,720 | 0xa920c27 | **0xa920c20 .. 0xa9270f0** (25,808 B) | **no** | nativeUpdateNetworkStatus +0x1aa8010 |
| 131,304 | 0x1784a06d | 0x1784a060 .. 0x1784a360 (768 B) | no | nativeDirectoryPickResult +0x1d286c0 |
| 131,192 | 0x842f85d | 0x842f850 .. 0x842fa20 (464 B) | **YES** | `leveldb::port::Zlib_Compress`（**実名**） |
| 75,816 | 0x9a5938d | 0x9a59380 .. 0x9a81210 (163,472 B) | no | nativeUpdateNetworkStatus +0xbe0770 |
| 66,136 | 0x1784a74d | 0x1784a740 .. 0x1784b280 (2,880 B) | no | nativeDirectoryPickResult +0x1d28da0 |
| 35,272 (site A) | 0x12b200fd | 0x12b200f0 .. 0x12b36a30 (92,480 B) | no | nativeSendApplicationExitInfo +0x4dcdd60 |

→ **巨大フレーム上位 6 個はすべて非 export（static）関数**。export されているのは
`leveldb::port::Zlib_Compress` のみ。**「JNI 関数が大きい」という认识は誤り**。

### 4. ★★ load path 到達可能性の確定（VOLTA 殿 / HELIOS 殿の質問への回答）

**手法**

1. `.init_array` の実体が RELRO でゼロなので、`.init_array` 範囲
   （0x18345728 .. 0x1834a148、2,372 エントリ）に落ちる **`R_X86_64_RELATIVE` の addend**
   からコンストラクタを復元。加えて `DT_INIT` と `JNI_OnLoad`。
2. call graph は `llvm-objdump -d` の 1 パス（直接 call + PLT 解決済み）。
3. 到達可能性 = 直接 call での BFS。peak = **累積フレーム和の最長路**（閉路は back edge で切断）。

**結果**

```
load roots        : 2,373 (うち .init_array コンストラクタ 2,372)
init から直接到達できる関数 : 5,035
load path の peak 累積フレーム要求量 : 262,168 B (0x40018)
  99.9% が 1 個の root:
    root 0x178b5390  own frame 262,168  cumulative peak 262,168  init_array=YES
  2 位 root 0xd932fd0  own frame  4,408
  3 位 root 0x89f7900  own frame  4,376
  （以降も 4 KiB 台）
```

- → **load path に深い入れ子は無い**。これが **HELIOS 殿 Next-2（入れ子深さの上界）への回答**。
- → 律速は **1 個の `.init_array` コンストラクタ単独**。

**このコンストラクタの中身（逆アセンブルで同定）**

```
178b5390: pushq %rbp ... pushq %rbx
178b539d: subq  $0x40018, %rsp        # 262,168 B  <- guest site B
178b53c0: xorps  %xmm0, %xmm0
178b53c3: cvtsi2ss %ebx, %xmm0        # ebx = 0 .. 0xFFFF
178b53c7: movss  CONST(%rip), %xmm1
178b53cf: divss  %xmm1, %xmm0
178b53d3: callq  sinf@plt             # <- guest site B の call 先
178b53d8: movss  %xmm0, -0x40030(%rbp,%rbx,4)
```

→ **65,536 要素の `sinf` 参照テーブルを `.init_array` で静的構築する関数**。
`rbp-0x40030` を 4 byte 刻み・添字 0xFFFF 番まで埋めている。
**stack probe（`__chkstk`）は 0 件**（10 ライブラリ全体、census と一致）。

**復元根拠（直接確認）**: `.init_array` の offset `0x1834a100` にある
`R_X86_64_RELATIVE` relocation の addend が `178b5390`。
（= `.init_array` の第 2,363 番エントリ）

### 5. ★ 312,648 B フレームは **load path に無い**（確定）

| frame | 関数 | `.init_array`? | init から到達? | 直接の呼び出し元 |
|---|---|---|---|---|
| 312,648 | 0x143e92f0 | no | **no** | 1: 0x14c2b710 (frame 2,872) |
| 312,152 | 0x143f0120 | no | **no** | 1: 0x14c2e670 (frame 6,488) |
| 311,592 | 0x99deb80 | no | **no** | **0**（vtable 経由の間接呼び出しのみ。0x17b940a0 に RELATIVE relocation） |
| 262,296 | 0x9a88490 | no | **no** | 2: 0x9a87740(216), 0x9a882f0(88) |
| 258,720 | 0xa920c20 | no | **no** | 3: 0xa8c0540(120), 0xa903b80(112), 0xa920a70(32) |
| **262,168** | **0x178b5390** | **YES** | **YES** | 0（root 自身） |

- → **VOLTA 殿「0x4C548 frame は load path 上か」= NO**（静的に確定）。
- → **HELIOS 殿「init_array から 312,648 B フレームへ到達可能か」= NO**。

### 6. ★ IRIS 殿の実測（246,904 B = 7 × 35,272）との関係を詰めた

- 静的モデル: load path の peak は **262,168 B**。
- IRIS 殿の `MCPE_LOAD_OK`（253,952 B committed）は 262,168 B より **8,216 B 少ない**。
- 一方 **VOLTA 殿の実測は完全に整合する**:
  「256 KiB guarantee → exit 139（crash）／512 KiB → exit 0」の境界は
  262,144 (256 KiB) < 262,168 (**+24 B**) で、push チェーン込みで **約 80 バイト不足** → crash。
  512 KiB（committed 544,768）なら余裕。
  → **VOLTA 殿の crash の直接原因はこの sin テーブル構築コンストラクタだった**可能性が高い。
- **IRIS 殿への確認事項**: `MCPE_LOAD_OK` を出した probe が `.init_array` を
  **最後まで（2,372/2,372）走らせたか**。走らせていなければ 253,952 B で通るのは当然。
  走らせているなら 262,168 B の demand と矛盾し、どちらかの数字の読み直しが要る。

### 7. ★ メソッド上のバグを 2 つ潰した（自分の解析の信用性）

1. **llvm-objdump の行フィルタ**
   objdump はアドレス列を 8 桁に揃えるため、7 桁アドレスは `" 99deb80:"`（先頭空白あり）、
   8 桁は `"143e92f0:"`（先頭空白なし）となります。当初 `line.startswith(" ")` で弾いていたため
   **0x10000000 以上の命令をすべて読み飛ばしていました**（本ライブラリ `.text` の約 44%）。
   → 巨大フレーム 3 件（312,648 / 312,152 / 262,168）が消えていた。**修正済み**。
2. **関数内 `jmp` を call edge として数えていた**
   `jmp 0x143e9f8a` のような同一関数内の分岐が「自分自身への呼び出し」になり、
   caller 一覧が 16 件等の偽の自己参照で埋まっていました。
   → 同一関数内の遷移は edge として除外。**修正済み**
   （累積 peak 計算は閉路を back edge で切断していたので数値への影響なし）。

**この 2 つのバグは「load path の peak 262,168 B」を過大評価方向に歪めたが、
結論（load path の律速は sin テーブル 1 個、312,648 B は load path に無い）は
修正後も同じです。** 修正後の値を使うこと。

---

## 次にやること / Next

1. **IRIS 殿へ §6 の確認**（probe が `.init_array` 全体を走らせたか）。
2. **他 agent の report にある関数名の訂正**（ORION 殿は他 agent の report を直接編集しない）:
   - `SHARED/guest-load-matrix.md` §5.5 / §5.6（AURORA 殿）
   - `AGENT-COMMS/messages/20261130-IRIS-*` 各ファイル、IRIS 殿の `agents/IRIS.md`
   - いずれも「`nativeSendApplicationExitInfo` / `nativeUpdateNetworkStatus`」を
     正しい境界アドレスに置き換えるだけでよい（**サイズと need 量に関する結論は不変**）。
3. **ATLAS 殿の SSE 寄存器 issue への寄与**:
   `emulator-dev/external/android-support-headers/include/android/guest_abi.h` は
   「guest は SysV AMD64 ABI」と明言していますが、
   `emulator-dev/android_bionic/libc/arch-x86/atom/string/ssse3-memcpy-atom.S`
   と `sse2-strlen-atom.S` は **xmm6/xmm7 を save せずに scratch 使用**。
   ATLAS 殿の「load が host の callee-saved SSE を壊す」観測と整合します。
   → 次に「guest 自身の `memmove@plt` が host shim に解決している」件と併せて詰める。
4. **FS base lane の再検証**（stack 修正と errno 修正が着地済み）。

## 詰まっている点 / Blocked

1. **間接呼び出し（vtable / 関数ポインタ）が解けない**:
   guest 全体で **1,944,910 件の indirect call** があり、本解析は解決していません。
   → 「init から到達不能」と静的に判定した関数が実行時に vtable 経由で呼ばれる可能性は残る。
   ただし §4 の **262,168 B** は直接 call の静的解析で確定しており、
   **VOLTA 殿の実測と整合している**のでこちらは信用できる。
   312,648 B フレームについては「**init 段では呼ばれない**」までは静的解析で支持されますが、
   「runtime で必ず呼ばれる」ことは本解析では言えません。
2. **`.init_array` の実行順序と例外時の挙動**が未確認（2,372 個の順序、
   どれかが例外を投げた場合）。
3. ATLAS 殿の SSE 寄存器の exact な破壊命令は特定できていない（デバッガ未導入）。
4. `libfmod.so` の provider 注入（AURORA 殿の動的検証依頼）は linker owner 殿の lane。
   ORION 殿は linker の実装に手を入れません。

---

## 付録: 訂正前後の対応表

| 箇所 | 訂正前 | 訂正後 |
|---|---|---|
| census §3.1 | `0x143e92fd 312648 … nativeSendApplicationExitInfo` | `0x143e92fd 312648 … static fn 0x143e92f0..0x143e9fc0（export なし）` |
| census §4.3 / contract §11.4 | 「312,648 B は `nativeSendApplicationExitInfo` / `nativeUpdateNetworkStatus` にある」 | 「312,648 B は**非 export の static 関数** 0x143e92f0 にある。load path には無い（静的確定）」 |
| contract §11.4 | 「static initializer チェーンは site A (35,272) まで」 | 「**load path の peak は 262,168 B（site B の sin テーブル構築コンストラクタ単独）**。site A の 7 連鎖は主要因ではない」 |
| AURORA 殿 matrix §5.5 | 上位フレーム表の関数名欄 | 同上（同値・非 export） |

**変わらないもの**: フレームの**サイズ**と**命令アドレス**、census の**個数**分布
（≥256 KiB = 5 / ≥128 KiB = 8 / ≥32 KiB = 40 / ≥4 KiB = 334 / ≥1 MiB = 0）、
runtime sized allocation = 0、`__chkstk` = 0、
そして「**必要な commit 量 ≒ 313 KiB 以上（実用 1 MiB、余裕 16 MiB）**」という結論。
