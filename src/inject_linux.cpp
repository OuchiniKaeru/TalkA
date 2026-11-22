#include "inject.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include <unistd.h>

#include "log.h"

namespace {

int x_error(Display * display, XErrorEvent * event) {
    if (display == nullptr) return 0;
    char text[256] = {};
    XGetErrorText(display, event->error_code, text, sizeof text);
    log("TalkA: X error %d: %s\n", event->error_code, text);
    return 0;
}

// Each thread that types has its own connection: the worker thread types while the key's thread watches.
Display * thread_display() {
    static thread_local Display * display = [] {
        Display * opened = XOpenDisplay(nullptr);
        if (opened != nullptr) XSetErrorHandler(x_error);
        return opened;
    }();
    return display;
}

// The keys the keyboard does not use, one per character of a chunk, whose keysyms are changed and put back
// afterwards. The server reports the changed keysym with the key event, and a client reads it as the character,
// whatever the layout is. A chunk's changes are all made before its keys are sent, so the client that reads the
// keys has already been told of the changes.
struct Spare {
    bool ready = false;
    bool single = false;  // one borrowed key, used one character at a time
    std::vector<int> keycodes;
    std::vector<KeySym> originals;
};

Spare & spare() {
    static thread_local Spare value;
    return value;
}

void prepare(Display * display, Spare & value) {
    int lowest = 0, highest = 0;
    XDisplayKeycodes(display, &lowest, &highest);
    for (int keycode = highest; keycode >= lowest; keycode--) {
        KeySym * symbols = nullptr;
        int count = 0;
        symbols = XGetKeyboardMapping(display, keycode, 1, &count);
        if (symbols == nullptr) continue;
        if (count >= 1 && symbols[0] == NoSymbol) {
            value.keycodes.push_back(keycode);
            value.originals.push_back(NoSymbol);
        }
        XFree(symbols);
    }
    if (!value.keycodes.empty()) {
        value.ready = true;
        return;
    }
    // No unused key: the highest one is borrowed, and its own keysym is put back after each character.
    if (highest >= lowest) {
        KeySym * symbols = nullptr;
        int count = 0;
        symbols = XGetKeyboardMapping(display, highest, 1, &count);
        if (symbols != nullptr && count >= 1) {
            value.keycodes.push_back(highest);
            value.originals.push_back(symbols[0]);
            value.ready = true;
            value.single = true;
        }
        XFree(symbols);
    }
}

// UTF-8 to code points. A sequence that is not valid UTF-8 is refused rather than replaced, so a text is never
// typed as something else than it is.
std::vector<char32_t> code_points(const std::string & text) {
    std::vector<char32_t> out;
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = (unsigned char) text[i];
        char32_t code = 0;
        size_t n = 0;
        if (c < 0x80) {
            code = c;
            n = 1;
        } else if ((c & 0xE0) == 0xC0) {
            code = c & 0x1F;
            n = 2;
        } else if ((c & 0xF0) == 0xE0) {
            code = c & 0x0F;
            n = 3;
        } else if ((c & 0xF8) == 0xF0) {
            code = c & 0x07;
            n = 4;
        } else {
            throw std::runtime_error("the text is not valid UTF-8 at byte " + std::to_string(i));
        }
        if (i + n > text.size()) throw std::runtime_error("the text ends inside a UTF-8 sequence");
        for (size_t k = 1; k < n; k++) {
            const unsigned char cont = (unsigned char) text[i + k];
            if ((cont & 0xC0) != 0x80) throw std::runtime_error("the text is not valid UTF-8 at byte " + std::to_string(i + k));
            code = (code << 6) | (char32_t) (cont & 0x3F);
        }
        i += n;
        out.push_back(code);
    }
    return out;
}

}  // namespace

void type_text(const std::string & text) {
    const std::vector<char32_t> points = code_points(text);
    if (points.empty()) return;
    Display * display = thread_display();
    if (display == nullptr) throw std::runtime_error("cannot open the display to type the text");
    Spare & value = spare();
    if (!value.ready) prepare(display, value);
    if (!value.ready) throw std::runtime_error("the keyboard has no key to carry the text");
    const size_t count = value.keycodes.size();
    size_t at = 0;
    while (at < points.size()) {
        const size_t n = std::min(count, points.size() - at);
        for (size_t i = 0; i < n; i++) {
            KeySym symbol = (KeySym) (0x01000000u + (uint32_t) points[at + i]);
            XChangeKeyboardMapping(display, value.keycodes[i], 1, &symbol, 1);
        }
        XSync(display, False);
        // A borrowed key is changed for one character at a time, so the reader has to be given a moment to take
        // the change in before its key arrives.
        if (value.single) usleep(10000);
        for (size_t i = 0; i < n; i++) {
            XTestFakeKeyEvent(display, value.keycodes[i], True, 0);
            XTestFakeKeyEvent(display, value.keycodes[i], False, 0);
        }
        XSync(display, False);
        for (size_t i = 0; i < n; i++) {
            XChangeKeyboardMapping(display, value.keycodes[i], 1, &value.originals[i], 1);
        }
        XSync(display, False);
        at += n;
    }
}

void * foreground_window() {
    Display * display = thread_display();
    if (display == nullptr) return nullptr;
    Window focus = None;
    int revert = 0;
    XGetInputFocus(display, &focus, &revert);
    if (focus == None || focus == PointerRoot) return nullptr;
    return reinterpret_cast<void *>(focus);
}

void set_foreground_window(void * window) {
    if (window == nullptr) return;
    Display * display = thread_display();
    if (display == nullptr) return;
    const Window target = reinterpret_cast<Window>(window);
    XWindowAttributes attributes;
    if (XGetWindowAttributes(display, target, &attributes) == 0) return;
    if (attributes.map_state != IsViewable) return;
    XSetInputFocus(display, target, RevertToPointerRoot, CurrentTime);
    XSync(display, False);
}
