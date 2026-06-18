#include "shell.h"

/* ── SIGCHLD: reap background children asynchronously ──────── */
static void handle_sigchld(int sig) {
    (void)sig;
    /* We do the real reaping in jobs_update() at the prompt.
       Just mark: nothing to do here, SA_RESTART keeps reads alive. */
}

/* ── SIGINT: shell ignores it; children get it via their group ─ */
static void handle_sigint(int sig) {
    (void)sig;
    /* Print a newline so the prompt appears on a fresh line.
       Return value intentionally ignored — signal handler context. */
    ssize_t _ignored = write(STDOUT_FILENO, "\n", 1);
    (void)_ignored;
}

/* ── SIGTSTP: shell ignores; foreground children get it ─────── */
static void handle_sigtstp(int sig) __attribute__((unused));
static void handle_sigtstp(int sig) {
    (void)sig;
    /* Shell itself should never stop — just swallow it */
}

/* ── Initialize signals for the shell process ──────────────── */
void signals_init(void) {
    struct sigaction sa;

    /* SIGCHLD */
    sa.sa_handler = handle_sigchld;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags   = SA_RESTART | SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sa, NULL);

    /* SIGINT — shell process catches to print newline */
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags   = SA_RESTART;
    sigaction(SIGINT, &sa, NULL);

    /* SIGTSTP — shell ignores */
    sa.sa_handler = SIG_IGN;
    sigaction(SIGTSTP,  &sa, NULL);
    sigaction(SIGTTIN,  &sa, NULL);
    sigaction(SIGTTOU,  &sa, NULL);

    /* SIGHUP — let it kill the shell (default) */
    sa.sa_handler = SIG_DFL;
    sigaction(SIGHUP, &sa, NULL);

    /* SIGQUIT — ignore in shell */
    sa.sa_handler = SIG_IGN;
    sigaction(SIGQUIT, &sa, NULL);
}

/* ── Restore signals for a child process ───────────────────── */
void signals_child(void) {
    signal(SIGINT,  SIG_DFL);
    signal(SIGQUIT, SIG_DFL);
    signal(SIGTSTP, SIG_DFL);
    signal(SIGTTIN, SIG_DFL);
    signal(SIGTTOU, SIG_DFL);
    signal(SIGCHLD, SIG_DFL);
}
