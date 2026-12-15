#!/usr/bin/env bash
# mayhem/test.sh — run the known-answer self-test (mayhem/test/pd_selftest.c, built by build.sh
# against a normally-built libpd). Each test opens a patch through libpd, sends messages and diffs
# what the patch prints against the expected values (expr, list store, soundfiler on doc/sound,
# OSC/FUDI round trip, text define, DSP).
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
cd "$SRC"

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

EXPECTED=6
runner=build-test/pd_selftest
if [ ! -x "$runner" ]; then
  echo "missing $runner — run mayhem/build.sh first" >&2
  emit_ctrf pd-selftest 0 "$EXPECTED"; exit 1
fi
log=$("$runner" "$SRC" 2>&1); rc=$?
echo "$log"
passed=$(grep -c '^PASS ' <<<"$log" || true)
failed=$(grep -c '^FAIL ' <<<"$log" || true)
# a test that never reported (crash, no-op binary) counts as failed
missing=$(( EXPECTED - passed - failed ))
[ "$missing" -gt 0 ] && failed=$(( failed + missing ))
[ "$rc" -ne 0 ] && [ "$failed" -eq 0 ] && failed=1
emit_ctrf pd-selftest "$passed" "$failed"
