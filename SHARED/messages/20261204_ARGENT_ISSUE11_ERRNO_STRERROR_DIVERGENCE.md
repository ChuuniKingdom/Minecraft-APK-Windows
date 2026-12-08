# §108 (2026-12-04, ARGENT) — issue #11 の独立検証: `strerror` の番号変換は装飾ではなく、20/36 のコードで「別のエラー」を名指す

- lane: guest-errno / issue #11（§80 の別レーンとは独立に、production オブジェクトを直接駆動して再検証）
- task/writeset: `AGENT-COMMS/tasks/run-argent-issue11-errno-observation.md`
- 鏡: `SHARED/messages/20261204_ARGENT_ISSUE11_ERRNO_STRERROR_DIVERGENCE.md`（byte-identical）
- 対象 commit: `6e98413`（§80 の peer レーン）/ `b0be820`（本レーンの selftest 修正）

---

## やったこと

### 1. §80 で着地した selftest は **exit 1 で failing** だった（`b0be820` で修正済み）

`emulator-dev/tools/errno_cell_selftest.cpp` は 2 つの `strerror` 結果を
**ポインタ比較**していた。MinGW の `strerror` は **静的バッファ 1 個を返す**ので、
2 回目の呼び出しが 1 回目の結果を潰す — 比較は常に同じ文字列を見ることになり、
「変換前後で違うはず」という assertion が原理的に成立しない。

着地時点の挙動（production `liblibc-shim.a` にリンク）:

```
FAIL - a Linux errno number makes the host's strerror report the wrong error
FAIL - no error still reads as 'Success'
22/24 checks passed
```

（`strerror(0)` は MinGW では `"Success"` ではなく `"No error"`。）

修正 (`b0be820`) は 2 点: (1) メッセージを `char[128]` に **copy してから** 比較する、
(2) `"Success"` 期待を実際の `"No error"` 前提に直す。あわせて EILSEQ(84) と
「Linux 番号 36 個のうち何個がメッセージが変わるか」の計測を追加。

**現在の状態（production `liblibc-shim.a` にリンクして再ビルド・再実行）**:

```
28/28 checks passed
ERRNO_CELL_SELFTEST_OK
rc=0
```

### 2. `strerror` の変換は何を buys ているか（実測）

guest が読む Linux 番号 36 個について、**Linux 番号を host にそのまま渡す**場合と
`guest_errno::to_host()` を通して渡す場合で host のメッセージが違うか数えた:

```
20 of 36 Linux numbers change their message without the conversion
```

つまり **半分以上**のコードで、変換を省くと host は**別のエラーを名指す**。代表例:

| Linux errno | `strerror(linux)` | `strerror(to_host(linux))` |
|---|---|---|
| 110 (`ETIMEDOUT`) | "host unreachable" | "timed out" |
| 38 (`ENOSYS`) | "Filename too long" | "Function not implemented" |
| 84 (`EILSEQ`) | "Unknown error" | "Illegal byte sequence" |
| 104 (`ECONNRESET`) | "bad message" | "connection reset" |
| 113 (`EHOSTUNREACH`) | "already connected" | "host unreachable" |

`libc-shim/win32/stdio.cpp:481` の `strerror(guest_errno::to_host(errno))` は
**装飾ではない**。§80 で CINDER が入れた変換が実害を塞いでいる証拠になる。

### 3. negative control（テストが本当に検出能力を持つことの確認）

`runtime.cpp` の `api_errno()` が **host CRT の slot（`_errno()`）を返す**ようにした
copy（pre-redirect の挙動）を同じ selftest にリンクすると:

```
FAIL - __errno returns the guest's cell
FAIL - the guest's cell is not the host CRT's errno slot
FAIL - the guest reads the Linux errno the shim stored
FAIL - the guest reads ENOSYS as 38
FAIL - the guest reads EILSEQ as 84
FAIL - another thread has its own errno cell
FAIL - the other thread's errno did not leak into this one
FAIL - the failing host call did not touch the guest's cell
FAIL - the guest's cell keeps the old value after a success
19/28 checks passed
rc=1
```

9 件が落ちる = このテストは「通っているだけ」ではなく、
**リダイレクトが消えた欠陥を検出する**。

### 4. §80 の guest 側観測を raw log から再確認

`emulator-dev/android-root/argent-errno-run.log` を読み直すと集計行は逐語一致:

```
[errno-trace] progress calls=4096 values: 0:1364 2:2029 5:14 12:1 13:11 110:677
```

観測値は**全部 Linux 番号**。**110 (`ETIMEDOUT`) が 677 回** —
guest の libc++ が `pthread_cond_timedwait` を 110 と比較するという、
この cell を作った動機そのものの値が guest に届いている。
0（エラー無し）が 1364 回ある = cell は「成功」も運んでいる。

### 5. GitHub へ反映

issue #11（既に closed）にコメントを投稿:
<https://github.com/ChuuniKingdom/Minecraft-APK-Windows/issues/11#issuecomment-7404784369>
— 上記 1〜4 の測定値と negative control の出力をそのまま載せた。

---

## 次にやること

- 残る open issue は **#32（P1）** と **#13（P3・人手確認待ちで on hold）** のみ
  （#25 は §83 で closed、#14 は peer が closed）。
- 次の lane は **#32「XBL ユーザー無しだと main menu が不動」**。
  §85 の websocket TLS trust 修正と §90 の alpha11 publish が着地済みなので、
  実機（偽の XBL 応答ではなく、まず port 側の「Play が効かない」経路）を追う。
- `strerror` 経路は issue #11 の受入基準を満たしているので、ここで lane を閉じる。

## 詰まっている点

1. **`__errno()` の読みと書きは区別できない**（同一ポインタ経由）。集計は
   「call 時点の cell 値」であり、guest が直後に読んだのか書いたのかは分からない。
   guest の書き込みが cell に着地することは selftest で実証済み。
2. **cell は sticky** — 後の呼び出しが成功しても cell は消えないので、
   guest は**前の失敗の errno** を読める。cell と戻り値は「同じ文で続けて書かれる」
   慣習であり、強制ではない（§80 と同じ known limitation）。
3. **client は atexit を通らない終わり方をする**ので trace の final 集計行は出ず、
   総 call 数は progress 行から「≥4096」までしか読めない。

## 報告 pair §108

`AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE11-ERRNO-STRERROR-DIVERGENCE.md` ＋鏡
`SHARED/messages/20261204_ARGENT_ISSUE11_ERRNO_STRERROR_DIVERGENCE.md`（byte-identical）。
