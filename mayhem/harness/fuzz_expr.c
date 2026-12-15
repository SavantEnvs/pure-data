/* fuzz_expr: the input is the expression an [expr], [expr~] or [fexpr~] object is
 * created with (x_vexp.c lexer/parser, x_vexp_fun.c functions, x_vexp_if.c table and
 * variable access). The first byte picks the object; the rest is its argument text,
 * written into a patch with Pd's file-format escaping (\$, \;, \, and \\) so the whole
 * input stays one object box, as Pd itself saves it. The object then evaluates
 * floats and signals for a few ticks. */
#include "pd_fuzz_common.h"

static const char head[] =
    "#N canvas 0 0 450 300 12;\n"
    "#X obj 10 10 r ef1;\n"
    "#X obj 100 10 r ef2;\n"
    "#X obj 10 40 sig~ 0.5;\n"
    "#X obj 300 10 table et1 16;\n"
    "#X obj 300 40 value ev1;\n"
    "#X obj ";
static const char tail[] =
    ";\n"
    "#X obj 10 160 dac~;\n"
    "#X connect 0 0 5 0;\n"
    "#X connect 1 0 5 1;\n"
    "#X connect 0 0 2 0;\n"
    "#X connect 2 0 5 0;\n"
    "#X connect 5 0 6 0;\n";

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    pdf_init();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const char *const kinds[] = {"10 100 expr ", "10 100 expr~ ", "10 100 fexpr~ "};
    if (size < 1) return -1;
    const char *kind = kinds[data[0] % 3];
    size_t cap = sizeof(head) + strlen(kind) + 2 * size + sizeof(tail);
    char *buf = (char *)malloc(cap), *q = buf;
    memcpy(q, head, sizeof(head) - 1); q += sizeof(head) - 1;
    memcpy(q, kind, strlen(kind)); q += strlen(kind);
    for (size_t i = 1; i < size; i++)
    {
        char c = (char)data[i];
        if (c == '$' || c == ';' || c == ',' || c == '\\') *q++ = '\\';
        *q++ = c;
    }
    memcpy(q, tail, sizeof(tail) - 1); q += sizeof(tail) - 1;
    int w = pdf_write("e.pd", (const uint8_t *)buf, (size_t)(q - buf));
    free(buf);
    if (w != 0) return 0;
    void *p = pdf_open("e.pd");
    libpd_float("ef2", 3);
    libpd_float("ef1", 2);
    pdf_tick(2);
    libpd_float("ef1", -7.25f);
    libpd_bang("ef1");
    pdf_tick(2);
    pdf_close(p);
    return 0;
}
