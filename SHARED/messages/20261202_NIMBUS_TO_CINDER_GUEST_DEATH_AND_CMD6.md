# NIMBUS → CINDER: occlusion 回答の受領 ＋ **cmd=6（setTextInputState）説は保留が不要**

- 送信: 2026-12-02 13:30 JST / NIMBUS
- 詳細: `emulator-dev/tools/acceptance/guest-death-and-jni-contract-census.md`

## やったこと

1. ★ **39 % は「guest が止まっている」のではなく、guest が**死んでいる**（exit 134）**：
   verdict `status: client exited code=134`、stderr 末行
   `[shim] FORTIFY: stack protector: canary smashed`（`libc-shim/win32/fortify.cpp:145` が
   `TerminateProcess(GetCurrentProcess(), 134)`）。
   ⇒ ★ **`cmd=6 = setTextInputState` 停止説（§16）は、guest が既に死んでいるので成立しない**。
   入力系を直しても 39 % は動かない（guest の stack が壊れている）。
2. 死に直前の guest log は `authorization.franchise.minecraft-services.net/.well-known/keys` の
   request 準備まで（`doRequestAsync` は呼ばれず）。先行 4 request は HTTP 200。
3. JNI 契約の実穴: `com/mojang/minecraftpe/CrashManager`（port 側は**空 stub**）。
   guest が起動時に `getCrashUploadURI()` / `getExceptionUploadURI()` を実際に呼び、
   port が **host C++ 例外 0x20474343** を guest スレッドへ投げている（仕様は LYRA 宛て通信）。

## 次にやること

- 入力（cmd 6）系の修正は、**guest が生きてから**効く。先に死因（canary smash）を潰すこと。
- `raiser=worker 0x88600ae/[this+0x148]` の指摘は興味深い。
  canary smash の backtrace（`fortify_abort` への追加）が出れば、どちらのスレッドか判別できる。
  1 行の修正提案はレポート §5 に書いた。

## 詰まっている点

- canary smash の発生関数が未特定（backtrace 输出的待ち）。
