/* fuzz_oscfudi: the input is a raw network packet as [oscparse] or [fudiparse] gets it
 * (a list of byte values, the way [netreceive -b] / [netreceive -u -b] hands packets
 * to them). The first byte picks the parser; the rest is the packet. The parsed
 * message is formatted again ([oscformat] / [fudiformat]) and re-parsed. */
#include "pd_fuzz_common.h"

static const char patch[] =
    "#N canvas 0 0 450 300 12;\n"
    "#X obj 10 10 r oscin;\n"
    "#X obj 10 40 oscparse;\n"
    "#X obj 10 70 list trim;\n"
    "#X obj 10 100 oscformat fz;\n"
    "#X obj 10 130 oscparse;\n"
    "#X obj 200 10 r fudiin;\n"
    "#X obj 200 40 fudiparse;\n"
    "#X obj 200 70 fudiformat;\n"
    "#X obj 200 100 fudiparse;\n"
    "#X obj 200 130 fudiformat -u;\n"
    "#X obj 200 160 fudiparse;\n"
    "#X connect 0 0 1 0;\n"
    "#X connect 1 0 3 0;\n"
    "#X connect 3 0 4 0;\n"
    "#X connect 5 0 6 0;\n"
    "#X connect 6 0 7 0;\n"
    "#X connect 7 0 8 0;\n"
    "#X connect 6 0 9 0;\n"
    "#X connect 9 0 10 0;\n";

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    pdf_init();
    pdf_fixture("of.pd", patch, sizeof(patch) - 1);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1) return -1;
    /* a Pd message is limited by the receiving buffer only; keep a packet-sized cap
       (UDP max payload) so one input stays one packet */
    if (size - 1 > 65507) return -1;
    void *p = pdf_open("of.pd");
    if (!p) abort();
    const char *recv = (data[0] & 1) ? "fudiin" : "oscin";
    size_t n = size - 1;
    t_atom *a = (t_atom *)malloc((n ? n : 1) * sizeof(t_atom));
    for (size_t i = 0; i < n; i++) libpd_set_float(a + i, data[1 + i]);
    libpd_list(recv, (int)n, a);
    free(a);
    pdf_tick(1);
    pdf_close(p);
    return 0;
}
