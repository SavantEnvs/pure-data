#!/usr/bin/env bash
# mayhem/build.sh — build Pure Data's embeddable library (libpd, the whole Pd core plus the
# extra/ externals, from libpd/Makefile) twice: sanitized + SanCov for the fuzz harnesses, and with
# normal flags for the functional self-test that mayhem/test.sh runs. Air-gapped: no fetches.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# UBSan checks relaxed because they fire on idiomatic Pd code that nearly every valid input reaches
# (ASan and the rest of UBSan stay on and halting):
#  - function: every method is dispatched through a generic function pointer cast from its real
#    prototype (m_class.c pd_typedmess/class_addmethod) — fires on the first object created.
#  - signed-integer-overflow: deliberate wrapping LCGs in noise~/random (d_osc.c, x_misc.c).
#  - shift: byte-swapping of header fields (d_soundfile.c) shifts a byte into the sign bit.
#  - float-cast-overflow: DSP/control code converts floats to int/char/long without range checks
#    (fudiparse on any byte > 127, expr, table indexing) by design.
#  - alignment: aiff_getsamplerate reads a uint32 from a char buffer at offset 2 for every AIFF file.
FUZZ_CFLAGS="$SANITIZER_FLAGS -fno-sanitize=function,signed-integer-overflow,shift,float-cast-overflow,alignment $DEBUG_FLAGS"

# 1) Sanitized + coverage-instrumented libpd. The Makefile builds objects in its cwd and finds the
#    sources through VPATH=../src, so the build dir sits beside src/ (its *.o / lib*.a outputs are
#    gitignored by upstream's .gitignore). CODECFLAGS replaces upstream's -O3 -ffast-math.
mkdir -p build-fuzz
make -C build-fuzz -f ../libpd/Makefile -j"$MAYHEM_JOBS" libpd.a \
    CC="$CC" CODECFLAGS="-O1 -fPIC $FUZZ_CFLAGS -fsanitize=fuzzer-no-link"

$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o build-fuzz/lsan_off.o
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build-fuzz/standalone_main.o

# Per-input reset of Pd's process-wide settings; it reads libpd internals (STUFF, s_stuff.h), so it
# is compiled with libpd's own preprocessor flags (libpd/Makefile CPPFLAGS).
# It also clears Pd's per-instance editor state (copy/find buffers), whose struct is private to
# g_editor.c: extract the definition from the source being built, so it always matches.
sed -n '/^struct _instanceeditor$/,/^};$/p' src/g_editor.c > build-fuzz/pd_editor_state.h
grep -q 'copy_binbuf' build-fuzz/pd_editor_state.h && grep -q '^};$' build-fuzz/pd_editor_state.h || {
    echo "build.sh: struct _instanceeditor not found in src/g_editor.c" >&2; exit 1; }
$CC -O1 $FUZZ_CFLAGS -fsanitize=fuzzer-no-link -DPD -DUSEAPI_DUMMY -DPD_INTERNAL -DHAVE_UNISTD_H \
    -DLIBPD_EXTRA -DPDINSTANCE -DHAVE_ENDIAN_H -DHAVE_ALLOCA_H -DHAVE_LIBDL -Isrc -Ibuild-fuzz -c mayhem/harness/pd_fuzz_reset.c -o build-fuzz/pd_fuzz_reset.o

LIBS="build-fuzz/pd_fuzz_reset.o build-fuzz/libpd.a build-fuzz/lsan_off.o -lm -lpthread -ldl"
link() { # <name> <source> [extra cflags...]
    local name=$1 src=$2; shift 2
    $CC $FUZZ_CFLAGS $LIB_FUZZING_ENGINE "$@" -Isrc -Imayhem/harness \
        "$src" $LIBS -o "/mayhem/$name"
    $CC $FUZZ_CFLAGS "$@" -Isrc -Imayhem/harness \
        build-fuzz/standalone_main.o "$src" $LIBS -o "/mayhem/$name-standalone"
}
link fuzz_patch     mayhem/harness/fuzz_patch.c
link fuzz_maxpatch  mayhem/harness/fuzz_patch.c '-DPDF_PATCH_NAME="x.pat"'
link fuzz_soundfile mayhem/harness/fuzz_soundfile.c
link fuzz_oscfudi   mayhem/harness/fuzz_oscfudi.c
link fuzz_expr      mayhem/harness/fuzz_expr.c
link fuzz_textfile  mayhem/harness/fuzz_textfile.c
link fuzz_fudi      mayhem/harness/fuzz_fudi.c
link fuzz_gui       mayhem/harness/fuzz_gui.c -Wl,--wrap=addrinfo_get_list,--wrap=socket_connect

# 2) Functional self-test against libpd built with upstream's normal flags (no sanitizers).
mkdir -p build-test
make -C build-test -f ../libpd/Makefile -j"$MAYHEM_JOBS" libpd.a CC="$CC" MORECFLAGS="$COVERAGE_FLAGS"
$CC -O2 $COVERAGE_FLAGS -Isrc mayhem/test/pd_selftest.c build-test/libpd.a -lm -lpthread -ldl \
    -o build-test/pd_selftest
