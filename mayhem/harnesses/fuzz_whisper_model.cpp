// Fuzzes the whisper ggml model loader (src/whisper.cpp whisper_model_load: magic, hparams, mel
// filters, vocab, tensor table) and state init through the public whisper_init_from_buffer_with_params.
#include "whisper.h"
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    whisper_log_set(fuzz_quiet_log, nullptr);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    // The API takes a non-const buffer; give it a private copy.
    std::vector<uint8_t> buf(data, data + size);
    struct whisper_context_params cparams = whisper_context_default_params();
    cparams.use_gpu = false;
    struct whisper_context * ctx = whisper_init_from_buffer_with_params(buf.data(), buf.size(), cparams);
    if (ctx) {
        // touch the parsed vocab/hparams through the public accessors
        const int n_vocab = whisper_n_vocab(ctx);
        for (int i = 0; i < n_vocab && i < 64; ++i) {
            (void) whisper_token_to_str(ctx, i);
        }
        (void) whisper_is_multilingual(ctx);
        whisper_free(ctx);
    }
    return 0;
}
