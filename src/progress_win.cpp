#include "progress.h"

// A start on Windows has no terminal to watch the log in either, but the box is drawn with zenity, which is a
// Linux program; without it the download is followed in the log alone.

std::string progress_since(const std::string & log_text, size_t from) {
    if (from >= log_text.size()) return std::string();
    return progress_line(log_text.substr(from));
}

bool progress_box_available() { return false; }