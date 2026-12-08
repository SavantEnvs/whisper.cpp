// Fuzzes the Silero VAD model loader (src/whisper.cpp whisper_vad_init_with_params via the public
// whisper_model_loader callback API) and, when a model loads, runs speech detection on a fixed signal.
#include "whisper.h"
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    whisper_log_set(fuzz_quiet_log, nullptr);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    fuzz_buf_reader r = { data, size, 0 };
    whisper_model_loader loader = { &r, fuzz_buf_read, fuzz_buf_eof, fuzz_buf_close };
    struct whisper_vad_context_params p = whisper_vad_default_context_params();
    p.use_gpu = false;
    p.n_threads = 1;
    struct whisper_vad_context * vctx = whisper_vad_init_with_params(&loader, p);
    if (vctx) {
        static const std::vector<float> pcm = fuzz_fixed_pcm(8000);
        if (whisper_vad_detect_speech(vctx, pcm.data(), (int) pcm.size())) {
            struct whisper_vad_segments * segs = whisper_vad_segments_from_probs(vctx, whisper_vad_default_params());
            if (segs) whisper_vad_free_segments(segs);
        }
        whisper_vad_free(vctx);
    }
    return 0;
}
