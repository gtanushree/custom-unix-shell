#include "shell.h"

/* ── Built-in table ────────────────────────────────────────── */
typedef struct {
    const char *name;
    int (*fn)(Command *);
} Builtin;

/* forward declarations */
static int bi_cd(Command *c);
static int bi_pwd(Command *c);
static int bi_exit(Command *c);
static int bi_echo(Command *c);
static int bi_type(Command *c);
static int bi_history(Command *c);
static int bi_jobs(Command *c);
static int bi_fg(Command *c);
static int bi_bg(Command *c);
static int bi_export(Command *c);
static int bi_unset(Command *c);

static Builtin builtins[] = {
    { "cd",      bi_cd      },
    { "pwd",     bi_pwd     },
    { "exit",    bi_exit    },
    { "echo",    bi_echo    },
    { "type",    bi_type    },
    { "history", bi_history },
    { "jobs",    bi_jobs    },
    { "fg",      bi_fg      },
    { "bg",      bi_bg      },
    { "export",  bi_export  },
    { "unset",   bi_unset   },
    { NULL, NULL }
};

int builtin_is(const char *name) {
    for (int i = 0; builtins[i].name; i++)
        if (strcmp(builtins[i].name, name) == 0) return 1;
    return 0;
}

int builtin_dispatch(Command *cmd) {
    if (!cmd->argc) return 0;
    for (int i = 0; builtins[i].name; i++)
        if (strcmp(builtins[i].name, cmd->argv[0]) == 0)
            return builtins[i].fn(cmd);
    return 127;  /* not found — shouldn't happen if builtin_is was checked */
}

/* ── cd ────────────────────────────────────────────────────── */
static int bi_cd(Command *c) {
    const char *dir;

    if (c->argc < 2) {
        dir = getenv("HOME");
        if (!dir) { sh_error("cd: HOME not set"); return 1; }
    } else if (strcmp(c->argv[1], "-") == 0) {
        dir = getenv("OLDPWD");
        if (!dir) { sh_error("cd: OLDPWD not set"); return 1; }
        printf("%s\n", dir);
    } else {
        dir = c->argv[1];
    }

    char *expanded = sh_expand_tilde(dir);

    char old[PATH_MAX];
    if (!getcwd(old, sizeof(old))) old[0] = '\0';

    if (chdir(expanded) < 0) {
        sh_error("cd: %s: %s", expanded, strerror(errno));
        free(expanded);
        return 1;
    }
    free(expanded);

    setenv("OLDPWD", old, 1);
    if (!getcwd(shell.cwd, PATH_MAX)) shell.cwd[0] = '\0';
    setenv("PWD", shell.cwd, 1);
    return 0;
}

/* ── pwd ───────────────────────────────────────────────────── */
static int bi_pwd(Command *c) {
    (void)c;
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd))) printf("%s\n", cwd);
    else { sh_error("pwd: %s", strerror(errno)); return 1; }
    return 0;
}

/* ── exit ──────────────────────────────────────────────────── */
static int bi_exit(Command *c) {
    int code = (c->argc > 1) ? atoi(c->argv[1]) : shell.last_status;
    printf("exit\n");
    exit(code);
}

/* ── echo ──────────────────────────────────────────────────── */
static int bi_echo(Command *c) {
    int newline  = 1;
    int escapes  = 1;   /* always interpret \n \t etc — matches common behaviour */
    int start    = 1;

    /* parse flags: -n, -e, -E and combinations like -ne */
    while (start < c->argc && c->argv[start][0] == '-') {
        const char *f = c->argv[start] + 1;
        if (!*f) break;  /* bare "-" is not a flag */
        int valid = 1;
        for (const char *fp = f; *fp; fp++) {
            if (*fp == 'n') newline = 0;
            else if (*fp == 'e') escapes = 1;
            else if (*fp == 'E') escapes = 0;
            else { valid = 0; break; }
        }
        if (!valid) break;
        start++;
    }

    for (int i = start; i < c->argc; i++) {
        if (i > start) putchar(' ');

        const char *s = c->argv[i];
        while (*s) {
            if (escapes && *s == '\\' && *(s+1)) {
                s++;
                switch (*s) {
                    case 'n': putchar('\n'); break;
                    case 't': putchar('\t'); break;
                    case 'r': putchar('\r'); break;
                    case '\\': putchar('\\'); break;
                    case 'a': putchar('\a'); break;
                    case 'b': putchar('\b'); break;
                    case 'e': putchar('\033'); break;
                    case '0': {   /* octal \0NNN */
                        int val = 0, cnt = 0;
                        s++;
                        while (cnt < 3 && *s >= '0' && *s <= '7')
                            { val = val*8 + (*s++ - '0'); cnt++; }
                        putchar(val);
                        continue;
                    }
                    default:  putchar('\\'); putchar(*s); break;
                }
            } else {
                putchar(*s);
            }
            s++;
        }
    }
    if (newline) putchar('\n');
    return 0;
}

/* ── type ──────────────────────────────────────────────────── */
static int bi_type(Command *c) {
    if (c->argc < 2) { sh_error("type: missing argument"); return 1; }
    int rc = 0;
    for (int i = 1; i < c->argc; i++) {
        if (builtin_is(c->argv[i])) {
            printf("%s is a shell builtin\n", c->argv[i]);
        } else {
            char *path = sh_which(c->argv[i]);
            if (path) {
                printf("%s is %s\n", c->argv[i], path);
                free(path);
            } else {
                sh_error("type: %s: not found", c->argv[i]);
                rc = 1;
            }
        }
    }
    return rc;
}

/* ── history ───────────────────────────────────────────────── */
static int bi_history(Command *c) {
    int n = -1;
    if (c->argc > 1) n = atoi(c->argv[1]);
    int start = (n > 0 && n < shell.hist_count) ? shell.hist_count - n : 0;
    for (int i = start; i < shell.hist_count; i++)
        printf("%5d  %s\n", shell.history[i].index, shell.history[i].line);
    return 0;
}

/* ── jobs ──────────────────────────────────────────────────── */
static int bi_jobs(Command *c) {
    (void)c;
    jobs_update();
    jobs_print_all();
    return 0;
}

/* ── fg ────────────────────────────────────────────────────── */
static int bi_fg(Command *c) {
    Job *j = NULL;
    if (c->argc < 2) {
        /* find most recent stopped or running job */
        for (int i = shell.job_count - 1; i >= 0; i--) {
            if (shell.jobs[i].state != JOB_DONE) { j = &shell.jobs[i]; break; }
        }
    } else {
        int id = atoi(c->argv[1] + (c->argv[1][0] == '%' ? 1 : 0));
        j = job_find_by_id(id);
    }

    if (!j) { sh_error("fg: no current job"); return 1; }

    printf("%s\n", j->cmdline);
    job_put_foreground(j, j->state == JOB_STOPPED);
    return shell.last_status;
}

/* ── bg ────────────────────────────────────────────────────── */
static int bi_bg(Command *c) {
    Job *j = NULL;
    if (c->argc < 2) {
        for (int i = shell.job_count - 1; i >= 0; i--) {
            if (shell.jobs[i].state == JOB_STOPPED) { j = &shell.jobs[i]; break; }
        }
    } else {
        int id = atoi(c->argv[1] + (c->argv[1][0] == '%' ? 1 : 0));
        j = job_find_by_id(id);
    }

    if (!j) { sh_error("bg: no current job"); return 1; }
    if (j->state != JOB_STOPPED) { sh_error("bg: job already running"); return 1; }

    job_put_background(j, 1);
    printf("[%d]+ %s &\n", j->id, j->cmdline);
    return 0;
}

/* ── export ────────────────────────────────────────────────── */
static int bi_export(Command *c) {
    if (c->argc < 2) {
        /* print all exported vars */
        extern char **environ;
        for (char **e = environ; *e; e++) printf("export %s\n", *e);
        return 0;
    }
    for (int i = 1; i < c->argc; i++) {
        char *eq = strchr(c->argv[i], '=');
        if (eq) {
            char name[256];
            int  len = eq - c->argv[i];
            strncpy(name, c->argv[i], len);
            name[len] = '\0';
            setenv(name, eq + 1, 1);
        } else {
            /* just mark for export — value already in environment */
            char *val = getenv(c->argv[i]);
            if (val) setenv(c->argv[i], val, 1);
        }
    }
    return 0;
}

/* ── unset ─────────────────────────────────────────────────── */
static int bi_unset(Command *c) {
    for (int i = 1; i < c->argc; i++) unsetenv(c->argv[i]);
    return 0;
}
