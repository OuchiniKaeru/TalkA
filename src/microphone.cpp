#include "microphone.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "miniaudio.h"

struct Microphone::Device {
    ma_device device;
};

namespace {

std::runtime_error microphone_failure(const std::string & what, ma_result result) {
    return std::runtime_error("cannot " + what + " the default microphone: " + ma_result_description(result) +
                              "; check that one is connected and turned on");
}

}  // namespace

Microphone::Microphone() : device_(new Device) {
    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_f32;
    config.capture.channels = 1;
    // The device's own rate, which the library resamples as it does a file's, rather than miniaudio's resampler.
    config.sampleRate = 0;
    config.pUserData = this;
    config.dataCallback = [](ma_device * device, void *, const void * input, ma_uint32 frames) {
        static_cast<Microphone *>(device->pUserData)->captured(static_cast<const float *>(input), frames);
    };
    if (const ma_result r = ma_device_init(nullptr, &config, &device_->device); r != MA_SUCCESS) throw microphone_failure("open", r);
    rate_ = (int) device_->device.sampleRate;
    char name[MA_MAX_DEVICE_NAME_LENGTH + 1] = {0};
    ma_device_get_name(&device_->device, ma_device_type_capture, name, sizeof name, nullptr);
    name_ = name;
    if (const ma_result r = ma_device_start(&device_->device); r != MA_SUCCESS) {
        ma_device_uninit(&device_->device);
        throw microphone_failure("start", r);
    }
}

Microphone::~Microphone() {
    ma_device_uninit(&device_->device);
}

void Microphone::captured(const float * samples, size_t n) {
    if (samples == nullptr || n == 0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    captured_.insert(captured_.end(), samples, samples + n);
    const size_t window = std::max<size_t>(1, (size_t) rate_ / 40);
    for (size_t i = 0; i < n; i++) {
        const double s = (double) samples[i];
        bucket_sum_sq_ += s * s;
        bucket_count_++;
        if (bucket_count_ >= window) {
            const float rms = (float) std::sqrt(bucket_sum_sq_ / (double) bucket_count_);
            const float db = 20.0f * std::log10(std::max(rms, 1e-5f));
            const float norm = std::clamp((db + 55.0f) / 49.0f, 0.0f, 1.0f);
            levels_[level_head_] = norm;
            level_head_ = (level_head_ + 1) % kLevelCount;
            bucket_sum_sq_ = 0.0;
            bucket_count_ = 0;
        }
    }
    arrived_.notify_all();
}

void Microphone::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    captured_.clear();
    levels_.fill(0.0f);
    level_head_ = 0;
    bucket_sum_sq_ = 0.0;
    bucket_count_ = 0;
}

std::vector<float> Microphone::take(std::chrono::milliseconds wait) {
    std::vector<float> out;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        arrived_.wait_for(lock, wait, [this] { return !captured_.empty(); });
        out.swap(captured_);
    }
    return out;
}

std::vector<float> Microphone::recent_levels(size_t count) {
    std::lock_guard<std::mutex> lock(mutex_);
    const size_t n = std::min(count, kLevelCount);
    std::vector<float> out(n, 0.0f);
    const size_t start = (level_head_ + kLevelCount - n) % kLevelCount;
    for (size_t i = 0; i < n; i++) {
        out[i] = levels_[(start + i) % kLevelCount];
    }
    return out;
}
