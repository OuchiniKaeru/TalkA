// TalkA: hold a key, speak, release, and the text is typed at the cursor of the window that has it.

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "log.h"

#include "config.h"
#include "fetch.h"
#include "hotkey.h"
#include "inject.h"
#include "microphone.h"
#include "models.h"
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

void attach_console() {
    // A GUI app has no console of its own: it takes the one its parent runs in, or opens a new one when it has none.
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) AllocConsole();
    FILE * out = nullptr;
    FILE * err = nullptr;
    freopen_s(&out, "CONOUT$", "w", stdout);
    freopen_s(&err, "CONERR$", "w", stderr);
}

void open_log(const std::string & directory) {
    if (log_file() != nullptr) return;
    FILE * file = nullptr;
    if (fopen_s(&file, (directory + "/talka.log").c_str(), "a") == 0) log_file() = file;
}

// A failure a double click has no console to read, so it is said on the screen as well as in the log. With
// --console there is a console, and a box over it would only be in the way.
bool g_console = false;

[[noreturn]] void fail(const std::string & message) {
    log("TalkA: %s\n", message.c_str());
    if (!g_console) MessageBoxA(nullptr, ("TalkA\n\n" + message).c_str(), "TalkA", MB_OK | MB_ICONERROR);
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

std::string exe_directory() {
    char path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (n == 0 || n == MAX_PATH) throw std::runtime_error("cannot find the folder of this executable");
    const std::string full(path);
    const size_t at = full.find_last_of("\\/");
    return at == std::string::npos ? std::string(".") : full.substr(0, at);
}

// The command line as UTF-8, which a Windows argument is not: argv holds it in the ANSI code page, so a text with
// any character outside ASCII would arrive as something else than it is.
std::vector<std::string> utf8_arguments() {
    int count = 0;
    wchar_t ** wide = CommandLineToArgvW(GetCommandLineW(), &count);
    if (wide == nullptr) throw std::runtime_error("cannot read the command line");
    std::vector<std::string> arguments;
    arguments.reserve((size_t) count);
    for (int i = 0; i < count; i++) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
        std::string text((size_t) size, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, text.data(), size, nullptr, nullptr);
        text.resize((size_t) size - 1);
        arguments.push_back(text);
    }
    LocalFree(wide);
    return arguments;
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

}  // namespace

int main(int, char **) {
    Arguments args;
    try {
        const std::vector<std::string> arguments = utf8_arguments();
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
    g_console = args.console;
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
            if (MessageBoxA(nullptr, question.c_str(), "TalkA", MB_YESNO | MB_ICONQUESTION) != IDYES) {
                fail("no model at " + model);
            }
            try {
                log("fetching %s\n", model.c_str());
                fetch_model(*entry, model_folder, log_path);
            } catch (const std::exception & failure) {
                fail(failure.what());
            }
        }
    }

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
            if (args.type && !text.empty()) type_text(text);
            return 0;
        }

        Tray tray(base_tooltip(config));
        Recognizer recognizer(model, config.device);
        Microphone microphone;
        Hotkey hotkey(config.key);
        Worker worker;
        const std::string idle = "TalkA: " + recognizer.device_name() + ", " + std::to_string(recognizer.sample_rate()) +
                                 " Hz (" + config.key + ")";
        tray.set_text(idle);

        std::mutex target_mutex;
        HWND target = nullptr;
        std::atomic<bool> finishing{false};

        // The release's work, which the key's thread only starts: what the microphone heard is recognized and
        // typed where the key was pressed, on a thread of its own, so the hook keeps watching.
        const auto finish = [&] {
            if (finishing.exchange(true)) return;
            const std::vector<float> samples = microphone.take(std::chrono::milliseconds(20));
            log("dictation: the key is up, %zu samples\n", samples.size());
            const size_t least = (size_t) (config.min_seconds * microphone.rate());
            if (samples.size() < least) {
                tray.set_text(idle);
                finishing = false;
                return;
            }
            const int rate = microphone.rate();
            worker.post([&, samples, rate] {
                HWND window = nullptr;
                {
                    std::lock_guard<std::mutex> lock(target_mutex);
                    window = target;
                }
                // The window that had the cursor when the key went down, as well as the system lets it be had.
                if (window != nullptr && GetForegroundWindow() != window) SetForegroundWindow(window);
                try {
                    const std::string text = recognizer.transcribe(samples, rate);
                    log("dictation: %s\n", text.c_str());
                    if (!text.empty()) type_text(text);
                } catch (const std::exception & failure) {
                    log("TalkA: %s\n", failure.what());
                }
                tray.set_text(idle);
                finishing = false;
            });
        };

        if (!hotkey.start(
                [&] {
                    log("dictation: the key is down\n");
                    finishing = false;
                    microphone.clear();
                    {
                        std::lock_guard<std::mutex> lock(target_mutex);
                        target = GetForegroundWindow();
                    }
                    tray.set_text("TalkA: recording (" + config.key + ")");
                    // A parakeet model attends over the whole request, so a hold longer than this is ended here
                    // rather than growing the memory with its square.
                    tray.start_timer((unsigned) (config.max_seconds * 1000), finish);
                },
                [&] {
                    tray.stop_timer();
                    finish();
                })) {
            fail("cannot watch the key " + config.key + "; another app may hold it");
        }
        tray.run();
        hotkey.stop();
        return 0;
    } catch (const std::exception & failure) {
        fail(failure.what());
    }
}
