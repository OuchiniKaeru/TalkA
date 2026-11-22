#include "fetch.h"

#include <openssl/evp.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

// Runs the system's curl to the end and returns its exit code, or -1 when it could not be started. What curl writes
// goes to `log_path`, which the child inherits rather than a shell's redirection.
int run(const std::string & url, const std::string & part, const std::string & log_path) {
    const int log = open(log_path.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (log < 0) throw std::runtime_error("cannot open " + log_path + " for the download's output");
    const pid_t pid = fork();
    if (pid < 0) {
        close(log);
        return -1;
    }
    if (pid == 0) {
        dup2(log, STDOUT_FILENO);
        dup2(log, STDERR_FILENO);
        close(log);
        const char * argv[] = {"curl", "--location", "--fail", "--retry", "3", "--continue-at", "-", "--progress-bar",
                               "--output", part.c_str(), url.c_str(), nullptr};
        execvp("curl", const_cast<char * const *>(argv));
        _exit(127);
    }
    close(log);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -1;
}

}  // namespace

std::string sha256(const std::string & path) {
    EVP_MD_CTX * context = EVP_MD_CTX_new();
    if (context == nullptr) throw std::runtime_error("cannot make a SHA-256 hash");
    if (EVP_DigestInit_ex(context, EVP_sha256(), nullptr) != 1) {
        EVP_MD_CTX_free(context);
        throw std::runtime_error("cannot start the SHA-256 of " + path);
    }
    FILE * file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        EVP_MD_CTX_free(context);
        throw std::runtime_error("cannot read " + path + " to check it");
    }
    std::vector<unsigned char> buffer(1 << 20);
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    size_t read = 0;
    while ((read = std::fread(buffer.data(), 1, buffer.size(), file)) > 0) {
        if (EVP_DigestUpdate(context, buffer.data(), read) != 1) {
            std::fclose(file);
            EVP_MD_CTX_free(context);
            throw std::runtime_error("cannot hash " + path);
        }
    }
    const bool failed = std::ferror(file) != 0;
    std::fclose(file);
    if (failed || EVP_DigestFinal_ex(context, digest, &length) != 1) {
        EVP_MD_CTX_free(context);
        throw std::runtime_error("cannot finish the SHA-256 of " + path);
    }
    EVP_MD_CTX_free(context);
    static const char * hex = "0123456789abcdef";
    std::string out;
    out.reserve(length * 2);
    for (unsigned int i = 0; i < length; i++) {
        out += hex[digest[i] >> 4];
        out += hex[digest[i] & 0x0F];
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
    const int exit_code = run(url, part, log_path);
    if (exit_code < 0) throw std::runtime_error("cannot start curl; the system's curl is needed to fetch a model");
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
