#pragma once

#include <string>

#include "models.h"

// A model fetched from Hugging Face with the system's curl, checked by its SHA-256.

/** Downloads `model` into `folder`, and returns the path it wrote; a failure throws std::runtime_error. */
std::string fetch_model(const Fetchable & model, const std::string & folder, const std::string & log_path);

/** The SHA-256 of a file, lowercase hex; a failure throws. */
std::string sha256(const std::string & path);
