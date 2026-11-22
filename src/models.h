#pragma once

#include <string>

// The models the app can fetch, from the catalog of speech.cpp's release: the Japanese-capable recognition
// models, each at every weight type the catalog names. A download is pinned by the repository's revision and
// checked by its SHA-256.

/** One file of a model, as the catalog names it. */
struct Fetchable {
    const char * name;
    const char * type;
    const char * repository;
    const char * revision;
    const char * file;
    const char * sha256;
    long long size;
};

/** The entry of `name` at `type`, or at the model's default type when `type` is empty; nullptr when there is none. */
const Fetchable * find_fetchable(const std::string & name, const std::string & type);

/** The entry whose file name is `file`, or nullptr when no model is filed under it. */
const Fetchable * find_fetchable_by_file(const std::string & file);

/** The names of the fetchable models, for a message. */
std::string fetchable_names();
