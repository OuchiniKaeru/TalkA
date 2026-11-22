#pragma once

#include <string>
#include <vector>

// A WAVE file read as the samples a request takes, for the --file mode.

/** A WAVE file's samples: mono float at `sample_rate`, or the file's own channels when it is not mono. */
struct Wav {
    int sample_rate = 0;
    int channels = 0;
    std::vector<float> samples;
};

/** Reads a 16-, 24- or 32-bit PCM or 32-bit float WAVE file; a format this app does not read throws. */
Wav read_wav(const std::string & path);
