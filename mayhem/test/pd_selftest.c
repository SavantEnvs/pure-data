/* pd_selftest: known-answer functional tests for Pure Data, run through libpd
 * (built by mayhem/build.sh with the project's normal flags). Each test opens a
 * small patch, sends messages, and compares everything the patch [print]s with the
 * expected text. Prints one "PASS <name>" / "FAIL <name>" line per test. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "z_libpd.h"

static char out[8192];
static void hook(const char *s) { strncat(out, s, sizeof(out) - strlen(out) - 1); }

static char dir[1024];
static int npass, nfail;

static void *open_patch(const char *name, const char *text)
{
    char path[2048];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "w");
    if (!f) { perror(path); exit(2); }
    fputs(text, f);
    fclose(f);
    return libpd_openfile(name, dir);
}

static void check(const char *name, const char *expect)
{
    if (!strcmp(out, expect)) { printf("PASS %s\n", name); npass++; }
    else
    {
        printf("FAIL %s\n  expected: [%s]\n  got:      [%s]\n", name, expect, out);
        nfail++;
    }
    out[0] = 0;
}

int main(int argc, char **argv)
{
    float inb[64], outb[128];
    const char *src = argc > 1 ? argv[1] : ".";
    const char *tmp = getenv("TMPDIR");
    snprintf(dir, sizeof(dir), "%s/pdselftest-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    if (!mkdtemp(dir)) { perror("mkdtemp"); return 2; }
    libpd_set_printhook(hook);
    libpd_init();
    libpd_init_audio(1, 2, 44100);
    memset(inb, 0, sizeof(inb));
    out[0] = 0;

    /* 1. expr arithmetic */
    void *p = open_patch("t1.pd",
        "#N canvas 0 0 450 300 12;\n"
        "#X obj 10 10 r t1;\n#X obj 10 40 expr \\$f1*2+1 \\; pow(\\$f1 \\, 2);\n"
        "#X obj 10 70 print A;\n#X obj 100 70 print B;\n"
        "#X connect 0 0 1 0;\n#X connect 1 0 2 0;\n#X connect 1 1 3 0;\n");
    libpd_float("t1", 3);
    check("expr", "B: 9\nA: 7\n");
    libpd_closefile(p);

    /* 2. [list store] insert/delete/get (x_list.c) */
    p = open_patch("t2.pd",
        "#N canvas 0 0 450 300 12;\n"
        "#X obj 10 10 r t2;\n#X obj 10 40 list store 1 2 3 4;\n"
        "#X obj 10 70 print L;\n#X connect 0 0 1 0;\n#X connect 1 0 2 0;\n");
    {
        t_atom a[2];
        libpd_set_float(a, 1); libpd_set_float(a + 1, 1);
        libpd_message("t2", "delete", 2, a);
        libpd_set_float(a, 9); libpd_set_float(a + 1, 0);
        libpd_message("t2", "insert", 2, a);
        libpd_bang("t2");
    }
    check("list-store", "L: 1 3 4 0\n");
    libpd_closefile(p);

    /* 3. soundfiler reads a known WAV and AIFF */
    p = open_patch("t3.pd",
        "#N canvas 0 0 450 300 12;\n"
        "#X obj 10 10 r t3;\n#X obj 10 40 soundfiler;\n#X obj 10 70 print S;\n"
        "#X obj 100 10 table t3a;\n"
        "#X connect 0 0 1 0;\n#X connect 1 0 2 0;\n");
    {
        char wav[2048], aif[2048];
        t_atom a[3];
        snprintf(wav, sizeof(wav), "%s/doc/sound/voice.wav", src);
        snprintf(aif, sizeof(aif), "%s/doc/sound/bell.aiff", src);
        libpd_set_symbol(a, "-resize"); libpd_set_symbol(a + 1, wav); libpd_set_symbol(a + 2, "t3a");
        libpd_message("t3", "read", 3, a);
        libpd_set_symbol(a + 1, aif);
        libpd_message("t3", "read", 3, a);
    }
    check("soundfiler", "S: 67569\nS: 169735\n");
    libpd_closefile(p);

    /* 4. OSC format -> parse round trip, FUDI format -> parse */
    p = open_patch("t4.pd",
        "#N canvas 0 0 450 300 12;\n"
        "#X obj 10 10 r t4;\n#X obj 10 40 oscformat foo bar;\n#X obj 10 70 oscparse;\n"
        "#X obj 10 100 print O;\n#X obj 200 10 r t4f;\n#X obj 200 40 fudiformat;\n"
        "#X obj 200 70 fudiparse;\n#X obj 200 100 print F;\n#X obj 300 40 print FB;\n"
        "#X connect 0 0 1 0;\n#X connect 1 0 2 0;\n#X connect 2 0 3 0;\n"
        "#X connect 4 0 5 0;\n#X connect 5 0 6 0;\n#X connect 6 0 7 0;\n#X connect 5 0 8 0;\n");
    {
        t_atom a[2];
        libpd_set_float(a, 5); libpd_set_symbol(a + 1, "hi");
        libpd_list("t4", 2, a);
        libpd_list("t4f", 2, a);
    }
    check("osc-fudi", "O: list foo bar 5 hi\nF: 5 hi\nFB: 108 105 115 116 32 53 32 104 105 59 10\n");
    libpd_closefile(p);

    /* 5. [text define] parses a file read with -c, [text get] reads lines back */
    {
        char path[2048];
        snprintf(path, sizeof(path), "%s/t5.txt", dir);
        FILE *f = fopen(path, "w");
        fputs("1 2 3\nfoo bar\n7\n", f);
        fclose(f);
    }
    p = open_patch("t5.pd",
        "#N canvas 0 0 450 300 12;\n"
        "#X obj 10 10 r t5;\n#X obj 10 40 text define t5t;\n#X obj 200 10 r t5g;\n"
        "#X obj 200 40 text get t5t;\n#X obj 200 70 print T;\n#X obj 300 10 r t5s;\n"
        "#X obj 300 40 text size t5t;\n#X obj 300 70 print N;\n"
        "#X connect 0 0 1 0;\n#X connect 2 0 3 0;\n#X connect 3 0 4 0;\n"
        "#X connect 5 0 6 0;\n#X connect 6 0 7 0;\n");
    {
        t_atom a[2];
        libpd_set_symbol(a, "-c"); libpd_set_symbol(a + 1, "t5.txt");
        libpd_message("t5", "read", 2, a);
        libpd_bang("t5s");
        libpd_float("t5g", 1);
        libpd_float("t5g", 0);
    }
    check("text", "N: 3\nT: list foo bar\nT: 1 2 3\n");
    libpd_closefile(p);

    /* 6. DSP: osc~ -> snapshot~ after a few ticks gives cos(2*pi*f*t) */
    p = open_patch("t6.pd",
        "#N canvas 0 0 450 300 12;\n"
        "#X obj 10 10 sig~ 0.25;\n#X obj 10 40 *~ 4;\n#X obj 10 70 snapshot~;\n"
        "#X obj 100 10 r t6;\n#X obj 10 100 print D;\n"
        "#X connect 0 0 1 0;\n#X connect 1 0 2 0;\n#X connect 3 0 2 0;\n#X connect 2 0 4 0;\n");
    libpd_start_message(1); libpd_add_float(1); libpd_finish_message("pd", "dsp");
    libpd_process_float(1, inb, outb);
    libpd_process_float(1, inb, outb);
    libpd_bang("t6");
    check("dsp", "D: 1\n");
    libpd_closefile(p);

    printf("RESULT passed=%d failed=%d\n", npass, nfail);
    return nfail ? 1 : 0;
}
