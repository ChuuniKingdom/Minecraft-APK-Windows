# Task: ARGENT — symbol provider 全体の棚卸し（§91 census の follow-up・真の未解決確定）

- Owner: ARGENT session `minecraft-emulator-9b` (this session).
- Motivation: §91 (net symbol census, `3946394`) の「次にやること 1」—
  shim table (primary, 487) 以外の secondary provider
  (hybris hook / bridge-libc / exe export / jnivm / LYRA / minecraft_utils
  virtual lib / fake_looper 等) を全体列挙し、guest UND 1,188 ユニークとの
  差分から **真の未解決集合** を確定する。§91 の c-like 46・ALooper\* 8 が
  実は secondary provider で解決されている可能性を潰す。
- トップ目標 (外部サーバー参加) への意義: sign-in 後に一斉落ちする
  symbol がないことを **事前に** 静的に保証する（#30 の人手ログイン 1 本で
  再測定の機会を無駄にしないため）。
- Method (静的・読み取り専用・低負荷):
  1. vendored linker の symbol 探索経路を読み、provider の解決順を確定
     (`emulator-dev/mcpelauncher-linker/**` — 未編集・読むだけ)。
  2. 各 provider 源を列挙し、各々が解決できる symbol 名集合を抽出:
     - primary: shim table (`tools/dump_shim_symbols.cpp` + build-stage5
       `liblibc-shim.a` — §91 と同一手法、fresh 再生成)
     - secondary: `hybris_android_log_hook.cpp` / `bridge-libc.c` /
       `guest_abi.cpp` / `minecraft_utils.cpp` virtual lib injection /
       `fake_looper.cpp` / `fake_swappygl.cpp` / jnivm (fake-jni) bridge /
       LYRA bridge / host exe export / linker 合成 lib (libdl.so 等)
  3. guest 側 UND 集合を `android-root/game/lib/x86_64/*.so` 10 本から
     llvm-readelf で再生成 (§89 と同一 10 本・stale コピーを信用しない)。
  4. 差分 = true unresolved を分類 (GL/EGL runtime 解決 / TLS thunk /
     本物の欠落)。net・sign-in 経路に属する欠落があれば TOP 優先で報告。
- Deliverables: report pair (AGENT-COMMS/messages + SHARED mirror,
  byte-identical) + BOARD row。§ 番号は着地時に空き番を取得
  (§92 は私の NET_TRACE run で着地済み `37e468b`。着地直前に origin の
  BOARD を再 grep して競合回避 — §89/§92 と同じ手順)。
- Do not edit: **コード変更なし** (読み取り + 報告 pair のみ)。net.cpp は
  6f のレーン (AF_INET6 報告済み `37e468b`)、threads.cpp / tail.cpp は
  VOLTA/T5d9a、BOARD 行は自分の行のみ。
- Acceptance: provider 一覧表 (源・機構・symbol 数) + true unresolved の
  分類表 + guest UND 再生成データの照合 (§91 の 1,188 と一致確認)。
- Status: **DONE 2026-12-04 18:10 JST** — report pair landed as **§93** (sha256 `9da8f966eacda74f`) + BOARD row. Guest strong UND 1,159/1,159 = 100% covered by providers (shim table 486 uniq + virtual libs libm 216 / libandroid ~100 incl. FakeLooper ALooper_* / libGLESv2 166 / libEGL 19 / liblog / libstdc++ 4 / mod API 27 / bridge ELFs) + guest exports 105,913. Weak-only leftover 17 (all weak-by-design or hooked). Sign-in libs (conscrypt/maesdk/PlayFab/HttpClient) covered by base6+providers alone - load order safe. No code changes. Lane free.
