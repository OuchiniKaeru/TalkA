#include "progress.h"

// A start on Windows has no terminal to watch the log in either, but the box is drawn with zenity, which is a
// Linux program; without it the download is followed in the log alone.

std::string progress_line(const std::string &) { return std::string(); }

std::string progress_since(const std::string &, size_t) { return std::string(); }

bool progress_box_available() { return false; }