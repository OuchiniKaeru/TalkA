#include "dictionary.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

#include "log.h"

namespace {

// A UTF-8 BOM. A hexadecimal escape would swallow the next character, so the three bytes are written out.
const char BOM[] = {(char) 0xEF, (char) 0xBB, (char) 0xBF};

// The first UTF-8 character of `text` at `at`: the length its lead byte promises, or one byte when the text is cut
// short. A replacement's key is grouped by it, and a text steps by it when nothing is replaced.
std::string first_character(const std::string & text, size_t at) {
    const unsigned char lead = (unsigned char) text[at];
    size_t length = 1;
    if (lead >= 0xF0 && lead <= 0xF7) length = 4;
    else if (lead >= 0xE0 && lead <= 0xEF) length = 3;
    else if (lead >= 0xC0 && lead <= 0xDF) length = 2;
    if (at + length > text.size()) length = 1;
    return text.substr(at, length);
}

// The CSV's lines, with a BOM and the CR of a CRLF taken off and every field kept as the person wrote it.
std::vector<std::string> lines_of(const std::string & text) {
    std::vector<std::string> lines;
    size_t at = 0;
    while (true) {
        const size_t end = text.find('\n', at);
        std::string line = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
        if (end == std::string::npos) break;
        at = end + 1;
    }
    return lines;
}

}  // namespace

// The replacements, read from the config's CSV when one is named. An empty path reads nothing, and a file that is
// not there is said once and left alone.
Dictionary read_dictionary(const std::string & path) {
    Dictionary dictionary;
    if (path.empty()) return dictionary;
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    if (!file) {
        log("dictionary: no file at %s; no replacements\n", path.c_str());
        return dictionary;
    }
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (text.compare(0, 3, BOM, 3) == 0) text.erase(0, 3);
    // The first comma splits a line. A key read twice stands once, the later line's word for it.
    std::map<std::string, std::string> pairs;
    const std::vector<std::string> lines = lines_of(text);
    for (size_t i = 0; i < lines.size(); i++) {
        const std::string & line = lines[i];
        if (line.empty() || line[0] == '#') continue;
        const size_t comma = line.find(',');
        if (comma == std::string::npos) {
            log("dictionary: skipped line %d: it has no comma\n", (int) (i + 1));
            continue;
        }
        if (comma == 0) {
            log("dictionary: skipped line %d: it has nothing to replace\n", (int) (i + 1));
            continue;
        }
        pairs[line.substr(0, comma)] = line.substr(comma + 1);
    }
    // One group per first character, the longest key first, so the first that matches at a place is the longest.
    for (const auto & pair : pairs) {
        dictionary.groups_[first_character(pair.first, 0)].push_back({pair.first, pair.second});
        dictionary.count_++;
    }
    for (auto & group : dictionary.groups_) {
        std::sort(group.second.begin(), group.second.end(), [](const Dictionary::Entry & a, const Dictionary::Entry & b) {
            return a.from.size() > b.from.size();
        });
    }
    log("dictionary: read %zu replacements from %s\n", dictionary.count_, path.c_str());
    return dictionary;
}

Dictionary Dictionary::load(const std::string & path) { return read_dictionary(path); }

std::string Dictionary::apply(const std::string & text) const {
    std::string out;
    out.reserve(text.size());
    size_t at = 0;
    while (at < text.size()) {
        const size_t width = first_character(text, at).size();
        bool replaced = false;
        const auto group = groups_.find(text.substr(at, width));
        if (group != groups_.end()) {
            for (const Entry & entry : group->second) {           // the longest first
                if (text.compare(at, entry.from.size(), entry.from) == 0) {
                    out += entry.to;
                    at += entry.from.size();                       // the replacement is never read again
                    replaced = true;
                    break;
                }
            }
        }
        if (!replaced) {                                           // one character, so the text steps as UTF-8
            out.append(text, at, width);
            at += width;
        }
    }
    return out;
}

bool Dictionary::empty() const { return count_ == 0; }