#pragma once

#include <array>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// The system's default microphone, through miniaudio, for a dictation.

/** The default capture device, started, giving mono 32-bit float samples at the device's own rate. */
class Microphone {
public:
    static constexpr size_t kLevelCount = 32;

    /** Opens and starts the default capture device; one that does not open or start throws. */
    Microphone();
    /** Stops the device. */
    ~Microphone();
    Microphone(const Microphone &) = delete;
    Microphone & operator=(const Microphone &) = delete;

    int rate() const { return rate_; }
    const std::string & name() const { return name_; }
    /** Drops what has been captured, so a dictation holds what follows the key. */
    void clear();
    /** The samples captured since the last clear, waiting up to `wait` while there are none. */
    std::vector<float> take(std::chrono::milliseconds wait);
    /** Normalized audio levels in [0.0, 1.0] for the most recent `count` frames, oldest first. */
    std::vector<float> recent_levels(size_t count = kLevelCount);

private:
    struct Device;

    void captured(const float * samples, size_t n);

    std::unique_ptr<Device> device_;
    int rate_ = 0;
    std::string name_;
    std::mutex mutex_;
    std::condition_variable arrived_;
    std::vector<float> captured_;
    std::array<float, kLevelCount> levels_{};
    size_t level_head_ = 0;
    double bucket_sum_sq_ = 0.0;
    size_t bucket_count_ = 0;
};
