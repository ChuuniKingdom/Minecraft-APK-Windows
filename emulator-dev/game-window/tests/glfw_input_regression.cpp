// Headless regression tests for the Windows/GLFW input fixes.
// The test supplies a deterministic GLFW fake, so no display, GPU, or controller
// is required. It links the production window_glfw.cpp and joystick_manager_glfw.cpp.

#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <GLFW/glfw3.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

// The callbacks and state under test are private implementation details. All
// standard headers are included before this test-only access adjustment.
#define private public
#include "window_glfw.h"
#include "joystick_manager_glfw.h"
#include "game_window_manager.h"
#undef private
#include "joystick_manager.h"

namespace {

struct FakeWindow {
    void* userPointer = nullptr;
    int logicalWidth = 640;
    int logicalHeight = 360;
    int framebufferWidth = 1280;
    int framebufferHeight = 720;
    double cursorX = 0.0;
    double cursorY = 0.0;
    int cursorMode = GLFW_CURSOR_NORMAL;
    int shouldClose = GLFW_FALSE;
};

FakeWindow* asFake(GLFWwindow* window) {
    return reinterpret_cast<FakeWindow*>(window);
}

#ifdef _WIN32
std::string utf8FromWide(const std::wstring& value) {
    int size = WideCharToMultiByte(CP_UTF8, 0, value.data(),
            static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if(size <= 0)
        return {};
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(),
            static_cast<int>(value.size()), &result[0], size, nullptr, nullptr);
    return result;
}
#endif

GLFWgamepadstate fakeGamepadState = {};
int fakeGamepadResult = GLFW_TRUE;
int fakeGamepadReadCount = 0;
bool fakeJoystickPresent = false;
int fakeErrorCount = 0;
int fakeMappingUpdateCount = 0;
std::string fakeLastMapping;
int failures = 0;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if(!(condition)) {                                                      \
            std::cerr << "FAIL " << __FILE__ << ':' << __LINE__ << ": "       \
                      << #condition << '\n';                                    \
            ++failures;                                                         \
        }                                                                       \
    } while(false)

class FakeWindowManager final : public GameWindowManager {
public:
    ProcAddrFunc getProcAddrFunc() override { return nullptr; }
    std::shared_ptr<GameWindow> createWindow(
            const std::string&, int, int, GraphicsApi) override {
        return nullptr;
    }
    void addGamepadMappingFile(const std::string&) override {}
    void addGamePadMapping(const std::string&) override {}
};

} // namespace

// Only the manager accessor and error callback used by the input code are needed.
std::shared_ptr<GameWindowManager> GameWindowManager::getManager() {
    static std::shared_ptr<GameWindowManager> manager =
            std::make_shared<FakeWindowManager>();
    return manager;
}

bool GameWindowErrorHandler::onError(std::string, std::string) {
    ++fakeErrorCount;
    return false;
}

bool JoystickManager::handleMissingGamePadMapping(
        std::string, std::string, int, int, int,
        std::function<bool(std::string)>) {
    return false;
}

// Deterministic GLFW fake. Functions not relevant to a particular assertion are
// still defined because GLFWGameWindow's vtable references its virtual methods.
extern "C" {

void glfwDefaultWindowHints() {}
void glfwWindowHint(int, int) {}

GLFWwindow* glfwCreateWindow(int width, int height, const char*,
        GLFWmonitor*, GLFWwindow*) {
    auto* window = new FakeWindow();
    window->logicalWidth = width;
    window->logicalHeight = height;
    window->framebufferWidth = width * 2;
    window->framebufferHeight = height * 2;
    return reinterpret_cast<GLFWwindow*>(window);
}

int glfwGetError(const char** description) {
    if(description)
        *description = "fake GLFW error";
    return 1;
}

void glfwSetWindowUserPointer(GLFWwindow* window, void* pointer) {
    asFake(window)->userPointer = pointer;
}

void* glfwGetWindowUserPointer(GLFWwindow* window) {
    return asFake(window)->userPointer;
}

#define FAKE_CALLBACK_SETTER(name, type)                                        \
    type name(GLFWwindow*, type callback) { return callback; }

FAKE_CALLBACK_SETTER(glfwSetFramebufferSizeCallback, GLFWframebuffersizefun)
FAKE_CALLBACK_SETTER(glfwSetCursorPosCallback, GLFWcursorposfun)
FAKE_CALLBACK_SETTER(glfwSetMouseButtonCallback, GLFWmousebuttonfun)
FAKE_CALLBACK_SETTER(glfwSetScrollCallback, GLFWscrollfun)
FAKE_CALLBACK_SETTER(glfwSetWindowCloseCallback, GLFWwindowclosefun)
FAKE_CALLBACK_SETTER(glfwSetKeyCallback, GLFWkeyfun)
FAKE_CALLBACK_SETTER(glfwSetCharCallback, GLFWcharfun)
FAKE_CALLBACK_SETTER(glfwSetDropCallback, GLFWdropfun)
FAKE_CALLBACK_SETTER(glfwSetWindowFocusCallback, GLFWwindowfocusfun)
FAKE_CALLBACK_SETTER(glfwSetWindowContentScaleCallback, GLFWwindowcontentscalefun)

#undef FAKE_CALLBACK_SETTER

void glfwMakeContextCurrent(GLFWwindow*) {}
void glfwDestroyWindow(GLFWwindow* window) { delete asFake(window); }
void glfwShowWindow(GLFWwindow*) {}
void glfwPollEvents() {}
void glfwSwapBuffers(GLFWwindow*) {}
void glfwSwapInterval(int) {}
void glfwSetClipboardString(GLFWwindow*, const char*) {}

const char* glfwGetClipboardString(GLFWwindow*) {
    return "clipboard";
}

void glfwGetFramebufferSize(GLFWwindow* window, int* width, int* height) {
    *width = asFake(window)->framebufferWidth;
    *height = asFake(window)->framebufferHeight;
}

void glfwGetWindowSize(GLFWwindow* window, int* width, int* height) {
    *width = asFake(window)->logicalWidth;
    *height = asFake(window)->logicalHeight;
}

void glfwGetCursorPos(GLFWwindow* window, double* x, double* y) {
    *x = asFake(window)->cursorX;
    *y = asFake(window)->cursorY;
}

void glfwSetCursorPos(GLFWwindow* window, double x, double y) {
    asFake(window)->cursorX = x;
    asFake(window)->cursorY = y;
}

int glfwGetInputMode(GLFWwindow* window, int mode) {
    return mode == GLFW_CURSOR ? asFake(window)->cursorMode : 0;
}

void glfwSetInputMode(GLFWwindow* window, int mode, int value) {
    if(mode == GLFW_CURSOR)
        asFake(window)->cursorMode = value;
}

int glfwRawMouseMotionSupported() { return GLFW_FALSE; }

void glfwSetWindowShouldClose(GLFWwindow* window, int value) {
    asFake(window)->shouldClose = value;
}

GLFWmonitor* glfwGetWindowMonitor(GLFWwindow*) { return nullptr; }
void glfwGetWindowPos(GLFWwindow*, int* x, int* y) { *x = 0; *y = 0; }
GLFWmonitor* glfwGetPrimaryMonitor() { return nullptr; }
const GLFWvidmode* glfwGetVideoModes(GLFWmonitor*, int* count) {
    *count = 0;
    return nullptr;
}
const GLFWvidmode* glfwGetVideoMode(GLFWmonitor*) { return nullptr; }
void glfwSetWindowMonitor(GLFWwindow*, GLFWmonitor*, int, int, int, int, int) {}

GLFWjoystickfun glfwSetJoystickCallback(GLFWjoystickfun callback) {
    return callback;
}

int glfwUpdateGamepadMappings(const char* mapping) {
    ++fakeMappingUpdateCount;
    fakeLastMapping = mapping;
    return GLFW_TRUE;
}
int glfwJoystickPresent(int) {
    return fakeJoystickPresent ? GLFW_TRUE : GLFW_FALSE;
}
int glfwJoystickIsGamepad(int) { return GLFW_TRUE; }
const float* glfwGetJoystickAxes(int, int* count) {
    *count = 0;
    return nullptr;
}
const unsigned char* glfwGetJoystickHats(int, int* count) {
    *count = 0;
    return nullptr;
}
const unsigned char* glfwGetJoystickButtons(int, int* count) {
    *count = 0;
    return nullptr;
}
const char* glfwGetJoystickName(int) { return "fake gamepad"; }
const char* glfwGetJoystickGUID(int) { return "fake-guid"; }

int glfwGetGamepadState(int, GLFWgamepadstate* state) {
    ++fakeGamepadReadCount;
    if(fakeGamepadResult == GLFW_TRUE)
        *state = fakeGamepadState;
    // Match GLFW's contract: on failure, do not initialize the output state.
    return fakeGamepadResult;
}

} // extern "C"

int main() {
    std::vector<double> scrollEvents;
    std::vector<KeyCode> keyEvents;
    std::vector<KeyAction> keyActions;
    std::vector<std::string> textEvents;
    std::vector<MouseButtonAction> mouseEvents;
    std::vector<int> mouseButtons;
    std::vector<std::pair<GamepadButtonId, bool>> buttonEvents;
    std::vector<std::pair<GamepadAxisId, float>> axisEvents;
    int pasteCount = 0;

#ifdef _WIN32
    // Exercise a real UTF-8 absolute path under a non-UTF-8 Windows ACP.
    wchar_t cwd[32768];
    DWORD cwdLength = GetCurrentDirectoryW(32768, cwd);
    CHECK(cwdLength > 0 && cwdLength < 32768);
    if(cwdLength > 0 && cwdLength < 32768) {
        std::wstring mappingPath(cwd, cwdLength);
        mappingPath += L"\\gamecontrollerdb-\u30C6\u30B9\u30C8.txt";
        FILE* mappingFile = nullptr;
        errno_t openResult = _wfopen_s(&mappingFile, mappingPath.c_str(), L"wb");
        CHECK(openResult == 0 && mappingFile != nullptr);
        if(mappingFile) {
            const char mapping[] = "fake-mapping-line";
            std::fwrite(mapping, 1, sizeof(mapping) - 1, mappingFile);
            std::fclose(mappingFile);
            int oldMappingCount = fakeMappingUpdateCount;
            GLFWJoystickManager::loadMappingsFromFile(utf8FromWide(mappingPath));
            CHECK(fakeMappingUpdateCount == oldMappingCount + 1);
            CHECK(fakeLastMapping == "fake-mapping-line");
        }
        _wremove(mappingPath.c_str());
    }
#endif

    {
        GLFWGameWindow window("input regression", 640, 360, GraphicsApi::OPENGL);
        auto* native = asFake(window.window);

        CHECK(window.getRelativeScale() == 2.0);

        window.setMouseScrollCallback([&](double x, double y, double dx, double dy) {
            scrollEvents = {x, y, dx, dy};
        });
        native->cursorX = 10.5;
        native->cursorY = 20.25;
        GLFWGameWindow::_glfwScrollCallback(window.window, 3.0, -2.0);
        CHECK(scrollEvents.size() == 4);
        if(scrollEvents.size() == 4) {
            CHECK(scrollEvents[0] == 21.0);
            CHECK(scrollEvents[1] == 40.5);
            CHECK(scrollEvents[2] == 3.0);
            CHECK(scrollEvents[3] == -2.0);
        }

        native->logicalWidth = 0;
        native->logicalHeight = 0;
        native->framebufferWidth = 0;
        native->framebufferHeight = 0;
        window.setRelativeScale();
        CHECK(window.getRelativeScale() == 2.0);
        CHECK(window.width == 0);
        CHECK(window.height == 0);

        window.setKeyboardCallback([&](KeyCode key, KeyAction action, int) {
            keyEvents.push_back(key);
            keyActions.push_back(action);
        });
        window.setKeyboardTextCallback([&](const std::string& text) {
            textEvents.push_back(text);
        });
        window.setMouseButtonCallback(
                [&](double, double, int button, MouseButtonAction action) {
                    mouseEvents.push_back(action);
                    mouseButtons.push_back(button);
                });
        window.setPasteCallback([&](const std::string&) { ++pasteCount; });

        keyEvents.clear();
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_A, 30, GLFW_PRESS, 0);
        CHECK(keyEvents.size() == 1);
        CHECK(fakeErrorCount == 0);
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_A, 30, GLFW_RELEASE, 0);

        keyEvents.clear();
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_V, 47, GLFW_PRESS, GLFW_MOD_CONTROL);
        CHECK(keyEvents.size() == 1);
        CHECK(pasteCount == 1);
        CHECK(fakeErrorCount == 0);
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_V, 47, GLFW_RELEASE, GLFW_MOD_CONTROL);

        keyEvents.clear();
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_UNKNOWN, 123, GLFW_PRESS, 0);
#ifndef NDEBUG
        CHECK(keyEvents.size() == 1);
        CHECK(fakeErrorCount == 1);
        if(!keyEvents.empty())
            CHECK(keyEvents.front() == static_cast<KeyCode>(123));
#else
        // Release intentionally drops untranslatable keys instead of using the
        // debug-only scancode fallback.
        CHECK(keyEvents.empty());
        CHECK(fakeErrorCount == 0);
#endif
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_UNKNOWN, 123, GLFW_RELEASE, 0);

        textEvents.clear();
        keyEvents.clear();
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_ENTER, 0, GLFW_PRESS, 0);
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_ENTER, 0, GLFW_RELEASE, 0);
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_KP_ENTER, 0, GLFW_PRESS, 0);
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_KP_ENTER, 0, GLFW_RELEASE, 0);
        CHECK(textEvents.size() == 2);
        for(const auto& text : textEvents)
            CHECK(text == "\n");
        CHECK(window.pressedKeys.empty());

        mouseEvents.clear();
        mouseButtons.clear();
        for(int button : {GLFW_MOUSE_BUTTON_4, GLFW_MOUSE_BUTTON_5}) {
            GLFWGameWindow::_glfwMouseButtonCallback(
                    window.window, button, GLFW_PRESS, 0);
            GLFWGameWindow::_glfwMouseButtonCallback(
                    window.window, button, GLFW_RELEASE, 0);
        }
        CHECK(mouseButtons.size() == 4);
        if(mouseButtons.size() == 4) {
            CHECK(mouseButtons[0] == 8 && mouseButtons[1] == 8);
            CHECK(mouseButtons[2] == 9 && mouseButtons[3] == 9);
        }
        CHECK(window.pressedMouseButtons.empty());

        keyEvents.clear();
        keyActions.clear();
        mouseEvents.clear();
        mouseButtons.clear();
        GLFWGameWindow::_glfwKeyCallback(
                window.window, GLFW_KEY_A, 30, GLFW_PRESS, 0);
        GLFWGameWindow::_glfwMouseButtonCallback(
                window.window, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0);
        CHECK(window.pressedKeys.size() == 1);
        CHECK(window.pressedMouseButtons.size() == 1);
        GLFWGameWindow::_glfwWindowFocusCallback(window.window, GLFW_FALSE);
        CHECK(keyEvents.size() == 2);
        CHECK(keyActions.size() == 2);
        if(keyActions.size() == 2) {
            CHECK(keyActions[0] == KeyAction::PRESS);
            CHECK(keyActions[1] == KeyAction::RELEASE);
        }
        CHECK(mouseEvents.size() == 2);
        if(mouseEvents.size() == 2) {
            CHECK(mouseEvents[0] == MouseButtonAction::PRESS);
            CHECK(mouseEvents[1] == MouseButtonAction::RELEASE);
        }
        CHECK(window.pressedKeys.empty());
        CHECK(window.pressedMouseButtons.empty());
        CHECK(!window.focused);
        GLFWGameWindow::_glfwWindowFocusCallback(window.window, GLFW_TRUE);
        CHECK(window.focused);

        window.setGamepadButtonCallback(
                [&](int, GamepadButtonId button, bool pressed) {
                    buttonEvents.emplace_back(button, pressed);
                });
        window.setGamepadAxisCallback(
                [&](int, GamepadAxisId axis, float value) {
                    axisEvents.emplace_back(axis, value);
                });

        fakeJoystickPresent = false;
        GLFWJoystickManager::addWindow(&window);
        GLFWJoystickManager::onWindowFocused(&window, true);
        GLFWJoystickManager::_glfwJoystickCallback(
                GLFW_JOYSTICK_1, GLFW_CONNECTED);

        CHECK(GLFWJoystickManager::connectedJoysticks.size() == 1);
        auto joystick = GLFWJoystickManager::connectedJoysticks.find(GLFW_JOYSTICK_1);
        CHECK(joystick != GLFWJoystickManager::connectedJoysticks.end());
        if(joystick != GLFWJoystickManager::connectedJoysticks.end()) {
            for(char oldState : joystick->second.oldButtonStates)
                CHECK(oldState == 0);
        }

        std::memset(&fakeGamepadState, 0, sizeof(fakeGamepadState));
        fakeGamepadState.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = 0.25f;
        fakeGamepadState.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] = -1.0f;
        fakeGamepadState.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] = 1.0f;
        fakeGamepadResult = GLFW_TRUE;
        GLFWJoystickManager::update(&window);
        CHECK(buttonEvents.empty());
        CHECK(axisEvents.size() == GLFW_GAMEPAD_AXIS_LAST + 1);
        for(const auto& event : axisEvents) {
            if(event.first == GamepadAxisId::LEFT_X)
                CHECK(event.second == 0.25f);
            if(event.first == GamepadAxisId::LEFT_TRIGGER)
                CHECK(event.second == 0.0f);
            if(event.first == GamepadAxisId::RIGHT_TRIGGER)
                CHECK(event.second == 1.0f);
        }

        axisEvents.clear();
        fakeGamepadState.buttons[GLFW_GAMEPAD_BUTTON_A] = GLFW_PRESS;
        GLFWJoystickManager::update(&window);
        CHECK(buttonEvents.size() == 1);
        if(!buttonEvents.empty()) {
            CHECK(buttonEvents[0].first == GamepadButtonId::A);
            CHECK(buttonEvents[0].second);
        }

        buttonEvents.clear();
        fakeGamepadState.buttons[GLFW_GAMEPAD_BUTTON_A] = GLFW_RELEASE;
        GLFWJoystickManager::update(&window);
        CHECK(buttonEvents.size() == 1);
        if(!buttonEvents.empty())
            CHECK(!buttonEvents[0].second);

        buttonEvents.clear();
        axisEvents.clear();
        fakeGamepadResult = GLFW_FALSE;
        GLFWJoystickManager::update(&window);
        CHECK(buttonEvents.empty());
        CHECK(axisEvents.empty());

        // Hold A and non-neutral axes when focus is lost. Focus loss itself must
        // release/neutralize them without polling the controller again.
        fakeGamepadResult = GLFW_TRUE;
        fakeGamepadState.buttons[GLFW_GAMEPAD_BUTTON_A] = GLFW_PRESS;
        GLFWJoystickManager::update(&window);
        buttonEvents.clear();
        axisEvents.clear();

        int reads = fakeGamepadReadCount;
        GLFWJoystickManager::onWindowFocused(&window, false);
        CHECK(buttonEvents.size() == 1);
        if(!buttonEvents.empty()) {
            CHECK(buttonEvents[0].first == GamepadButtonId::A);
            CHECK(!buttonEvents[0].second);
        }
        CHECK(axisEvents.size() == GLFW_GAMEPAD_AXIS_LAST + 1);
        for(const auto& event : axisEvents)
            CHECK(event.second == 0.0f);
        GLFWJoystickManager::update();
        GLFWJoystickManager::update(nullptr);
        CHECK(fakeGamepadReadCount == reads);

        GLFWJoystickManager::onWindowFocused(&window, true);
        GLFWJoystickManager::removeWindow(&window);
        CHECK(GLFWJoystickManager::focusedWindow == nullptr);
        GLFWJoystickManager::update();
        CHECK(fakeGamepadReadCount == reads);

        GLFWJoystickManager::_glfwJoystickCallback(
                GLFW_JOYSTICK_1, GLFW_DISCONNECTED);
        CHECK(GLFWJoystickManager::connectedJoysticks.empty());

        // Exercise the destructor path separately from explicit removeWindow().
        GLFWJoystickManager::addWindow(&window);
        GLFWJoystickManager::onWindowFocused(&window, true);
    }

    CHECK(GLFWJoystickManager::focusedWindow == nullptr);
    CHECK(GLFWJoystickManager::windows.empty());

    // Disconnecting a held controller is another form of input loss. It must
    // release/neutralize the old state before reporting the device as gone.
    {
        GLFWGameWindow window("disconnect regression", 640, 360, GraphicsApi::OPENGL);
        std::vector<std::pair<GamepadButtonId, bool>> disconnectButtons;
        std::vector<std::pair<GamepadAxisId, float>> disconnectAxes;
        std::vector<bool> disconnectStates;
        window.setGamepadButtonCallback(
                [&](int, GamepadButtonId button, bool pressed) {
                    disconnectButtons.emplace_back(button, pressed);
                });
        window.setGamepadAxisCallback(
                [&](int, GamepadAxisId axis, float value) {
                    disconnectAxes.emplace_back(axis, value);
                });
        window.setGamepadStateCallback(
                [&](int, bool connected) { disconnectStates.push_back(connected); });

        GLFWJoystickManager::addWindow(&window);
        GLFWJoystickManager::onWindowFocused(&window, true);
        GLFWJoystickManager::_glfwJoystickCallback(
                GLFW_JOYSTICK_1, GLFW_CONNECTED);
        std::memset(&fakeGamepadState, 0, sizeof(fakeGamepadState));
        fakeGamepadState.buttons[GLFW_GAMEPAD_BUTTON_A] = GLFW_PRESS;
        fakeGamepadState.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = 0.75f;
        fakeGamepadResult = GLFW_TRUE;
        GLFWJoystickManager::update(&window);
        disconnectButtons.clear();
        disconnectAxes.clear();
        disconnectStates.clear();

        GLFWJoystickManager::_glfwJoystickCallback(
                GLFW_JOYSTICK_1, GLFW_DISCONNECTED);
        CHECK(disconnectButtons.size() == 1);
        if(!disconnectButtons.empty()) {
            CHECK(disconnectButtons[0].first == GamepadButtonId::A);
            CHECK(!disconnectButtons[0].second);
        }
        CHECK(disconnectAxes.size() == GLFW_GAMEPAD_AXIS_LAST + 1);
        for(const auto& event : disconnectAxes)
            CHECK(event.second == 0.0f);
        CHECK(disconnectStates.size() == 1);
        if(!disconnectStates.empty())
            CHECK(!disconnectStates[0]);
        CHECK(GLFWJoystickManager::connectedJoysticks.empty());
    }

    if(failures != 0) {
        std::cerr << "GLFW_INPUT_REGRESSION_FAILED: " << failures << " check(s)\n";
        return 1;
    }

    std::cout << "GLFW_INPUT_REGRESSION_OK: UTF-8 mappings, HiDPI/minimized scale, "
                 "keyboard/numpad/focus, mouse mapping, gamepad/focus/disconnect\n";
    return 0;
}
