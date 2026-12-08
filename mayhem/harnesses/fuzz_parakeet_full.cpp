// Fuzzes parakeet_full on fuzzed PCM with the fixed parakeet test model: mel frontend, conformer
// encoder, TDT decode loop and segment/token accessors. Input: int16 LE PCM (<= 5 s of 16 kHz).
#include "parakeet.h"
#include "fuzz_common.h"

static struct parakeet_context * g_ctx;

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    parakeet_log_set(fuzz_quiet_log, nullptr);
    struct parakeet_context_params cparams = parakeet_context_default_params();
    cparams.use_gpu = false;
    g_ctx = parakeet_init_from_file_with_params(PARAKEET_TEST_MODEL, cparams);
    if (!g_ctx) __builtin_trap();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    // The input is int16 PCM; fewer than 2 bytes holds no sample at all. (parakeet_full with
    // n_samples == 0 trips an assert in parakeet_encode_internal; reported, not fuzzed every exec.)
    if (size < 2) return -1;
    std::vector<float> pcm = fuzz_bytes_to_pcm(data, size, 80000);
    struct parakeet_full_params fp = parakeet_full_default_params(PARAKEET_SAMPLING_GREEDY);
    fp.n_threads  = 1;
    fp.no_context = true;
    if (parakeet_full(g_ctx, fp, pcm.data(), (int) pcm.size()) == 0) {
        const int n = parakeet_full_n_segments(g_ctx);
        for (int i = 0; i < n; ++i) {
            (void) parakeet_full_get_segment_text(g_ctx, i);
            const int nt = parakeet_full_n_tokens(g_ctx, i);
            for (int j = 0; j < nt; ++j) {
                (void) parakeet_full_get_token_text(g_ctx, i, j);
                (void) parakeet_full_get_token_id(g_ctx, i, j);
            }
        }
    }
    return 0;
}
