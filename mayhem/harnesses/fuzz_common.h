// Shared helpers for the whisper.cpp fuzz harnesses (mayhem integration).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#include "ggml.h"

// Logging is a pure side effect (stderr); silence it so exec speed is not dominated by printing.
static void fuzz_quiet_log(enum ggml_log_level, const char *, void *) {}

// Fixed, deterministic 16 kHz test signal (a chirp-ish tone) used where the fuzzed input is the
// model or a parameter set, not the audio.
static std::vector<float> fuzz_fixed_pcm(int n) {
    std::vector<float> pcm(n);
    for (int i = 0; i < n; ++i) {
        pcm[i] = 0.3f * (float)((i * 37 % 200) - 100) / 100.0f;
    }
    return pcm;
}

// int16 little-endian bytes -> float PCM in [-1, 1), at most max_samples.
static std::vector<float> fuzz_bytes_to_pcm(const uint8_t * data, size_t size, size_t max_samples) {
    size_t n = size / 2;
    if (n > max_samples) n = max_samples;
    std::vector<float> pcm(n);
    for (size_t i = 0; i < n; ++i) {
        int16_t s;
        memcpy(&s, data + 2 * i, 2);
        pcm[i] = (float)s / 32768.0f;
    }
    return pcm;
}

// Memory-backed whisper_model_loader (the callback form of the public loader API).
struct fuzz_buf_reader {
    const uint8_t * data;
    size_t size;
    size_t pos;
};
static size_t fuzz_buf_read(void * ctx, void * out, size_t n) {
    fuzz_buf_reader * r = (fuzz_buf_reader *) ctx;
    size_t avail = r->size - r->pos;
    if (n > avail) n = avail;
    memcpy(out, r->data + r->pos, n);
    r->pos += n;
    return n;
}
static bool fuzz_buf_eof(void * ctx) {
    fuzz_buf_reader * r = (fuzz_buf_reader *) ctx;
    return r->pos >= r->size;
}
static void fuzz_buf_close(void *) {}
