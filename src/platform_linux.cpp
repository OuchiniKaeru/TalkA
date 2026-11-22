#include "platform.h"

#include <X11/Xlib.h>

#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

#include <langinfo.h>
#include <limits.h>
#include <unistd.h>

#include "log.h"

namespace {

bool g_started = false;

// An X call that fails, such as setting the focus of a window that went away, must not end the process: the default
// handler would print and exit.
int x_error(Display * display, XErrorEvent * event) {
    if (display == nullptr) return 0;
    char text[256] = {};
    XGetErrorText(display, event->error_code, text, sizeof text);
    log("TalkA: X error %d: %s\n", event->error_code, text);
    return 0;
}

}  // namespace

void platform_startup() {
    if (g_started) return;
    g_started = true;
    // Several threads open their own display, so Xlib has to be told before the first call.
    XInitThreads();
    setlocale(LC_ALL, "");
    // The injected text is read as UTF-8, which a locale that is not UTF-8 would turn into something else.
    const char * codeset = nl_langinfo(CODESET);
    if (codeset == nullptr || std::string(codeset) != "UTF-8") {
        if (!setlocale(LC_CTYPE, "C.UTF-8")) setlocale(LC_CTYPE, "C");
        log("TalkA: the locale's codeset is not UTF-8; set the character type to %s so that text can be typed\n",
            nl_langinfo(CODESET));
    }
    XSetErrorHandler(x_error);
}

std::string exe_directory() {
    char path[PATH_MAX] = {};
    const ssize_t n = readlink("/proc/self/exe", path, sizeof path - 1);
    if (n <= 0) throw std::runtime_error("cannot find the folder of this executable");
    path[n] = '\0';
    const std::string full(path);
    const size_t at = full.find_last_of('/');
    return at == std::string::npos ? std::string(".") : full.substr(0, at);
}

std::vector<std::string> command_arguments(int argc, char ** argv) {
    std::vector<std::string> arguments;
    arguments.reserve((size_t) argc);
    for (int i = 0; i < argc; i++) arguments.push_back(argv[i] == nullptr ? std::string() : argv[i]);
    return arguments;
}

void attach_console() {
    // A program started from a shell already has a console; one started from a desktop has stderr to the journal.
}

void open_log(const std::string & directory) {
    if (log_file() != nullptr) return;
    FILE * file = std::fopen((directory + "/talka.log").c_str(), "a");
    if (file != nullptr) log_file() = file;
}

void report_error(const std::string & message) {
    std::fprintf(stderr, "TalkA: %s\n", message.c_str());
}

bool ask_question(const std::string & question) {
    std::fprintf(stderr, "TalkA: %s [y/N] ", question.c_str());
    std::fflush(stderr);
    if (!isatty(STDIN_FILENO)) return false;
    char line[64] = {};
    if (std::fgets(line, sizeof line, stdin) == nullptr) return false;
    return line[0] == 'y' || line[0] == 'Y';
}
