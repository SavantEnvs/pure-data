/* fuzz_gui: the input is a Pd patch file, opened with a GUI attached, so that the
 * editor exists and messages the patch sends to its own canvas ("pd-x.pd mouse ...",
 * motion, mouseup, key, editmode, ...; usually from a loadbang -> [delay] -> message
 * box) run the interactive code a user's clicks run: g_editor.c canvas_doclick/key,
 * g_rtext.c, g_scalar.c/g_template.c scalar and plot clicks, g_undo.c, and every
 * object's vis/draw code (skipped when headless, as in fuzz_patch).
 *
 * The GUI is a stub: one end of an AF_UNIX socketpair, drained and discarded by a
 * thread. No network is used (Mayhem's sandbox has none): while libpd_start_gui
 * runs, the link-time wraps below (-Wl,--wrap=addrinfo_get_list,--wrap=socket_connect)
 * hand Pd's "connect to an existing GUI" path an AF_UNIX address instead of resolving
 * localhost, and replace the socket it created with our socketpair end; at any other
 * time (e.g. [netsend] in a fuzzed patch) the real functions run. After connecting,
 * the harness sends the two messages the real GUI sends back: "pd init" with font
 * metrics (which turns the GUI on, glob_initfromgui -> sys_doneglobinit) and
 * "pd ping" after each flush (the flow-control acknowledgement, glob_ping). Nothing
 * read from the socket influences Pd, so each input's result depends only on it. */
#include "pd_fuzz_common.h"
#include <errno.h>
#include <netdb.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>

extern int sys_guisetportnumber; /* s_main.c: port of an already running GUI */

static int gui_pair[2] = {-1, -1};
static int faking_gui = 0;

int __real_addrinfo_get_list(struct addrinfo **ailist, const char *hostname,
                             int port, int protocol);
int __real_socket_connect(int sock, const struct sockaddr *addr, socklen_t addrlen,
                          float timeout);

int __wrap_addrinfo_get_list(struct addrinfo **ailist, const char *hostname,
                             int port, int protocol)
{
    if (!faking_gui) return __real_addrinfo_get_list(ailist, hostname, port, protocol);
    /* one block, like glibc's getaddrinfo, so freeaddrinfo() frees it */
    struct addrinfo *ai = calloc(1, sizeof(*ai) + sizeof(struct sockaddr_un));
    if (!ai) return EAI_MEMORY;
    struct sockaddr_un *sun = (struct sockaddr_un *)(ai + 1);
    sun->sun_family = AF_UNIX;
    ai->ai_family = AF_UNIX;
    ai->ai_socktype = protocol;
    ai->ai_protocol = 0;
    ai->ai_addr = (struct sockaddr *)sun;
    ai->ai_addrlen = sizeof(*sun);
    *ailist = ai;
    return 0;
}

int __wrap_socket_connect(int sock, const struct sockaddr *addr, socklen_t addrlen,
                          float timeout)
{
    if (!faking_gui) return __real_socket_connect(sock, addr, addrlen, timeout);
    return dup2(gui_pair[0], sock) < 0 ? -1 : 0;
}

static void *drain(void *arg)
{
    (void)arg;
    char buf[65536];
    for (;;)
    {
        ssize_t n = read(gui_pair[1], buf, sizeof(buf));
        if (n > 0 || (n < 0 && errno == EINTR)) continue;
        break;
    }
    return NULL;
}

static void gui_sync(void)
{
    for (int i = 0; i < 4; i++)
    {
        libpd_poll_gui();
        libpd_message("pd", "ping", 0, NULL);
    }
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    pdf_init();

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, gui_pair) != 0)
    {
        perror("gui stub socketpair");
        abort();
    }
    pthread_t th;
    if (pthread_create(&th, NULL, drain, NULL) != 0) abort();
    pthread_detach(th);

    sys_guisetportnumber = 1; /* any nonzero: "connect to a running GUI" */
    faking_gui = 1;
    int rc = libpd_start_gui(pdf_dir);
    faking_gui = 0;
    if (rc != 0)
    {
        fprintf(stderr, "fuzz_gui: libpd_start_gui failed\n");
        abort();
    }
    /* "pd init <dir> <tclversion> <size width height> x 6": what pd-gui sends on startup */
    static const int fonts[6][3] = {
        {8, 5, 11}, {10, 6, 13}, {12, 7, 16}, {16, 10, 19}, {24, 14, 29}, {36, 22, 44}};
    t_atom a[2 + 18];
    libpd_set_symbol(a, pdf_dir);
    libpd_set_float(a + 1, 8.6f);
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 3; j++) libpd_set_float(a + 2 + 3 * i + j, (float)fonts[i][j]);
    libpd_message("pd", "init", 20, a);
    gui_sync();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (pdf_write("x.pd", data, size) != 0) return 0;
    void *p = pdf_open("x.pd");
    gui_sync();
    for (int i = 0; i < PDF_TICKS; i++)
    {
        pdf_tick(1);
        gui_sync();
    }
    pdf_close(p);
    gui_sync();
    return 0;
}
