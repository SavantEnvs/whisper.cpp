// Fuzzes Silero VAD inference and segment extraction with a fixed test VAD model:
// whisper_vad_segments_from_samples (STFT, encoder, LSTM, then segment merging/padding/splitting
// driven by fuzzed whisper_vad_params). Input: 16 bytes of params, then int16 LE PCM (<= 3 s).
#include "whisper.h"
#include "fuzz_common.h"
#include <cmath>

static struct whisper_vad_context * g_vctx;

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    whisper_log_set(fuzz_quiet_log, nullptr);
    struct whisper_vad_context_params p = whisper_vad_default_context_params();
    p.use_gpu = false;
    p.n_threads = 1;
    g_vctx = whisper_vad_init_from_file_with_params(VAD_TEST_MODEL, p);
    if (!g_vctx) __builtin_trap();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    if (size < 16) return -1;
    uint16_t v[8];
    memcpy(v, data, 16);
    struct whisper_vad_params vp = whisper_vad_default_params();
    vp.threshold               = v[0] / 65535.0f;
    vp.min_speech_duration_ms  = v[1];
    vp.min_silence_duration_ms = v[2];
    vp.max_speech_duration_s   = (v[3] == 0xffff) ? INFINITY : v[3] / 100.0f;
    vp.speech_pad_ms           = v[4];
    vp.samples_overlap         = v[5] / 1000.0f;
    std::vector<float> pcm = fuzz_bytes_to_pcm(data + 16, size - 16, 48000);

    struct whisper_vad_segments * segs =
        whisper_vad_segments_from_samples(g_vctx, vp, pcm.data(), (int) pcm.size());
    if (segs) {
        const int n = whisper_vad_segments_n_segments(segs);
        for (int i = 0; i < n; ++i) {
            (void) whisper_vad_segments_get_segment_t0(segs, i);
            (void) whisper_vad_segments_get_segment_t1(segs, i);
        }
        whisper_vad_free_segments(segs);
    }
    return 0;
}
