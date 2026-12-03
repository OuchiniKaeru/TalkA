#pragma once

#include <string>

// The app's settings, read from the JSON file beside the executable.

/** The model's file, the key that starts a dictation, the device the model runs on, the CSV of replacements for what
 * was recognized, and the shortest hold transcribed. */
struct Config {
    std::string model = "models/parakeet-tdt_ctc-0.6B-ja-Q8_0.gguf";
    std::string key = "right-shift";
    std::string device = "auto";
    std::string dictionary;
    double min_seconds = 0.2;
    double max_seconds = 30;
};

/** The config at `path`, or the defaults when the file is missing or holds no value for a key. */
Config load_config(const std::string & path);

/** Writes `config` as JSON to `path`; a failure throws std::runtime_error. */
void save_config(const std::string & path, const Config & config);

/** The text a missing config file is written with. */
std::string default_config_text();
