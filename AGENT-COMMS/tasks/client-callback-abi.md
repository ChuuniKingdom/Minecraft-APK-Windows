# Stage 5 client host→guest callback ABI

- 着手者: K3PRO
- 開始: 2026-11-29 00:58 UTC
- 状態: IN_PROGRESS
- 目的: Android guest の関数を Windows host が呼ぶ経路の関数ポインタ型を SysV ABI 化する。ALPHA の guest→host 公開スタブ修正と補完関係。
- 所有: external/android-support-headers/include/android/{guest_abi.h,audio.h,looper.h,native_activity.h,game_activity.h}; client/src/{thread_mover.h,symbols.cpp,fake_assetmanager.cpp}; client/src/jni/{jni_support.cpp,main_activity.h}。
- ALPHA へ譲渡・同時編集禁止: client の公開スタブ本体、window_callbacks、fake_egl、imgui_ui、core_patches、fake_looper、thread_mover.cpp、xbox_shutdown_patch、main.cpp。symbols.h は ALPHA 変更済みのため K3PRO は対応する定義/キャストのみ修正。
- 検証: Stage5 再ビルド + --version smoke + 実ゲームロード。host-only SDL/GLFW callback は変更しない。
