#include "hotkey.h"

#include <X11/X.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XInput2.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <thread>

#include "log.h"

namespace {

struct Key {
    const char * name;
    KeySym symbol;
};

constexpr Key keys[] = {
    {"right-shift", XK_Shift_R}, {"right-ctrl", XK_Control_R}, {"right-alt", XK_Alt_R},
    {"f1", XK_F1},   {"f2", XK_F2},    {"f3", XK_F3},    {"f4", XK_F4},
    {"f5", XK_F5},   {"f6", XK_F6},    {"f7", XK_F7},    {"f8", XK_F8},
    {"f9", XK_F9},   {"f10", XK_F10},  {"f11", XK_F11},  {"f12", XK_F12},
};

const Key * find_key(const std::string & name) {
    for (const Key & key : keys) {
        if (name == key.name) return &key;
    }
    return nullptr;
}

int x_error(Display * display, XErrorEvent * event) {
    if (display == nullptr) return 0;
    char text[256] = {};
    XGetErrorText(display, event->error_code, text, sizeof text);
    log("TalkA: X error %d: %s\n", event->error_code, text);
    return 0;
}

}  // namespace

struct HotkeyState {
    std::string name;
    KeySym symbol = 0;
    KeyCode keycode = 0;
    int opcode = -1;
    std::atomic<bool> stop{false};
    std::atomic<int> status{0};  // 0 not watched yet, 1 watched, -1 failed
    bool pressed = false;
    bool busy = false;
    std::thread thread;
    std::function<void()> on_press;
    std::function<void()> on_release;
};

Hotkey::Hotkey(const std::string & key) : state_(new HotkeyState) {
    const Key * found = find_key(key);
    if (found == nullptr) throw std::runtime_error("\"" + key + "\" is not a key this app takes; give right-shift, right-ctrl, right-alt or f1 to f12");
    state_->name = key;
    state_->symbol = found->symbol;
}

Hotkey::~Hotkey() {
    stop();
}

bool Hotkey::start(std::function<void()> on_press, std::function<void()> on_release) {
    state_->on_press = std::move(on_press);
    state_->on_release = std::move(on_release);
    state_->pressed = false;
    state_->busy = false;
    state_->stop = false;
    state_->status = 0;
    state_->thread = std::thread([this] {
        HotkeyState * self = state_.get();
        Display * display = XOpenDisplay(nullptr);
        if (display == nullptr) {
            self->status = -1;
            return;
        }
        XSetErrorHandler(x_error);
        int event = 0, error = 0;
        if (!XQueryExtension(display, "XInputExtension", &self->opcode, &event, &error)) {
            XCloseDisplay(display);
            self->status = -1;
            return;
        }
        Window root = DefaultRootWindow(display);
        KeyCode keycode = XKeysymToKeycode(display, self->symbol);
        if (keycode == 0) {
            XCloseDisplay(display);
            self->status = -1;
            return;
        }
        self->keycode = keycode;
        // XInput2's grab is used rather than the core grab: an input method, which holds the core keyboard, does
        // not keep this one away, and the key is taken from the window that would otherwise have it.
        XIEventMask mask;
        mask.deviceid = XIAllMasterDevices;
        mask.mask_len = XIMaskLen(XI_LASTEVENT);
        mask.mask = static_cast<unsigned char *>(std::calloc(mask.mask_len, 1));
        if (mask.mask == nullptr) {
            XCloseDisplay(display);
            self->status = -1;
            return;
        }
        XISetMask(mask.mask, XI_KeyPress);
        XISetMask(mask.mask, XI_KeyRelease);
        XISelectEvents(display, root, &mask, 1);
        XIGrabModifiers modifiers = {static_cast<int>(XIAnyModifier), 0};
        const int grabbed = XIGrabKeycode(display, XIAllMasterDevices, keycode, root, GrabModeAsync, GrabModeAsync,
                                          False, &mask, 1, &modifiers);
        XSync(display, False);
        std::free(mask.mask);
        if (grabbed != 0) {
            XCloseDisplay(display);
            self->status = -1;
            return;
        }
        self->status = 1;
        while (!self->stop) {
            while (XPending(display)) {
                XEvent arriving;
                XNextEvent(display, &arriving);
                if (arriving.type != GenericEvent || arriving.xcookie.extension != self->opcode) continue;
                XGetEventData(display, &arriving.xcookie);
                if (arriving.xcookie.evtype == XI_KeyPress || arriving.xcookie.evtype == XI_KeyRelease) {
                    const auto * detail = static_cast<const XIDeviceEvent *>(arriving.xcookie.data);
                    if (detail->detail == self->keycode) {
                        if (arriving.xcookie.evtype == XI_KeyPress) {
                            // A held key repeats its press; the dictation has one press and one release.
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
                    }
                }
                XFreeEventData(display, &arriving.xcookie);
            }
            struct pollfd watch = {ConnectionNumber(display), POLLIN, 0};
            poll(&watch, 1, 100);
        }
        XIUngrabKeycode(display, XIAllMasterDevices, keycode, root, 1, &modifiers);
        XCloseDisplay(display);
        self->keycode = 0;
    });
    // The watch is installed on the thread's own loop; a moment later it is either there or it failed.
    for (int waited = 0; waited < 100 && state_->status == 0; waited++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    return state_->status == 1;
}

void Hotkey::stop() {
    state_->stop = true;
    if (state_->thread.joinable()) state_->thread.join();
}

std::string Hotkey::name() const {
    return state_->name;
}
