#include "inject.h"

#include <windows.h>

#include <stdexcept>
#include <string>
#include <vector>

namespace {

// UTF-8 to UTF-16, as the code units the system's Unicode input takes. A sequence that is not valid UTF-8 is
// refused rather than replaced, so a text is never typed as something else than it is.
std::vector<wchar_t> utf16(const std::string & utf8) {
    std::vector<wchar_t> out;
    for (size_t i = 0; i < utf8.size();) {
        const unsigned char c = (unsigned char) utf8[i];
        unsigned code = 0;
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
        if (i + n > utf8.size()) throw std::runtime_error("the text ends inside a UTF-8 sequence");
        for (size_t k = 1; k < n; k++) {
            const unsigned char cont = (unsigned char) utf8[i + k];
            if ((cont & 0xC0) != 0x80) throw std::runtime_error("the text is not valid UTF-8 at byte " + std::to_string(i + k));
            code = (code << 6) | (cont & 0x3F);
        }
        i += n;
        if (code < 0x10000) {
            out.push_back((wchar_t) code);
        } else {
            code -= 0x10000;
            out.push_back((wchar_t) (0xD800 + (code >> 10)));
            out.push_back((wchar_t) (0xDC00 + (code & 0x3FF)));
        }
    }
    return out;
}

}  // namespace

void type_text(const std::string & text) {
    const std::vector<wchar_t> units = utf16(text);
    if (units.empty()) return;
    std::vector<INPUT> inputs(units.size() * 2);
    for (size_t i = 0; i < units.size(); i++) {
        inputs[i * 2].type = INPUT_KEYBOARD;
        inputs[i * 2].ki.wScan = units[i];
        inputs[i * 2].ki.dwFlags = KEYEVENTF_UNICODE;
        // A character above the BMP is two code units, and the second of them is the low half of the pair.
        inputs[i * 2].ki.time = 0;
        inputs[i * 2].ki.dwExtraInfo = 0;
        inputs[i * 2 + 1] = inputs[i * 2];
        inputs[i * 2 + 1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
    }
    if (SendInput((UINT) inputs.size(), inputs.data(), sizeof(INPUT)) != inputs.size()) {
        throw std::runtime_error("cannot type the text: the system refused the input");
    }
}

void * foreground_window() {
    return GetForegroundWindow();
}

void set_foreground_window(void * window) {
    if (window != nullptr) SetForegroundWindow((HWND) window);
}
