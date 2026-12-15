/* fuzz_textfile: the input is a text/data file that patch objects read with their
 * "read" method: [text define] (read -c), [qlist], [textfile] (read ... cr) and an
 * [array define] (garray read of floats) — binbuf_read and x_text.c/x_qlist.
 * After reading, the contents are walked: text get/size/search/sequence, qlist
 * rewind+next (which sends each line to its named receiver, as qlist does) and
 * textfile bang. */
#include "pd_fuzz_common.h"

static const char patch[] =
    "#N canvas 0 0 450 300 12;\n"
    "#X obj 10 10 r tdin;\n"            /* 0 */
    "#X obj 10 40 text define -k tx1;\n" /* 1 */
    "#X obj 10 70 r tqin;\n"            /* 2 */
    "#X obj 10 100 qlist;\n"            /* 3 */
    "#X obj 10 130 r tfin;\n"           /* 4 */
    "#X obj 10 160 textfile;\n"         /* 5 */
    "#X obj 200 10 array define tar1 64;\n" /* 6 */
    "#X obj 200 40 r tget;\n"           /* 7 */
    "#X obj 200 70 text get tx1;\n"     /* 8 */
    "#X obj 200 100 r tsize;\n"         /* 9 */
    "#X obj 200 130 text size tx1;\n"   /* 10 */
    "#X obj 200 160 r tsearch;\n"       /* 11 */
    "#X obj 200 190 text search tx1 > 1;\n" /* 12 */
    "#X obj 200 220 r tseq;\n"          /* 13 */
    "#X obj 200 250 text sequence tx1 -g;\n" /* 14 */
    "#X obj 200 280 text tolist tx1;\n" /* 15 */
    "#X obj 400 10 r ttl;\n"            /* 16 */
    "#X obj 400 40 text fromlist tx2;\n" /* 17 */
    "#X obj 400 70 text define tx2;\n"  /* 18 */
    "#X connect 0 0 1 0;\n"
    "#X connect 2 0 3 0;\n"
    "#X connect 4 0 5 0;\n"
    "#X connect 7 0 8 0;\n"
    "#X connect 9 0 10 0;\n"
    "#X connect 11 0 12 0;\n"
    "#X connect 13 0 14 0;\n"
    "#X connect 16 0 15 0;\n"
    "#X connect 15 0 17 0;\n";

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    pdf_init();
    pdf_fixture("tx.pd", patch, sizeof(patch) - 1);
    return 0;
}

static void msg1(const char *recv, const char *sel, const char *s1, const char *s2)
{
    t_atom a[2];
    int n = 0;
    if (s1) libpd_set_symbol(a + n++, s1);
    if (s2) libpd_set_symbol(a + n++, s2);
    libpd_message(recv, sel, n, a);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (pdf_write("x.txt", data, size) != 0) return 0;
    void *p = pdf_open("tx.pd");
    if (!p) abort();
    msg1("tdin", "read", "-c", "x.txt");
    msg1("tqin", "read", "x.txt", NULL);
    msg1("tfin", "read", "x.txt", "cr");
    msg1("tar1", "read", "x.txt", NULL);
    libpd_bang("tsize");
    for (int i = 0; i < 4; i++) libpd_float("tget", (float)i);
    libpd_float("tsearch", 2);
    libpd_bang("ttl");
    libpd_message("tseq", "line", 0, NULL);
    for (int i = 0; i < 4; i++) libpd_bang("tseq");
    libpd_message("tqin", "rewind", 0, NULL);
    for (int i = 0; i < 4; i++) libpd_message("tqin", "next", 0, NULL);
    libpd_message("tfin", "rewind", 0, NULL);
    for (int i = 0; i < 4; i++) libpd_bang("tfin");
    pdf_tick(PDF_TICKS);
    pdf_close(p);
    return 0;
}
