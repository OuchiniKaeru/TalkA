#pragma once

#include <string>
#include <vector>

#include "speech.h"

// A recognition model held for the app's life, transcribing one buffer of audio at a time.

/** A loaded recognition model; the constructor throws std::runtime_error naming the failure. */
class Recognizer {
public:
    /** Loads the model file at `path` on `device` ("auto", "gpu", "cpu" or a device's name). */
    Recognizer(const std::string & path, const std::string & device);
    ~Recognizer();
    Recognizer(const Recognizer &) = delete;
    Recognizer & operator=(const Recognizer &) = delete;

    /** The text of `samples` at `rate`, or "" when the model heard none; a failure throws. */
    std::string transcribe(const std::vector<float> & samples, int rate);
    /** The model's sample rate. */
    int sample_rate() const { return sample_rate_; }
    /** The device the model runs on, as the library names it. */
    std::string device_name() const { return device_; }

private:
    speech_model * model_ = nullptr;
    int sample_rate_ = 0;
    std::string device_;
};
