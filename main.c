#include "shell.h"

/* ── Global shell state ───────────────────────────────────────*/
Shell shell;

/* ── Build and print the prompt ────────────────────────────── */
static void print_prompt(void) {
    char cwd[PATH_MAX];
    if (!getcwd(cwd, sizeof(cwd))) { perror("getcwd"); return; }

    /* Shorten home directory to ~ */
    const char *home = getenv("HOME");
    char       *display = cwd;
    char        short_cwd[PATH_MAX];
    if (home && strncmp(cwd, home, strlen(home)) == 0) {
        snprintf(short_cwd, sizeof(short_cwd), "~%s", cwd + strlen(home));
        display = short_cwd;
    }

    const char *user = getenv("USER");
    char  host[256];
    gethostname(host, sizeof(host));
    /* trim domain from hostname */
    char *dot = strchr(host, '.');
    if (dot) *dot = '\0';

    char indicator = (getuid() == 0) ? '#' : '$';

    printf("\033[1;32m%s@%s\033[0m:\033[1;34m%s\033[0m%c ",
           user ? user : "user", host, display, indicator);
    fflush(stdout);
}

/* ── Read one line of input ────────────────────────────────── */
static char *read_line(void) {
    static char buf[MAX_INPUT];
    if (!fgets(buf, sizeof(buf), stdin)) return NULL;

    /* strip trailing newline */
    size_t len = strlen(buf);
    if (len > 0 && buf[len-1] == '\n') buf[--len] = '\0';

    /* handle line continuation */
    while (len > 0 && buf[len-1] == '\\') {
        buf[--len] = '\0';
        printf("> "); fflush(stdout);
        char cont[MAX_INPUT];
        if (!fgets(cont, sizeof(cont), stdin)) break;
        size_t clen = strlen(cont);
        if (clen > 0 && cont[clen-1] == '\n') cont[--clen] = '\0';
        strncat(buf, cont, sizeof(buf) - len - 1);
        len = strlen(buf);
    }

    return buf;
}

/* ── Shell initialisation ──────────────────────────────────── */
static void shell_init(void) {
    memset(&shell, 0, sizeof(shell));

    shell.interactive = isatty(STDIN_FILENO);
    shell.last_status = 0;
    shell.hist_index  = 0;

    if (shell.interactive) {
        /* become process group leader */
        shell.shell_pgid = getpid();
        if (setpgid(shell.shell_pgid, shell.shell_pgid) < 0) {
            /* already a process group leader — that's fine */
        }
        tcsetpgrp(STDIN_FILENO, shell.shell_pgid);
    }

    if (!getcwd(shell.cwd, PATH_MAX)) shell.cwd[0] = '\0';
    jobs_init();
    signals_init();
}

/* ── Source a startup file if it exists ────────────────────── */
static void source_rc(void) {
    const char *home = getenv("HOME");
    if (!home) return;

    char rc[PATH_MAX];
    snprintf(rc, sizeof(rc), "%s/.myshellrc", home);

    FILE *f = fopen(rc, "r");
    if (!f) return;

    char line[MAX_INPUT];
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        if (len > 0 && line[len-1] == '\n') line[--len] = '\0';
        if (!line[0] || line[0] == '#') continue;

        int   tok_count;
        Token    *toks = lexer_tokenize(line, &tok_count);
        Pipeline *pl   = parser_parse(toks, tok_count);
        if (pl) { executor_run(pl); parser_free_pipeline(pl); }
        lexer_free_tokens(toks, tok_count);
    }
    fclose(f);
}

/* ── Execute a script file (non-interactive) ────────────────── */
static int run_script(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { sh_error("cannot open %s: %s", path, strerror(errno)); return 1; }

    char line[MAX_INPUT];
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        if (len > 0 && line[len-1] == '\n') line[--len] = '\0';
        if (!line[0] || line[0] == '#') continue;

        int   tok_count;
        Token    *toks = lexer_tokenize(line, &tok_count);
        Pipeline *pl   = parser_parse(toks, tok_count);
        if (pl) { executor_run(pl); parser_free_pipeline(pl); }
        lexer_free_tokens(toks, tok_count);
    }
    fclose(f);
    return shell.last_status;
}

/* ── Main REPL ─────────────────────────────────────────────── */
int main(int argc, char *argv[]) {
    shell_init();

    /* non-interactive: run script */
    if (argc > 1) {
        return run_script(argv[1]);
    }

    source_rc();

    while (1) {
        if (shell.interactive) {
            jobs_update();
            print_prompt();
        }

        char *line = read_line();
        if (!line) {
            /* EOF (Ctrl-D) */
            if (shell.interactive) printf("exit\n");
            break;
        }

        /* skip blank lines */
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) continue;

        history_add(line);

        int   tok_count;
        Token    *toks = lexer_tokenize(line, &tok_count);
        Pipeline *pl   = parser_parse(toks, tok_count);

        if (pl) {
            executor_run(pl);
            parser_free_pipeline(pl);
        }

        lexer_free_tokens(toks, tok_count);
    }

    return shell.last_status;
}
