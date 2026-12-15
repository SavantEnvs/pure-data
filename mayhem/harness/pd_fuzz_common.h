/* Shared setup for the Pure Data (libpd) fuzz harnesses.
 *
 * libpd_init() may run only once per process, so the Pd instance is created once
 * (in pdf_init) and kept. Per-input isolation comes from opening a fresh patch for
 * every input and closing it afterwards (libpd_closefile frees every object, array,
 * receiver name and clock the patch created). Process-wide state a patch can change
 * is reset after every input (pdf_close):
 *  - Pd's global settings (search/temp paths, extern list, verbose, standard-path,
 *    compatibility level, perf, startup flags, audio settings) and the per-instance editor
 *    state (copy/find buffers, undo slot): pd_fuzz_reset.c;
 *  - the scratch directory under $TMPDIR, which is the cwd, the patch directory and
 *    $HOME (so "pd save-preferences" writes ~/.pdsettings there): emptied, then the
 *    harness's fixture files (pdf_fixture) are written again;
 *  - DSP is switched on again before each input.
 * Kept on purpose: the one Pd instance, its classes and the fixture contents (read-only
 * by construction). Not reset: files a patch writes at an absolute path outside the
 * scratch dir ([file delete/mkdir], [text define] write /abs/...) -- Pd resolves those
 * itself, and the harness does not filter the patch.
 */
#ifndef PD_FUZZ_COMMON_H
#define PD_FUZZ_COMMON_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* nftw, FTW_DEPTH/FTW_PHYS */
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ftw.h>
#include "z_libpd.h"

#define PDF_TICKS 8
#define PDF_IN_CH 1
#define PDF_OUT_CH 2

static char pdf_dir[1024];
static float pdf_inbuf[64 * PDF_IN_CH * PDF_TICKS];
static float pdf_outbuf[64 * PDF_OUT_CH * PDF_TICKS];

static void pdf_noprint(const char *s) { (void)s; }

void pdf_save_globals(void);    /* pd_fuzz_reset.c */
void pdf_restore_globals(void);
void pdf_close_canvases(void);
int pdf_count_canvases(void);
int pdf_editor_copy_natoms(void);

#define PDF_MAX_FIXTURES 4
static struct { const char *name; const uint8_t *data; size_t size; } pdf_fixtures[PDF_MAX_FIXTURES];
static int pdf_nfixtures;

static void pdf_init(void)
{
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !*tmp) tmp = "/tmp";
    snprintf(pdf_dir, sizeof(pdf_dir), "%s/pdfuzz-XXXXXX", tmp);
    if (!mkdtemp(pdf_dir)) { perror("mkdtemp"); abort(); }
    if (chdir(pdf_dir) != 0) { perror("chdir"); abort(); }
    setenv("HOME", pdf_dir, 1);
    if (!getenv("PDFUZZ_VERBOSE")) libpd_set_printhook(pdf_noprint);
    libpd_init();
    libpd_init_audio(PDF_IN_CH, PDF_OUT_CH, 44100);
    for (size_t i = 0; i < sizeof(pdf_inbuf) / sizeof(pdf_inbuf[0]); i++)
        pdf_inbuf[i] = (float)((int)(i % 64) - 32) / 32.f;
    pdf_save_globals();
}

static void pdf_dsp(int on)
{
    libpd_start_message(1);
    libpd_add_float((float)on);
    libpd_finish_message("pd", "dsp");
}

static int pdf_write(const char *name, const uint8_t *data, size_t size)
{
    FILE *f = fopen(name, "wb");
    if (!f) return -1;
    if (size && fwrite(data, 1, size, f) != size) { fclose(f); return -1; }
    fclose(f);
    return 0;
}

/* a file the harness itself provides (its fixed patch): written now and again after
 * every input, when the scratch dir is emptied. data must stay valid (static). */
static void pdf_fixture(const char *name, const char *data, size_t size)
{
    if (pdf_nfixtures >= PDF_MAX_FIXTURES || pdf_write(name, (const uint8_t *)data, size) != 0)
        abort();
    pdf_fixtures[pdf_nfixtures].name = name;
    pdf_fixtures[pdf_nfixtures].data = (const uint8_t *)data;
    pdf_fixtures[pdf_nfixtures].size = size;
    pdf_nfixtures++;
}

static int pdf_rm(const char *path, const struct stat *st, int flag, struct FTW *ftw)
{
    (void)st; (void)flag;
    if (ftw->level > 0) remove(path);
    return 0;
}

static void pdf_tick(int ticks)
{
    libpd_process_float(ticks, pdf_inbuf, pdf_outbuf);
}

/* open <name> from the scratch dir with DSP on */
static void *pdf_open(const char *name)
{
    pdf_dsp(1);
    return libpd_openfile(name, pdf_dir);
}

/* p is not freed by itself: the input may already have closed it ("; pd-x.pd menuclose"),
 * and it is a root canvas, so pdf_close_canvases frees it if it is still alive */
static void pdf_close(void *p)
{
    (void)p;
    if (getenv("PDFUZZ_VERBOSE"))
        fprintf(stderr, "pdfuzz: closing %d toplevel canvas(es)\n", pdf_count_canvases());
    pdf_close_canvases();
    if (getenv("PDFUZZ_VERBOSE"))
        fprintf(stderr, "pdfuzz: %d toplevel canvas(es) left, copy buffer %d atom(s)\n",
                pdf_count_canvases(), pdf_editor_copy_natoms());
    pdf_restore_globals();
    if (getenv("PDFUZZ_VERBOSE"))
        fprintf(stderr, "pdfuzz: after reset, copy buffer %d atom(s)\n", pdf_editor_copy_natoms());
    if (chdir(pdf_dir) != 0) { perror("chdir"); abort(); }
    nftw(pdf_dir, pdf_rm, 16, FTW_DEPTH | FTW_PHYS);
    for (int i = 0; i < pdf_nfixtures; i++)
        if (pdf_write(pdf_fixtures[i].name, pdf_fixtures[i].data, pdf_fixtures[i].size) != 0)
            abort();
}

#endif
