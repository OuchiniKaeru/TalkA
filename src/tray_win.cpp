#include "tray.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <mutex>
#include <stdexcept>
#include <string>

#include "resource.h"

struct TrayState {
    static constexpr unsigned kTrayMessage = WM_APP + 1;
    static constexpr unsigned kRefreshMessage = WM_APP + 2;
    static constexpr unsigned kQuit = 1;

    HWND window = nullptr;
    void * icon = nullptr;
    unsigned long long timer = 0;
    std::function<void()> on_expire;
    std::mutex mutex;
    std::string tooltip;
};

namespace {

constexpr const char * kClassName = "talka-tray";
unsigned g_atom = 0;

void refresh(TrayState * self) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(self->mutex);
        text = self->tooltip;
    }
    NOTIFYICONDATAA icon = {};
    icon.cbSize = sizeof icon;
    icon.hWnd = self->window;
    icon.uID = 1;
    icon.uFlags = NIF_TIP;
    std::snprintf(icon.szTip, sizeof icon.szTip, "%s", text.c_str());
    Shell_NotifyIconA(NIM_MODIFY, &icon);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    TrayState * self = static_cast<TrayState *>(reinterpret_cast<void *>(GetWindowLongPtrA(window, GWLP_USERDATA)));
    if (message == TrayState::kRefreshMessage) {
        if (self != nullptr) refresh(self);
        return 0;
    }
    if (message == WM_CREATE) {
        CREATESTRUCTA * create = reinterpret_cast<CREATESTRUCTA *>(lParam);
        SetWindowLongPtrA(window, GWLP_USERDATA, (LONG_PTR) create->lpCreateParams);
        return 0;
    }
    if (message == WM_TIMER) {
        if (wParam == 1 && self != nullptr && self->on_expire != nullptr) {
            std::function<void()> on_expire = self->on_expire;
            KillTimer(window, self->timer);
            self->timer = 0;
            self->on_expire = nullptr;
            on_expire();
        }
        return 0;
    }
    if (message == TrayState::kTrayMessage) {
        if (lParam == WM_RBUTTONUP) {
            HMENU menu = CreatePopupMenu();
            AppendMenuA(menu, MF_STRING, TrayState::kQuit, "Quit");
            POINT point = {};
            GetCursorPos(&point);
            SetForegroundWindow(window);
            TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, point.x, point.y, 0, window, nullptr);
            DestroyMenu(menu);
            PostMessageA(window, WM_NULL, 0, 0);
        }
        return 0;
    }
    if (message == WM_COMMAND) {
        if (LOWORD(wParam) == TrayState::kQuit) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(window, message, wParam, lParam);
}

}  // namespace

Tray::Tray(const std::string & tooltip, const std::string &) : state_(new TrayState) {
    if (g_atom == 0) {
        WNDCLASSEXA type = {};
        type.cbSize = sizeof type;
        type.lpfnWndProc = window_proc;
        type.hInstance = GetModuleHandleA(nullptr);
        type.lpszClassName = kClassName;
        type.hCursor = LoadCursor(nullptr, IDC_ARROW);
        type.hIcon = LoadIcon(GetModuleHandleA(nullptr), MAKEINTATOM(IDI_TALKA_ICON));
        type.hIconSm = type.hIcon;
        g_atom = RegisterClassExA(&type);
        if (g_atom == 0) throw std::runtime_error("cannot register the tray window's class");
    }
    state_->tooltip = tooltip;
    state_->window = CreateWindowExA(0, MAKEINTATOM(g_atom), "TalkA", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                     GetModuleHandleA(nullptr), state_.get());
    if (state_->window == nullptr) throw std::runtime_error("cannot create the tray's window");
    state_->icon = LoadIcon(GetModuleHandleA(nullptr), MAKEINTATOM(IDI_TALKA_ICON));
    NOTIFYICONDATAA icon = {};
    icon.cbSize = sizeof icon;
    icon.hWnd = state_->window;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    icon.uCallbackMessage = TrayState::kTrayMessage;
    icon.hIcon = (HICON) state_->icon;
    std::snprintf(icon.szTip, sizeof icon.szTip, "%s", tooltip.c_str());
    if (!Shell_NotifyIconA(NIM_ADD, &icon)) {
        DestroyWindow(state_->window);
        state_->window = nullptr;
        throw std::runtime_error("cannot add the tray icon");
    }
}

Tray::~Tray() {
    if (state_->window != nullptr) {
        NOTIFYICONDATAA icon = {};
        icon.cbSize = sizeof icon;
        icon.hWnd = state_->window;
        icon.uID = 1;
        Shell_NotifyIconA(NIM_DELETE, &icon);
        stop_timer();
        DestroyWindow(state_->window);
        state_->window = nullptr;
    }
}

void Tray::set_text(const std::string & text) {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->tooltip = text;
    }
    PostMessageA(state_->window, TrayState::kRefreshMessage, 0, 0);
}

void Tray::start_timer(unsigned milliseconds, std::function<void()> on_expire) {
    stop_timer();
    state_->on_expire = std::move(on_expire);
    state_->timer = SetTimer(state_->window, 1, milliseconds, nullptr);
    if (state_->timer == 0) state_->on_expire = nullptr;
}

void Tray::stop_timer() {
    if (state_->timer != 0) {
        KillTimer(state_->window, state_->timer);
        state_->timer = 0;
    }
    state_->on_expire = nullptr;
}

void Tray::run() {
    MSG message;
    while (GetMessageA(&message, nullptr, 0, 0)) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
}
