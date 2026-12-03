#include "config.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

// A JSON object of strings, numbers and booleans, which is all a config holds. It is read by hand rather than by a
// library, since the app has no dependency beyond speech.cpp's.
struct Parser {
    const std::string & text;
    size_t at = 0;

    explicit Parser(const std::string & s) : text(s) {}

    void space() {
        while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\n' || text[at] == '\r')) at++;
    }

    char peek() {
        space();
        return at < text.size() ? text[at] : '\0';
    }

    bool eat(char c) {
        space();
        if (at < text.size() && text[at] == c) {
            at++;
            return true;
        }
        return false;
    }

    std::string string() {
        space();
        if (at >= text.size() || text[at] != '"') return {};
        at++;
        std::string out;
        while (at < text.size() && text[at] != '"') {
            if (text[at] == '\\' && at + 1 < text.size()) {
                at++;
                switch (text[at]) {
                    case 'n': out += '\n'; break;
                    case 't': out += '\t'; break;
                    case 'r': out += '\r'; break;
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'u': {
                        if (at + 4 < text.size()) {
                            unsigned code = 0;
                            for (size_t k = 1; k <= 4; k++) {
                                const char c = text[at + k];
                                code <<= 4;
                                if (c >= '0' && c <= '9') code |= (unsigned) (c - '0');
                                else if (c >= 'a' && c <= 'f') code |= (unsigned) (c - 'a' + 10);
                                else if (c >= 'A' && c <= 'F') code |= (unsigned) (c - 'A' + 10);
                            }
                            at += 4;
                            if (code < 0x80) out += (char) code;
                            else if (code < 0x800) {
                                out += (char) (0xC0 | (code >> 6));
                                out += (char) (0x80 | (code & 0x3F));
                            } else {
                                out += (char) (0xE0 | (code >> 12));
                                out += (char) (0x80 | ((code >> 6) & 0x3F));
                                out += (char) (0x80 | (code & 0x3F));
                            }
                        }
                        break;
                    }
                    default: out += text[at];
                }
                at++;
            } else {
                out += text[at++];
            }
        }
        if (at < text.size()) at++;
        return out;
    }

    std::string scalar() {
        space();
        if (at < text.size() && text[at] == '"') return string();
        const size_t start = at;
        while (at < text.size() && text[at] != ',' && text[at] != '}' && text[at] != '\n' && text[at] != '\r') at++;
        while (at > start && (text[at - 1] == ' ' || text[at - 1] == '\t')) at--;
        return text.substr(start, at - start);
    }
};

}  // namespace

Config load_config(const std::string & path) {
    Config config;
    std::ifstream file(std::filesystem::u8path(path));
    if (!file) return config;
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    Parser parser(text);
    if (!parser.eat('{')) return config;
    while (true) {
        parser.space();
        if (parser.eat('}')) break;
        const std::string key = parser.string();
        if (key.empty() || !parser.eat(':')) break;
        const std::string value = parser.scalar();
        if (key == "model") config.model = value;
        else if (key == "key") config.key = value;
        else if (key == "device") config.device = value;
        else if (key == "dictionary") config.dictionary = value;
        else if (key == "min_seconds") config.min_seconds = std::strtod(value.c_str(), nullptr);
        else if (key == "max_seconds") config.max_seconds = std::strtod(value.c_str(), nullptr);
        parser.space();
        if (parser.eat(',')) continue;
        parser.eat('}');
        break;
    }
    return config;
}

namespace {

std::string escape_json(const std::string & value) {
    std::string out;
    out.reserve(value.size() + 8);
    for (const unsigned char c : value) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[7];
                    std::snprintf(buf, sizeof buf, "\\u%04x", (unsigned) c);
                    out += buf;
                } else {
                    out += (char) c;
                }
        }
    }
    return out;
}

std::string format_number(double value) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << value;
    return out.str();
}

}  // namespace

void save_config(const std::string & path, const Config & config) {
    const std::filesystem::path target = std::filesystem::u8path(path);
    const std::filesystem::path temp = std::filesystem::u8path(path + ".tmp");
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("cannot open " + path + " for writing");
        out << "{\n"
            << "  \"model\": \"" << escape_json(config.model) << "\",\n"
            << "  \"key\": \"" << escape_json(config.key) << "\",\n"
            << "  \"device\": \"" << escape_json(config.device) << "\",\n"
            << "  \"min_seconds\": " << format_number(config.min_seconds) << ",\n"
            << "  \"max_seconds\": " << format_number(config.max_seconds) << ",\n"
            << "  \"dictionary\": \"" << escape_json(config.dictionary) << "\"\n"
            << "}\n";
        out.flush();
        if (!out) {
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            throw std::runtime_error("cannot write " + path);
        }
    }
    std::error_code error;
    std::filesystem::rename(temp, target, error);
    if (error) {
        std::error_code rm_error;
        std::filesystem::remove(target, rm_error);
        error.clear();
        std::filesystem::rename(temp, target, error);
        if (error) {
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            throw std::runtime_error("cannot save " + path + ": " + error.message());
        }
    }
}

std::string default_config_text() {
    return "{\n"
           "  \"model\": \"models/parakeet-tdt_ctc-0.6B-ja-Q8_0.gguf\",\n"
           "  \"key\": \"right-shift\",\n"
           "  \"device\": \"auto\",\n"
           "  \"min_seconds\": 0.2,\n"
           "  \"max_seconds\": 30,\n"
           "  \"dictionary\": \"\"\n"
           "}\n";
}
