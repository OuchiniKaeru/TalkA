#include "hotkey.h"

#include <windows.h>

#include <stdexcept>
#include <string>
#include <thread>

struct HotkeyState {
    std::string name;
    int vk = 0;
    int vk_right = 0;
    bool extended = false;
    bool pressed = false;
    bool busy = false;
    void * hook = nullptr;
    std::thread thread;
    std::function<void()> on_press;
    std::function<void()> on_release;
};

namespace {

HotkeyState * watching = nullptr;

struct Key {
    const char * name;
    int vk;
    int vk_right;
    bool extended;
};

// A keyboard reports a right key either as its own virtual key or as the left one's with the extended flag, by the
// keyboard and the driver, so both are watched.
constexpr Key keys[] = {
    {"right-shift", VK_SHIFT, VK_RSHIFT, true},
    {"right-ctrl", VK_CONTROL, VK_RCONTROL, true},
    {"right-alt", VK_MENU, VK_RMENU, true},
    {"f1", VK_F1, 0, false},   {"f2", VK_F2, 0, false},   {"f3", VK_F3, 0, false},   {"f4", VK_F4, 0, false},
    {"f5", VK_F5, 0, false},   {"f6", VK_F6, 0, false},   {"f7", VK_F7, 0, false},   {"f8", VK_F8, 0, false},
    {"f9", VK_F9, 0, false},   {"f10", VK_F10, 0, false}, {"f11", VK_F11, 0, false}, {"f12", VK_F12, 0, false},
};

const Key * find_key(const std::string & name) {
    for (const Key & key : keys) {
        if (name == key.name) return &key;
    }
    return nullptr;
}

LRESULT CALLBACK hook(int code, WPARAM wParam, LPARAM lParam) {
    HotkeyState * self = watching;
    if (code >= 0 && self != nullptr) {
        const auto * info = static_cast<const KBDLLHOOKSTRUCT *>(reinterpret_cast<const void *>(lParam));
        const bool right = self->vk_right != 0 && (int) info->vkCode == self->vk_right;
        const bool left_extended = self->vk_right != 0 && (int) info->vkCode == self->vk && (info->flags & LLKHF_EXTENDED) != 0;
        const bool plain = self->vk_right == 0 && (int) info->vkCode == self->vk && ((info->flags & LLKHF_EXTENDED) != 0) == self->extended;
        if (right || left_extended || plain) {
            const bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
            const bool up = wParam == WM_KEYUP || wParam == WM_SYSKEYUP;
            if (down || up) {
                // A held key repeats its press; the dictation has one press and one release.
                if (down) {
                    if (!self->pressed && !self->busy) {
                        self->pressed = true;
                        self->busy = true;
                        self->on_press();
                    }
                } else if (self->pressed) {
                    self->pressed = false;
                    self->on_release();
                    // The release's work is done before the next press is taken.
                    self->busy = false;
                }
                // The key is the dictation's own: it does not reach the window that is typing into.
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

}  // namespace

Hotkey::Hotkey(const std::string & key) : state_(new HotkeyState) {
    const Key * found = find_key(key);
    if (found == nullptr) throw std::runtime_error("\"" + key + "\" is not a key this app takes; give right-shift, right-ctrl, right-alt or f1 to f12");
    state_->name = key;
    state_->vk = found->vk;
    state_->vk_right = found->vk_right;
    state_->extended = found->extended;
}

Hotkey::~Hotkey() {
    stop();
}

bool Hotkey::start(std::function<void()> on_press, std::function<void()> on_release) {
    state_->on_press = std::move(on_press);
    state_->on_release = std::move(on_release);
    state_->pressed = false;
    state_->busy = false;
    watching = state_.get();
    state_->thread = std::thread([this] {
        HotkeyState * self = state_.get();
        self->hook = SetWindowsHookExA(WH_KEYBOARD_LL, hook, GetModuleHandleA(nullptr), 0);
        if (self->hook == nullptr) return;
        MSG message;
        while (GetMessageA(&message, nullptr, 0, 0)) {
            TranslateMessage(&message);
            DispatchMessageA(&message);
        }
        UnhookWindowsHookEx((HHOOK) self->hook);
        self->hook = nullptr;
    });
    // The hook is installed on the thread's own message loop; a moment later it is either there or it failed.
    for (int waited = 0; waited < 50 && state_->hook == nullptr; waited++) Sleep(10);
    return state_->hook != nullptr;
}

void Hotkey::stop() {
    if (state_->thread.joinable()) {
        PostThreadMessageA(GetThreadId((HANDLE) state_->thread.native_handle()), WM_QUIT, 0, 0);
        state_->thread.join();
    }
    watching = nullptr;
}

std::string Hotkey::name() const {
    return state_->name;
}
