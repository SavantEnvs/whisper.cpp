// Fuzzes whisper's text inputs with a fixed tiny test model: the BPE tokenizer (whisper_tokenize,
// whisper_token_count), language lookup (whisper_lang_id), and, when the first byte asks for it,
// initial-prompt handling in whisper_full on a short fixed signal.
#include "whisper.h"
#include "fuzz_common.h"
#include <string>

static struct whisper_context * g_ctx;

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    whisper_log_set(fuzz_quiet_log, nullptr);
    struct whisper_context_params cparams = whisper_context_default_params();
    cparams.use_gpu = false;
    g_ctx = whisper_init_from_file_with_params(WHISPER_TEST_MODEL, cparams);
    if (!g_ctx) __builtin_trap();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    if (size < 1) return -1;
    const uint8_t flags = data[0];
    std::string text((const char *) data + 1, size - 1);   // NUL-terminated copy

    (void) whisper_lang_id(text.c_str());
    (void) whisper_token_count(g_ctx, text.c_str());
    std::vector<whisper_token> toks(flags & 1 ? 4 : 1024);
    int n = whisper_tokenize(g_ctx, text.c_str(), toks.data(), (int) toks.size());
    for (int i = 0; i < n; ++i) (void) whisper_token_to_str(g_ctx, toks[i]);

    if (flags & 2) {
        static const std::vector<float> pcm = fuzz_fixed_pcm(4800);
        struct whisper_full_params wp = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
        wp.n_threads            = 1;
        wp.audio_ctx            = 64;
        wp.no_context           = true;
        wp.print_progress       = false;
        wp.print_realtime       = false;
        wp.temperature_inc      = 0.0f;
        wp.language             = "en";
        wp.initial_prompt       = text.c_str();
        wp.carry_initial_prompt = flags & 4;
        (void) whisper_full(g_ctx, wp, pcm.data(), (int) pcm.size());
    }
    return 0;
}
