#include "overlay.h"

#include <windows.h>
#include <gdiplus.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>

namespace {

constexpr const wchar_t * kOverlayClass = L"talka-overlay";
constexpr UINT kMsgShow = WM_APP + 10;
constexpr UINT kMsgHide = WM_APP + 11;
constexpr UINT kMsgSetModel = WM_APP + 12;
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kFrameIntervalMs = 33;

constexpr int kLogicalWidth = 260;
constexpr int kLogicalHeight = 76;
constexpr int kLogicalMargin = 16;
constexpr size_t kBarCount = 32;

ATOM g_overlay_atom = 0;

std::wstring utf8_to_wide(const std::string & utf8) {
    if (utf8.empty()) return std::wstring();
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int) utf8.size(), nullptr, 0);
    if (needed <= 0) return std::wstring();
    std::wstring wide((size_t) needed, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int) utf8.size(), wide.data(), needed);
    return wide;
}

UINT monitor_dpi(HMONITOR monitor, HWND window) {
    using GetDpiForMonitorFn = HRESULT(WINAPI *)(HMONITOR, int, UINT *, UINT *);
    static const GetDpiForMonitorFn get_dpi_for_monitor = []() -> GetDpiForMonitorFn {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        if (shcore == nullptr) return nullptr;
        return reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor"));
    }();
    if (get_dpi_for_monitor != nullptr && monitor != nullptr) {
        UINT dpix = 96, dpiy = 96;
        if (SUCCEEDED(get_dpi_for_monitor(monitor, 0 /* MDT_EFFECTIVE_DPI */, &dpix, &dpiy)) && dpix > 0) {
            return dpix;
        }
    }
    using GetDpiForWindowFn = UINT(WINAPI *)(HWND);
    static const GetDpiForWindowFn get_dpi_for_window = []() -> GetDpiForWindowFn {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32 == nullptr) return nullptr;
        return reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(user32, "GetDpiForWindow"));
    }();
    if (get_dpi_for_window != nullptr && window != nullptr) {
        const UINT dpi = get_dpi_for_window(window);
        if (dpi > 0) return dpi;
    }
    HDC screen = GetDC(nullptr);
    const UINT dpi = screen != nullptr ? (UINT) GetDeviceCaps(screen, LOGPIXELSX) : 96u;
    if (screen != nullptr) ReleaseDC(nullptr, screen);
    return dpi > 0 ? dpi : 96u;
}

void add_rounded_rect(Gdiplus::GraphicsPath & path, float x, float y, float w, float h, float r) {
    const float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

}  // namespace

struct OverlayState {
    HWND window = nullptr;
    ULONG_PTR gdiplus_token = 0;
    std::function<std::vector<float>()> level_provider;

    std::mutex mutex;
    std::string model_name;
    HWND target_window = nullptr;
    bool wanted_visible = false;

    std::array<float, kBarCount> smoothed{};
    int width_px = kLogicalWidth;
    int height_px = kLogicalHeight;
    float scale = 1.0f;
    UINT_PTR timer = 0;
};

namespace {

void render_overlay(OverlayState * self) {
    if (self == nullptr || self->window == nullptr) return;

    std::string model_name;
    {
        std::lock_guard<std::mutex> lock(self->mutex);
        model_name = self->model_name;
    }

    std::vector<float> raw = self->level_provider ? self->level_provider() : std::vector<float>(kBarCount, 0.0f);
    for (size_t i = 0; i < kBarCount; i++) {
        const float next = i < raw.size() ? std::clamp(raw[i], 0.0f, 1.0f) : 0.0f;
        self->smoothed[i] = (std::max)(next, self->smoothed[i] * 0.72f);
    }

    const int w = self->width_px;
    const int h = self->height_px;
    const float s = self->scale;

    HDC screen_dc = GetDC(nullptr);
    HDC mem_dc = CreateCompatibleDC(screen_dc);
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void * bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib != nullptr && mem_dc != nullptr) {
        HGDIOBJ old_bmp = SelectObject(mem_dc, dib);

        {
            Gdiplus::Graphics g(mem_dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            g.Clear(Gdiplus::Color(0, 0, 0, 0));

            const float radius = 12.0f * s;
            const float pad_x = 14.0f * s;
            const float pad_y = 10.0f * s;

            Gdiplus::GraphicsPath bg_path;
            add_rounded_rect(bg_path, 0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, radius);
            Gdiplus::SolidBrush bg_brush(Gdiplus::Color(230, 30, 30, 36));
            g.FillPath(&bg_brush, &bg_path);
            Gdiplus::Pen border_pen(Gdiplus::Color(64, 255, 255, 255), 1.0f);
            g.DrawPath(&border_pen, &bg_path);

            // Header: recording indicator dot + model name without extension
            const float dot_d = 8.0f * s;
            const float dot_x = pad_x;
            const float header_h = 20.0f * s;
            const float dot_y = pad_y + (header_h - dot_d) * 0.5f;
            Gdiplus::SolidBrush dot_brush(Gdiplus::Color(255, 239, 68, 68));
            g.FillEllipse(&dot_brush, dot_x, dot_y, dot_d, dot_d);

            const std::wstring wide_name = utf8_to_wide(model_name);
            Gdiplus::FontFamily family(L"Segoe UI");
            Gdiplus::Font font(&family, 11.5f * s, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::StringFormat fmt;
            fmt.SetAlignment(Gdiplus::StringAlignmentNear);
            fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            Gdiplus::SolidBrush text_brush(Gdiplus::Color(255, 244, 244, 245));
            const float text_x = dot_x + dot_d + 8.0f * s;
            const Gdiplus::RectF text_rect(text_x, pad_y, (float) w - text_x - pad_x, header_h);
            g.DrawString(wide_name.c_str(), (INT) wide_name.size(), &font, text_rect, &fmt, &text_brush);

            // Waveform bars (32 symmetric rounded bars)
            const float wave_top = pad_y + header_h + 6.0f * s;
            const float wave_bottom = (float) h - pad_y;
            const float wave_h = (std::max)(8.0f * s, wave_bottom - wave_top);
            const float center_y = wave_top + wave_h * 0.5f;
            const float wave_w = (float) w - pad_x * 2.0f;
            const float step = wave_w / (float) kBarCount;
            const float bar_w = (std::max)(2.0f, step * 0.52f);
            const float min_h = 2.5f * s;

            Gdiplus::LinearGradientBrush active_brush(
                Gdiplus::PointF(0.0f, wave_top),
                Gdiplus::PointF(0.0f, wave_bottom),
                Gdiplus::Color(255, 222, 176, 250),
                Gdiplus::Color(255, 140, 36, 251));
            Gdiplus::Pen active_pen(&active_brush, bar_w);
            active_pen.SetStartCap(Gdiplus::LineCapRound);
            active_pen.SetEndCap(Gdiplus::LineCapRound);

            Gdiplus::Pen idle_pen(Gdiplus::Color(255, 90, 69, 115), bar_w);
            idle_pen.SetStartCap(Gdiplus::LineCapRound);
            idle_pen.SetEndCap(Gdiplus::LineCapRound);

            for (size_t i = 0; i < kBarCount; i++) {
                const float level = self->smoothed[i];
                const float half_h = (min_h + level * (wave_h - min_h)) * 0.5f;
                const float cx = pad_x + ((float) i + 0.5f) * step;
                Gdiplus::Pen & pen = level > 0.04f ? active_pen : idle_pen;
                g.DrawLine(&pen, cx, center_y - half_h, cx, center_y + half_h);
            }
        }

        POINT pt_src = {0, 0};
        SIZE wnd_size = {w, h};
        BLENDFUNCTION blend = {};
        blend.BlendOp = AC_SRC_OVER;
        blend.SourceConstantAlpha = 255;
        blend.AlphaFormat = AC_SRC_ALPHA;
        UpdateLayeredWindow(self->window, screen_dc, nullptr, &wnd_size, mem_dc, &pt_src, 0, &blend, ULW_ALPHA);

        SelectObject(mem_dc, old_bmp);
    }

    if (dib != nullptr) DeleteObject(dib);
    if (mem_dc != nullptr) DeleteDC(mem_dc);
    if (screen_dc != nullptr) ReleaseDC(nullptr, screen_dc);
}

void position_and_show(OverlayState * self) {
    if (self == nullptr || self->window == nullptr) return;
    HWND target = nullptr;
    {
        std::lock_guard<std::mutex> lock(self->mutex);
        if (!self->wanted_visible) return;
        target = self->target_window;
    }
    if (target == nullptr) target = GetForegroundWindow();
    HMONITOR monitor = target != nullptr ? MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST)
                                         : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {};
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(monitor, &mi)) {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &mi.rcWork, 0);
    }

    const UINT dpi = monitor_dpi(monitor, self->window);
    self->scale = (float) dpi / 96.0f;
    self->width_px = (int) std::lround((float) kLogicalWidth * self->scale);
    self->height_px = (int) std::lround((float) kLogicalHeight * self->scale);
    const int margin = (int) std::lround((float) kLogicalMargin * self->scale);

    const int x = mi.rcWork.right - self->width_px - margin;
    const int y = mi.rcWork.bottom - self->height_px - margin;

    self->smoothed.fill(0.0f);
    SetWindowPos(self->window, HWND_TOPMOST, x, y, self->width_px, self->height_px, SWP_NOACTIVATE);
    render_overlay(self);
    ShowWindow(self->window, SW_SHOWNOACTIVATE);
    if (self->timer == 0) {
        self->timer = SetTimer(self->window, kTimerId, kFrameIntervalMs, nullptr);
    }
}

void hide_overlay(OverlayState * self) {
    if (self == nullptr || self->window == nullptr) return;
    if (self->timer != 0) {
        KillTimer(self->window, self->timer);
        self->timer = 0;
    }
    ShowWindow(self->window, SW_HIDE);
}

LRESULT CALLBACK overlay_proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    OverlayState * self = static_cast<OverlayState *>(reinterpret_cast<void *>(GetWindowLongPtrW(window, GWLP_USERDATA)));
    if (message == WM_CREATE) {
        auto * cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR) cs->lpCreateParams);
        return 0;
    }
    if (message == kMsgShow) {
        position_and_show(self);
        return 0;
    }
    if (message == kMsgHide) {
        hide_overlay(self);
        return 0;
    }
    if (message == kMsgSetModel) {
        if (self != nullptr && IsWindowVisible(window)) render_overlay(self);
        return 0;
    }
    if (message == WM_TIMER && wParam == kTimerId) {
        if (self != nullptr) render_overlay(self);
        return 0;
    }
    if (message == WM_MOUSEACTIVATE) {
        return MA_NOACTIVATE;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace

Overlay::Overlay(std::function<std::vector<float>()> level_provider) : state_(new OverlayState) {
    state_->level_provider = std::move(level_provider);

    Gdiplus::GdiplusStartupInput input;
    Gdiplus::GdiplusStartup(&state_->gdiplus_token, &input, nullptr);

    HINSTANCE instance = GetModuleHandleW(nullptr);
    if (g_overlay_atom == 0) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = overlay_proc;
        wc.hInstance = instance;
        wc.lpszClassName = kOverlayClass;
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        g_overlay_atom = RegisterClassExW(&wc);
    }

    const DWORD ex_style = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT;
    state_->window = CreateWindowExW(ex_style, kOverlayClass, L"TalkA Overlay", WS_POPUP,
                                     0, 0, kLogicalWidth, kLogicalHeight, nullptr, nullptr, instance, state_.get());
}

Overlay::~Overlay() {
    if (state_->window != nullptr) {
        hide_overlay(state_.get());
        DestroyWindow(state_->window);
        state_->window = nullptr;
    }
    if (state_->gdiplus_token != 0) {
        Gdiplus::GdiplusShutdown(state_->gdiplus_token);
        state_->gdiplus_token = 0;
    }
}

void Overlay::set_model_name(const std::string & model_name) {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->model_name = model_name;
    }
    if (state_->window != nullptr) PostMessageW(state_->window, kMsgSetModel, 0, 0);
}

void Overlay::show(void * target_window) {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->target_window = static_cast<HWND>(target_window);
        state_->wanted_visible = true;
    }
    if (state_->window != nullptr) PostMessageW(state_->window, kMsgShow, 0, 0);
}

void Overlay::hide() {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->wanted_visible = false;
    }
    if (state_->window != nullptr) PostMessageW(state_->window, kMsgHide, 0, 0);
}
