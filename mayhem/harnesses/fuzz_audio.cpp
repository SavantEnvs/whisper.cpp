// Fuzzes the audio decoding used by whisper-cli / whisper-server on uploaded audio
// (examples/common-whisper.cpp read_audio_data over a memory buffer: miniaudio's WAV/FLAC/MP3
// decoders and stb_vorbis, plus resampling to 16 kHz).
#include "common-whisper.h"
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    if (size < 1) return 0;
    const bool stereo = data[0] & 1;
    std::vector<float> pcm;
    std::vector<std::vector<float>> pcms;
    read_audio_data((const char *) data + 1, size - 1, pcm, pcms, stereo);
    return 0;
}
