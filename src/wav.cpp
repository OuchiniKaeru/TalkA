#include "wav.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr uint16_t kFormatPcm = 1, kFormatFloat = 3, kFormatExtensible = 0xFFFE;

uint16_t u16(const uint8_t * p) { return (uint16_t) (p[0] | p[1] << 8); }
uint32_t u32(const uint8_t * p) {
    return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

}  // namespace

Wav read_wav(const std::string & path) {
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + path + "; check the path and that the file can be read");
    const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const auto * data = reinterpret_cast<const uint8_t *>(bytes.data());
    const size_t size = bytes.size();
    if (size < 12 || std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0) {
        throw std::runtime_error(path + " is not a WAVE file");
    }
    uint16_t format = 0, bits = 0;
    Wav wav;
    const uint8_t * samples = nullptr;
    size_t sample_bytes = 0;
    for (size_t at = 12; at + 8 <= size;) {
        const uint8_t * chunk = data + at;
        const size_t chunk_size = u32(chunk + 4);
        if (at + 8 + chunk_size > size) throw std::runtime_error(path + " ends inside a chunk");
        if (std::memcmp(chunk, "fmt ", 4) == 0 && chunk_size >= 16) {
            format = u16(chunk + 8);
            wav.channels = u16(chunk + 10);
            wav.sample_rate = (int) u32(chunk + 12);
            bits = u16(chunk + 22);
            if (format == kFormatExtensible && chunk_size >= 40) format = u16(chunk + 32);
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            samples = chunk + 8;
            sample_bytes = chunk_size;
        }
        at += 8 + chunk_size + (chunk_size & 1);
    }
    if (samples == nullptr || wav.channels == 0) throw std::runtime_error(path + " has no format or no data");
    const bool pcm = format == kFormatPcm && (bits == 16 || bits == 24 || bits == 32);
    const bool ieee = format == kFormatFloat && bits == 32;
    if (!pcm && !ieee) {
        throw std::runtime_error(path + " is neither 16-, 24- or 32-bit PCM nor 32-bit float WAVE (format " +
                                 std::to_string(format) + ", " + std::to_string(bits) + " bits)");
    }
    const size_t width = bits / 8, n = sample_bytes / width;
    wav.samples.resize(n);
    for (size_t i = 0; i < n; i++) {
        const uint8_t * p = samples + i * width;
        if (ieee) {
            std::memcpy(&wav.samples[i], p, 4);
            if (!std::isfinite(wav.samples[i])) throw std::runtime_error(path + " holds a sample that is not a finite number");
        } else if (bits == 16) {
            wav.samples[i] = (float) (int16_t) u16(p) / 32768.0f;
        } else if (bits == 24) {
            const int32_t v = (int32_t) ((uint32_t) p[0] << 8 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 24) >> 8;
            wav.samples[i] = (float) v / 8388608.0f;
        } else {
            wav.samples[i] = (float) ((double) (int32_t) u32(p) / 2147483648.0);
        }
    }
    return wav;
}
