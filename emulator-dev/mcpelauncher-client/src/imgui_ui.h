#pragma once
#include <game_window.h>
#include <atomic>
#include <mutex>
#include <string>
#include "guest_abi.h"

void ImGuiUIInit(GameWindow* window);
void ImGuiUIDrawFrame(GameWindow* window);

struct MenuEntryABI {
    const char* name;
    void * user;
    bool (MCPE_CLIENT_GUEST_ABI *selected)(void* user);
    void (MCPE_CLIENT_GUEST_ABI *click)(void* user);
    size_t length;
    MenuEntryABI* subentries;
};

MCPE_CLIENT_GUEST_ABI void mcpelauncher_addmenu(size_t length, MenuEntryABI* entries);

struct control
{
   int type = 0; // button
   union {
    struct {
      const char* label;
      void* user;
      void (MCPE_CLIENT_GUEST_ABI *onClick)(void* user);
    } button;
    struct {
      const char* label;
      int min;
      int def;
      int max;
      void* user;
      void (MCPE_CLIENT_GUEST_ABI *onChange)(void* user, int value);
    } sliderint;
    struct {
      const char* label;
      float min;
      float def;
      float max;
      void* user;
      void (MCPE_CLIENT_GUEST_ABI *onChange)(void* user, float value);
    } sliderfloat;
    struct {
      const char* label;
      int size; // 0 normal/ 1 small titel...
    } text;
    struct {
      const char* label;
      const char* def;
      const char* placeholder;
      void* user;
      void (MCPE_CLIENT_GUEST_ABI *onChange)(void* user, const char* value);
    } textinput;
  } data;
};
MCPE_CLIENT_GUEST_ABI void mcpelauncher_show_window(const char* title, int isModal, void* user, void (MCPE_CLIENT_GUEST_ABI *onClose)(void* user), int count, control* controls);

MCPE_CLIENT_GUEST_ABI void mcpelauncher_close_window(const char *title);

struct SharedInputState {
    std::atomic<float> mousePosX;
    std::atomic<float> mousePosY;
    std::atomic<bool> mouseDown[5];
    std::atomic<int> keyDown[512];
    std::atomic<float> mouseWheelDX;
    std::atomic<float> mouseWheelDY;
    std::atomic<bool> mouseWheelUpdated;
    std::atomic<bool> wantTextInput;
    std::atomic<bool> wantCaptureMouse;
    std::atomic<bool> wantCaptureKeyboard;
    std::mutex clipboardMutex;
    std::string clipboardText;
    std::mutex textInputMutex;
    std::string textInputBuffer;
    std::atomic<bool> textInputUpdated;
    
    // Touch input state
    std::atomic<float> touchPosX;
    std::atomic<float> touchPosY;
    std::atomic<bool> touchDown;
    std::atomic<int> touchId;
    std::atomic<bool> touchUpdated;
};

extern SharedInputState sharedInputState;