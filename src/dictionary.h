#pragma once

#include <map>
#include <string>
#include <vector>

// The replacements the config's CSV names, applied to what the recognizer produced.

class Dictionary {
public:
    /** The replacements read from `path`, or nothing when it names no file. */
    static Dictionary load(const std::string & path);

    /** `text` with every match replaced, the longest one that stands at each place. */
    std::string apply(const std::string & text) const;

    /** Whether no replacement was read. */
    bool empty() const;

private:
    struct Entry {
        std::string from;
        std::string to;
    };
    // The first UTF-8 character of `from` to its entries, the longest first. Two entries cannot both stand at one
    // place unless one contains the other, so the first that matches is the longest.
    std::map<std::string, std::vector<Entry>> groups_;
    size_t count_ = 0;

    // A reader in this file fills a fresh dictionary from a CSV; nothing else writes one.
    friend Dictionary read_dictionary(const std::string & path);
};