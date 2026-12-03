#include "tray.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cwchar>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#include "resource.h"

struct TrayState {
    static constexpr unsigned kTrayMessage = WM_APP + 1;
    static constexpr unsigned kRefreshMessage = WM_APP + 2;
    static constexpr UINT kQuit = 1;
    static constexpr UINT kModelIdBase = 100;

    HWND window = nullptr;
    void * icon = nullptr;
    unsigned long long timer = 0;
    std::function<void()> on_expire;
    std::function<std::vector<ModelItem>()> model_provider;
    std::function<void(const std::string &)> on_model_select;
    std::mutex mutex;
    std::string tooltip;
};

namespace {

constexpr const wchar_t * kClassName = L"talka-tray";
ATOM g_atom = 0;

std::wstring utf8_to_wide(const std::string & utf8) {
    if (utf8.empty()) return std::wstring();
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int) utf8.size(), nullptr, 0);
    if (needed <= 0) return std::wstring();
    std::wstring wide((size_t) needed, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int) utf8.size(), wide.data(), needed);
    return wide;
}

std::wstring escape_menu_label(const std::string & label) {
    std::wstring wide = utf8_to_wide(label);
    std::wstring escaped;
    escaped.reserve(wide.size() + 4);
    for (wchar_t ch : wide) {
        if (ch == L'&') escaped += L"&&";
        else escaped += ch;
    }
    return escaped;
}

void copy_tip(wchar_t * dst, size_t dst_cap, const std::string & text) {
    if (dst_cap == 0) return;
    std::wstring wide = utf8_to_wide(text);
    if (wide.size() >= dst_cap) wide.resize(dst_cap - 1);
    std::wmemcpy(dst, wide.c_str(), wide.size());
    dst[wide.size()] = L'\0';
}

void refresh(TrayState * self) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(self->mutex);
        text = self->tooltip;
    }
    NOTIFYICONDATAW icon = {};
    icon.cbSize = sizeof icon;
    icon.hWnd = self->window;
    icon.uID = 1;
    icon.uFlags = NIF_TIP;
    copy_tip(icon.szTip, sizeof icon.szTip / sizeof icon.szTip[0], text);
    Shell_NotifyIconW(NIM_MODIFY, &icon);
}

void show_context_menu(TrayState * self, HWND window) {
    std::function<std::vector<ModelItem>()> provider;
    std::function<void(const std::string &)> on_select;
    {
        std::lock_guard<std::mutex> lock(self->mutex);
        provider = self->model_provider;
        on_select = self->on_model_select;
    }

    std::vector<ModelItem> items = provider ? provider() : std::vector<ModelItem>{};
    HMENU menu = CreatePopupMenu();
    if (items.empty()) {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"(No models found)");
    } else {
        for (size_t i = 0; i < items.size(); i++) {
            UINT flags = MF_STRING;
            if (items[i].selected) flags |= MF_CHECKED;
            if (!items[i].enabled) flags |= MF_GRAYED;
            const std::wstring label = escape_menu_label(items[i].label);
            AppendMenuW(menu, flags, TrayState::kModelIdBase + (UINT) i, label.c_str());
        }
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, TrayState::kQuit, L"Quit");

    POINT point = {};
    GetCursorPos(&point);
    SetForegroundWindow(window);
    const UINT cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_RETURNCMD | TPM_NONOTIFY,
                                    point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    PostMessageW(window, WM_NULL, 0, 0);

    if (cmd == TrayState::kQuit) {
        PostQuitMessage(0);
    } else if (cmd >= TrayState::kModelIdBase) {
        const size_t idx = (size_t) (cmd - TrayState::kModelIdBase);
        if (idx < items.size() && on_select) {
            on_select(items[idx].path);
        }
    }
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    TrayState * self = static_cast<TrayState *>(reinterpret_cast<void *>(GetWindowLongPtrW(window, GWLP_USERDATA)));
    if (message == TrayState::kRefreshMessage) {
        if (self != nullptr) refresh(self);
        return 0;
    }
    if (message == WM_CREATE) {
        CREATESTRUCTW * create = reinterpret_cast<CREATESTRUCTW *>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR) create->lpCreateParams);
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
        if (lParam == WM_RBUTTONUP && self != nullptr) {
            show_context_menu(self, window);
        }
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace

Tray::Tray(const std::string & tooltip, const std::string &) : state_(new TrayState) {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    if (g_atom == 0) {
        WNDCLASSEXW type = {};
        type.cbSize = sizeof type;
        type.lpfnWndProc = window_proc;
        type.hInstance = instance;
        type.lpszClassName = kClassName;
        type.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_TALKA_ICON));
        type.hIconSm = type.hIcon;
        g_atom = RegisterClassExW(&type);
        if (g_atom == 0) throw std::runtime_error("cannot register the tray window's class");
    }
    state_->tooltip = tooltip;
    state_->window = CreateWindowExW(0, kClassName, L"TalkA", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                     instance, state_.get());
    if (state_->window == nullptr) throw std::runtime_error("cannot create the tray's window");
    state_->icon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_TALKA_ICON));
    NOTIFYICONDATAW icon = {};
    icon.cbSize = sizeof icon;
    icon.hWnd = state_->window;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    icon.uCallbackMessage = TrayState::kTrayMessage;
    icon.hIcon = (HICON) state_->icon;
    copy_tip(icon.szTip, sizeof icon.szTip / sizeof icon.szTip[0], tooltip);
    if (!Shell_NotifyIconW(NIM_ADD, &icon)) {
        DestroyWindow(state_->window);
        state_->window = nullptr;
        throw std::runtime_error("cannot add the tray icon");
    }
}

Tray::~Tray() {
    if (state_->window != nullptr) {
        NOTIFYICONDATAW icon = {};
        icon.cbSize = sizeof icon;
        icon.hWnd = state_->window;
        icon.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &icon);
        stop_timer();
        DestroyWindow(state_->window);
        state_->window = nullptr;
    }
}

void Tray::set_model_menu(std::function<std::vector<ModelItem>()> provider,
                          std::function<void(const std::string & path)> on_select) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    state_->model_provider = std::move(provider);
    state_->on_model_select = std::move(on_select);
}

void Tray::set_text(const std::string & text) {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->tooltip = text;
    }
    PostMessageW(state_->window, TrayState::kRefreshMessage, 0, 0);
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
    while (GetMessageW(&message, nullptr, 0, 0)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}
