#!/usr/bin/env bash
#
# mayhem/build.sh — build whisper.cpp's fuzz harnesses (sanitized, libFuzzer + standalone) and the
# upstream test suite (normal flags). Runs in the commit image as `mayhem` in /mayhem; re-runnable and
# offline (ggml is vendored in ggml/, no fetches).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# Common CMake options: static libs, portable CPU code (no -march=native), no OpenMP threads, no GPU.
COMMON_OPTS=(-DBUILD_SHARED_LIBS=OFF -DGGML_NATIVE=OFF -DGGML_OPENMP=OFF -DWHISPER_BUILD_SERVER=OFF
             -DWHISPER_SDL2=OFF -DWHISPER_CURL=OFF -DWHISPER_ALL_WARNINGS=OFF)

# UBSan's `function` check is relaxed (only it): ggml-cpu calls its type-specific vec_dot kernels
# (e.g. ggml_vec_dot_f16_f32, declared with typed pointer params) through one generic
# `void (*)(int, float *, size_t, const void *, ...)` table pointer on every matmul, so it fires on every
# inference before any input-dependent code runs. ASan and the rest of UBSan stay on and halting.
[ -z "$SANITIZER_FLAGS" ] || SANITIZER_FLAGS="$SANITIZER_FLAGS -fno-sanitize=function"

# 1) The project itself, instrumented (ASan+UBSan + SanCov) with DWARF-3: libwhisper, libparakeet,
#    libcommon (audio decoding, grammar parser) and ggml.
FUZZ_CFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link"
cmake -S . -B build-fuzz -DCMAKE_BUILD_TYPE=RelWithDebInfo "${COMMON_OPTS[@]}" \
      -DWHISPER_BUILD_TESTS=OFF -DWHISPER_BUILD_EXAMPLES=ON \
      -DCMAKE_C_FLAGS="$FUZZ_CFLAGS" -DCMAKE_CXX_FLAGS="$FUZZ_CFLAGS" \
      -DCMAKE_C_FLAGS_RELWITHDEBINFO="-O1" -DCMAKE_CXX_FLAGS_RELWITHDEBINFO="-O1"
cmake --build build-fuzz -j"$MAYHEM_JOBS" --target common whisper parakeet

LIBS=(build-fuzz/examples/libcommon.a build-fuzz/src/libwhisper.a build-fuzz/src/libparakeet.a
      build-fuzz/ggml/src/libggml.a build-fuzz/ggml/src/libggml-cpu.a build-fuzz/ggml/src/libggml-base.a)
for l in "${LIBS[@]}"; do [ -f "$l" ] || { echo "missing $l" >&2; exit 1; }; done
INCS=(-Iinclude -Iggml/include -Iexamples -Imayhem/harnesses)
DEFS=(-DWHISPER_TEST_MODEL="\"$SRC/models/for-tests-ggml-tiny.bin\""
      -DVAD_TEST_MODEL="\"$SRC/models/for-tests-silero-v6.2.0-ggml.bin\""
      -DPARAKEET_TEST_MODEL="\"$SRC/models/for-tests-ggml-parakeet-tdt.bin\"")

# 2) Each harness twice: libFuzzer binary + run-once standalone reproducer. LeakSanitizer is turned
#    off at build time via mayhem/lsan_off.cc (leaks are not this fleet's bug class).
OUT=build-fuzz/bin
mkdir -p "$OUT"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o build-fuzz/lsan_off.o
$CC  $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build-fuzz/standalone_main.o
HARNESSES=(fuzz_whisper_model fuzz_audio fuzz_vad_model fuzz_parakeet_model fuzz_whisper_full
           fuzz_grammar fuzz_tokenize fuzz_vad_segments fuzz_parakeet_full fuzz_quantize)
for h in "${HARNESSES[@]}"; do
  $CXX -std=c++17 $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link "${INCS[@]}" "${DEFS[@]}" \
       -c "mayhem/harnesses/$h.cpp" -o "build-fuzz/$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "build-fuzz/$h.o" build-fuzz/lsan_off.o \
       "${LIBS[@]}" -lpthread -ldl -lm -o "$OUT/$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link "build-fuzz/$h.o" build-fuzz/standalone_main.o \
       build-fuzz/lsan_off.o "${LIBS[@]}" -lpthread -ldl -lm -o "$OUT/$h-standalone"
done

# 3) The upstream test suite with the project's NORMAL flags (no sanitizers). An empty build type keeps
#    asserts live in the tests (Release would add -DNDEBUG).
cmake -S . -B build-tests -DCMAKE_BUILD_TYPE= "${COMMON_OPTS[@]}" \
      -DWHISPER_BUILD_TESTS=ON -DWHISPER_BUILD_EXAMPLES=ON \
      -DCMAKE_C_FLAGS="-O2 $COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="-O2 $COVERAGE_FLAGS" \
      -DCMAKE_EXE_LINKER_FLAGS="$COVERAGE_FLAGS"
cmake --build build-tests -j"$MAYHEM_JOBS" --target whisper-cli whisper-vad-speech-segments \
      test-common-utf8 test-whisper-buffer-loader test-whisper-zero-samples \
      test-whisper-lang-detect-abort test-vad test-parakeet
