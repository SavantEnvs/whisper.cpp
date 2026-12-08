// Fuzzes whisper_full on fuzzed PCM with a fixed tiny test model: mel spectrogram, encoder/decoder
// graphs, sampling (greedy/beam), timestamp + segment logic, token timestamps, max_len/word split.
// Input: 4 bytes of option bits, then int16 LE PCM (capped at 1 s of 16 kHz audio).
#include "whisper.h"
#include "fuzz_common.h"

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
    if (size < 4) return -1;
    const uint8_t f0 = data[0], f1 = data[1], f2 = data[2], f3 = data[3];
    std::vector<float> pcm = fuzz_bytes_to_pcm(data + 4, size - 4, 16000);

    struct whisper_full_params wp = whisper_full_default_params(
        (f0 & 1) ? WHISPER_SAMPLING_BEAM_SEARCH : WHISPER_SAMPLING_GREEDY);
    wp.n_threads        = 1;
    wp.audio_ctx        = 64;            // keep the encoder small: exec speed
    wp.no_context       = true;          // no carry-over between inputs
    wp.print_progress   = false;
    wp.print_realtime   = false;
    wp.print_timestamps = false;
    wp.print_special    = false;
    wp.no_timestamps    = f0 & 2;
    wp.single_segment   = f0 & 4;
    wp.token_timestamps = f0 & 8;
    wp.split_on_word    = f0 & 16;
    wp.suppress_blank   = f0 & 32;
    wp.detect_language  = f0 & 64;
    wp.language         = (f0 & 128) ? "auto" : "en";
    wp.max_len          = f1 & 0x3f;
    wp.max_tokens       = f2 & 0x1f;
    wp.temperature_inc  = (f3 & 1) ? 0.4f : 0.0f;
    wp.beam_search.beam_size = 1 + (f3 >> 1 & 3);
    wp.greedy.best_of        = 1 + (f3 >> 3 & 3);

    if (whisper_full(g_ctx, wp, pcm.data(), (int) pcm.size()) == 0) {
        const int n = whisper_full_n_segments(g_ctx);
        for (int i = 0; i < n; ++i) {
            (void) whisper_full_get_segment_text(g_ctx, i);
            (void) whisper_full_get_segment_t0(g_ctx, i);
            (void) whisper_full_get_segment_t1(g_ctx, i);
            const int nt = whisper_full_n_tokens(g_ctx, i);
            for (int j = 0; j < nt; ++j) {
                (void) whisper_full_get_token_text(g_ctx, i, j);
                (void) whisper_full_get_token_data(g_ctx, i, j);
            }
        }
    }
    return 0;
}
