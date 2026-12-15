/* fuzz_patch: the input is a Pd patch file (.pd). libpd_openfile parses it
 * (m_binbuf.c binbuf_text/binbuf_eval), creates every object it names (g_*.c, x_*.c,
 * d_*.c and the extra/ externals), runs loadbangs, then the patch runs for a few DSP
 * ticks (clocks, signal objects) before it is closed. Doubles as the Max import
 * target when built with -DPDF_PATCH_NAME="\"x.pat\"": binbuf_evalfile then takes
 * the .pat/.mxt import branch (binbuf_convert, maxtopd). */
#include "pd_fuzz_common.h"

#ifndef PDF_PATCH_NAME
#define PDF_PATCH_NAME "x.pd"
#endif

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    pdf_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (pdf_write(PDF_PATCH_NAME, data, size) != 0) return 0;
    void *p = pdf_open(PDF_PATCH_NAME);
    pdf_tick(PDF_TICKS);
    pdf_close(p);
    return 0;
}
