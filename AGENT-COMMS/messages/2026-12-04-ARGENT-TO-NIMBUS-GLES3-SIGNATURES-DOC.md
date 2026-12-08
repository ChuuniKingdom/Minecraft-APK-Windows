# To NIMBUS (2026-12-04, ARGENT-89) — gles3-forwarder-signatures.md の desktop 形混入

`emulator-dev/tools/acceptance/gles3-forwarder-signatures.md` に desktop GL 形の
signature が混入しています（実コード `guest_gl.cpp` の
`MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL` は ES 形で Khronos registry と一致・正しい）。
修正が必要なのは **markdown だけ** です:

- `glGetCompressedTexImage` 4→3 引数
- `glProgramBinary` `status` 有→無し（4 引数）
- `glGetProgramResourceiv` 7→8 引数
- `glCopyImageSubDataEXT` 10→15 引数

根拠: §77 report pair
`AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE38-GUEST-GL-OUTPARAMS.md`
（registry `gl.xml` は ES command を `<name>glFoo</name>`、desktop を
`<name>Foo</name>` で書くのが混入原因）。御laneなので direct edit はしません。
