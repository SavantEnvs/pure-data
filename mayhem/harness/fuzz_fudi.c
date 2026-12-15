/* fuzz_fudi: the input is a FUDI message stream as [netreceive] (or the GUI socket)
 * gets it: text parsed by [fudiparse] (binbuf_text: escapes, $-args, ';' and ','
 * separators), each message then delivered to a subpatch canvas, i.e. Pd's dynamic
 * patching interface (obj, msg, connect, clear, ...; g_canvas.c, g_editor.c,
 * g_text.c) — the same path a remote "pd-<name> ..." FUDI message takes. */
#include "pd_fuzz_common.h"

static const char patch[] =
    "#N canvas 0 0 450 300 12;\n"
    "#X obj 10 10 r fin;\n"
    "#X obj 10 40 fudiparse;\n"
    "#X obj 10 70 list trim;\n"
    "#X obj 10 100 s pd-dyn;\n"
    "#N canvas 0 0 450 300 dyn 0;\n"
    "#X obj 10 10 inlet;\n"
    "#X obj 10 40 outlet~;\n"
    "#X restore 200 10 pd dyn;\n"
    "#X obj 200 40 dac~;\n"
    "#X connect 0 0 1 0;\n"
    "#X connect 1 0 2 0;\n"
    "#X connect 2 0 3 0;\n"
    "#X connect 4 0 5 0;\n";

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    pdf_init();
    pdf_fixture("fd.pd", patch, sizeof(patch) - 1);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size > 65507) return -1; /* one UDP datagram at most, as [netreceive -u] */
    void *p = pdf_open("fd.pd");
    if (!p) abort();
    t_atom *a = (t_atom *)malloc((size ? size : 1) * sizeof(t_atom));
    for (size_t i = 0; i < size; i++) libpd_set_float(a + i, data[i]);
    libpd_list("fin", (int)size, a);
    free(a);
    pdf_tick(2);
    pdf_close(p);
    return 0;
}
