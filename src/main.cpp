// TalkA: hold a key, speak, release, and the text is typed at the cursor of the window that has it.

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "log.h"

#include "config.h"
#include "dictionary.h"
#include "fetch.h"
#include "hotkey.h"
#include "inject.h"
#include "microphone.h"
#include "models.h"
#include "overlay.h"
#include "platform.h"
#include "progress.h"
#include "recognizer.h"
#include "speech.h"
#include "tray.h"
#include "wav.h"
#include "worker.h"

namespace {

std::string usage_text() {
    return "TalkA: hold a key, speak, release, and the text is typed at the cursor\n"
           "  TalkA [--console] [--config PATH]\n"
           "  TalkA --file WAVE [--type]   transcribe a WAVE file, and type it with --type\n"
           "  TalkA --text TEXT            type a text, for a check\n"
           "  TalkA --mic-test SECONDS     print what the microphone hears\n"
           "  TalkA --fetch [MODEL [TYPE]] fetch a model into the config's folder\n";
}

void usage() {
    std::fprintf(stderr, "%s", usage_text().c_str());
}

// A failure a person started from a desktop has no console to read, so it is said on the screen where there is one
// as well as in the log.
[[noreturn]] void fail(const std::string & message) {
    log("TalkA: %s\n", message.c_str());
    report_error(message);
    std::exit(1);
}

// The config beside the executable, and then the folders above it: a double click on the built app finds the one
// that stands with the models, and an install's own beside it.
std::string find_config(const std::string & directory) {
    std::filesystem::path folder(directory);
    for (int level = 0; level < 4; level++) {
        const std::filesystem::path candidate = folder / "talka.json";
        std::error_code error;
        if (std::filesystem::exists(candidate, error)) return candidate.string();
        if (!folder.has_parent_path() || folder.parent_path() == folder) break;
        folder = folder.parent_path();
    }
    return directory + "/talka.json";
}

std::string resolve(const std::string & directory, const std::string & path) {
    const std::filesystem::path candidate(path);
    if (candidate.is_absolute()) return path;
    return (std::filesystem::path(directory) / candidate).string();
}

struct Arguments {
    bool console = false;
    bool help = false;
    bool type = false;
    bool fetch = false;
    double mic_test = -1;
    std::string config;
    std::string file;
    std::string text;
    std::string fetch_name;
    std::string fetch_type;
};

Arguments parse(int argc, char ** argv) {
    Arguments args;
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        const std::string next = i + 1 < argc ? std::string(argv[i + 1]) : std::string();
        if (arg == "--console") {
            args.console = true;
        } else if (arg == "--help" || arg == "-h") {
            args.help = true;
        } else if (arg == "--type") {
            args.type = true;
        } else if (arg == "--fetch") {
            args.fetch = true;
            // The model and its type are optional: without them the config's model is fetched.
            if (next.empty() == false && next.compare(0, 2, "--") != 0) {
                args.fetch_name = next;
                i++;
                if (i + 1 < argc && std::string(argv[i + 1]).compare(0, 2, "--") != 0) {
                    args.fetch_type = argv[i + 1];
                    i++;
                }
            }
        } else if (arg == "--mic-test") {
            if (next.empty()) throw std::runtime_error("--mic-test takes the seconds to listen");
            args.mic_test = std::stod(next);
            i++;
        } else if (arg == "--config") {
            if (next.empty()) throw std::runtime_error("--config takes a path");
            args.config = next;
            i++;
        } else if (arg == "--file") {
            if (next.empty()) throw std::runtime_error("--file takes a WAVE file");
            args.file = next;
            i++;
        } else if (arg == "--text") {
            if (next.empty()) throw std::runtime_error("--text takes the text to type");
            args.text = next;
            i++;
        } else {
            throw std::runtime_error("\"" + arg + "\" is not an argument this app takes; give --help");
        }
    }
    return args;
}

std::string base_tooltip(const Config & config) {
    return "TalkA: " + config.model + " (" + config.key + ")";
}

std::string ascii_lower(std::string s) {
    for (char & c : s) {
        c = (char) std::tolower(static_cast<unsigned char>(c));
    }
    return s;
}

std::string model_display_name(const std::string & path) {
    const std::string filename = std::filesystem::u8path(path).filename().u8string();
    if (filename.size() > 5 && ascii_lower(filename.substr(filename.size() - 5)) == ".gguf") {
        return filename.substr(0, filename.size() - 5);
    }
    return filename;
}

std::string normalize_model_key(const std::string & path) {
    std::error_code ec;
    const std::filesystem::path raw = std::filesystem::u8path(path);
    std::filesystem::path norm = std::filesystem::weakly_canonical(raw, ec);
    if (ec) norm = raw.lexically_normal();
    std::string text = norm.generic_u8string();
#if defined(_WIN32)
    text = ascii_lower(text);
#endif
    return text;
}

bool same_model_path(const std::string & a, const std::string & b) {
    return normalize_model_key(a) == normalize_model_key(b);
}

std::string config_model_value(const std::string & base_folder, const std::string & full_path) {
    std::error_code ec;
    const std::filesystem::path rel =
            std::filesystem::relative(std::filesystem::u8path(full_path), std::filesystem::u8path(base_folder), ec);
    if (!ec && !rel.empty()) {
        const std::string rel_str = rel.generic_u8string();
        if (rel_str != ".." && rel_str.compare(0, 3, "../") != 0) {
            return rel_str;
        }
    }
    return std::filesystem::u8path(full_path).generic_u8string();
}

std::vector<std::string> scan_model_files(const std::string & folder) {
    std::vector<std::string> paths;
    std::error_code ec;
    for (const auto & entry : std::filesystem::directory_iterator(std::filesystem::u8path(folder), ec)) {
        if (ec) break;
        std::error_code file_ec;
        if (!entry.is_regular_file(file_ec)) continue;
        const std::string ext = ascii_lower(entry.path().extension().u8string());
        if (ext == ".gguf") {
            paths.push_back(entry.path().u8string());
        }
    }
    std::sort(paths.begin(), paths.end(), [](const std::string & a, const std::string & b) {
        const std::string na = ascii_lower(std::filesystem::u8path(a).filename().u8string());
        const std::string nb = ascii_lower(std::filesystem::u8path(b).filename().u8string());
        if (na != nb) return na < nb;
        return a < b;
    });
    return paths;
}

// The icon beside the executable, in the folders above it, or where an install puts it.
std::string find_icon(const std::string & directory) {
    const std::string candidates[] = {
        directory + "/assets/TalkA.png",
        directory + "/../assets/TalkA.png",
        directory + "/../share/icons/hicolor/256x256/apps/talka.png",
        "/usr/local/share/icons/hicolor/256x256/apps/talka.png",
        "/usr/share/icons/hicolor/256x256/apps/talka.png",
    };
    for (const std::string & candidate : candidates) {
        std::error_code error;
        if (std::filesystem::exists(candidate, error)) return candidate;
    }
    return std::string();
}

}  // namespace

int main(int argc, char ** argv) {
    platform_startup();
    Arguments args;
    try {
        const std::vector<std::string> arguments = command_arguments(argc, argv);
        std::vector<const char *> argv;
        argv.reserve(arguments.size() + 1);
        for (const std::string & argument : arguments) argv.push_back(argument.c_str());
        argv.push_back(nullptr);
        args = parse((int) arguments.size(), (char **) argv.data());
    } catch (const std::exception & error) {
        fail(std::string(error.what()) + "\n\n" + usage_text());
    }
    if (args.help) {
        usage();
        return 0;
    }
    const std::string directory = exe_directory();
    open_log(directory);
    if (args.console) {
        attach_console();
        speech_log_set([](speech_log_level, const char * text, void *) { log("%s\n", text); }, nullptr);
    }

    // A config given as a relative path is the one the caller stands in; the default is the executable's own or one
    // of the folders above it.
    const std::string config_path = args.config.empty()
                                        ? find_config(directory)
                                        : (std::filesystem::path(args.config).is_absolute()
                                               ? args.config
                                               : (std::filesystem::current_path() / args.config).string());
    {
        std::error_code error;
        if (!std::filesystem::exists(config_path, error)) {
            std::ofstream out(std::filesystem::u8path(config_path));
            out << default_config_text();
            log("wrote %s; edit it to name another model or key\n", config_path.c_str());
        }
    }
    const Config config = load_config(config_path);
    if (!(config.min_seconds >= 0) || !(config.max_seconds > config.min_seconds)) {
        throw std::runtime_error("the config's min_seconds must be at least 0 and its max_seconds above it");
    }
    // A relative model path is the config's own folder, which in an install is the executable's.
    const std::string base = std::filesystem::path(config_path).parent_path().string();
    const std::string folder = base.empty() ? directory : base;
    const std::string model = resolve(folder, config.model);
    const std::string model_folder = std::filesystem::path(model).parent_path().string();
    // The download has a log of its own, which can be read while it runs; the app holds its own log open.
    const std::string log_path = directory + "/talka-download.log";

    // The model --fetch names, or, without a name, the one the config's file name belongs to.
    const std::string wanted = args.fetch_name.empty() ? std::filesystem::path(config.model).filename().string() : args.fetch_name;
    const Fetchable * entry = args.fetch_name.empty() && args.fetch_type.empty() ? find_fetchable_by_file(wanted)
                                                                                   : find_fetchable(wanted, args.fetch_type);

    if (args.fetch) {
        if (entry == nullptr) {
            fail("\"" + wanted + "\" is not a model TalkA fetches; give " + fetchable_names() +
                 " and a type q8_0, f16, q6_k, q5_k or q4_k");
        }
        try {
            const std::string path = fetch_model(*entry, model_folder, log_path);
            log("fetched %s\n", path.c_str());
            std::printf("fetched %s\n", path.c_str());
        } catch (const std::exception & failure) {
            fail(failure.what());
        }
        return 0;
    }

    {
        std::error_code error;
        if (!std::filesystem::exists(model, error)) {
            if (entry == nullptr) {
                fail("no model at " + model + "; put the GGUF file there, name it in " + config_path + ", or run TalkA --fetch");
            }
            const std::string question = "no model at " + model + "\n\nfetch " + entry->name + " (" + entry->type + ", " +
                                         std::to_string(entry->size / (1024 * 1024)) + " MB) from Hugging Face?";
            if (!ask_question(question)) {
                fail("no model at " + model);
            }
            log("fetching %s\n", model.c_str());
            // The fetch writes its progress to the log; a start without a terminal has nowhere to watch it, so a box
            // follows the log's tail. The box is a courtesy: when it cannot be opened, or is closed, the fetch goes on.
            std::atomic<bool> done{false};
#if !defined(_WIN32)
            FILE * box = progress_box_available()
                                 ? popen(("zenity --progress --pulsate --auto-close --title TalkA --text \"fetching " +
                                          std::string(entry->name) + " ...\"").c_str(), "w")
                                 : nullptr;
            std::thread reader;
            if (box != nullptr) {
                reader = std::thread([box, log_path, &done] {
                    FILE * log = std::fopen(log_path.c_str(), "r");
                    if (log == nullptr) return;
                    std::string text;
                    size_t at = 0;
                    char buffer[512];
                    while (true) {
                        const size_t read = std::fread(buffer, 1, sizeof buffer, log);
                        if (read > 0) {
                            text.append(buffer, read);
                            // Only what curl appended since the last look, so a previous run's 100 is not read again.
                            const std::string line = progress_since(text, at);
                            at = text.size();
                            if (!line.empty()) {
                                if (std::fprintf(box, "%s\n", line.c_str()) < 0) return;  // the box is gone
                                std::fflush(box);
                                if (line == "100") break;
                            }
                        }
                        if (read == 0) {
                            if (done.load()) break;
                            std::this_thread::sleep_for(std::chrono::milliseconds(250));
                        }
                    }
                    std::fclose(log);
                });
            }
#endif
            try {
                fetch_model(*entry, model_folder, log_path);
            } catch (...) {
                done.store(true);
#if !defined(_WIN32)
                if (box != nullptr) {
                    reader.join();
                    pclose(box);
                }
#endif
                throw;
            }
            done.store(true);
#if !defined(_WIN32)
            if (box != nullptr) {
                reader.join();
                pclose(box);
            }
#endif
        }
    }

    // The replacements for what was recognized, read from the config's CSV when one is named. Without a name there
    // is nothing to read, and a file that is not there is said once and left alone.
    const Dictionary dictionary =
            config.dictionary.empty() ? Dictionary() : Dictionary::load(resolve(folder, config.dictionary));

    try {
        if (args.mic_test >= 0) {
            Microphone microphone;
            std::this_thread::sleep_for(std::chrono::milliseconds((int) (args.mic_test * 1000)));
            const std::vector<float> samples = microphone.take(std::chrono::milliseconds(100));
            double squares = 0;
            for (const float s : samples) squares += (double) s * s;
            const double rms = samples.empty() ? 0 : std::sqrt(squares / samples.size());
            log("microphone %s, %d Hz, %zu samples, RMS %.4f\n", microphone.name().c_str(), microphone.rate(),
                samples.size(), rms);
            return 0;
        }

        if (!args.text.empty()) {
            type_text(args.text);
            return 0;
        }

        if (!args.file.empty()) {
            const Wav wav = read_wav(args.file);
            std::vector<float> mono = wav.samples;
            if (wav.channels != 1) {
                mono.resize(wav.samples.size() / wav.channels);
                for (size_t i = 0; i < mono.size(); i++) {
                    float sum = 0;
                    for (int c = 0; c < wav.channels; c++) sum += wav.samples[i * wav.channels + c];
                    mono[i] = sum / (float) wav.channels;
                }
            }
            Recognizer recognizer(model, config.device);
            const std::string text = recognizer.transcribe(mono, wav.sample_rate);
            log("%s\n", text.c_str());
            const std::string typed = dictionary.apply(text);
            if (typed != text) log("dictionary: %s\n", typed.c_str());
            if (args.type && !typed.empty()) type_text(typed);
            return 0;
        }

        std::mutex state_mutex;
        Config current_config = config;
        std::string current_model_path = model;
        std::string current_model_name = model_display_name(model);
        const std::string scan_folder = model_folder.empty() ? folder : model_folder;
        std::string idle_tooltip = base_tooltip(config);

        std::mutex target_mutex;
        void * target = nullptr;
        std::atomic<bool> recording{false};
        std::atomic<bool> switching{false};
        std::atomic<bool> model_ready{true};
        std::atomic<bool> finishing{false};

        Tray tray(base_tooltip(config), find_icon(directory));
        Microphone microphone;
        Overlay overlay([&] { return microphone.recent_levels(Microphone::kLevelCount); });
        std::unique_ptr<Recognizer> recognizer = std::make_unique<Recognizer>(model, config.device);
        {
            std::lock_guard<std::mutex> lock(state_mutex);
            idle_tooltip = "TalkA: " + recognizer->device_name() + ", " + std::to_string(recognizer->sample_rate()) +
                           " Hz (" + config.key + ")";
        }
        overlay.set_model_name(current_model_name);
        tray.set_text(idle_tooltip);

        Worker worker;
        Hotkey hotkey(config.key);

        tray.set_model_menu(
            [&] {
                const std::vector<std::string> files = scan_model_files(scan_folder);
                std::string active_path;
                {
                    std::lock_guard<std::mutex> lock(state_mutex);
                    active_path = current_model_path;
                }
                const bool can_switch = !switching.load() && !recording.load();
                std::vector<ModelItem> items;
                items.reserve(files.size());
                for (const std::string & path : files) {
                    ModelItem item;
                    item.label = std::filesystem::u8path(path).filename().u8string();
                    item.path = path;
                    item.selected = same_model_path(path, active_path);
                    item.enabled = can_switch;
                    items.push_back(std::move(item));
                }
                return items;
            },
            [&](const std::string & new_path) {
                if (switching.load() || recording.load()) return;
                std::string prev_path;
                std::string prev_name;
                std::string prev_idle;
                std::string device;
                std::string key;
                {
                    std::lock_guard<std::mutex> lock(state_mutex);
                    if (same_model_path(new_path, current_model_path)) return;
                    prev_path = current_model_path;
                    prev_name = current_model_name;
                    prev_idle = idle_tooltip;
                    device = current_config.device;
                    key = current_config.key;
                }
                if (switching.exchange(true)) return;
                const std::string next_name = model_display_name(new_path);
                tray.set_text("TalkA: loading " + next_name + "...");
                worker.post([&, new_path, prev_path, prev_name, prev_idle, device, key, next_name] {
                    recognizer.reset();
                    try {
                        auto next = std::make_unique<Recognizer>(new_path, device);
                        recognizer = std::move(next);
                        model_ready = true;
                        const std::string next_idle = "TalkA: " + recognizer->device_name() + ", " +
                                                      std::to_string(recognizer->sample_rate()) + " Hz (" + key + ")";
                        Config to_save;
                        {
                            std::lock_guard<std::mutex> lock(state_mutex);
                            current_model_path = new_path;
                            current_model_name = next_name;
                            idle_tooltip = next_idle;
                            current_config.model = config_model_value(folder, new_path);
                            to_save = current_config;
                        }
                        overlay.set_model_name(next_name);
                        tray.set_text(next_idle);
                        try {
                            save_config(config_path, to_save);
                        } catch (const std::exception & save_error) {
                            log("TalkA: %s\n", save_error.what());
                        }
                        log("model: switched to %s\n", new_path.c_str());
                        switching = false;
                    } catch (const std::exception & failure) {
                        log("TalkA: cannot switch to %s: %s\n", new_path.c_str(), failure.what());
                        try {
                            recognizer = std::make_unique<Recognizer>(prev_path, device);
                            model_ready = true;
                            overlay.set_model_name(prev_name);
                            tray.set_text(prev_idle);
                        } catch (const std::exception & rollback_error) {
                            recognizer.reset();
                            model_ready = false;
                            tray.set_text("TalkA: no model loaded (" + key + ")");
                            log("TalkA: fallback reload failed: %s\n", rollback_error.what());
                        }
                        switching = false;
                        report_error("Cannot load model:\n" + new_path + "\n\n" + failure.what());
                    }
                });
            });

        // The release's work, which the key's thread only starts: what the microphone heard is recognized and
        // typed where the key was pressed, on a thread of its own, so the watch keeps watching.
        const auto finish = [&] {
            if (!recording.exchange(false)) return;
            if (finishing.exchange(true)) return;
            overlay.hide();
            const std::vector<float> samples = microphone.take(std::chrono::milliseconds(20));
            log("dictation: the key is up, %zu samples\n", samples.size());
            const size_t least = (size_t) (config.min_seconds * microphone.rate());
            if (samples.size() < least) {
                std::string idle;
                {
                    std::lock_guard<std::mutex> lock(state_mutex);
                    idle = idle_tooltip;
                }
                tray.set_text(idle);
                finishing = false;
                return;
            }
            const int rate = microphone.rate();
            worker.post([&, samples, rate] {
                void * window = nullptr;
                {
                    std::lock_guard<std::mutex> lock(target_mutex);
                    window = target;
                }
                // The window that had the cursor when the key went down, as well as the system lets it be had.
                if (window != nullptr) set_foreground_window(window);
                try {
                    if (recognizer != nullptr) {
                        const std::string raw = recognizer->transcribe(samples, rate);
                        log("dictation: %s\n", raw.c_str());
                        const std::string text = dictionary.apply(raw);
                        if (text != raw) log("dictionary: %s\n", text.c_str());
                        if (!text.empty()) type_text(text);
                    }
                } catch (const std::exception & failure) {
                    log("TalkA: %s\n", failure.what());
                }
                if (!switching.load()) {
                    std::string idle;
                    {
                        std::lock_guard<std::mutex> lock(state_mutex);
                        idle = idle_tooltip;
                    }
                    tray.set_text(idle);
                }
                finishing = false;
            });
        };

        if (!hotkey.start(
                [&] {
                    if (switching.load() || !model_ready.load()) {
                        log("dictation: ignored while model is not ready\n");
                        return;
                    }
                    log("dictation: the key is down\n");
                    finishing = false;
                    recording = true;
                    microphone.clear();
                    void * fg = foreground_window();
                    {
                        std::lock_guard<std::mutex> lock(target_mutex);
                        target = fg;
                    }
                    overlay.show(fg);
                    tray.set_text("TalkA: recording (" + config.key + ")");
                    // A parakeet model attends over the whole request, so a hold longer than this is ended here
                    // rather than growing the memory with its square.
                    tray.start_timer((unsigned) (config.max_seconds * 1000), finish);
                },
                [&] {
                    if (!recording.load()) return;
                    tray.stop_timer();
                    finish();
                })) {
            fail("cannot watch the key " + config.key + "; another app may hold it");
        }
        tray.run();
        overlay.hide();
        hotkey.stop();
        return 0;
    } catch (const std::exception & failure) {
        fail(failure.what());
    }
}
