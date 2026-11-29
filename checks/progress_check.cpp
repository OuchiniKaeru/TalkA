// The progress a line of the download log says, which the zenity box shows.
//
//   build/talka_progress_check
//
// Exits 0 when every case holds.

#include <cstdio>
#include <string>

#include "progress.h"

namespace {

int failures = 0;

void expect(const std::string & what, const std::string & got, const std::string & want) {
    if (got == want) return;
    std::printf("FAIL %s: got \"%s\", want \"%s\"\n", what.c_str(), got.c_str(), want.c_str());
    failures++;
}

}  // namespace

int main() {
    expect("the last percentage", progress_line("fetching\n  45% 12 MB\n  46% 13 MB\n"), "46");
    expect("one line", progress_line("  7% 1 MB\n"), "7");
    expect("nothing to show", progress_line("fetching\n"), "");
    expect("empty", progress_line(""), "");
    expect("only the appended tail", progress_since("  10% 1 MB\n  20% 2 MB\n", 11), "20");
    expect("nothing appended yet", progress_since("  10% 1 MB\n", 11), "");
    std::printf("progress check: %s\n", failures == 0 ? "every case holds" : "FAILURES");
    return failures == 0 ? 0 : 1;
}