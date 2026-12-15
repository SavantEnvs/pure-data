/* fuzz_soundfile: the input is a sound file (WAV, AIFF, CAF or NeXT/Sun .snd; Pd picks
 * the type from the header, d_soundfile*.c). A fixed patch reads it into an array
 * with [soundfiler] ("read -resize ..."), the way a patch loads a user's sample. */
#include "pd_fuzz_common.h"

static const char patch[] =
    "#N canvas 0 0 450 300 12;\n"
    "#X obj 10 10 r sfin;\n"
    "#X obj 10 40 soundfiler;\n"
    "#X obj 10 70 s sfout;\n"
    "#X obj 100 10 table sfa1;\n"
    "#X obj 100 40 table sfa2;\n"
    "#X obj 200 10 r sfa1-play;\n"
    "#X obj 200 40 tabplay~ sfa1;\n"
    "#X obj 200 70 dac~;\n"
    "#X connect 0 0 1 0;\n"
    "#X connect 1 0 2 0;\n"
    "#X connect 5 0 6 0;\n"
    "#X connect 6 0 7 0;\n";

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    pdf_init();
    pdf_fixture("sf.pd", patch, sizeof(patch) - 1);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    t_atom a[6];
    if (pdf_write("x.wav", data, size) != 0) return 0;
    void *p = pdf_open("sf.pd");
    if (!p) abort();
    libpd_set_symbol(a + 0, "-resize");
    libpd_set_symbol(a + 1, "-maxsize");
    libpd_set_float(a + 2, 100000);
    libpd_set_symbol(a + 3, "x.wav");
    libpd_set_symbol(a + 4, "sfa1");
    libpd_set_symbol(a + 5, "sfa2");
    libpd_message("sfin", "read", 6, a);
    libpd_bang("sfa1-play");
    pdf_tick(PDF_TICKS);
    pdf_close(p);
    return 0;
}
