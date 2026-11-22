#include "tray.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <mutex>
#include <stdexcept>
#include <string>

#include "resource.h"

namespace {

constexpr const char * kClassName = "talka-tray";
unsigned g_atom = 0;
std::mutex g_mutex;
std::string g_tooltip;

}  // namespace

Tray::Tray(const std::string & tooltip) {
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
    window_ = CreateWindowExA(0, MAKEINTATOM(g_atom), "TalkA", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleA(nullptr), this);
    if (window_ == nullptr) throw std::runtime_error("cannot create the tray's window");
    icon_ = LoadIcon(GetModuleHandleA(nullptr), MAKEINTATOM(IDI_TALKA_ICON));
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_tooltip = tooltip;
    }
    NOTIFYICONDATAA icon = {};
    icon.cbSize = sizeof icon;
    icon.hWnd = window_;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    icon.uCallbackMessage = kTrayMessage;
    icon.hIcon = (HICON) icon_;
    std::snprintf(icon.szTip, sizeof icon.szTip, "%s", tooltip.c_str());
    if (!Shell_NotifyIconA(NIM_ADD, &icon)) {
        DestroyWindow(window_);
        window_ = nullptr;
        throw std::runtime_error("cannot add the tray icon");
    }
}

Tray::~Tray() {
    if (window_ != nullptr) {
        NOTIFYICONDATAA icon = {};
        icon.cbSize = sizeof icon;
        icon.hWnd = window_;
        icon.uID = 1;
        Shell_NotifyIconA(NIM_DELETE, &icon);
        stop_timer();
        DestroyWindow(window_);
        window_ = nullptr;
    }
}

void Tray::set_text(const std::string & text) {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_tooltip = text;
    }
    PostMessageA(window_, kRefreshMessage, 0, 0);
}

void Tray::start_timer(unsigned milliseconds, std::function<void()> on_expire) {
    stop_timer();
    on_expire_ = std::move(on_expire);
    timer_ = SetTimer(window_, 1, milliseconds, nullptr);
    if (timer_ == 0) on_expire_ = nullptr;
}

void Tray::stop_timer() {
    if (timer_ != 0) {
        KillTimer(window_, timer_);
        timer_ = 0;
    }
    on_expire_ = nullptr;
}

void Tray::run() {
    MSG message;
    while (GetMessageA(&message, nullptr, 0, 0)) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
}

void Tray::refresh() {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        text = g_tooltip;
    }
    NOTIFYICONDATAA icon = {};
    icon.cbSize = sizeof icon;
    icon.hWnd = window_;
    icon.uID = 1;
    icon.uFlags = NIF_TIP;
    std::snprintf(icon.szTip, sizeof icon.szTip, "%s", text.c_str());
    Shell_NotifyIconA(NIM_MODIFY, &icon);
}

LRESULT CALLBACK Tray::window_proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == kRefreshMessage) {
        Tray * self = static_cast<Tray *>(reinterpret_cast<void *>(GetWindowLongPtrA(window, GWLP_USERDATA)));
        if (self != nullptr) self->refresh();
        return 0;
    }
    if (message == WM_CREATE) {
        CREATESTRUCTA * create = reinterpret_cast<CREATESTRUCTA *>(lParam);
        SetWindowLongPtrA(window, GWLP_USERDATA, (LONG_PTR) create->lpCreateParams);
        return 0;
    }
    if (message == WM_TIMER) {
        if (wParam == 1) {
            Tray * self = static_cast<Tray *>(reinterpret_cast<void *>(GetWindowLongPtrA(window, GWLP_USERDATA)));
            if (self != nullptr && self->on_expire_ != nullptr) {
                std::function<void()> on_expire = self->on_expire_;
                self->stop_timer();
                on_expire();
            }
        }
        return 0;
    }
    if (message == kTrayMessage) {
        if (lParam == WM_RBUTTONUP) {
            HMENU menu = CreatePopupMenu();
            AppendMenuA(menu, MF_STRING, kQuit, "Quit");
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
        if (LOWORD(wParam) == kQuit) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(window, message, wParam, lParam);
}
