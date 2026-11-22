#include "fetch.h"

#include <windows.h>

#include <bcrypt.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// Runs a command to the end and returns its exit code; false when the system could not start it. What the command
// writes goes to `log_path`, which the process inherits rather than a shell's redirection, which CreateProcess does
// not do.
bool run(const std::string & command, const std::string & log_path, DWORD & exit_code) {
    std::vector<char> buffer(command.begin(), command.end());
    buffer.push_back('\0');
    SECURITY_ATTRIBUTES security = {};
    security.nLength = sizeof security;
    security.bInheritHandle = TRUE;
    const HANDLE log = CreateFileA(log_path.c_str(), FILE_APPEND_DATA,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &security, OPEN_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot open " + log_path + " for the download's output");
    STARTUPINFOA startup = {};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    startup.hStdOutput = log;
    startup.hStdError = log;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(nullptr, buffer.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        CloseHandle(log);
        return false;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    const BOOL got = GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    CloseHandle(log);
    return got == TRUE;
}

}  // namespace

std::string sha256(const std::string & path) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) {
        throw std::runtime_error("cannot open the SHA-256 algorithm");
    }
    DWORD length = 0, written = 0;
    if (BCryptGetProperty(algorithm, BCRYPT_HASH_LENGTH, (PUCHAR) &length, sizeof length, &written, 0) != 0) {
        BCryptCloseAlgorithmProvider(algorithm, 0);
        throw std::runtime_error("cannot read the SHA-256 length");
    }
    std::vector<BYTE> digest(length);
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) != 0) {
        BCryptCloseAlgorithmProvider(algorithm, 0);
        throw std::runtime_error("cannot make a SHA-256 hash");
    }
    FILE * file = nullptr;
    if (fopen_s(&file, path.c_str(), "rb") != 0) {
        BCryptDestroyHash(hash);
        BCryptCloseAlgorithmProvider(algorithm, 0);
        throw std::runtime_error("cannot read " + path + " to check it");
    }
    std::vector<char> buffer(1 << 20);
    size_t read = 0;
    while ((read = std::fread(buffer.data(), 1, buffer.size(), file)) > 0) {
        if (BCryptHashData(hash, (PUCHAR) buffer.data(), (ULONG) read, 0) != 0) {
            std::fclose(file);
            BCryptDestroyHash(hash);
            BCryptCloseAlgorithmProvider(algorithm, 0);
            throw std::runtime_error("cannot hash " + path);
        }
    }
    std::fclose(file);
    if (BCryptFinishHash(hash, digest.data(), (ULONG) digest.size(), 0) != 0) {
        BCryptDestroyHash(hash);
        BCryptCloseAlgorithmProvider(algorithm, 0);
        throw std::runtime_error("cannot finish the SHA-256 of " + path);
    }
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    static const char * hex = "0123456789abcdef";
    std::string out;
    out.reserve(digest.size() * 2);
    for (const BYTE byte : digest) {
        out += hex[byte >> 4];
        out += hex[byte & 0x0F];
    }
    return out;
}

std::string fetch_model(const Fetchable & model, const std::string & folder, const std::string & log_path) {
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (error) throw std::runtime_error("cannot make the folder " + folder + ": " + error.message());
    const std::string out = (std::filesystem::path(folder) / model.file).string();
    const std::string part = out + ".part";
    const std::string url = "https://huggingface.co/" + std::string(model.repository) + "/resolve/" + model.revision + "/" + model.file;
    // curl's own output is the download's progress, and it goes to the log. An interrupted .part is left for the
    // next run, which --continue-at - resumes.
    const std::string command = "curl.exe --location --fail --retry 3 --continue-at - --progress-bar --output \"" + part + "\" \"" +
                                url + "\"";
    DWORD exit_code = 0;
    if (!run(command, log_path, exit_code)) throw std::runtime_error("cannot start curl.exe; the system's curl is needed to fetch a model");
    if (exit_code != 0) {
        throw std::runtime_error("curl left " + part + " unfinished with exit code " + std::to_string(exit_code) + "; see " + log_path);
    }
    const std::string actual = sha256(part);
    if (actual != model.sha256) {
        std::filesystem::remove(part, error);
        throw std::runtime_error("the file fetched as " + part + " has the SHA-256 " + actual + ", not " + model.sha256 +
                                 "; it was removed");
    }
    std::filesystem::rename(part, out, error);
    if (error) throw std::runtime_error("cannot rename " + part + " to " + out + ": " + error.message());
    return out;
}
