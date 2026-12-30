"""Exercise the linked Switch 1 focus and keyboard paths with a mock view tree."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from test_stream_lifecycle import ROOT, method

prefix = r"""
#include <algorithm>
#include <bitset>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>
struct View;
struct Activity;
struct Point {};
using Sound = int;
constexpr int SOUND_TOUCH = 9, BUTTON_A = 1, BUTTON_X = 2, BUTTON_B = 3;
constexpr int BUTTON_LB = 4, BUTTON_RB = 5, BUTTON_Y = 6;
namespace brls {
    using ControllerButton = int;
    using ::BUTTON_LB, ::BUTTON_RB, ::BUTTON_X, ::BUTTON_Y;
}
struct ControllerState { bool buttons[7]{}; };
enum class InputType { TOUCH, GAMEPAD };
enum class TouchPhase { NONE, START, STAY, END };
enum class GestureState { UNSURE, FAILED, INTERRUPTED, END };
struct TouchState { View* view{}; TouchPhase phase{}; Point position{}; };
struct MouseState { View* view{}; };
struct TapGestureStatus { GestureState state; };
struct TapGestureConfig { bool highlightOnSelect{}; int unsureSound{}, failedSound{}; };
struct TapGestureRecognizer {
    TapGestureRecognizer(View*, TapGestureConfig);
    struct {
        std::function<void(TapGestureStatus, Sound*)> fire;
        void subscribe(decltype(fire) f) { fire = f; }
    } tapEvent;
};
enum ActionType { ACTION_GAMEPAD };
struct Action {
    int button, sound;
    std::function<bool(View*)> callback;
    ActionType getType() const { return ACTION_GAMEPAD; }
    int getButton() const { return button; }
    bool isAvailable() const { return true; }
    bool isAllowRepeating() const { return false; }
    auto getActionListener() const { return callback; }
    int getSound() const { return sound; }
};
struct Audio { int last{}; void play(int sound, float = 1) { last = sound; } };
struct Logger { template<class... T> static void debug(T...) {} };
struct Event { template<class... T> void fire(T...) {} };
struct Application {
    inline static Audio audio;
    inline static ControllerState pad;
    static const ControllerState& getControllerState() { return pad; }
    inline static Event globalHintsUpdateEvent, globalFocusChangeEvent, globalInputTypeChangeEvent;
    inline static std::vector<Activity*> activitiesStack;
    inline static std::vector<View*> focusStack;
    inline static std::deque<View*> deletionPool;
    inline static View *currentFocus{}, *repetitionOldFocus{};
    inline static std::vector<TouchState> currentTouchState;
    inline static MouseState currentMouseState;
    inline static InputType inputType = InputType::TOUCH;
    static void giveFocus(View*);
    static View* getCurrentFocus() { return currentFocus; }
    static void setDrawCoursor(bool) {}
    static Audio* getAudioPlayer() { return &audio; }
    static void tryDeinitFirstResponder(View*);
    static bool handleAction(ActionType, int, bool);
    static bool setInputType(InputType);
    static void touches(std::vector<TouchState>);
    static void save();
    static void restore(Activity*);
};
struct View {
    View* parent{};
    View* defaultChild{};
    Activity* owner{};
    std::vector<std::shared_ptr<Action>> actions;
    bool focusable = true;
    int gained{}, lost{}, clicks{}, touches{}, locks{};
    View* getParent() { return parent; }
    void* getParentUserData() { return nullptr; }
    Activity* getParentActivity() { return owner; }
    void ptrLock() { ++locks; }
    void ptrUnlock() { assert(locks); --locks; }
    View* getDefaultFocus() { return focusable ? this : defaultChild; }
    View* hitTest(Point) { return this; }
    int gestureRecognizerRequest(TouchState, MouseState, View*) { ++touches; return 0; }
    void playClickAnimation(bool = false) { ++clicks; }
    void onFocusGained() { ++gained; }
    void onFocusLost() { ++lost; }
    void interruptGestures(bool) {}
    bool isDetached() const { return true; }
    void* getYGNode() { return nullptr; }
    const char* describe() { return "view"; }
    virtual void willDisappear(bool) {}
    const auto& getActions() { return actions; }
    void freeView() { Application::deletionPool.push_back(this); }
    virtual ~View();
};
struct Activity { View* root; View* getContentView() { return root; } };
void YGNodeRemoveChild(void*, void*) { assert(false); }
struct Box : View {
    std::vector<View*> children;
    View* lastFocusedView{};
    void* ygNode{};
    void removeView(View*, bool = true);
    void addView(View* child) { children.push_back(child); child->parent = this; }
    void invalidate() {}
};
enum KeyboardKeys { Shift, Letter, VK_LEFT, VK_RIGHT, VK_SPACE, VK_BACK, _VK_KEY_MAX };
constexpr int KeyboardCodes[] = {Shift, Letter, VK_LEFT, VK_RIGHT, VK_SPACE, VK_BACK};
struct KeyboardState { bool keys[_VK_KEY_MAX]{}; };
constexpr int KEY_ACTION_DOWN = 1, KEY_ACTION_UP = 2;
static bool refuse;
static std::vector<int> events;
static bool rumblingActive;
struct Motor {
    int stops = 0;
    void sendRumble(int id, int low, int high) {
        assert(id == 0 && low == 0 && high == 0);
        ++stops;
    }
} motor;
static Motor* inputManager = &motor;
int LiSendKeyboardEvent(int key, int action, int) {
    if (refuse) return -1;
    events.push_back(10*key + action);
    return 0;
}
struct KeyboardView : Box {
    bool keysState[_VK_KEY_MAX]{};
    KeyboardState sent{};
    // SHORTCUTS
    Event shiftUpdated;
    unsigned inputGeneration = 1;
    bool windowFocused = true;
    bool waitForConfirmUp = false;
    explicit KeyboardView(bool) {}
    int getKeyCode(KeyboardKeys key) { return key; }
    KeyboardState getKeyboardState();
    void pressShortcut(brls::ControllerButton);
    void windowFocusChanged(bool);
    void releaseKeys();
    static void beginConnection();
    static void retryReleases();
    bool acceptTap(bool, unsigned&) const;
    bool acceptConfirm(bool);
    void forwardKeys();
    void willDisappear(bool) override;
};
struct StreamingInputOverlay : Box {
    Box* inner;
    KeyboardView* keyboard{};
    bool isKeyboardOpen{};
    void showHide();
};
"""

cases = r"""
using App = Application;
int main() {
    Box inner;
    Activity session{&inner};
    App::activitiesStack = {&session};
    inner.owner = &session;
    App::giveFocus(&inner);
    View hint;
    hint.focusable = false;
    App::giveFocus(&hint);
    assert(App::currentFocus == &inner);

    // A covered view is replaced while its saved focus is on the stack.
    auto* old = new View;
    old->owner = &session;
    App::giveFocus(old);
    App::repetitionOldFocus = old;
    App::save();
    App::currentTouchState = {{old, TouchPhase::STAY}};
    App::currentMouseState = {old};
    delete old;
    assert(!App::currentFocus && !App::repetitionOldFocus);
    assert(!App::currentTouchState[0].view && !App::currentMouseState.view);
    App::save();
    assert(App::focusStack.size() == 2 && !App::focusStack[0] && !App::focusStack[1]);
    App::restore(&session);
    App::restore(&session);
    assert(App::currentFocus == &inner && App::focusStack.empty());
    App::touches({{nullptr, TouchPhase::END}});
    assert(!inner.touches);
    App::touches({{nullptr, TouchPhase::START}});
    assert(inner.touches == 1);
    App::currentTouchState.clear();

    // Both forms of activation can replace their own action in the callback.
    for (int button : {BUTTON_X, BUTTON_A}) {
        int original = 0, replacement = 0;
        inner.actions.clear();
        inner.actions.push_back(std::make_shared<Action>(Action{button, 41, [&](View* v) {
            ++original;
            v->actions.clear();
            v->actions.shrink_to_fit();
            v->actions.push_back(std::make_shared<Action>(Action{button, 52, [&](View*) {
                ++replacement;
                return true;
            }}));
            return true;
        }}));
        if (button == BUTTON_A) {
            Sound sound{};
            TapGestureRecognizer tap(&inner, {});
            tap.tapEvent.fire({GestureState::END}, &sound);
            assert(sound == 41);
        } else {
            assert(App::handleAction(ACTION_GAMEPAD, button, false));
            assert(App::audio.last == 41);
        }
        assert(original == 1 && !replacement && !inner.locks);
        assert(App::handleAction(ACTION_GAMEPAD, button, false));
        assert(original == 1 && replacement == 1 && App::audio.last == 52);
    }
    inner.actions.clear();
    StreamingInputOverlay menu;
    // stream_input_overlay.xml makes the inner box the default focus.
    menu.focusable = false;
    menu.defaultChild = &inner;
    menu.inner = &inner;
    inner.actions.push_back(std::make_shared<Action>(Action{BUTTON_X, 1, [&](View*) {
        menu.isKeyboardOpen = true;
        menu.showHide();
        return true;
    }}));
    inner.actions.push_back(std::make_shared<Action>(Action{BUTTON_B, 2, [&](View*) {
        menu.isKeyboardOpen = false;
        menu.showHide();
        return true;
    }}));
    for (int round=0; round<20; ++round) {
        events.clear();
        assert(App::handleAction(ACTION_GAMEPAD, BUTTON_X, false));
        auto* keyboard = menu.keyboard;
        assert(keyboard && !keyboard->sent.keys[Shift] && !keyboard->keysState[Letter]);
        inner.lastFocusedView = keyboard;
        App::giveFocus(keyboard);
        App::currentTouchState = {{keyboard, TouchPhase::STAY}};
        keyboard->keysState[Letter] = keyboard->keysState[Shift] = true;
        refuse = true;
        keyboard->forwardKeys();
        assert(events.empty());
        refuse = false;
        keyboard->forwardKeys();
        keyboard->forwardKeys();
        assert(App::handleAction(ACTION_GAMEPAD, BUTTON_B, false));
        assert(!inner.lastFocusedView && !menu.keyboard && keyboard->lost == 1);
        assert(App::currentFocus == &inner && App::deletionPool.front() == keyboard);
        assert((events == std::vector<int>{1,11,2,12}));
        App::deletionPool.pop_front();
        delete keyboard;
        assert(!App::currentTouchState[0].view);
        App::touches({{nullptr, TouchPhase::END}});
        assert(inner.touches == round + 1);
        App::touches({{nullptr, TouchPhase::START}});
        assert(inner.touches == round + 2);
        App::currentTouchState.clear();
    }
    // A touch can begin just before HOME and finish after resuming. The
    // keyboard must also work when the first release could not be queued.
    for (bool retry : {false, true}) {
        KeyboardView keyboard(true);
        unsigned finger = 0, other = 0;
        events.clear();
        assert(keyboard.acceptTap(true, finger));
        assert(keyboard.acceptTap(true, other));
        assert(keyboard.acceptConfirm(true));
        keyboard.keysState[Letter] = keyboard.keysState[Shift] = true;
        keyboard.forwardKeys();
        refuse = retry;
        int stops = motor.stops;
        rumblingActive = true;
        keyboard.windowFocusChanged(false);
        keyboard.windowFocusChanged(false);
        assert(!rumblingActive && motor.stops == stops + 1);
        assert(!keyboard.keysState[Shift] && !keyboard.keysState[Letter]);
        assert(events.size() == (retry ? 2u : 4u));
        assert(!keyboard.acceptTap(false, finger) && !keyboard.acceptTap(true, other));
        assert(!keyboard.acceptConfirm(false) && !keyboard.acceptConfirm(true));
        refuse = false;
        keyboard.windowFocusChanged(true);
        keyboard.windowFocusChanged(true);
        assert((events == std::vector<int>{1,11,2,12}));
        assert(!keyboard.acceptTap(false, finger));
        assert(!keyboard.acceptTap(false, other));
        assert(!keyboard.acceptConfirm(true));
        assert(keyboard.acceptConfirm(false) && keyboard.acceptConfirm(true));
        assert(keyboard.acceptTap(true, finger) && keyboard.acceptTap(false, finger));
        assert(!keyboard.acceptTap(false, other));
        keyboard.keysState[Letter] = true;
        keyboard.forwardKeys();
        keyboard.willDisappear(true);
        assert(!keyboard.acceptTap(false, finger));
        assert((events == std::vector<int>{1,11,2,12,11,12}));
    }
    // Use the real shortcut table and expire pulses without sleeping.
    KeyboardView keyboard(true);
    auto& buttons = App::pad.buttons;
    for (auto& shortcut : keyboard.shortcuts) {
        const int button = shortcut.button;
        const int key = button == BUTTON_X ? VK_BACK : button == BUTTON_Y ? VK_SPACE :
                        button == BUTTON_LB ? VK_LEFT : VK_RIGHT;
        const int down = key*10 + 1, up = down + 1;
        events.clear();
        buttons[button] = true;
        keyboard.sampleShortcutButtons();
        keyboard.pressShortcut(button);
        assert(events.empty()); // opening or resuming with a held button
        buttons[button] = false;
        keyboard.sampleShortcutButtons();
        refuse = true;
        keyboard.pressShortcut(button);
        refuse = false;
        keyboard.forwardKeys();
        assert(events.empty());
        keyboard.pressShortcut(button);
        keyboard.pressShortcut(button);
        assert((events == std::vector<int>{down,up,down}));
        keyboard.keysState[key] = true;
        shortcut.releaseAt = {};
        keyboard.forwardKeys();
        keyboard.pressShortcut(button);
        assert(events.size() == 3); // an overlapping finger still holds it
        keyboard.keysState[key] = false;
        keyboard.forwardKeys();
        assert((events == std::vector<int>{down,up,down,up}));
        events.clear();
        keyboard.pressShortcut(button);
        refuse = true;
        keyboard.windowFocusChanged(false);
        refuse = false;
        keyboard.pressShortcut(button);
        assert((events == std::vector<int>{down}));
        keyboard.windowFocusChanged(true);
        keyboard.pressShortcut(button);
        assert((events == std::vector<int>{down,up}));
        keyboard.sampleShortcutButtons();
        keyboard.pressShortcut(button);
        keyboard.willDisappear(true);
        keyboard.forwardKeys();
        assert((events == std::vector<int>{down,up,down,up}));
    }
    // Back removes the keyboard even if common-c declined the key-up.
    for (auto key : {Shift, Letter, VK_LEFT, VK_RIGHT, VK_SPACE, VK_BACK}) {
        events.clear();
        {
            KeyboardView closing(true);
            closing.keysState[key] = true;
            closing.forwardKeys();
            refuse = true;
            closing.willDisappear(true);
            closing.willDisappear(true);
        }
        KeyboardView::retryReleases();
        refuse = false;
        KeyboardView reopened(true);
        reopened.keysState[Letter] = true;
        reopened.forwardKeys();
        assert((events == std::vector<int>{10*key+1}));
        KeyboardView::retryReleases();
        KeyboardView::retryReleases();
        reopened.forwardKeys();
        reopened.willDisappear(true);
        assert((events == std::vector<int>{10*key+1,10*key+2,11,12}));
    }
    // A keyboard may still be visible when the next connection starts.
    events.clear();
    KeyboardView closing(true), visible(true);
    closing.keysState[Shift] = visible.keysState[Letter] = true;
    closing.forwardKeys();
    visible.forwardKeys();
    refuse = true;
    closing.willDisappear(true);
    KeyboardView::beginConnection();
    refuse = false;
    KeyboardView::retryReleases();
    visible.forwardKeys();
    visible.willDisappear(true);
    assert(!visible.keysState[Letter] && (events == std::vector<int>{1,11}));
    visible.keysState[Letter] = true;
    visible.forwardKeys();
    visible.willDisappear(true);
    assert((events == std::vector<int>{1,11,11,12}));
}
"""

def fragment(source, start, end):
    begin = source.index(start)
    return source[begin:source.index(end, begin)]


def fixture(path):
    core = ROOT / "extern/borealis/library/lib/core"
    for unit in ("application.cpp", "box.cpp", "touch/tap_gesture.cpp"):
        (path / unit).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(core / unit, path / unit)
    subprocess.run(["patch", "-s", "--batch", "--fuzz=0", "-p1", "-i",
                    ROOT / "app/src/switch/focus.patch"], cwd=path, check=True)
    app = (path / "application.cpp").read_text()
    tap = (path / "touch/tap_gesture.cpp").read_text()
    keys = (ROOT / "app/src/keyboard_view.cpp").read_text()
    header = (ROOT / "app/include/keyboard_view.hpp").read_text()
    shortcuts = fragment(header, "inline static std::bitset", "brls::Event<bool>::Subscription")
    overlay = (ROOT / "app/src/streaming_input_overlay.cpp").read_text()
    view = (core / "view.cpp").read_text()
    return "\n".join((prefix.replace("// SHORTCUTS", shortcuts),
        method(app, "void Application::giveFocus("),
        method(app, "bool Application::setInputType("),
        method(app, "bool Application::handleAction("),
        method(app, "void Application::tryDeinitFirstResponder("),
        method((path / "box.cpp").read_text(), "void Box::removeView("),
        method(tap, "TapGestureRecognizer::TapGestureRecognizer(View* view, TapGestureConfig"),
        method(keys, "bool KeyboardView::acceptTap("),
        method(keys, "bool KeyboardView::acceptConfirm("),
        method(keys, "void KeyboardView::clearInput("),
        method(keys, "void KeyboardView::beginConnection("),
        method(keys, "void KeyboardView::retryReleases("),
        method(keys, "void KeyboardView::releaseKeys("),
        method(keys, "void KeyboardView::windowFocusChanged("),
        method(keys, "KeyboardState KeyboardView::getKeyboardState("),
        method(keys, "bool KeyboardView::queueKey("),
        method(keys, "void KeyboardView::sampleShortcutButtons("),
        method(keys, "void KeyboardView::pressShortcut("),
        method(keys, "void KeyboardView::forwardKeys("),
        method(keys, "void KeyboardView::willDisappear("),
        "View::~View() {",
        fragment(view, "// Focus sanity check", "    for (GestureRecognizer*"),
        "}\nvoid Application::save() {",
        fragment(method(app, "void Application::pushActivity("), "// Focus", "// Create the activity"),
        "}\nvoid Application::restore(Activity* toShow) {",
        fragment(method(app, "bool Application::popActivity("), "// Focus", "// A resumed view"),
        "}\nvoid Application::touches(std::vector<TouchState> touchState) {",
        fragment(app, "    for (auto& i : touchState)", "    MouseState mouseState ="),
        "}\nvoid StreamingInputOverlay::showHide() {",
        fragment(overlay, "// Show/Hide keyboard", "// Clear old actions"),
        "}", cases))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        output = Path(folder)
        exe = output / "focus"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *sys.argv[1:],
                        "-D_GLIBCXX_DEBUG", "-DPLATFORM_SWITCH", "-x", "c++", "-",
                        "-o", exe], input=fixture(output), text=True, check=True)
        subprocess.run([exe], check=True, timeout=8)
        print("PASS focus and keyboard lifetime")
