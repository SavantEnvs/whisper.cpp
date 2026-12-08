// Fuzzes whisper-quantize (examples/quantize/quantize.cpp + examples/common-ggml.cpp): the second,
// independent parser of the whisper ggml model format (header/hparams/mel filters/vocab copy, per-tensor
// dims/ftype parsing) and ggml_quantize_chunk. quantize.cpp keeps its logic in a file-static function
// beside main(), so the tool's own main() is compiled in under another name and driven exactly as the CLI
// is: `whisper-quantize <in> <out> <type>`. Input: 1 byte selecting the type, then the model file.
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#define main quantize_main
#include "../../examples/quantize/quantize.cpp"
#undef main

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size) {
    if (size < 1) return -1;
    static const char * types[] = { "q4_0", "q4_1", "q5_0", "q5_1", "q8_0" };
    const char * type = types[data[0] % 5];

    const char * tmp = getenv("TMPDIR");
    std::string dir = (tmp && *tmp) ? tmp : "/tmp";
    std::string in = dir + "/fuzzq-in-XXXXXX", out = dir + "/fuzzq-out-XXXXXX";
    int fi = mkstemp(&in[0]);
    if (fi < 0) return 0;
    int fo = mkstemp(&out[0]);
    if (fo < 0) { close(fi); unlink(in.c_str()); return 0; }
    close(fo);
    size_t off = 1;
    while (off < size) {
        ssize_t w = write(fi, data + off, size - off);
        if (w <= 0) break;
        off += (size_t) w;
    }
    close(fi);

    char a0[] = "whisper-quantize";
    std::vector<char *> argv = { a0, &in[0], &out[0], const_cast<char *>(type), nullptr };
    (void) quantize_main(4, argv.data());

    unlink(in.c_str());
    unlink(out.c_str());
    return 0;
}
