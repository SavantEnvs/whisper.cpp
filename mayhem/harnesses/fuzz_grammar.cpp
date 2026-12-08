// Fuzzes the GBNF grammar path used by whisper-cli --grammar: examples/grammar-parser.cpp
// grammar_parser::parse, then (when it yields a "root" rule) grammar-constrained decoding in
// whisper_full (grammar init, stack advance, token suppression) with a fixed tiny test model.
#include "whisper.h"
#include "grammar-parser.h"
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
    std::string src((const char *) data, size);   // parse() expects a NUL-terminated string
    grammar_parser::parse_state st = grammar_parser::parse(src.c_str());
    if (st.rules.empty()) return 0;
    auto it = st.symbol_ids.find("root");
    if (it == st.symbol_ids.end()) return 0;
    std::vector<const whisper_grammar_element *> rules = st.c_rules();

    static const std::vector<float> pcm = fuzz_fixed_pcm(8000);
    struct whisper_full_params wp = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    wp.n_threads       = 1;
    wp.audio_ctx       = 64;
    wp.no_context      = true;
    wp.print_progress  = false;
    wp.print_realtime  = false;
    wp.temperature_inc = 0.0f;
    wp.language        = "en";
    wp.grammar_rules   = rules.data();
    wp.n_grammar_rules = rules.size();
    wp.i_start_rule    = it->second;
    wp.grammar_penalty = 100.0f;
    if (whisper_full(g_ctx, wp, pcm.data(), (int) pcm.size()) == 0) {
        const int n = whisper_full_n_segments(g_ctx);
        for (int i = 0; i < n; ++i) (void) whisper_full_get_segment_text(g_ctx, i);
    }
    return 0;
}
