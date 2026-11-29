#include "progress.h"

#include <unistd.h>

#include <cstdio>
#include <string>

namespace {

// Whether `name` is a program PATH can run, so the progress box is only opened where it can be drawn.
bool command_in_path(const char * name) {
    const char * path = getenv("PATH");
    if (path == nullptr) return false;
    const std::string list(path);
    size_t at = 0;
    while (at <= list.size()) {
        const size_t end = list.find(':', at);
        const std::string folder = list.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (!folder.empty() && access((folder + "/" + name).c_str(), X_OK) == 0) return true;
        if (end == std::string::npos) break;
        at = end + 1;
    }
    return false;
}

}  // namespace

std::string progress_line(const std::string & log_text) {
    std::string found;
    size_t at = 0;
    while (at <= log_text.size()) {
        const size_t end = log_text.find('\n', at);
        const std::string line = log_text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        const size_t percent = line.rfind('%');
        if (percent != std::string::npos && percent > 0) {
            size_t digit = percent;
            while (digit > 0 && line[digit - 1] >= '0' && line[digit - 1] <= '9') digit--;
            if (digit < percent) found = line.substr(digit, percent - digit);
        }
        if (end == std::string::npos) break;
        at = end + 1;
    }
    return found;
}

std::string progress_since(const std::string & log_text, size_t from) {
    if (from >= log_text.size()) return std::string();
    return progress_line(log_text.substr(from));
}

bool progress_box_available() {
    // A terminal start has a place to watch the log, so the box is for a start that has none.
    if (isatty(STDIN_FILENO)) return false;
    const char * display = getenv("DISPLAY");
    return display != nullptr && *display != '\0' && command_in_path("zenity");
}
