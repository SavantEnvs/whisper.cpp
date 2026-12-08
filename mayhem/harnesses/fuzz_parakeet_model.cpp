// Fuzzes the parakeet ggml model loader (src/parakeet.cpp parakeet_model_load: hparams, vocab,
// tensors) through parakeet_init_from_buffer_with_params, then runs parakeet_full on a fixed signal.
#include "parakeet.h"
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    parakeet_log_set(fuzz_quiet_log, nullptr);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    std::vector<uint8_t> buf(data, data + size);
    struct parakeet_context_params cparams = parakeet_context_default_params();
    cparams.use_gpu = false;
    struct parakeet_context * ctx = parakeet_init_from_buffer_with_params(buf.data(), buf.size(), cparams);
    if (ctx) {
        static const std::vector<float> pcm = fuzz_fixed_pcm(8000);
        struct parakeet_full_params fp = parakeet_full_default_params(PARAKEET_SAMPLING_GREEDY);
        fp.n_threads = 1;
        fp.no_context = true;
        if (parakeet_full(ctx, fp, pcm.data(), (int) pcm.size()) == 0) {
            const int n = parakeet_full_n_segments(ctx);
            for (int i = 0; i < n; ++i) (void) parakeet_full_get_segment_text(ctx, i);
        }
        parakeet_free(ctx);
    }
    return 0;
}
