#include "overlay.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/shape.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include <glib.h>

namespace {

constexpr int kOverlayWidth = 260;
constexpr int kOverlayHeight = 76;
constexpr int kOverlayMargin = 16;
constexpr size_t kBarCount = 32;
constexpr guint kFrameIntervalMs = 33;

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

uint32_t argb_pixel(bool argb, uint8_t a, uint8_t r, uint8_t g, uint8_t b) {
    if (!argb) {
        return ((uint32_t) r << 16) | ((uint32_t) g << 8) | (uint32_t) b;
    }
    const uint32_t pr = ((uint32_t) r * a + 127u) / 255u;
    const uint32_t pg = ((uint32_t) g * a + 127u) / 255u;
    const uint32_t pb = ((uint32_t) b * a + 127u) / 255u;
    return ((uint32_t) a << 24) | (pr << 16) | (pg << 8) | pb;
}

uint32_t blend_pixel(uint32_t dst, uint8_t a, uint8_t r, uint8_t g, uint8_t b, bool argb) {
    if (a == 0) return dst;
    if (a == 255) return argb_pixel(argb, a, r, g, b);
    const uint8_t da = argb ? (uint8_t) ((dst >> 24) & 0xFF) : 255;
    const uint8_t dr = (uint8_t) ((dst >> 16) & 0xFF);
    const uint8_t dg = (uint8_t) ((dst >> 8) & 0xFF);
    const uint8_t db = (uint8_t) (dst & 0xFF);
    const float fa = (float) a / 255.0f;
    const float fda = (float) da / 255.0f;
    if (!argb) {
        const uint8_t nr = (uint8_t) std::clamp((float) r * fa + (float) dr * (1.0f - fa), 0.0f, 255.0f);
        const uint8_t ng = (uint8_t) std::clamp((float) g * fa + (float) dg * (1.0f - fa), 0.0f, 255.0f);
        const uint8_t nb = (uint8_t) std::clamp((float) b * fa + (float) db * (1.0f - fa), 0.0f, 255.0f);
        return ((uint32_t) nr << 16) | ((uint32_t) ng << 8) | (uint32_t) nb;
    }
    const float out_a = fa + fda * (1.0f - fa);
    const uint8_t na = (uint8_t) std::clamp(out_a * 255.0f, 0.0f, 255.0f);
    const uint8_t nr = (uint8_t) std::clamp((float) r * fa + (float) dr * (1.0f - fa), 0.0f, 255.0f);
    const uint8_t ng = (uint8_t) std::clamp((float) g * fa + (float) dg * (1.0f - fa), 0.0f, 255.0f);
    const uint8_t nb = (uint8_t) std::clamp((float) b * fa + (float) db * (1.0f - fa), 0.0f, 255.0f);
    return ((uint32_t) na << 24) | ((uint32_t) nr << 16) | ((uint32_t) ng << 8) | (uint32_t) nb;
}

float rounded_box_sdf(float px, float py, float cx, float cy, float hw, float hh, float r) {
    const float qx = std::abs(px - cx) - (hw - r);
    const float qy = std::abs(py - cy) - (hh - r);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

float capsule_sdf(float px, float py, float x, float y1, float y2, float r) {
    const float cy = std::clamp(py, y1, y2);
    const float dx = px - x;
    const float dy = py - cy;
    return std::sqrt(dx * dx + dy * dy) - r;
}

Rect monitor_workarea(Display * display, Window target_window) {
    const int screen = DefaultScreen(display);
    const Window root = RootWindow(display, screen);
    Rect screen_rect = {0, 0, DisplayWidth(display, screen), DisplayHeight(display, screen)};

    Window focus = target_window;
    if (focus == None) {
        int revert = 0;
        XGetInputFocus(display, &focus, &revert);
    }

    int cx = screen_rect.w / 2;
    int cy = screen_rect.h / 2;
    if (focus != None && focus != PointerRoot) {
        Window root_ret = None;
        int lx = 0, ly = 0;
        unsigned int w = 0, h = 0, bw = 0, depth = 0;
        if (XGetGeometry(display, focus, &root_ret, &lx, &ly, &w, &h, &bw, &depth) != 0) {
            int rx = 0, ry = 0;
            Window child = None;
            if (XTranslateCoordinates(display, focus, root, (int) w / 2, (int) h / 2, &rx, &ry, &child) != 0) {
                cx = rx;
                cy = ry;
            }
        }
    }

    Rect monitor = screen_rect;
    int rr_event = 0, rr_error = 0;
    if (XRRQueryExtension(display, &rr_event, &rr_error)) {
        XRRScreenResources * res = XRRGetScreenResourcesCurrent(display, root);
        if (res != nullptr) {
            bool matched = false;
            for (int i = 0; i < res->noutput && !matched; i++) {
                XRROutputInfo * out = XRRGetOutputInfo(display, res, res->outputs[i]);
                if (out != nullptr && out->connection == RR_Connected && out->crtc != None) {
                    XRRCrtcInfo * crtc = XRRGetCrtcInfo(display, res, out->crtc);
                    if (crtc != nullptr && crtc->width > 0 && crtc->height > 0) {
                        if (cx >= crtc->x && cx < crtc->x + (int) crtc->width &&
                            cy >= crtc->y && cy < crtc->y + (int) crtc->height) {
                            monitor = {crtc->x, crtc->y, (int) crtc->width, (int) crtc->height};
                            matched = true;
                        }
                    }
                    if (crtc != nullptr) XRRFreeCrtcInfo(crtc);
                }
                if (out != nullptr) XRRFreeOutputInfo(out);
            }
            XRRFreeScreenResources(res);
        }
    }

    // Clamp against _NET_WORKAREA if available to avoid overlapping panels/docks.
    Atom workarea_atom = XInternAtom(display, "_NET_WORKAREA", True);
    if (workarea_atom != None) {
        Atom actual_type = None;
        int actual_format = 0;
        unsigned long nitems = 0, bytes_after = 0;
        unsigned char * prop = nullptr;
        if (XGetWindowProperty(display, root, workarea_atom, 0, 4, False, XA_CARDINAL,
                               &actual_type, &actual_format, &nitems, &bytes_after, &prop) == Success &&
            prop != nullptr && actual_format == 32 && nitems >= 4) {
            const long * vals = reinterpret_cast<const long *>(prop);
            const int wx = (int) vals[0];
            const int wy = (int) vals[1];
            const int ww = (int) vals[2];
            const int wh = (int) vals[3];
            const int ix1 = std::max(monitor.x, wx);
            const int iy1 = std::max(monitor.y, wy);
            const int ix2 = std::min(monitor.x + monitor.w, wx + ww);
            const int iy2 = std::min(monitor.y + monitor.h, wy + wh);
            if (ix2 - ix1 >= kOverlayWidth + kOverlayMargin * 2 && iy2 - iy1 >= kOverlayHeight + kOverlayMargin * 2) {
                monitor = {ix1, iy1, ix2 - ix1, iy2 - iy1};
            }
        }
        if (prop != nullptr) XFree(prop);
    }
    return monitor;
}

std::string trim_utf8_to_width(XFontSet fontset, const std::string & text, int max_width) {
    if (fontset == nullptr || text.empty()) return text;
    XRectangle ink = {}, logical = {};
    Xutf8TextExtents(fontset, text.c_str(), (int) text.size(), &ink, &logical);
    if (logical.width <= max_width) return text;

    const std::string ellipsis = "...";
    std::vector<size_t> boundaries;
    for (size_t i = 0; i < text.size(); i++) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) boundaries.push_back(i);
    }
    for (size_t idx = boundaries.size(); idx > 0; idx--) {
        const std::string candidate = text.substr(0, boundaries[idx - 1]) + ellipsis;
        Xutf8TextExtents(fontset, candidate.c_str(), (int) candidate.size(), &ink, &logical);
        if (logical.width <= max_width) return candidate;
    }
    return ellipsis;
}

}  // namespace

struct OverlayState {
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
    std::function<std::vector<float>()> level_provider;

    std::mutex mutex;
    std::string model_name;
    Window target_window = None;
    bool wanted_visible = false;

    Display * display = nullptr;
    Window window = None;
    Pixmap buffer = None;
    GC gc = nullptr;
    Colormap colormap = None;
    Visual * visual = nullptr;
    int depth = 24;
    bool argb = false;
    XFontSet fontset = nullptr;
    guint timer = 0;
    std::array<float, kBarCount> smoothed{};
};

namespace {

void ensure_window(OverlayState * self) {
    if (self->display != nullptr) return;
    self->display = XOpenDisplay(nullptr);
    if (self->display == nullptr) return;

    const int screen = DefaultScreen(self->display);
    const Window root = RootWindow(self->display, screen);

    char cm_name[64];
    std::snprintf(cm_name, sizeof cm_name, "_NET_WM_CM_S%d", screen);
    const bool has_compositor = XGetSelectionOwner(self->display, XInternAtom(self->display, cm_name, False)) != None;

    XVisualInfo vinfo = {};
    if (has_compositor && XMatchVisualInfo(self->display, screen, 32, TrueColor, &vinfo)) {
        self->visual = vinfo.visual;
        self->depth = 32;
        self->argb = true;
        self->colormap = XCreateColormap(self->display, root, self->visual, AllocNone);
    } else {
        self->visual = DefaultVisual(self->display, screen);
        self->depth = DefaultDepth(self->display, screen);
        self->argb = false;
        self->colormap = DefaultColormap(self->display, screen);
    }

    XSetWindowAttributes attrs = {};
    attrs.override_redirect = True;
    attrs.colormap = self->colormap;
    attrs.background_pixel = argb_pixel(self->argb, 230, 30, 30, 36);
    attrs.border_pixel = 0;
    attrs.event_mask = ExposureMask;

    self->window = XCreateWindow(self->display, root, 0, 0, kOverlayWidth, kOverlayHeight, 0,
                                 self->depth, InputOutput, self->visual,
                                 CWOverrideRedirect | CWColormap | CWBackPixel | CWBorderPixel | CWEventMask, &attrs);

    // Click-through input shape.
    XShapeCombineRectangles(self->display, self->window, ShapeInput, 0, 0, nullptr, 0, ShapeSet, 0);

    Atom wm_type = XInternAtom(self->display, "_NET_WM_WINDOW_TYPE", False);
    Atom wm_tooltip = XInternAtom(self->display, "_NET_WM_WINDOW_TYPE_TOOLTIP", False);
    XChangeProperty(self->display, self->window, wm_type, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char *>(&wm_tooltip), 1);

    Atom wm_state = XInternAtom(self->display, "_NET_WM_STATE", False);
    Atom states[2] = {
        XInternAtom(self->display, "_NET_WM_STATE_ABOVE", False),
        XInternAtom(self->display, "_NET_WM_STATE_STICKY", False),
    };
    XChangeProperty(self->display, self->window, wm_state, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char *>(states), 2);

    self->buffer = XCreatePixmap(self->display, self->window, kOverlayWidth, kOverlayHeight, (unsigned) self->depth);
    self->gc = XCreateGC(self->display, self->buffer, 0, nullptr);

    char ** missing = nullptr;
    int missing_count = 0;
    char * def_string = nullptr;
    self->fontset = XCreateFontSet(self->display, "-*-*-medium-r-*-*-13-*-*-*-*-*-*-*,*", &missing, &missing_count, &def_string);
    if (missing != nullptr) XFreeStringList(missing);
    if (self->fontset == nullptr) {
        self->fontset = XCreateFontSet(self->display, "fixed,*", &missing, &missing_count, &def_string);
        if (missing != nullptr) XFreeStringList(missing);
    }
}

void render_overlay(OverlayState * self) {
    if (self->display == nullptr || self->window == None || self->buffer == None) return;

    std::string model_name;
    {
        std::lock_guard<std::mutex> lock(self->mutex);
        model_name = self->model_name;
    }

    std::vector<float> raw = self->level_provider ? self->level_provider() : std::vector<float>(kBarCount, 0.0f);
    for (size_t i = 0; i < kBarCount; i++) {
        const float next = i < raw.size() ? std::clamp(raw[i], 0.0f, 1.0f) : 0.0f;
        self->smoothed[i] = std::max(next, self->smoothed[i] * 0.72f);
    }

    std::vector<uint32_t> pixels((size_t) kOverlayWidth * kOverlayHeight,
                                 self->argb ? 0u : argb_pixel(false, 255, 30, 30, 36));

    const float hw = (float) kOverlayWidth * 0.5f;
    const float hh = (float) kOverlayHeight * 0.5f;
    const float pad_x = 14.0f;
    const float pad_y = 10.0f;
    const float header_h = 20.0f;
    const float dot_cx = pad_x + 4.0f;
    const float dot_cy = pad_y + header_h * 0.5f;
    const float dot_r = 4.0f;

    const float wave_top = pad_y + header_h + 6.0f;
    const float wave_bottom = (float) kOverlayHeight - pad_y;
    const float wave_h = std::max(8.0f, wave_bottom - wave_top);
    const float center_y = wave_top + wave_h * 0.5f;
    const float wave_w = (float) kOverlayWidth - pad_x * 2.0f;
    const float step = wave_w / (float) kBarCount;
    const float bar_r = std::max(1.0f, step * 0.26f);
    const float min_h = 2.5f;

    for (int py = 0; py < kOverlayHeight; py++) {
        for (int px = 0; px < kOverlayWidth; px++) {
            uint32_t color = pixels[(size_t) py * kOverlayWidth + px];
            if (self->argb) {
                const float d = rounded_box_sdf((float) px + 0.5f, (float) py + 0.5f, hw, hh, hw - 0.5f, hh - 0.5f, 12.0f);
                const float alpha = std::clamp(0.5f - d, 0.0f, 1.0f);
                if (alpha > 0.0f) {
                    color = blend_pixel(color, (uint8_t) std::lround(230.0f * alpha), 30, 30, 36, true);
                    if (d > -1.2f && d <= 0.5f) {
                        const float ba = std::clamp(1.0f - std::abs(d + 0.25f), 0.0f, 1.0f);
                        color = blend_pixel(color, (uint8_t) std::lround(64.0f * ba), 255, 255, 255, true);
                    }
                }
            } else {
                if (px == 0 || py == 0 || px == kOverlayWidth - 1 || py == kOverlayHeight - 1) {
                    color = argb_pixel(false, 255, 63, 63, 70);
                }
            }

            // Recording indicator dot
            const float dx = (float) px + 0.5f - dot_cx;
            const float dy = (float) py + 0.5f - dot_cy;
            const float dd = std::sqrt(dx * dx + dy * dy) - dot_r;
            if (dd < 0.75f) {
                const float da = std::clamp(0.5f - dd, 0.0f, 1.0f);
                color = blend_pixel(color, (uint8_t) std::lround(255.0f * da), 239, 68, 68, self->argb);
            }

            pixels[(size_t) py * kOverlayWidth + px] = color;
        }
    }

    // Waveform bars
    for (size_t i = 0; i < kBarCount; i++) {
        const float level = self->smoothed[i];
        const float half_h = (min_h + level * (wave_h - min_h)) * 0.5f;
        const float cx = pad_x + ((float) i + 0.5f) * step;
        const float y1 = center_y - (half_h - bar_r);
        const float y2 = center_y + (half_h - bar_r);
        const float top = std::min(y1, y2);
        const float bot = std::max(y1, y2);
        const bool active = level > 0.04f;

        const int x0 = std::max(0, (int) std::floor(cx - bar_r - 1.0f));
        const int x1 = std::min(kOverlayWidth - 1, (int) std::ceil(cx + bar_r + 1.0f));
        const int y0 = std::max(0, (int) std::floor(top - bar_r - 1.0f));
        const int y1_px = std::min(kOverlayHeight - 1, (int) std::ceil(bot + bar_r + 1.0f));
        for (int py = y0; py <= y1_px; py++) {
            const float grad = std::clamp(((float) py - wave_top) / wave_h, 0.0f, 1.0f);
            const uint8_t br = active ? (uint8_t) std::lround(222.0f + (140.0f - 222.0f) * grad) : 90;
            const uint8_t bg = active ? (uint8_t) std::lround(176.0f + (36.0f - 176.0f) * grad) : 69;
            const uint8_t bb = active ? (uint8_t) std::lround(250.0f + (251.0f - 250.0f) * grad) : 115;
            for (int px = x0; px <= x1; px++) {
                const float cd = capsule_sdf((float) px + 0.5f, (float) py + 0.5f, cx, top, bot, bar_r);
                if (cd < 0.75f) {
                    const float ba = std::clamp(0.5f - cd, 0.0f, 1.0f);
                    pixels[(size_t) py * kOverlayWidth + px] = blend_pixel(
                        pixels[(size_t) py * kOverlayWidth + px],
                        (uint8_t) std::lround(255.0f * ba), br, bg, bb, self->argb);
                }
            }
        }
    }

    XImage * image = XCreateImage(self->display, self->visual, (unsigned) self->depth, ZPixmap, 0,
                                  reinterpret_cast<char *>(pixels.data()), kOverlayWidth, kOverlayHeight, 32, 0);
    if (image != nullptr) {
        XPutImage(self->display, self->buffer, self->gc, image, 0, 0, 0, 0, kOverlayWidth, kOverlayHeight);
        image->data = nullptr;
        XDestroyImage(image);
    }

    // Draw UTF-8 model name text over the pixmap
    if (self->fontset != nullptr && !model_name.empty()) {
        const int text_x = (int) (pad_x + dot_r * 2.0f + 8.0f);
        const int max_text_w = std::max(20, kOverlayWidth - text_x - (int) pad_x);
        const std::string trimmed = trim_utf8_to_width(self->fontset, model_name, max_text_w);
        XSetForeground(self->display, self->gc, argb_pixel(self->argb, 255, 244, 244, 245));
        XRectangle ink = {}, logical = {};
        Xutf8TextExtents(self->fontset, trimmed.c_str(), (int) trimmed.size(), &ink, &logical);
        const int text_y = (int) (pad_y + (header_h - (float) logical.height) * 0.5f) - logical.y;
        Xutf8DrawString(self->display, self->buffer, self->fontset, self->gc, text_x, text_y,
                        trimmed.c_str(), (int) trimmed.size());
    }

    XCopyArea(self->display, self->buffer, self->window, self->gc, 0, 0, kOverlayWidth, kOverlayHeight, 0, 0);
    XFlush(self->display);
}

gboolean on_frame(gpointer data) {
    OverlayState * self = static_cast<OverlayState *>(data);
    render_overlay(self);
    return G_SOURCE_CONTINUE;
}

void apply_show(OverlayState * self) {
    Window target = None;
    {
        std::lock_guard<std::mutex> lock(self->mutex);
        if (!self->wanted_visible) return;
        target = self->target_window;
    }
    ensure_window(self);
    if (self->display == nullptr || self->window == None) return;

    const Rect mon = monitor_workarea(self->display, target);
    const int x = mon.x + mon.w - kOverlayWidth - kOverlayMargin;
    const int y = mon.y + mon.h - kOverlayHeight - kOverlayMargin;
    self->smoothed.fill(0.0f);
    XMoveResizeWindow(self->display, self->window, x, y, kOverlayWidth, kOverlayHeight);
    XMapRaised(self->display, self->window);
    render_overlay(self);
    if (self->timer == 0) {
        self->timer = g_timeout_add(kFrameIntervalMs, on_frame, self);
    }
}

void apply_hide(OverlayState * self) {
    if (self->timer != 0) {
        g_source_remove(self->timer);
        self->timer = 0;
    }
    if (self->display != nullptr && self->window != None) {
        XUnmapWindow(self->display, self->window);
        XFlush(self->display);
    }
}

struct Dispatch {
    OverlayState * state;
    std::shared_ptr<std::atomic<bool>> alive;
    int kind;  // 0 show, 1 hide, 2 model
};

void dispatch(OverlayState * self, int kind) {
    auto * job = new Dispatch{self, self->alive, kind};
    g_main_context_invoke(g_main_context_default(), [](gpointer data) -> gboolean {
        Dispatch * job = static_cast<Dispatch *>(data);
        if (job->alive->load()) {
            if (job->kind == 0) apply_show(job->state);
            else if (job->kind == 1) apply_hide(job->state);
            else if (job->kind == 2 && job->state->timer != 0) render_overlay(job->state);
        }
        delete job;
        return G_SOURCE_REMOVE;
    }, job);
}

}  // namespace

Overlay::Overlay(std::function<std::vector<float>()> level_provider) : state_(new OverlayState) {
    state_->level_provider = std::move(level_provider);
}

Overlay::~Overlay() {
    state_->alive->store(false);
    if (state_->timer != 0) {
        g_source_remove(state_->timer);
        state_->timer = 0;
    }
    if (state_->display != nullptr) {
        if (state_->fontset != nullptr) XFreeFontSet(state_->display, state_->fontset);
        if (state_->gc != nullptr) XFreeGC(state_->display, state_->gc);
        if (state_->buffer != None) XFreePixmap(state_->display, state_->buffer);
        if (state_->window != None) XDestroyWindow(state_->display, state_->window);
        if (state_->argb && state_->colormap != None) XFreeColormap(state_->display, state_->colormap);
        XCloseDisplay(state_->display);
        state_->display = nullptr;
    }
}

void Overlay::set_model_name(const std::string & model_name) {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->model_name = model_name;
    }
    dispatch(state_.get(), 2);
}

void Overlay::show(void * target_window) {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->target_window = reinterpret_cast<Window>(target_window);
        state_->wanted_visible = true;
    }
    dispatch(state_.get(), 0);
}

void Overlay::hide() {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->wanted_visible = false;
    }
    dispatch(state_.get(), 1);
}
