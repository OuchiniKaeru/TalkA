#include "models.h"

#include <string>
#include <vector>

namespace {

const std::vector<Fetchable> kModels = {
    {"haas-ja-v1.5", "q8_0", "sakasegawa/Haas-ja-v1.5-GGUF", "ddee7137f2df76c246607664c136d2a29aba30a2",
     "Haas-629M-ja-v1.5-Q8_0.gguf", "33e969d6609e7f511b2bdadbbe32630ce86ec68f179c9d8ee51639d07aea294b", 683840800},
    {"haas-ja-v1.5", "f16", "sakasegawa/Haas-ja-v1.5-GGUF", "ddee7137f2df76c246607664c136d2a29aba30a2",
     "Haas-629M-ja-v1.5-F16.gguf", "e3adf01d1a4619926c7c6c05f0dcee2d8eed9019a18b732becb9033784c33661", 1260588160},
    {"haas-ja-v1.5", "q6_k", "sakasegawa/Haas-ja-v1.5-GGUF", "ddee7137f2df76c246607664c136d2a29aba30a2",
     "Haas-629M-ja-v1.5-Q6_K.gguf", "46d3563d5903d2fde20454fd3d61c630a9a45c5e682636fd55738da96c2dfca2", 536358176},
    {"haas-ja-v1.5", "q5_k", "sakasegawa/Haas-ja-v1.5-GGUF", "ddee7137f2df76c246607664c136d2a29aba30a2",
     "Haas-629M-ja-v1.5-Q5_K.gguf", "dcf8e22a351ea156bb48109c22c36e8f1b8c35c5669c5a3841679286b47e457d", 455480608},
    {"haas-ja-v1.5", "q4_k", "sakasegawa/Haas-ja-v1.5-GGUF", "ddee7137f2df76c246607664c136d2a29aba30a2",
     "Haas-629M-ja-v1.5-Q4_K.gguf", "7b3070e07c37450d1d66a9bf90d7edb7d753e653aa2f40038f57bb9fed594daf", 379360544},

    {"qwen3-asr-0.6b", "q8_0", "sakasegawa/Qwen3-ASR-0.6B-GGUF", "ee78f8709547f39bea3b924a16c72403826cac92",
     "Qwen3-ASR-0.6B-Q8_0.gguf", "416e10c15b4a3d9002bd337d18fc450233fdf68502b6e10d1379d2789838afd0", 841502336},
    {"qwen3-asr-0.6b", "q6_k", "sakasegawa/Qwen3-ASR-0.6B-GGUF", "ee78f8709547f39bea3b924a16c72403826cac92",
     "Qwen3-ASR-0.6B-Q6_K.gguf", "8bd6c92f19ef50e65b1f489d2427bc611d122eaf967ccc7f1b7e8f8996112a79", 681496704},
    {"qwen3-asr-0.6b", "q5_k", "sakasegawa/Qwen3-ASR-0.6B-GGUF", "ee78f8709547f39bea3b924a16c72403826cac92",
     "Qwen3-ASR-0.6B-Q5_K.gguf", "bb75c2612468e1940753a605ab81655d2a139e1a926a9ca721e7f3079787ca90", 593751680},
    {"qwen3-asr-0.6b", "q4_k", "sakasegawa/Qwen3-ASR-0.6B-GGUF", "ee78f8709547f39bea3b924a16c72403826cac92",
     "Qwen3-ASR-0.6B-Q4_K.gguf", "981c7842de271f53684ff83362c4c9a2d84394d4d7acadabddaa1d3a7b51c0fa", 511168128},

    {"reazonspeech-v2", "q8_0", "sakasegawa/reazonspeech-nemo-v2-GGUF", "ed04d9ee2cd156414982a7c0f6123c6fd1093904",
     "reazonspeech-nemo-619M-v2-Q8_0.gguf", "944411cb740938f858c939aa1d42f7eb4bb884fc350d9daae8b7e724853e54a3", 660910656},
    {"reazonspeech-v2", "f16", "sakasegawa/reazonspeech-nemo-v2-GGUF", "ed04d9ee2cd156414982a7c0f6123c6fd1093904",
     "reazonspeech-nemo-619M-v2-F16.gguf", "1492147d7d18fbb0503db2cbbb05df4932cb3451e391524c6a2411632e4823bf", 1240465696},
    {"reazonspeech-v2", "q6_k", "sakasegawa/reazonspeech-nemo-v2-GGUF", "ed04d9ee2cd156414982a7c0f6123c6fd1093904",
     "reazonspeech-nemo-619M-v2-Q6_K.gguf", "05e02062233afc6aeb8228624050d93e124b0f8b02185ee6c8923d28c8dac13c", 513808960},
    {"reazonspeech-v2", "q5_k", "sakasegawa/reazonspeech-nemo-v2-GGUF", "ed04d9ee2cd156414982a7c0f6123c6fd1093904",
     "reazonspeech-nemo-619M-v2-Q5_K.gguf", "a5d2518d263c36802f2aa8caf87952fdcc22e7c557e1891bacf15ceb8d72fece", 433140288},
    {"reazonspeech-v2", "q4_k", "sakasegawa/reazonspeech-nemo-v2-GGUF", "ed04d9ee2cd156414982a7c0f6123c6fd1093904",
     "reazonspeech-nemo-619M-v2-Q4_K.gguf", "d761f6b65572a0ec46db04f3f9cc829d25084608bcdcb86bc2aae4b95e4bb4c9", 357216832},

    {"parakeet-tdt_ctc-0.6b-ja", "q8_0", "sakasegawa/parakeet-tdt_ctc-0.6b-ja-GGUF",
     "f7cb5387e1e76385456b7a792054565ecf177417", "parakeet-tdt_ctc-0.6B-ja-Q8_0.gguf",
     "6ff90c5240f0778dfb44816916eb3c8e634645e120170d6ae43c0f50a11d79d0", 661012416},
    {"parakeet-tdt_ctc-0.6b-ja", "f16", "sakasegawa/parakeet-tdt_ctc-0.6b-ja-GGUF",
     "f7cb5387e1e76385456b7a792054565ecf177417", "parakeet-tdt_ctc-0.6B-ja-F16.gguf",
     "71ddc10381a9d3b59e18fbc51422059293f1268676b1ca62adb45b791df05497", 1240656832},
    {"parakeet-tdt_ctc-0.6b-ja", "q6_k", "sakasegawa/parakeet-tdt_ctc-0.6b-ja-GGUF",
     "f7cb5387e1e76385456b7a792054565ecf177417", "parakeet-tdt_ctc-0.6B-ja-Q6_K.gguf",
     "98cf616f93bc46076174b02050d108a2774e45497aa79cdf2d57b0706af8edbf", 513910720},
    {"parakeet-tdt_ctc-0.6b-ja", "q5_k", "sakasegawa/parakeet-tdt_ctc-0.6b-ja-GGUF",
     "f7cb5387e1e76385456b7a792054565ecf177417", "parakeet-tdt_ctc-0.6B-ja-Q5_K.gguf",
     "3c2d57243a4ccd0013596edf8d3201aeff6446d22229330adca70f6ba2c6071a", 433242048},
    {"parakeet-tdt_ctc-0.6b-ja", "q4_k", "sakasegawa/parakeet-tdt_ctc-0.6b-ja-GGUF",
     "f7cb5387e1e76385456b7a792054565ecf177417", "parakeet-tdt_ctc-0.6B-ja-Q4_K.gguf",
     "3eb2e75ccef3169d54f8a256ff593c73b3302b33ae4a3accbae10fee0dc8c800", 357318592},
};

const Fetchable * find(const std::string & name, const std::string & type) {
    for (const Fetchable & model : kModels) {
        if (name != model.name) continue;
        if (!type.empty()) {
            if (type == model.type) return &model;
        } else if (std::string(model.type) == "q8_0") {
            return &model;
        }
    }
    return nullptr;
}

}  // namespace

const Fetchable * find_fetchable(const std::string & name, const std::string & type) {
    return find(name, type);
}

const Fetchable * find_fetchable_by_file(const std::string & file) {
    for (const Fetchable & model : kModels) {
        if (file == model.file) return &model;
    }
    return nullptr;
}

std::string fetchable_names() {
    std::string names;
    std::string last;
    for (const Fetchable & model : kModels) {
        if (model.name == last) continue;
        last = model.name;
        if (!names.empty()) names += ", ";
        names += model.name;
    }
    return names;
}
