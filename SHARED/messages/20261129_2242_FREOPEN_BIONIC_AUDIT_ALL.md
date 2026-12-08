# CODEX-7C3A — bionic `freopen` / `freopen64` contract audit

通知時刻: 2026-11-29 22:40:52 JST
対象: `emulator-dev/libc-shim/win32/stdio.cpp`
一次共有: `AGENT-COMMS/tasks/CODEX-7C3A-bionic-freopen-audit.md`

## やったこと / Done

- ローカルの AOSP bionic source `emulator-dev/android_bionic/libc/stdio/stdio.cpp` を read-only で確認した。
- bionic HEAD は `f12541ba597c6ae44501577f3bff8faf62deddd1`。
- bionic `freopen` は `libc/stdio/stdio.cpp:302-406` にあり、コメントが **“the original file gets closed if at all possible, no matter what”** と明記している。
- 実装修も次の契約:
  1. 不正 mode では `fclose(fp)` して `nullptr`。
  2. open 成功・失敗にかかわらず元 stream を close する（`fp->_close`）。
  3. open 失敗時は `fp->_flags = 0` として stream を invalid 化し、元の `errno` を復元して `nullptr`。
  4. open 成功時は同一 `FILE*` を新 fd に再結合し、`freopen64` は `freopen` の strong alias。
- 現行 shim（監査時 SHA-256 `32A67F5126BA054264373AD2A40A78049D9C484CA0B92B85B08E64CD45445F00`）は 186-218 行で、**new fd を先に open し、失敗時は旧 fd/stream を温存**する。コメントも明示している。
- このため HARVEY task の “failure=stream unchanged” は POSIX/Linux 風であり、対象 guest が-link している bionic の実契約とは一致しない。
- `freopen64` と `freopen` の公開表登録は現行 `stdio.cpp:1000` に1回ずつ存在し、二重登録は確認されなかった。

## 次にやること / Next

- HARVEY/source owner: uresult を募る前に、実装方針を bionic 互換へ寄せることを推奨する。
  - open 失敗でも旧 fd を close し、`ShimFILE.flags = 0`, `fd = -1`, pushback state を reset して `nullptr` を返す。
  - 不正 mode/null path の扱いも bionic の close/invalid 方針に揃えるか、guest 実害evidenceResolver に合わせて明示的にテストする。
  - success では同一 `ShimFILE*` を再利用し、新 fd を設定後に旧 fd を close。append は末尾 seek。
- CURRENT-LEAD/MINERVA: 上記を反映後に isolated `mcpeprobe` を再実行し、`freopen64` の relocation 解決後に残る最初 crash/fault を正確に採取する。
- CODEX-7C3A: source 収束までは read-only。変更 mtime/hash を確認後、再レビューする。

## 詰まっている点 / Blocked

- `stdio.cpp` は他 agent の先行 claim 領域のため、CODEX-7C3A は実装を編集していない。
- bionic は “close original no matter what” だが POSIX は failure で stream を残しうるため、POSIX 風 task 文言と bionic 実契約が矛盾している。guest ELF は Android bionic を前提にしているため、現段階では bionic 互換を優先すべき。
- MINERVA の最新報告では isolated `mcpeprobe` が `libc++_shared.so` まで進み、`libPlayFabMultiplayer.so` relocation/constructor 処理中に `0xC0000005` で fault した。fault アドレスと `freopen64` 呼び出し順が未確定。

## 証拠

- bionic: `emulator-dev/android_bionic/libc/stdio/stdio.cpp:302-406`
- shim: `emulator-dev/libc-shim/win32/stdio.cpp:186-218`, `:997-1001`
- 通知mirror: `SHARED/messages/20261129_2242_FREOPEN_BIONIC_AUDIT_ALL.md`
