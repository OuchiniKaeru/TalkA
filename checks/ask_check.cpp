// Asks the platform's question the way a desktop start would, with a stand-in for zenity.
//
//   build/talka_ask_check
//
// Exits 0 when every case holds.

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "platform.h"
#include "progress.h"

namespace {

int failures = 0;

// A folder with a `zenity` that exits with `code`, first on PATH.
std::string stand_in(const std::string & name, int code) {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("talka-ask-" + name);
    std::filesystem::create_directories(folder);
    const std::filesystem::path script = folder / "zenity";
    std::ofstream out(script);
    out << "#!/bin/sh\nexit " << code << "\n";
    std::filesystem::permissions(script, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace);
    return folder.string();
}

void expect(bool condition, const char * what) {
    if (condition) return;
    std::printf("FAIL %s\n", what);
    failures++;
}

}  // namespace

int main() {
    // A start from a desktop has no terminal and a display.
    const std::string path = getenv("PATH") == nullptr ? std::string() : std::string(getenv("PATH"));
    setenv("PATH", (stand_in("yes", 0) + ":" + path).c_str(), 1);
    setenv("DISPLAY", ":0", 1);
    expect(ask_question("fetch?"), "a desktop start asks zenity and takes yes");
    setenv("PATH", (stand_in("no", 1) + ":" + path).c_str(), 1);
    expect(!ask_question("fetch?"), "zenity's no is a no");
    // A start from a terminal keeps the terminal's question, so the stand-in is not asked at all: stdin is not a tty.
    expect(!ask_question("fetch?"), "a terminal start with no tty still asks the terminal, which says no");
    // A terminal start with a display keeps the terminal too, so no box is offered. stdin here is not a tty, so the
    // box is offered: the stand-in's folder is on PATH and DISPLAY is set.
    expect(progress_box_available(), "a start without a terminal and with a display is offered a box");
    // No display: zenity cannot draw, so the terminal is asked, and there is none.
    unsetenv("DISPLAY");
    expect(!ask_question("fetch?"), "without a display the terminal is asked, and it says no");
    // No zenity on PATH: the terminal is asked.
    setenv("PATH", "/nonexistent", 1);
    setenv("DISPLAY", ":0", 1);
    expect(!ask_question("fetch?"), "without zenity the terminal is asked, and it says no");
    std::printf("ask check: %s\n", failures == 0 ? "every case holds" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
