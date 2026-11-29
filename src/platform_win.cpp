#include "platform.h"

#include <windows.h>

#include <cstdio>
#include <stdexcept>

#include "log.h"

void platform_startup() {
}

std::string exe_directory() {
    char path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (n == 0 || n == MAX_PATH) throw std::runtime_error("cannot find the folder of this executable");
    const std::string full(path);
    const size_t at = full.find_last_of("\\/");
    return at == std::string::npos ? std::string(".") : full.substr(0, at);
}

std::vector<std::string> command_arguments(int, char **) {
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

void report_error(const std::string & message) {
    MessageBoxA(nullptr, ("TalkA\n\n" + message).c_str(), "TalkA", MB_OK | MB_ICONERROR);
}

bool ask_question(const std::string & question) {
    return MessageBoxA(nullptr, question.c_str(), "TalkA", MB_YESNO | MB_ICONQUESTION) == IDYES;
}
