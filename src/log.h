#pragma once

#include <cstdarg>
#include <cstdio>

// A line to stderr and, when a console was asked for, to the log beside the executable.

/** The log's file, or NULL when there is none. */
inline FILE *& log_file() {
    static FILE * file = nullptr;
    return file;
}

/** Writes one line to stderr and to the log. */
inline void log(const char * format, ...) {
    char line[4096];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof line, format, arguments);
    va_end(arguments);
    std::fprintf(stderr, "%s", line);
    if (log_file() != nullptr) {
        std::fprintf(log_file(), "%s", line);
        std::fflush(log_file());
    }
}
