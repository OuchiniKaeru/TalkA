// Reads the config's own keys and says what a missing one leaves behind.
//
//   build/talka_config_check
//
// Exits 0 when every case holds.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "config.h"

namespace {

int failures = 0;

// A config of its own for every case, byte by byte so an escape is never half of a UTF-8 character.
std::string hold(const std::string & name, const std::string & content) {
    static int serial = 0;
    const std::filesystem::path path =
            std::filesystem::temp_directory_path() / ("talka-config-" + std::to_string(++serial) + "-" + name + ".json");
    std::ofstream out(std::filesystem::u8path(path.string()), std::ios::binary);
    for (const unsigned char byte : content) out.put((char) byte);
    return path.string();
}

void expect(const std::string & what, const std::string & got, const std::string & want) {
    if (got == want) return;
    std::printf("FAIL %s: got \"%s\", want \"%s\"\n", what.c_str(), got.c_str(), want.c_str());
    failures++;
}

}  // namespace

int main() {
    expect("the key is read", load_config(hold("key", "{\"dictionary\": \"my.csv\"}")).dictionary, "my.csv");
    expect("a missing key is empty", load_config(hold("missing", "{\"model\": \"m.gguf\"}")).dictionary, "");
    expect("an empty key stays empty", load_config(hold("empty", "{\"dictionary\": \"\"}")).dictionary, "");
    expect("the written config names it",
           default_config_text().find("\"dictionary\"") == std::string::npos ? "absent" : "present", "present");
    {
        Config saved;
        saved.model = "models/音声 \"テスト\"\\m.gguf";
        saved.key = "f8";
        saved.device = "cpu";
        saved.dictionary = "dict.csv";
        saved.min_seconds = 0.5;
        saved.max_seconds = 45;
        const std::filesystem::path save_path =
                std::filesystem::temp_directory_path() / "talka-config-roundtrip.json";
        save_config(save_path.u8string(), saved);
        const Config loaded = load_config(save_path.u8string());
        expect("roundtrip model", loaded.model, saved.model);
        expect("roundtrip key", loaded.key, saved.key);
        expect("roundtrip device", loaded.device, saved.device);
        expect("roundtrip dictionary", loaded.dictionary, saved.dictionary);
        if (loaded.min_seconds != saved.min_seconds || loaded.max_seconds != saved.max_seconds) {
            std::printf("FAIL roundtrip numbers: got %.3f/%.3f\n", loaded.min_seconds, loaded.max_seconds);
            failures++;
        }
        std::error_code ec;
        std::filesystem::remove(save_path, ec);
    }
    std::printf("config check: %s\n", failures == 0 ? "every case holds" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
