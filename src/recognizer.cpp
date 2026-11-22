#include "recognizer.h"

#include <stdexcept>
#include <string>

namespace {

std::string failure(const std::string & what, speech_status status) {
    std::string message = what + ": " + speech_status_name(status);
    if (const char * text = speech_last_error()) message += ": " + std::string(text);
    if (const char * option = speech_last_error_option()) message += " (" + std::string(option) + ")";
    return message;
}

}  // namespace

Recognizer::Recognizer(const std::string & path, const std::string & device) {
    speech_load_params * params = nullptr;
    if (const speech_status status = speech_load_params_new(&params); status != SPEECH_OK) throw std::runtime_error(failure("cannot make load parameters", status));
    if (const speech_status status = speech_load_params_set_device(params, device.c_str()); status != SPEECH_OK) {
        speech_load_params_free(params);
        throw std::runtime_error(failure("cannot set the device of " + path, status));
    }
    // The kernels are compiled at the load, so the first dictation does not pay for them.
    if (const speech_status status = speech_load_params_set_warmup(params, 1); status != SPEECH_OK) {
        speech_load_params_free(params);
        throw std::runtime_error(failure("cannot warm up " + path, status));
    }
    speech_model * model = nullptr;
    const speech_status status = speech_model_load(path.c_str(), params, &model);
    speech_load_params_free(params);
    if (status != SPEECH_OK || model == nullptr) throw std::runtime_error(failure("cannot load " + path, status));
    model_ = model;
    speech_model_info * info = nullptr;
    if (const speech_status s = speech_model_get_info(model_, &info); s != SPEECH_OK) {
        speech_model_free(model_);
        model_ = nullptr;
        throw std::runtime_error(failure("cannot read the information of " + path, s));
    }
    sample_rate_ = speech_model_info_sample_rate(info);
    device_ = speech_model_info_device(info);
    speech_model_info_free(info);
}

Recognizer::~Recognizer() {
    speech_model_free(model_);
}

std::string Recognizer::transcribe(const std::vector<float> & samples, int rate) {
    if (samples.empty()) return "";
    speech_request * request = nullptr;
    if (const speech_status status = speech_request_new(model_, &request); status != SPEECH_OK) {
        throw std::runtime_error(failure("cannot make a request", status));
    }
    speech_status status = speech_request_set_audio(request, samples.data(), samples.size(), rate);
    if (status == SPEECH_OK) status = speech_transcribe(request);
    const speech_result * result = status == SPEECH_OK ? speech_request_result(request) : nullptr;
    std::string text;
    if (result != nullptr && speech_result_text(result) != nullptr) text = speech_result_text(result);
    speech_request_free(request);
    if (status != SPEECH_OK && status != SPEECH_CANCELLED) throw std::runtime_error(failure("cannot transcribe", status));
    return text;
}
