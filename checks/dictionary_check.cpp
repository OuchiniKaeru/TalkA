// Holds a CSV, replaces a text with what it says, and reports what does not hold.
//
//   build/talka_dictionary_check
//
// Exits 0 when every case holds.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "dictionary.h"

namespace {

int failures = 0;

// A CSV of its own for every case, which Dictionary::load reads back. The counter keeps two runs from sharing one,
// and the text is written byte by byte so an escape is never half of a UTF-8 character.
std::string hold(const std::string & name, const std::string & content) {
    static int serial = 0;
    const std::filesystem::path path =
            std::filesystem::temp_directory_path() / ("talka-dictionary-" + std::to_string(++serial) + "-" + name + ".csv");
    std::ofstream out(std::filesystem::u8path(path.string()), std::ios::binary);
    for (const unsigned char byte : content) out.put((char) byte);
    return path.string();
}

Dictionary from(const std::string & name, const std::string & content) {
    return Dictionary::load(hold(name, content));
}

void expect(const std::string & what, const std::string & got, const std::string & want) {
    if (got == want) return;
    std::printf("FAIL %s: got \"%s\", want \"%s\"\n", what.c_str(), got.c_str(), want.c_str());
    failures++;
}

void expect(bool condition, const char * what) {
    if (condition) return;
    std::printf("FAIL %s\n", what);
    failures++;
}

}  // namespace

int main() {
    expect("a match is replaced", from("match", "そらしど,TalkA\n").apply("そらしどの入力"), "TalkAの入力");
    expect("the longer entry wins", from("longest", "あ,1\nあい,2\n").apply("あい"), "2");
    expect("a match in the middle is replaced", from("middle", "ab,X\nbc,Y\n").apply("abc"), "Xc");
    expect("two entries take two places", from("two", "ab,X\nbc,Y\n").apply("abbc"), "XY");
    expect("a replacement is not read again", from("again", "a,b\nb,c\n").apply("a"), "b");
    expect("text without a match stands", from("plain", "x,y\n").apply("xax"), "yay");
    expect("an empty replacement deletes", from("delete", "あ,\n").apply("あい"), "い");
    expect("a comment and an empty line are skipped", from("comment", "# comment\n\nあ,1\n\n").apply("あ"), "1");
    expect("a BOM and a CR do not reach the fields",
           from("bom", std::string("\xEF\xBB") + "\xBF" + "ab,X\r\n").apply("ab"), "X");
    const Dictionary no_comma = from("nocomma", "no-comma\nx,y\n");
    expect("a line without a comma is skipped", no_comma.apply("no-comma"), "no-comma");
    expect("a line without a comma leaves the others", no_comma.apply("x"), "y");
    const Dictionary no_key = from("nokey", ",y\nx,z\n");
    expect("a line with nothing to replace is skipped", no_key.apply("y"), "y");
    expect("a line with nothing to replace leaves the others", no_key.apply("x"), "z");
    expect("the last of a repeated key wins", from("repeat", "x,1\nx,2\n").apply("x"), "2");
    expect("a field keeps its spaces", from("spaces", " a , b \n").apply(" a "), " b ");
    expect("one entry works wherever it stands", from("wherever", "あ,1\n").apply("いあい"), "い1い");
    expect(!no_comma.empty(), "a dictionary with one entry left is not empty");
    expect(!no_key.empty(), "a dictionary of nothing but skipped lines is empty");
    const Dictionary none = Dictionary::load("");
    expect(none.empty(), "a path that names no file is empty");
    const Dictionary missing = Dictionary::load(hold("missing", "x,1\n") + ".absent");
    expect("a missing file leaves the text", missing.apply("abc"), "abc");
    std::printf("dictionary check: %s\n", failures == 0 ? "every case holds" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
