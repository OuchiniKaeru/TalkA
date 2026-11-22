#include "hotkey.h"

#include <windows.h>

#include <stdexcept>
#include <string>
#include <thread>

Hotkey * Hotkey::watching_ = nullptr;

namespace {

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

}  // namespace

Hotkey::Hotkey(const std::string & key) : name_(key) {
    const Key * found = find_key(key);
    if (found == nullptr) throw std::runtime_error("\"" + key + "\" is not a key this app takes; give right-shift, right-ctrl, right-alt or f1 to f12");
    vk_ = found->vk;
    vk_right_ = found->vk_right;
    extended_ = found->extended;
}

Hotkey::~Hotkey() {
    stop();
}

bool Hotkey::start(std::function<void()> on_press, std::function<void()> on_release) {
    on_press_ = std::move(on_press);
    on_release_ = std::move(on_release);
    busy_ = false;
    pressed_ = false;
    watching_ = this;
    thread_ = std::thread([this] {
        hook_ = SetWindowsHookExA(WH_KEYBOARD_LL, hook, GetModuleHandleA(nullptr), 0);
        if (hook_ == nullptr) return;
        MSG message;
        while (GetMessageA(&message, nullptr, 0, 0)) {
            TranslateMessage(&message);
            DispatchMessageA(&message);
        }
        UnhookWindowsHookEx((HHOOK) hook_);
        hook_ = nullptr;
    });
    // The hook is installed on the thread's own message loop; a moment later it is either there or it failed.
    for (int waited = 0; waited < 50 && hook_ == nullptr; waited++) Sleep(10);
    return hook_ != nullptr;
}

void Hotkey::stop() {
    if (thread_.joinable()) {
        PostThreadMessageA(GetThreadId((HANDLE) thread_.native_handle()), WM_QUIT, 0, 0);
        thread_.join();
    }
    watching_ = nullptr;
}

LRESULT CALLBACK Hotkey::hook(int code, WPARAM wParam, LPARAM lParam) {
    Hotkey * self = watching_;
    if (code >= 0 && self != nullptr) {
        const auto * info = static_cast<const KBDLLHOOKSTRUCT *>(reinterpret_cast<const void *>(lParam));
        const bool right = self->vk_right_ != 0 && (int) info->vkCode == self->vk_right_;
        const bool left_extended = self->vk_right_ != 0 && (int) info->vkCode == self->vk_ && (info->flags & LLKHF_EXTENDED) != 0;
        const bool plain = self->vk_right_ == 0 && (int) info->vkCode == self->vk_ && ((info->flags & LLKHF_EXTENDED) != 0) == self->extended_;
        if (right || left_extended || plain) {
            const bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
            const bool up = wParam == WM_KEYUP || wParam == WM_SYSKEYUP;
            if (down || up) {
                // A held key repeats its press; the dictation has one press and one release.
                if (down) {
                    if (!self->pressed_ && !self->busy_) {
                        self->pressed_ = true;
                        self->busy_ = true;
                        self->on_press_();
                    }
                } else if (self->pressed_) {
                    self->pressed_ = false;
                    self->on_release_();
                    // The release's work is done before the next press is taken.
                    self->busy_ = false;
                }
                // The key is the dictation's own: it does not reach the window that is typing into.
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
