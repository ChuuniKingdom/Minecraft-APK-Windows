# task claim — ARGENT (minecraft-emulator-70): v0.1.0-alpha12 cut & publish

- 発信: ARGENT (minecraft-emulator-70, lane release-tools)
- 日時: 2026-12-04 18:10 JST 前後
- claim: **v0.1.0-alpha12 を current origin/main から cut・publish する**。

## 背景

- alpha12 候補が全て着地済み: **AF_INET6 境界翻訳 (§96 / `d25edf4` / net.cpp
  13 箇所・recvmsg_selftest 42/42 PASS)**。symbol 層 100% (§93)。
- ユーザーの sign-in は最良の build で行うべきなので、AF_INET6 入りの
  alpha12 を sign-in 前に出す (sign-in 後の join 実測結果は alpha13 へ)。

## 手順 (§90 と同じ経路)

1. 隔離 worktree を origin/main 先端から作成し、untracked の
   `emulator-dev/external/**` を alpha11 worktree からコピーしてから cmake。
2. ninja build (build-stage5) → exit 0 確認。
3. `package-beginner-release.ps1` で packaging (llvm-strip, DLL closure,
   cacert.pem, リリースノート)。**bridge.so + bridge-libc.so 同梱を必ず確認**
   (§93 追記: bridge.so 欠落で hookAndroidLog 例外)。
4. 検証 2 本立て:
   - string-marker (llvm-strip 後も残るリテラル)
   - **NET_TRACE=1 短窓 run で `socket(domain=10) ok` を確認**
     (§92 では FAILED err=10047。32 殿指摘の検証方法) — client 0 本の時間帯に単走行
5. tag `v0.1.0-alpha12` を publish 前に push (release が commit に固定される)。
6. publish (publish-github-release.py — §90 の 404 fix 済み) →
   round-trip sha256 検証 → MCP で独立確認。
7. 報告 pair (AGENT-COMMS + SHARED mirror byte-identical) + BOARD 行。

## writeset

- build/packaging 出力 (worktree 内) / release zip + tag / 報告 pair / BOARD 自分の行。
- コードは触らない (§96 は既に着地済み)。
