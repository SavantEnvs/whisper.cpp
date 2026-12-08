#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# The suite is upstream's ctest suite (tests/CMakeLists.txt) built by build.sh into build-tests/ with
# normal flags, run per test so each is counted. Model-size CLI smoke tests other than the tiny ones are
# left out (they only check the exit status); test-vad-full needs a model upstream does not ship.
B="$SRC/build-tests"
[ -x "$B/bin/whisper-cli" ] && [ -x "$B/bin/test-vad" ] || { echo "build-tests missing: run mayhem/build.sh" >&2; exit 1; }
TESTS=(test-common-utf8 test-whisper-buffer-loader test-whisper-zero-samples test-whisper-lang-detect-abort
       test-vad test-parakeet test-whisper-cli-tiny test-whisper-cli-tiny.en
       test-whisper-cli-bad-audio test-whisper-cli-bad-output)
passed=0 failed=0
for t in "${TESTS[@]}"; do
  if (cd "$B" && ctest --output-on-failure -R "^${t//./\\.}\$" 2>&1 | tee /tmp/ctest-one.log | grep -q "100% tests passed, 0 tests failed out of 1"); then
    passed=$((passed+1)); echo "PASS $t"
  else
    failed=$((failed+1)); echo "FAIL $t"; tail -20 /tmp/ctest-one.log
  fi
done

# Known-answer test: Silero VAD on samples/jfk.wav must find exactly these speech segments.
out=$("$B/bin/whisper-vad-speech-segments" -t 1 -vm "$SRC/models/for-tests-silero-v6.2.0-ggml.bin" \
        -f "$SRC/samples/jfk.wav" 2>/dev/null | grep -E '^(Detected|Speech segment)')
if [ "$out" = "$(cat "$SRC/mayhem/golden/jfk-vad-segments.txt")" ]; then
  passed=$((passed+1)); echo "PASS vad-speech-segments-golden"
else
  failed=$((failed+1)); echo "FAIL vad-speech-segments-golden"; echo "$out"
fi

emit_ctrf "cmake-ctest" "$passed" "$failed" 0
